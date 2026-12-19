/*
 * Ma so            : HV01
 * Yeu cau dac ta   : read() co du lieu tra ve toi da so byte yeu cau, byte cu
 *                    nhat truoc va xoa khoi buffer; stream_open() -> lseek()
 *                    tra ve -ESPIPE; /dev/sbpipe0 va /dev/sbpipe1 doc lap.
 * Dieu kien ban dau: Module nap voi capacity=64, hai FIFO deu rong.
 * Cac buoc thuc hien:
 *   1. Goi lseek(fd0, 0, SEEK_SET) kiem tra loi ESPIPE.
 *   2. Ghi 10 byte "ABCDEFGHIJ" vao /dev/sbpipe0; doc /dev/sbpipe1 kiem tra
 * rong.
 *   3. Doc 4 byte ("ABCD"), doc tiep 10 byte (chi con 6 byte "EFGHIJ"), xac
 * nhan can.
 *   4. Ghi 56 byte '0', doc 48 byte '0', ghi 26 chu cai 'A'..'Z', doc 64 byte
 *      de kiem chung ghep du lieu qua ranh gioi quay vong mang 64 byte.
 * Ket qua mong doi : lseek tra -1/ESPIPE; sbpipe1 khong bi anh huong; doc dung
 *                    thu tu FIFO, partial read 6 byte va 34 byte quay vong.
 * Tieu chi dat     : Ma thoat 0 va in "[HV01] PASS".
 */
#include "test_helper.h"

int main(void) {
  int fd0 = -1, fd1 = -1, status = TEST_ERROR;
  char buf[64], zeros[56], expected[34];

  if (verify_fifo_empty("/dev/sbpipe0") != TEST_PASS ||
      verify_fifo_empty("/dev/sbpipe1") != TEST_PASS)
    goto done;

  fd0 = open("/dev/sbpipe0", O_RDWR | O_NONBLOCK);
  fd1 = open("/dev/sbpipe1", O_RDWR | O_NONBLOCK);
  if (fd0 < 0 || fd1 < 0) {
    perror("open");
    goto done;
  }

  status = TEST_FAIL;

  /* 1. Kiem tra stream_open(): lseek phai tra ve -1 voi errno = ESPIPE. */
  errno = 0;
  if (lseek(fd0, 0, SEEK_SET) != -1 || errno != ESPIPE) {
    fprintf(stderr, "lseek khong tra ve ESPIPE (errno=%d)\n", errno);
    goto done;
  }

  /* 2. Ghi vao sbpipe0 va kiem tra sbpipe1 van rong. */
  if (write(fd0, "ABCDEFGHIJ", 10) != 10)
    goto done;
  errno = 0;
  if (read(fd1, buf, 1) != -1 || errno != EAGAIN) {
    fprintf(stderr, "sbpipe1 bi anh huong boi sbpipe0\n");
    goto done;
  }

  /* 3. Doc dung thu tu FIFO va partial read khi chi con 6 byte. */
  if (read(fd0, buf, 4) != 4 || memcmp(buf, "ABCD", 4) != 0)
    goto done;
  if (read(fd0, buf, 10) != 6 || memcmp(buf, "EFGHIJ", 6) != 0)
    goto done;
  errno = 0;
  if (read(fd0, buf, 1) != -1 || errno != EAGAIN)
    goto done;

  /* 4. Quay vong ring buffer 64 byte (head/tail dang o chi so 10). */
  memset(zeros, '0', sizeof(zeros));
  if (write(fd0, zeros, 56) != 56)
    goto done;
  if (read(fd0, buf, 48) != 48 || memcmp(buf, zeros, 48) != 0)
    goto done;
  if (write(fd0, "ABCDEFGHIJKLMNOPQRSTUVWXYZ", 26) != 26)
    goto done;

  memcpy(expected, zeros, 8);
  memcpy(expected + 8, "ABCDEFGHIJKLMNOPQRSTUVWXYZ", 26);
  if (read(fd0, buf, sizeof(buf)) != 34 ||
      memcmp(buf, expected, sizeof(expected)) != 0)
    goto done;

  errno = 0;
  if (read(fd0, buf, 1) != -1 || errno != EAGAIN)
    goto done;

  status = TEST_PASS;
done:
  if (fd1 >= 0)
    close(fd1);
  if (fd0 >= 0)
    close(fd0);
  print_verdict("HV01", status);
  return status;
}