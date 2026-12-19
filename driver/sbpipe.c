// SPDX-License-Identifier: GPL-2.0
/*
 * sbpipe - Character device driver hoat dong nhu pipe vong tron co gioi han.
 * Phat trien tu simplebuf.c cho hai thiet bi /dev/sbpipe0 va /dev/sbpipe1.
 */
#include <asm/barrier.h>
#include <linux/cdev.h>
#include <linux/compiler.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/poll.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/smp.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <linux/wait.h>

#define DEVICE_NAME      "sbpipe"
#define DEVICE_COUNT     2
#define DEFAULT_CAPACITY 4096
#define ATOMIC_SIZE      64

static unsigned int capacity = DEFAULT_CAPACITY;
module_param(capacity, uint, 0444);
MODULE_PARM_DESC(capacity, "FIFO capacity per device in bytes (minimum 64)");

struct sbpipe_device {
	struct cdev cdev;
	dev_t devt;
	char *buffer;
	char *scratch;
	size_t head;
	size_t tail;
	size_t count;
	size_t writers;
	struct mutex lock;
	wait_queue_head_t read_queue;
	wait_queue_head_t write_queue;
};

static dev_t first_dev;
static struct sbpipe_device devices[DEVICE_COUNT];
static struct class *sbpipe_class;
static bool devices_ready;

static void sbpipe_free_buffers(void)
{
	int i;

	for (i = 0; i < DEVICE_COUNT; i++) {
		kvfree(devices[i].buffer);
		devices[i].buffer = NULL;
		devices[i].scratch = NULL;
	}
}

static int sbpipe_open(struct inode *inode, struct file *filp)
{
	struct sbpipe_device *dev;
	int ret;

	if (!smp_load_acquire(&devices_ready))          /* Chưa sẵn sàng */
		return -ENODEV;

	dev = container_of(inode->i_cdev, struct sbpipe_device, cdev);
	filp->private_data = dev;                       /* Lưu cho lần đọc, ghi sau */

	ret = stream_open(inode, filp);                 /* Không cho định vị */
	if (ret)
		return ret;                             /* Chưa tăng bộ đếm */

	/* Ca O_WRONLY va O_RDWR deu mang co FMODE_WRITE. */
	if (filp->f_mode & FMODE_WRITE) {               /* Mở ghi hoặc đọc và ghi */
		if (mutex_lock_interruptible(&dev->lock))
			return -ERESTARTSYS;            /* Chưa lấy được khóa */

		WRITE_ONCE(dev->writers, dev->writers + 1);  /* Thêm đầu ghi */
		mutex_unlock(&dev->lock);               /* Cho phép truy cập FIFO */
	}

	pr_debug("sbpipe: opened device minor=%u\n", MINOR(dev->devt));
	return 0;
}

static int sbpipe_release(struct inode *inode, struct file *filp)
{
	struct sbpipe_device *dev = filp->private_data;
	bool last_writer;

	if (filp->f_mode & FMODE_WRITE) {               /* Tệp có quyền ghi */
		mutex_lock(&dev->lock);
		WRITE_ONCE(dev->writers, dev->writers - 1);  /* Bớt một đầu ghi */
		last_writer = (dev->writers == 0);      /* Kiểm tra khi còn giữ khóa */
		mutex_unlock(&dev->lock);               /* Nhả khóa trước khi báo */

		if (last_writer)
			wake_up_interruptible(&dev->read_queue);  /* Bên đọc xét lại EOF */
	}

	pr_debug("sbpipe: released device minor=%u\n", MINOR(dev->devt));
	return 0;
}

