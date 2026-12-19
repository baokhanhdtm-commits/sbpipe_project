/*
 * Ma so            : HV06
 * Yeu cau dac ta   : write() toi da 64 byte moi truong hop phai luu toan bo
 *                    mot lan, khong bao gio xen ke voi byte cua writer khac.
 * Dieu kien ban dau: Module nap voi capacity=64, /dev/sbpipe0 rong.
 * Cac buoc thuc hien:
 *   1. Ghi 1 byte '#' (con trong 63 byte); con goi write(64) -> phai ngu cho
 *      den khi cha doc '#' roi moi ghi tron khoi 64 byte.
 *   2. Ghi day 64 byte '0'; tao 2 writer con cung ghi 32 byte 'A' va 32 byte
 * 'B'. Cha doc het 64 byte '0' va kiem tra hai khoi 32 byte khong bi tron lan.
 * Ket qua mong doi : Khong partial write voi khoi <= 64B; ket qua doc la
 *                    32 'A' + 32 'B' hoac 32 'B' + 32 'A' lien khoi.
 * Tieu chi dat     : Ma thoat 0 va in "[HV06] PASS".
 */
#include "test_helper.h"

int main(void) {
  int fd = -1, wfd = -1, status = TEST_ERROR, child_rc = -1;
  pid_t pid = 0, w[2] = {0, 0};
  char blockA[32], blockB[32], full[64], buf[64];

  if (verify_fifo_empty("/dev/sbpipe0") != TEST_PASS)
    goto done;

  fd = open("/dev/sbpipe0", O_RDWR | O_NONBLOCK);
  wfd = open("/dev/sbpipe0", O_WRONLY);
  if (fd < 0 || wfd < 0)
    goto done;

  memset(blockA, 'A', 32);
  memset(blockB, 'B', 32);
  memset(full, '0', 64);

  /* 1. Con 63 byte trong: write(64) phai ngu cho du 64 byte. */
  if (write(fd, "#", 1) != 1) {
    status = TEST_FAIL;
    goto done;
  }
  pid = fork();
  if (pid < 0)
    goto done;
  if (pid == 0) {
    alarm(8);
    close(fd);
    ssize_t n = write(wfd, full, 64);
    close(wfd);
    _exit(n == 64 ? TEST_PASS : TEST_FAIL);
  }

  status = wait_proc_sleeping(pid, SYS_write, wfd, 2000);
  if (status != TEST_PASS)
    goto done;
  close(wfd);
  wfd = -1;

  if (read(fd, buf, 64) != 1 || buf[0] != '#') {
    status = TEST_FAIL;
    goto done;
  }
  if (reap_child_timeout(&pid, 2000, &child_rc) != TEST_PASS ||
      child_rc != TEST_PASS) {
    status = TEST_FAIL;
    goto done;
  }
  if (read(fd, buf, 64) != 64 || memcmp(buf, full, 64) != 0) {
    status = TEST_FAIL;
    goto done;
  }
  puts("[HV06] WAIT PASS");
  status = TEST_ERROR;

  /* 2. Hai writer 32 byte cung tranh cho -> khong duoc xen ke byte. */
  if (write(fd, full, 64) != 64) {
    status = TEST_FAIL;
    goto done;
  }
  for (int i = 0; i < 2; i++) {
    status = TEST_ERROR;
    int cfd = open("/dev/sbpipe0", O_WRONLY);
    if (cfd < 0)
      goto done;
    w[i] = fork();
    if (w[i] < 0) {
      close(cfd);
      goto done;
    }
    if (w[i] == 0) {
      alarm(8);
      close(fd);
      ssize_t n = write(cfd, i == 0 ? blockA : blockB, 32);
      close(cfd);
      _exit(n == 32 ? TEST_PASS : TEST_FAIL);
    }
    status = wait_proc_sleeping(w[i], SYS_write, cfd, 2000);
    close(cfd);
    if (status != TEST_PASS)
      goto done;
  }

  if (read(fd, buf, 64) != 64 || memcmp(buf, full, 64) != 0) {
    status = TEST_FAIL;
    goto done;
  }
  for (int i = 0; i < 2; i++) {
    if (reap_child_timeout(&w[i], 2000, &child_rc) != TEST_PASS ||
        child_rc != TEST_PASS) {
      status = TEST_FAIL;
      goto done;
    }
  }
  if (read(fd, buf, 64) != 64) {                /* Phải đọc đủ cả hai khối */
    status = TEST_FAIL;                         /* Thiếu byte */
    goto done;
  }

  bool ab = (memcmp(buf, blockA, 32) == 0 && memcmp(buf + 32, blockB, 32) == 0);
  bool ba = (memcmp(buf, blockB, 32) == 0 && memcmp(buf + 32, blockA, 32) == 0);
  status = (ab || ba) ? TEST_PASS : TEST_FAIL;  /* Chấp nhận AB hoặc BA */
done:
  cleanup_child_proc(&pid);
  cleanup_child_proc(&w[0]);
  cleanup_child_proc(&w[1]);
  if (wfd >= 0)
    close(wfd);
  if (fd >= 0)
    close(fd);
  print_verdict("HV06", status);
  return status;
}