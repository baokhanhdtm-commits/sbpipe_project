/*
 * Ma so            : HV05
 * Yeu cau dac ta   : write() khi buffer day phai ngu cho den khi tien trinh
 *                    doc giai phong cho.
 * Dieu kien ban dau: Module nap voi capacity=64, /dev/sbpipe0 rong.
 * Cac buoc thuc hien:
 *   1. Cha ghi day 64 byte '0', mo wfd (O_WRONLY) va fork() tien trinh con.
 *   2. Con goi write(wfd, "ABCD", 4) -> ngu trong SYS_write.
 *   3. Cha xac nhan con dang ngu, doc 4 byte ("0000") de mo cho trong.
 * Ket qua mong doi : Con thuc day, ghi du "ABCD", du lieu doc lai gom 60 '0'
 *                    va 4 byte "ABCD" theo dung thu tu FIFO.
 * Tieu chi dat     : Ma thoat 0 va in "[HV05] PASS".
 */
#include "test_helper.h"

int main(void)
{
	int fd = -1, wfd = -1, status = TEST_ERROR, child_rc = -1;
	pid_t pid = 0;
	char zeros[64], buf[64];

	if (verify_fifo_empty("/dev/sbpipe0") != TEST_PASS)
		goto done;

	fd = open("/dev/sbpipe0", O_RDWR | O_NONBLOCK);
	wfd = open("/dev/sbpipe0", O_WRONLY);
	if (fd < 0 || wfd < 0)
		goto done;

	memset(zeros, '0', sizeof(zeros));
	if (write(fd, zeros, 64) != 64) {
		status = TEST_FAIL;
		goto done;
	}

	pid = fork();
	if (pid < 0)
		goto done;
	if (pid == 0) {
		alarm(8);
		close(fd);
		ssize_t n = write(wfd, "ABCD", 4);
		close(wfd);
		_exit(n == 4 ? TEST_PASS : TEST_FAIL);
	}

	status = wait_proc_sleeping(pid, SYS_write, wfd, 2000);
	if (status != TEST_PASS)
		goto done;
	close(wfd);
	wfd = -1;

	/* Doc 4 byte de giai phong cho cho writer con. */
	if (read(fd, buf, 4) != 4 || memcmp(buf, "0000", 4) != 0) {
		status = TEST_FAIL;
		goto done;
	}
	if (reap_child_timeout(&pid, 2000, &child_rc) != TEST_PASS ||
	    child_rc != TEST_PASS) {
		status = TEST_FAIL;
		goto done;
	}

	if (read(fd, buf, 64) != 64 ||
	    memcmp(buf, zeros, 60) != 0 ||
	    memcmp(buf + 60, "ABCD", 4) != 0) {
		status = TEST_FAIL;
		goto done;
	}
	status = TEST_PASS;
done:
	cleanup_child_proc(&pid);
	if (wfd >= 0)
		close(wfd);
	if (fd >= 0)
		close(fd);
	print_verdict("HV05", status);
	return status;
}
