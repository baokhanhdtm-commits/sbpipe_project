/*
 * Ma so            : HV04
 * Yeu cau dac ta   : write() khi con cho trong luu nhieu byte nhat co the va
 *                    tra ve so byte da luu; read(0)/write(0) tra ve 0.
 * Dieu kien ban dau: Module nap voi capacity=64, /dev/sbpipe0 rong.
 * Cac buoc thuc hien:
 *   1. Kiem tra read(0) == 0 va write(0) == 0.
 *   2. Ghi 80 byte vao FIFO rong 64 byte -> chi ghi duoc 64 byte.
 *   3. Ghi 8 byte "12345678", sau do ghi 80 byte -> chi ghi them 56 byte.
 * Ket qua mong doi : Tra ve dung so byte da luu (64 va 56), khong tran bo dem.
 * Tieu chi dat     : Ma thoat 0 va in "[HV04] PASS".
 */
#include "test_helper.h"

int main(void)
{
	int wfd = -1, rfd = -1, status = TEST_ERROR;
	char data[80], buf[80], dummy = 0;

	if (verify_fifo_empty("/dev/sbpipe0") != TEST_PASS)
		goto done;

	wfd = open("/dev/sbpipe0", O_WRONLY);
	rfd = open("/dev/sbpipe0", O_RDONLY | O_NONBLOCK);
	if (wfd < 0 || rfd < 0)
		goto done;

	status = TEST_FAIL;
	for (size_t i = 0; i < sizeof(data); i++)
		data[i] = (char)('A' + (i % 26));

	if (read(rfd, &dummy, 0) != 0 || write(wfd, &dummy, 0) != 0)
		goto done;

	/* 1. Ghi 80 byte khi trong 64 byte -> luu 64 byte. */
	if (write(wfd, data, 80) != 64)
		goto done;
	if (read(rfd, buf, sizeof(buf)) != 64 || memcmp(buf, data, 64) != 0)
		goto done;

	/* 2. Da co 8 byte (trong 56 byte), ghi 80 byte -> luu 56 byte. */
	if (write(wfd, "12345678", 8) != 8)
		goto done;
	if (write(wfd, data, 80) != 56)
		goto done;
	if (read(rfd, buf, sizeof(buf)) != 64 ||
	    memcmp(buf, "12345678", 8) != 0 ||
	    memcmp(buf + 8, data, 56) != 0)
		goto done;

	errno = 0;
	if (read(rfd, &dummy, 1) == -1 && errno == EAGAIN)
		status = TEST_PASS;
done:
	if (rfd >= 0)
		close(rfd);
	if (wfd >= 0)
		close(wfd);
	print_verdict("HV04", status);
	return status;
}
