/*
 * Ma so            : HV03
 * Yeu cau dac ta   : read() khi buffer rong va khong con tien trinh ghi nao mo
 *                    tra ve 0 (het file / EOF); doc het du lieu ton truoc EOF.
 * Dieu kien ban dau: Module nap voi capacity=64, /dev/sbpipe0 rong.
 * Cac buoc thuc hien:
 *   1. Mo rfd (O_RDONLY) khi khong co writer -> read() tra ve 0 ngay lap tuc.
 *   2. Cho tien trinh con ngu trong read(rfd), cha dong writer cuoi -> con
 *      thuc day va nhan 0 (EOF).
 *   3. Writer ghi "ABCD" roi dong; reader mo doc 4 byte "ABCD" truoc roi moi
 *      nhan 0 (EOF) o lan doc ke tiep.
 * Ket qua mong doi : Ca 3 tinh huong deu tra ve 0 dung thoi diem.
 * Tieu chi dat     : Ma thoat 0 va in "[HV03] PASS".
 */
#include "test_helper.h"

int main(void) {
  int wfd = -1, rfd = -1, status = TEST_ERROR, child_rc = -1;
  pid_t pid = 0;
  char buf[8];

  if (verify_fifo_empty("/dev/sbpipe0") != TEST_PASS)
    goto done;

  /* 1. FIFO rong, 0 writer -> read blocking tra EOF ngay. */
  rfd = open("/dev/sbpipe0", O_RDONLY);
  if (rfd < 0)
    goto done;
  if (read(rfd, buf, sizeof(buf)) != 0) {
    status = TEST_FAIL;
    goto done;
  }
  close(rfd);
  rfd = -1;

  /* 2. Reader dang ngu, writer cuoi dong -> danh thuc va tra EOF. */
  wfd = open("/dev/sbpipe0", O_WRONLY);
  rfd = open("/dev/sbpipe0", O_RDONLY);
  if (wfd < 0 || rfd < 0)
    goto done;

  pid = fork();
  if (pid < 0)
    goto done;
  if (pid == 0) {
    alarm(8);
    close(wfd);
    ssize_t n = read(rfd, buf, 4);
    close(rfd);
    _exit(n == 0 ? TEST_PASS : TEST_FAIL);
  }

  status = wait_proc_sleeping(pid, SYS_read, rfd, 2000);
  if (status != TEST_PASS)
    goto done;
  close(rfd);
  rfd = -1;
  close(wfd);
  wfd = -1;

  if (reap_child_timeout(&pid, 2000, &child_rc) != TEST_PASS ||
      child_rc != TEST_PASS) {
    status = TEST_FAIL;
    goto done;
  }

  /* 3. Writer ghi "ABCD" roi dong -> doc het du lieu roi moi EOF. */
  status = TEST_ERROR;
  wfd = open("/dev/sbpipe0", O_WRONLY);
  if (wfd < 0)
    goto done;
  if (write(wfd, "ABCD", 4) != 4) {
    status = TEST_FAIL;
    goto done;
  }
  close(wfd);
  wfd = -1;

  rfd = open("/dev/sbpipe0", O_RDONLY | O_NONBLOCK);
  if (rfd < 0)
    goto done;
  if (read(rfd, buf, sizeof(buf)) != 4 || memcmp(buf, "ABCD", 4) != 0) {
    status = TEST_FAIL;
    goto done;
  }
  status = (read(rfd, buf, sizeof(buf)) == 0) ? TEST_PASS : TEST_FAIL;
done:
  cleanup_child_proc(&pid);
  if (rfd >= 0)
    close(rfd);
  if (wfd >= 0)
    close(wfd);
  print_verdict("HV03", status);
  return status;
}