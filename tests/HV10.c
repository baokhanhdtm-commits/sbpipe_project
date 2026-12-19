/*
 * Ma so            : HV10
 * Yeu cau dac ta   : poll() moi truong hop bao doc duoc khi co du lieu, ghi
 *                    duoc khi con cho trong (va danh thuc khi trang thai doi).
 * Dieu kien ban dau: Module nap voi capacity=64, /dev/sbpipe0 rong.
 * Cac buoc thuc hien:
 *   1. FIFO rong -> poll tra POLLOUT (khong POLLIN).
 *   2. Ghi 1 byte -> poll tra POLLIN | POLLOUT.
 *   3. Ghi day 64 byte -> poll tra POLLIN (khong POLLOUT).
 *   4. Cho con ngu trong syscall(SYS_poll) cho POLLIN tren FIFO rong -> cha ghi
 *      1 byte -> con thuc day nhan POLLIN.
 *   5. Cho con ngu trong syscall(SYS_poll) cho POLLOUT tren FIFO day -> cha doc
 *      1 byte -> con thuc day nhan POLLOUT.
 * Ket qua mong doi : Mat na revents chinh xac va danh thuc dung su kien.
 * Tieu chi dat     : Ma thoat 0 va in "[HV10] PASS".
 */
#include "test_helper.h"
int main(void) {
  int fd = -1, rfd = -1, wfd = -1, status = TEST_ERROR, child_rc = -1;
  pid_t pid = 0;
  char full[64], ch;

  if (verify_fifo_empty("/dev/sbpipe0") != TEST_PASS)
    goto done;

  fd = open("/dev/sbpipe0", O_RDWR | O_NONBLOCK);
  if (fd < 0)
    goto done;

  struct pollfd pfd = {.fd = fd, .events = POLLIN | POLLOUT, .revents = 0};

  /* 1. Rong -> chi POLLOUT. */
  if (poll(&pfd, 1, 0) != 1 || !(pfd.revents & POLLOUT) ||
      (pfd.revents & POLLIN)) {
    status = TEST_FAIL;
    goto done;
  }

  /* 2. Co 1 byte -> POLLIN | POLLOUT. */
  if (write(fd, "A", 1) != 1 || poll(&pfd, 1, 0) != 1 ||
      !(pfd.revents & POLLIN) || !(pfd.revents & POLLOUT)) {
    status = TEST_FAIL;
    goto done;
  }

  /* 3. Day 64 byte -> chi POLLIN. */
  memset(full, 'B', sizeof(full));
  if (write(fd, full, 63) != 63 || poll(&pfd, 1, 0) != 1 ||
      !(pfd.revents & POLLIN) || (pfd.revents & POLLOUT)) {
    status = TEST_FAIL;
    goto done;
  }
  if (read(fd, full, 64) != 64) {
    status = TEST_FAIL;
    goto done;
  }

  /* 4. Danh thuc poll(POLLIN) khi co du lieu (truyen expected_fd = -1 cho
   * SYS_poll). */
  rfd = open("/dev/sbpipe0", O_RDONLY);
  if (rfd < 0)
    goto done;
  pid = fork();
  if (pid < 0)
    goto done;
  if (pid == 0) {
    alarm(8);
    close(fd);
    struct pollfd cp = {.fd = rfd, .events = POLLIN, .revents = 0};
    long rc = syscall(SYS_poll, &cp, 1, 5000);
    close(rfd);
    _exit((rc == 1 && (cp.revents & POLLIN)) ? TEST_PASS : TEST_FAIL);
  }
  status = wait_proc_sleeping(pid, SYS_poll, -1, 2000);
  if (status != TEST_PASS)
    goto done;
  status = TEST_ERROR;
  close(rfd);
  rfd = -1;
  if (write(fd, "X", 1) != 1 ||
      reap_child_timeout(&pid, 2000, &child_rc) != TEST_PASS ||
      child_rc != TEST_PASS) {
    status = TEST_FAIL;
    goto done;
  }

  /* 5. Danh thuc poll(POLLOUT) khi giai phong cho trong. */
  if (write(fd, full, 63) != 63) {
    status = TEST_FAIL;
    goto done;
  }
  wfd = open("/dev/sbpipe0", O_WRONLY);
  if (wfd < 0)
    goto done;
  pid = fork();
  if (pid < 0)
    goto done;
  if (pid == 0) {
    alarm(8);
    close(fd);
    struct pollfd cp = {.fd = wfd, .events = POLLOUT, .revents = 0};
    long rc = syscall(SYS_poll, &cp, 1, 5000);
    close(wfd);
    _exit((rc == 1 && (cp.revents & POLLOUT)) ? TEST_PASS : TEST_FAIL);
  }
  status = wait_proc_sleeping(pid, SYS_poll, -1, 2000);
  if (status != TEST_PASS)
    goto done;
  status = TEST_ERROR;
  close(wfd);
  wfd = -1;
  if (read(fd, &ch, 1) != 1 ||
      reap_child_timeout(&pid, 2000, &child_rc) != TEST_PASS ||
      child_rc != TEST_PASS) {
    status = TEST_FAIL;
    goto done;
  }

  status = TEST_PASS;
done:
  cleanup_child_proc(&pid);
  if (wfd >= 0)
    close(wfd);
  if (rfd >= 0)
    close(rfd);
  if (fd >= 0)
    close(fd);
  print_verdict("HV10", status);
  return status;
}