/*
 * Ma so            : HV02
 * Yeu cau dac ta   : read() khi buffer rong va van con tien trinh ghi mo thiet
 *                    bi phai ngu cho den khi co du lieu.
 * Dieu kien ban dau: Module nap voi capacity=64, /dev/sbpipe0 rong.
 * Cac buoc thuc hien:
 *   1. Cha mo wfd (O_RDWR|O_NONBLOCK) va rfd (O_RDONLY), fork() tien trinh con.
 *   2. Con dong wfd, goi read(rfd, buf, 4) va roi vao trang thai ngu.
 *   3. Cha xac nhan con ngu trong SYS_read qua /proc, dong rfd phia cha va
 *      ghi 4 byte "ABCD" vao wfd.
 * Ket qua mong doi : Con duoc danh thuc, doc du 4 byte "ABCD", FIFO sau do can.
 * Tieu chi dat     : Con thoat 0, cha kiem tra FIFO rong va in "[HV02] PASS".
 */
#include "test_helper.h"

int main(void)
{
	int wfd = -1, rfd = -1, status = TEST_ERROR, child_rc = -1;
	pid_t pid = 0;
	char buf[4];

	if (verify_fifo_empty("/dev/sbpipe0") != TEST_PASS)
		goto done;

	wfd = open("/dev/sbpipe0", O_RDWR | O_NONBLOCK);
	rfd = open("/dev/sbpipe0", O_RDONLY);
	if (wfd < 0 || rfd < 0) {
		perror("open");
		goto done;
	}

	pid = fork();                           /* Tách tiến trình cha và con */
	if (pid < 0) {
		perror("fork");
		goto done;
	}
	if (pid == 0) {                         /* Nhánh con */
		alarm(8);                       /* Giới hạn thời gian */
		close(wfd);                     /* Chỉ cha giữ đầu ghi */
		ssize_t n = read(rfd, buf, sizeof(buf));  /* Chờ dữ liệu */
		close(rfd);
		_exit((n == 4 && memcmp(buf, "ABCD", 4) == 0) ? TEST_PASS : TEST_FAIL);
	}

	status = wait_proc_sleeping(pid, SYS_read, rfd, 2000);  /* Cha kiểm tra */
	if (status != TEST_PASS)                /* Con chưa ngủ đúng chỗ */
		goto done;

	close(rfd);
	rfd = -1;
	if (write(wfd, "ABCD", 4) != 4) {       /* Đánh thức con */
		status = TEST_FAIL;
		goto done;
	}

	if (reap_child_timeout(&pid, 2000, &child_rc) != TEST_PASS ||
	    child_rc != TEST_PASS) {            /* Con phải xác nhận đúng ABCD */
		status = TEST_FAIL;
		goto done;
	}

	errno = 0;
	status = (read(wfd, buf, 1) == -1 && errno == EAGAIN) ? TEST_PASS : TEST_FAIL;
done:
	cleanup_child_proc(&pid);
	if (rfd >= 0)
		close(rfd);
	if (wfd >= 0)
		close(wfd);
	print_verdict("HV02", status);
	return status;
}
