/*
 * Ma so            : HV07
 * Yeu cau dac ta   : read() / write() mo voi O_NONBLOCK va le ra phai ngu
 *                    tra ve -EAGAIN.
 * Dieu kien ban dau: Module nap voi capacity=64, /dev/sbpipe0 rong.
 * Cac buoc thuc hien:
 *   1. Mo O_RDWR|O_NONBLOCK khi FIFO rong -> read(1) tra -1/EAGAIN.
 *   2. Ghi day 64 byte 'A' -> write(1) tra -1/EAGAIN.
 *   3. Doc 4 byte (con trong 4 byte): write(5) (nguyen tu <=64) tra -1/EAGAIN;
 *      write(80) 'B' (>64, khong nguyen tu) ghi duoc 4 byte.
 *   4. Doc lai toan bo 64 byte cuoi cung de xac nhan 60 'A' + 4 'B' nguyen ven.
 * Ket qua mong doi : Khong bao gio bi chan ngu; tra dung -1/EAGAIN; du lieu
 *                    khong bi ghi de khi thao tac nonblock that bai hoac ghi
 * mot phan. Tieu chi dat     : Ma thoat 0 va in "[HV07] PASS".
 */
#include "test_helper.h"

int main(void) {
  int fd = -1, status = TEST_ERROR;
  char data[64], more[80], expected[64], buf[64];

  if (verify_fifo_empty("/dev/sbpipe0") != TEST_PASS)
    goto done;

  fd = open("/dev/sbpipe0", O_RDWR | O_NONBLOCK);
  if (fd < 0)
    goto done;

  status = TEST_FAIL;
  memset(data, 'A', sizeof(data));
  memset(more, 'B', sizeof(more));

  /* 1. Rong -> read nonblock phai tra EAGAIN. */
  errno = 0;
  if (read(fd, buf, 1) != -1 || errno != EAGAIN)
    goto done;

  /* 2. Day 64 byte -> write nonblock phai tra EAGAIN. */
  if (write(fd, data, 64) != 64)
    goto done;
  errno = 0;
  if (write(fd, "Z", 1) != -1 || errno != EAGAIN)
    goto done;

  /* 3. Trong 4 byte: write(5) phai tra EAGAIN; write(80) ghi 4 byte. */
  if (read(fd, buf, 4) != 4 || memcmp(buf, "AAAA", 4) != 0)
    goto done;
  errno = 0;
  if (write(fd, "12345", 5) != -1 || errno != EAGAIN)
    goto done;
  if (write(fd, more, 80) != 4)
    goto done;

  /* 4. Doc lai 64 byte cuoi cung: phai la 60 'A' + 4 'B', sau do EAGAIN. */
  memset(expected, 'A', 60);
  memset(expected + 60, 'B', 4);
  if (read(fd, buf, 64) != 64 || memcmp(buf, expected, 64) != 0)
    goto done;
  errno = 0;
  if (read(fd, buf, 1) != -1 || errno != EAGAIN)
    goto done;

  status = TEST_PASS;
done:
  if (fd >= 0)
    close(fd);
  print_verdict("HV07", status);
  return status;
}