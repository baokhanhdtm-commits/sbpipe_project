/*
 * Ma so            : HV08
 * Yeu cau dac ta   : read() / write() dang ngu thi nhan tin hieu (signal)
 *                    tra ve -ERESTARTSYS (user space nhan -1 va errno=EINTR).
 * Dieu kien ban dau: Module nap voi capacity=64, /dev/sbpipe0 rong.
 * Cac buoc thuc hien:
 *   1. Cai dat handler SIGUSR1 khong bat co SA_RESTART.
 *   2. Cho con ngu trong read() tren FIFO rong -> gui SIGUSR1 -> tra -1/EINTR.
 *   3. Ghi day 64 byte 'Z', cho con ngu trong write() -> gui SIGUSR1 -> tra
 *      -1/EINTR va du lieu 64 byte 'Z' khong bi sai lech.
 * Ket qua mong doi : Ca read() va write() deu bi ngat sach voi errno == EINTR.
 * Tieu chi dat     : Ma thoat 0 va in "[HV08] PASS".
 */
#include "test_helper.h"

static volatile sig_atomic_t got_sigusr1;

static void on_sigusr1(int signo) {
  (void)signo;
  got_sigusr1 = 1;
}

static int install_sigusr1(void) {
  struct sigaction sa;
  memset(&sa, 0, sizeof(sa));
  sa.sa_handler = on_sigusr1;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = 0; /* Khong SA_RESTART de kernel tra -ERESTARTSYS -> -EINTR */
  return sigaction(SIGUSR1, &sa, NULL);
}
int main(void) {
  int fd = -1, rfd = -1, wfd = -1, status = TEST_ERROR, child_rc = -1;
  pid_t pid = 0;
  char full[64], buf[64];

  if (verify_fifo_empty("/dev/sbpipe0") != TEST_PASS || install_sigusr1() != 0)
    goto done;

  fd = open("/dev/sbpipe0", O_RDWR | O_NONBLOCK);
  rfd = open("/dev/sbpipe0", O_RDONLY);
  wfd = open("/dev/sbpipe0", O_WRONLY);
  if (fd < 0 || rfd < 0 || wfd < 0)
    goto done;

  /* 1. Ngat read() dang ngu. */
  pid = fork();
  if (pid < 0)
    goto done;
  if (pid == 0) {
    alarm(8);
    close(fd);
    close(wfd);
    errno = 0;
    ssize_t n = read(rfd, buf, 4);
    int err = errno;
    close(rfd);
    _exit((n == -1 && err == EINTR && got_sigusr1) ? TEST_PASS : TEST_FAIL);
  }
  status = wait_proc_sleeping(pid, SYS_read, rfd, 2000);
  if (status != TEST_PASS)
    goto done;
  status = TEST_ERROR;
  if (kill(pid, SIGUSR1) != 0)
    goto done;
  if (reap_child_timeout(&pid, 2000, &child_rc) != TEST_PASS ||
      child_rc != TEST_PASS) {
    status = TEST_FAIL;
    goto done;
  }

  /* 2. Ngat write() dang ngu khi FIFO day. */
  memset(full, 'Z', sizeof(full));
  if (write(fd, full, 64) != 64) {
    status = TEST_FAIL;
    goto done;
  }
  pid = fork();
  if (pid < 0)
    goto done;
  if (pid == 0) {
    alarm(8);
    close(fd);
    close(rfd);
    errno = 0;
    ssize_t n = write(wfd, "ABCD", 4);
    int err = errno;
    close(wfd);
    _exit((n == -1 && err == EINTR && got_sigusr1) ? TEST_PASS : TEST_FAIL);
  }
  status = wait_proc_sleeping(pid, SYS_write, wfd, 2000);
  if (status != TEST_PASS)
    goto done;
  status = TEST_ERROR;
  if (kill(pid, SIGUSR1) != 0)
    goto done;
  if (reap_child_timeout(&pid, 2000, &child_rc) != TEST_PASS ||
      child_rc != TEST_PASS) {
    status = TEST_FAIL;
    goto done;
  }

  /* Xac nhan 64 byte 'Z' van nguyen ven. */
  status = (read(fd, buf, 64) == 64 && memcmp(buf, full, 64) == 0) ? TEST_PASS
                                                                   : TEST_FAIL;
done:
  cleanup_child_proc(&pid);
  if (wfd >= 0)
    close(wfd);
  if (rfd >= 0)
    close(rfd);
  if (fd >= 0)
    close(fd);
  print_verdict("HV08", status);
  return status;
}