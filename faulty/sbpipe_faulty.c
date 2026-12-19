// SPDX-License-Identifier: GPL-2.0
/*
 * sbpipe_faulty - Phien ban doi chung co y tao race condition trong write()
 * (nha mutex khi dua goi <= 64 byte qua vung dem dung chung fault_slot)
 * de kiem chung kha nang phat hien loi cua bo test DD01.
 */
#include <asm/barrier.h>
#include <linux/atomic.h>
#include <linux/cdev.h>
#include <linux/compiler.h>
#include <linux/delay.h>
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

#define DEVICE_NAME "sbpipe"
#define DEVICE_COUNT 2
#define DEFAULT_CAPACITY 4096
#define ATOMIC_SIZE 64

static unsigned int capacity = DEFAULT_CAPACITY;
module_param(capacity, uint, 0444);
MODULE_PARM_DESC(capacity, "FIFO capacity per device in bytes (minimum 64)");

struct sbpipe_device {
  struct cdev cdev;
  dev_t devt;
  char *buffer;
  char *scratch;
  char fault_slot[ATOMIC_SIZE];
  size_t head;
  size_t tail;
  size_t count;
  size_t writers;
  atomic_t active_writers;
  atomic_t staging_busy;
  atomic_t staging_collisions;
  struct mutex lock;
  wait_queue_head_t read_queue;
  wait_queue_head_t write_queue;
};

static dev_t first_dev;
static struct sbpipe_device devices[DEVICE_COUNT];
static struct class *sbpipe_class;
static bool devices_ready;

static void sbpipe_free_buffers(void) {
  int i;

  for (i = 0; i < DEVICE_COUNT; i++) {
    kvfree(devices[i].buffer);
    devices[i].buffer = NULL;
    devices[i].scratch = NULL;
  }
}

static int sbpipe_open(struct inode *inode, struct file *filp) {
  struct sbpipe_device *dev;
  int ret;

  if (!smp_load_acquire(&devices_ready))
    return -ENODEV;

  dev = container_of(inode->i_cdev, struct sbpipe_device, cdev);
  filp->private_data = dev;

  ret = stream_open(inode, filp);
  if (ret)
    return ret;

  if (filp->f_mode & FMODE_WRITE) {
    if (mutex_lock_interruptible(&dev->lock))
      return -ERESTARTSYS;

    WRITE_ONCE(dev->writers, dev->writers + 1);
    mutex_unlock(&dev->lock);
  }

  return 0;
}

static int sbpipe_release(struct inode *inode, struct file *filp) {
  struct sbpipe_device *dev = filp->private_data;
  bool last_writer;

  if (filp->f_mode & FMODE_WRITE) {
    mutex_lock(&dev->lock);
    WRITE_ONCE(dev->writers, dev->writers - 1);
    last_writer = (dev->writers == 0);
    mutex_unlock(&dev->lock);

    if (last_writer)
      wake_up_interruptible(&dev->read_queue);
  }

  return 0;
}

static ssize_t sbpipe_read(struct file *filp, char __user *buf, size_t count,
                           loff_t *ppos) {
  struct sbpipe_device *dev = filp->private_data;
  size_t first;
  ssize_t ret;

  if (count == 0)
    return 0;

  for (;;) {
    if (mutex_lock_interruptible(&dev->lock))
      return -ERESTARTSYS;

    if (dev->count > 0)
      break;

    if (dev->writers == 0) {
      ret = 0;
      goto out_unlock;
    }

    if (READ_ONCE(filp->f_flags) & O_NONBLOCK) {
      ret = -EAGAIN;
      goto out_unlock;
    }

    mutex_unlock(&dev->lock);
    ret = wait_event_interruptible(dev->read_queue,
                                   READ_ONCE(dev->count) > 0 ||
                                       READ_ONCE(dev->writers) == 0);
    if (ret)
      return ret;
  }

  if (count > dev->count)
    count = dev->count;

  first = capacity - dev->head;
  if (first > count)
    first = count;

  memcpy(dev->scratch, dev->buffer + dev->head, first);
  if (count > first)
    memcpy(dev->scratch + first, dev->buffer, count - first);

  if (copy_to_user(buf, dev->scratch, count)) {
    ret = -EFAULT;
    goto out_unlock;
  }

  dev->head = (dev->head + count) % capacity;
  WRITE_ONCE(dev->count, dev->count - count);
  ret = count;

out_unlock:
  mutex_unlock(&dev->lock);
  if (ret > 0)
    wake_up_interruptible(&dev->write_queue);
  return ret;
}