static ssize_t sbpipe_read(struct file *filp, char __user *buf,
			   size_t count, loff_t *ppos)
{
	struct sbpipe_device *dev = filp->private_data;
	size_t first;
	ssize_t ret;

	if (count == 0)                                 /* Đọc 0 byte không cần chờ */
		return 0;

	for (;;) {                                      /* Xét lại sau mỗi lần thức */
		if (mutex_lock_interruptible(&dev->lock))  /* [1] Lấy khóa */
			return -ERESTARTSYS;

		if (dev->count > 0)                     /* [2] Ưu tiên dữ liệu còn lại */
			break;

		if (dev->writers == 0) {                /* FIFO rỗng và hết đầu ghi */
			ret = 0;                        /* Trả EOF sau khi nhả khóa */
			goto out_unlock;
		}

		if (READ_ONCE(filp->f_flags) & O_NONBLOCK) {  /* Đọc không chặn */
			ret = -EAGAIN;                  /* Không ngủ */
			goto out_unlock;
		}

		/* Nha mutex truoc khi ngu de writer co the ghi hoac dong file. */
		mutex_unlock(&dev->lock);               /* [3] Nhả khóa cho bên ghi */
		ret = wait_event_interruptible(dev->read_queue,  /* [4] Chờ đọc */
					       READ_ONCE(dev->count) > 0 ||  /* Có dữ liệu */
					       READ_ONCE(dev->writers) == 0);  /* Hết đầu ghi */
		if (ret)                                /* Tín hiệu ngắt lúc chờ */
			return ret;
	}

	if (count > dev->count)
		count = dev->count;                     /* Lấy tối đa số đang có */

	first = capacity - dev->head;                   /* Khoảng tới cuối mảng */
	if (first > count)
		first = count;                          /* Độ dài đoạn đầu */

	memcpy(dev->scratch, dev->buffer + dev->head, first);  /* Đoạn cuối mảng */
	if (count > first)                              /* Còn dữ liệu ở đầu mảng */
		memcpy(dev->scratch + first, dev->buffer, count - first);

	/* Chi cap nhat con tro FIFO sau khi copy_to_user thanh cong. */
	if (copy_to_user(buf, dev->scratch, count)) {   /* Chép ra vùng đích */
		ret = -EFAULT;                          /* Giữ nguyên FIFO nếu lỗi */
		goto out_unlock;
	}

	dev->head = (dev->head + count) % capacity;     /* Dịch đầu đọc */
	WRITE_ONCE(dev->count, dev->count - count);     /* Trừ đúng số byte đã lấy */
	ret = count;

out_unlock:
	mutex_unlock(&dev->lock);
	if (ret > 0)
		wake_up_interruptible(&dev->write_queue);
	return ret;
}

static ssize_t sbpipe_write(struct file *filp, const char __user *buf,
			    size_t count, loff_t *ppos)
{
	struct sbpipe_device *dev = filp->private_data;
	size_t needed, available, first;
	ssize_t ret;

	if (count == 0)                                 /* Không thay đổi FIFO */
		return 0;

	/* Ghi <= 64 byte phai nguyen tu; > 64 byte co the ghi tung phan. */
	needed = (count > ATOMIC_SIZE) ? 1 : count;     /* Ngưỡng chờ */

	for (;;) {                                      /* Có thể phải chờ nhiều lần */
		if (mutex_lock_interruptible(&dev->lock))  /* Lấy lại khóa */
			return -ERESTARTSYS;

		available = capacity - dev->count;      /* Tính lại sau khi thức */
		if (available >= needed)                /* Giữ khóa để ghi */
			break;

		if (READ_ONCE(filp->f_flags) & O_NONBLOCK) {  /* Ghi không chặn */
			ret = -EAGAIN;                  /* Thiếu chỗ */
			goto out_unlock;
		}

		/* Nha mutex truoc khi ngu de reader co the giai phong cho. */
		mutex_unlock(&dev->lock);               /* Cho bên đọc lấy khóa */
		ret = wait_event_interruptible(dev->write_queue,
					       capacity - READ_ONCE(dev->count) >= needed);  /* Chờ đủ chỗ */
		if (ret)                                /* Bị ngắt khi chờ */
			return ret;
	}

	if (count > available)
		count = available;                      /* Cho phép ghi một phần */

	/* Chi sua doi FIFO sau khi copy_from_user thanh cong. */
	if (copy_from_user(dev->scratch, buf, count)) {  /* Chép vào vùng tạm */
		ret = -EFAULT;                          /* Chưa sửa FIFO */
		goto out_unlock;
	}

	first = capacity - dev->tail;                   /* Số ô tới cuối mảng */
	if (first > count)
		first = count;                          /* Giới hạn phần đầu */

	memcpy(dev->buffer + dev->tail, dev->scratch, first);  /* Ghi đoạn đầu */
	if (count > first)                              /* Nếu phải quay vòng */
		memcpy(dev->buffer, dev->scratch + first, count - first);

	dev->tail = (dev->tail + count) % capacity;     /* Dịch đầu ghi */
	WRITE_ONCE(dev->count, dev->count + count);     /* Cộng số byte mới ghi */
	ret = count;

out_unlock:
	mutex_unlock(&dev->lock);                       /* Xong mới nhả khóa */
	if (ret > 0)
		wake_up_interruptible(&dev->read_queue);  /* Báo có dữ liệu */
	return ret;
}

