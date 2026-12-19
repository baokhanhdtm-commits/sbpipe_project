/*
 * Ma so            : HV09
 * Yeu cau dac ta   : read() / write() con tro user khong hop le tra ve -EFAULT;
 *                    buffer khong thay doi.
 * Dieu kien ban dau: Module nap voi capacity=64, /dev/sbpipe0 rong.
 * Cac buoc thuc hien:
 *   1. Dung mmap tao 2 trang: trang 1 RW, trang 2 PROT_NONE.
 *   2. Tao con tro loi toan phan (bad_ptr) va loi mot nua (edge_ptr = 2B hop le
 *      + 2B PROT_NONE). Nap san 4 byte "DATA" vao FIFO.
 *   3. Goi write() va read() voi bad_ptr va edge_ptr -> tat ca tra -1/EFAULT.
 *   4. Doc lai 4 byte bang buffer hop le de xac minh "DATA" van nguyen ven.
 * Ket qua mong doi : Moi thao tac voi con tro loi deu tra -EFAULT, khong mat byte.
 * Tieu chi dat     : Ma thoat 0 va in "[HV09] PASS".
 */
#include "test_helper.h"

int main(void)
{
	int fd = -1, status = TEST_ERROR;
	long page_sz = sysconf(_SC_PAGESIZE);
	char *mem = MAP_FAILED, ok_buf[8];

	if (page_sz <= 0 || verify_fifo_empty("/dev/sbpipe0") != TEST_PASS)
		goto done;

	mem = mmap(NULL, (size_t)page_sz * 2, PROT_READ | PROT_WRITE,
		   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (mem == MAP_FAILED)
		goto done;
	if (mprotect(mem + page_sz, (size_t)page_sz, PROT_NONE) != 0)
		goto done;

	char *bad_ptr  = mem + page_sz;
	char *edge_ptr = mem + page_sz - 2;
	edge_ptr[0] = 'X';
	edge_ptr[1] = 'Y';

	fd = open("/dev/sbpipe0", O_RDWR | O_NONBLOCK);
	if (fd < 0)
		goto done;

	status = TEST_FAIL;                     /* Chỉ đạt sau lần đọc cuối */
	if (write(fd, "DATA", 4) != 4)          /* Nạp trước 4 byte */
		goto done;

	errno = 0;
	if (write(fd, bad_ptr, 4) != -1 || errno != EFAULT)
		goto done;                      /* Nguồn ghi bị cấm */
	errno = 0;
	if (write(fd, edge_ptr, 4) != -1 || errno != EFAULT)
		goto done;                      /* Nguồn ghi chỉ hợp lệ 2 byte */
	errno = 0;
	if (read(fd, bad_ptr, 4) != -1 || errno != EFAULT)
		goto done;                      /* Đọc vào vùng cấm phải lỗi */
	errno = 0;
	if (read(fd, edge_ptr, 4) != -1 || errno != EFAULT)
		goto done;                      /* Đọc qua ranh giới phải lỗi */

	/* Du lieu "DATA" ban dau phai con nguyen ven, sau do FIFO can. */
	if (read(fd, ok_buf, sizeof(ok_buf)) != 4 ||
	    memcmp(ok_buf, "DATA", 4) != 0)     /* Dữ liệu cũ còn nguyên */
		goto done;
	errno = 0;
	if (read(fd, ok_buf, 1) == -1 && errno == EAGAIN)
		status = TEST_PASS;             /* Đã lấy hết DATA */
done:
	if (fd >= 0)
		close(fd);
	if (mem != MAP_FAILED)
		munmap(mem, (size_t)page_sz * 2);
	print_verdict("HV09", status);
	return status;
}