static ssize_t sbpipe_write(struct file *filp, const char __user *buf,
                            size_t count, loff_t *ppos) {
  struct sbpipe_device *dev = filp->private_data;
  size_t orig_count = count, needed, available, first;
  ssize_t ret;

  if (count == 0)
    return 0;

  needed = (count > ATOMIC_SIZE) ? 1 : count;
  atomic_inc(&dev->active_writers);

  for (;;) {
    if (mutex_lock_interruptible(&dev->lock)) {
      ret = -ERESTARTSYS;
      goto out_dec;
    }

    available = capacity - dev->count;
    if (available >= needed)
      break;

    if (READ_ONCE(filp->f_flags) & O_NONBLOCK) {
      ret = -EAGAIN;
      goto out_unlock;
    }

    mutex_unlock(&dev->lock);
    ret = wait_event_interruptible(dev->write_queue,
                                   capacity - READ_ONCE(dev->count) >= needed);
    if (ret)
      goto out_dec;
  }

  if (count > available)
    count = available;

  if (copy_from_user(dev->scratch, buf, count)) {
    ret = -EFAULT;
    goto out_unlock;
  }

  /*
   * LOI CO Y (Race Condition doc lap voi chuong trinh test):
   * Khi co nhieu writer blocking cung ghi goi <= 64 byte, dua du lieu vao
   * fault_slot dung chung roi nha mutex va ngu 1-2 ms. Writer khac
   * chen vao ghi de fault_slot gay mat va trung ban ghi.
   */
  if (orig_count <= ATOMIC_SIZE && !(READ_ONCE(filp->f_flags) & O_NONBLOCK) &&
      atomic_read(&dev->active_writers) > 1) {  /* Nhiều bên cùng ghi */
    if (atomic_xchg(&dev->staging_busy, 1) != 0)
      atomic_inc(&dev->staging_collisions);     /* Đếm lần chồng lấn */

    memcpy(dev->fault_slot, dev->scratch, count);  /* A lưu khối của mình */
    mutex_unlock(&dev->lock);                   /* [1] A nhả khóa quá sớm */

    usleep_range(1000, 2000);                   /* [2] B có thể ghi đè lên A */

    mutex_lock(&dev->lock);                     /* [3] A lấy lại khóa */
    atomic_set(&dev->staging_busy, 0);

    while (capacity - dev->count < count) {     /* Chỉ xét số ô trống */
      if (READ_ONCE(filp->f_flags) & O_NONBLOCK) {
        ret = -EAGAIN;                          /* Tránh ngủ nếu không chặn */
        goto out_unlock;
      }
      mutex_unlock(&dev->lock);                 /* Cho bên đọc giải phóng chỗ */
      if (wait_event_interruptible(dev->write_queue,
                                   capacity - READ_ONCE(dev->count) >= count)) {
        ret = -ERESTARTSYS;                     /* Chờ bị ngắt */
        goto out_dec;
      }
      mutex_lock(&dev->lock);                   /* Kiểm tra lại chỗ trống */
    }

    memcpy(dev->scratch, dev->fault_slot, count);  /* [4] Có thể lấy khối B */
  }

  first = capacity - dev->tail;
  if (first > count)
    first = count;

  memcpy(dev->buffer + dev->tail, dev->scratch, first);
  if (count > first)
    memcpy(dev->buffer, dev->scratch + first, count - first);

  dev->tail = (dev->tail + count) % capacity;
  WRITE_ONCE(dev->count, dev->count + count);
  ret = count;

out_unlock:
  mutex_unlock(&dev->lock);
  if (ret > 0)
    wake_up_interruptible(&dev->read_queue);
out_dec:
  atomic_dec(&dev->active_writers);
  return ret;
}

static __poll_t sbpipe_poll(struct file *filp, poll_table *wait) {
  struct sbpipe_device *dev = filp->private_data;
  __poll_t mask = 0;
  size_t count;

  poll_wait(filp, &dev->read_queue, wait);
  poll_wait(filp, &dev->write_queue, wait);

  count = READ_ONCE(dev->count);

  if (count > 0)
    mask |= EPOLLIN | EPOLLRDNORM;

  if (READ_ONCE(dev->writers) == 0)
    mask |= EPOLLHUP;

  if (count < capacity)
    mask |= EPOLLOUT | EPOLLWRNORM;

  return mask;
}

static const struct file_operations sbpipe_fops = {
    .owner = THIS_MODULE,
    .open = sbpipe_open,
    .release = sbpipe_release,
    .read = sbpipe_read,
    .write = sbpipe_write,
    .poll = sbpipe_poll,
};

static int __init sbpipe_faulty_init(void) {
  struct sbpipe_device *dev;
  struct device *node;
  int ret, i;

  if (capacity < ATOMIC_SIZE)
    return -EINVAL;

  for (i = 0; i < DEVICE_COUNT; i++) {
    dev = &devices[i];

    dev->buffer = kvmalloc_array(2, capacity, GFP_KERNEL);
    if (!dev->buffer) {
      ret = -ENOMEM;
      goto err_buffers;
    }

    dev->scratch = dev->buffer + capacity;
    dev->head = 0;
    dev->tail = 0;
    dev->count = 0;
    dev->writers = 0;
    atomic_set(&dev->active_writers, 0);
    atomic_set(&dev->staging_busy, 0);
    atomic_set(&dev->staging_collisions, 0);
    mutex_init(&dev->lock);
    init_waitqueue_head(&dev->read_queue);
    init_waitqueue_head(&dev->write_queue);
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

    node =
        device_create(sbpipe_class, NULL, dev->devt, NULL, DEVICE_NAME "%d", i);
    if (IS_ERR(node)) {
      ret = PTR_ERR(node);
      cdev_del(&dev->cdev);
      goto err_devices;
    }
  }

  smp_store_release(&devices_ready, true);
  pr_info("sbpipe_faulty: registered %d devices (major=%u, capacity=%u)\n",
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

static void __exit sbpipe_faulty_exit(void) {
  int i, total_collisions = 0;

  smp_store_release(&devices_ready, false);

  for (i = DEVICE_COUNT - 1; i >= 0; i--) {
    total_collisions += atomic_read(&devices[i].staging_collisions);
    device_destroy(sbpipe_class, devices[i].devt);
    cdev_del(&devices[i].cdev);
  }
  class_destroy(sbpipe_class);
  unregister_chrdev_region(first_dev, DEVICE_COUNT);
  sbpipe_free_buffers();
  pr_info("sbpipe_faulty: unregistered (staging_collisions=%d)\n",
          total_collisions);
}

module_init(sbpipe_faulty_init);
module_exit(sbpipe_faulty_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Student");
MODULE_DESCRIPTION(
    "Faulty sbpipe driver with intentional write lock-drop race");