static __poll_t sbpipe_poll(struct file *filp, poll_table *wait)
{
	struct sbpipe_device *dev = filp->private_data;
	__poll_t mask = 0;
	size_t count;

	/* Dang ky hang doi truoc khi doc trang thai de tranh mat danh thuc. */
	poll_wait(filp, &dev->read_queue, wait);        /* Theo dõi bên đọc */
	poll_wait(filp, &dev->write_queue, wait);       /* Theo dõi bên ghi */

	count = READ_ONCE(dev->count);                  /* Đọc số byte hiện có */

	if (count > 0)
		mask |= EPOLLIN | EPOLLRDNORM;          /* Có thể đọc */

	if (READ_ONCE(dev->writers) == 0)
		mask |= EPOLLHUP;                       /* Hết đầu ghi */

	if (count < capacity)
		mask |= EPOLLOUT | EPOLLWRNORM;         /* Còn chỗ */

	return mask;
}

static const struct file_operations sbpipe_fops = {
	.owner   = THIS_MODULE,
	.open    = sbpipe_open,
	.release = sbpipe_release,
	.read    = sbpipe_read,
	.write   = sbpipe_write,
	.poll    = sbpipe_poll,
};

static int __init sbpipe_init(void)
{
	struct sbpipe_device *dev;
	struct device *node;
	int ret, i;

	if (capacity < ATOMIC_SIZE)                     /* Ít nhất 64 byte */
		return -EINVAL;

	for (i = 0; i < DEVICE_COUNT; i++) {
		dev = &devices[i];                      /* Chọn riêng từng minor */

		/* Nua dau la ring buffer FIFO, nua sau la vung dem scratch. */
		dev->buffer = kvmalloc_array(2, capacity, GFP_KERNEL);  /* Cấp hai nửa */
		if (!dev->buffer) {                     /* Thu hồi cả vùng đã cấp trước */
			ret = -ENOMEM;
			goto err_buffers;
		}

		dev->scratch = dev->buffer + capacity;  /* Nửa sau làm vùng tạm */
		dev->head = 0;
		dev->tail = 0;
		dev->count = 0;                         /* FIFO ban đầu rỗng */
		dev->writers = 0;
		mutex_init(&dev->lock);                 /* Mỗi minor có khóa riêng */
		init_waitqueue_head(&dev->read_queue);  /* Chờ đọc */
		init_waitqueue_head(&dev->write_queue);  /* Chờ ghi */
	}

	ret = alloc_chrdev_region(&first_dev, 0, DEVICE_COUNT, DEVICE_NAME);
	if (ret < 0)
		goto err_buffers;

	sbpipe_class = class_create(DEVICE_NAME);
	if (IS_ERR(sbpipe_class)) {
		ret = PTR_ERR(sbpipe_class);
		goto err_region;
	}

	for (i = 0; i < DEVICE_COUNT; i++) {
		dev = &devices[i];
		dev->devt = MKDEV(MAJOR(first_dev), MINOR(first_dev) + i);

		cdev_init(&dev->cdev, &sbpipe_fops);
		dev->cdev.owner = THIS_MODULE;
		ret = cdev_add(&dev->cdev, dev->devt, 1);
		if (ret < 0)
			goto err_devices;

		node = device_create(sbpipe_class, NULL, dev->devt, NULL,
				     DEVICE_NAME "%d", i);
		if (IS_ERR(node)) {
			ret = PTR_ERR(node);
			cdev_del(&dev->cdev);
			goto err_devices;
		}
	}

	smp_store_release(&devices_ready, true);
	pr_info("sbpipe: registered %d devices (major=%u, capacity=%u)\n",
		DEVICE_COUNT, MAJOR(first_dev), capacity);
	return 0;

err_devices:
	while (--i >= 0) {
		device_destroy(sbpipe_class, devices[i].devt);
		cdev_del(&devices[i].cdev);
	}
	class_destroy(sbpipe_class);
err_region:
	unregister_chrdev_region(first_dev, DEVICE_COUNT);
err_buffers:
	sbpipe_free_buffers();
	return ret;
}

static void __exit sbpipe_exit(void)
{
	int i;

	smp_store_release(&devices_ready, false);       /* Ngừng nhận tệp mới */

	for (i = DEVICE_COUNT - 1; i >= 0; i--) {       /* Gỡ theo thứ tự ngược */
		device_destroy(sbpipe_class, devices[i].devt);  /* Hủy thiết bị */
		cdev_del(&devices[i].cdev);             /* Bỏ ánh xạ cdev */
	}
	class_destroy(sbpipe_class);                    /* Gỡ lớp trong sysfs */
	unregister_chrdev_region(first_dev, DEVICE_COUNT);  /* Trả dải số */
	sbpipe_free_buffers();                          /* Giải phóng hai vùng nhớ */
	pr_info("sbpipe: unregistered devices\n");
}

module_init(sbpipe_init);
module_exit(sbpipe_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Student");
MODULE_DESCRIPTION("Two sbpipe character streams with blocking I/O and poll");