#ifndef SBPIPE_TEST_HELPER_H
#define SBPIPE_TEST_HELPER_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/poll.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum test_status { TEST_PASS = 0, TEST_FAIL = 1, TEST_ERROR = 2 };

static inline void sleep_ms(long ms) {
  struct timespec ts = {.tv_sec = ms / 1000, .tv_nsec = (ms % 1000) * 1000000L};
  while (nanosleep(&ts, &ts) < 0 && errno == EINTR)
    ;
}

/* Kiem tra FIFO dang rong bang cach mo O_NONBLOCK va doc thu 1 byte. */
static inline int verify_fifo_empty(const char *dev_path) {
  char byte;
  int fd = open(dev_path, O_RDWR | O_NONBLOCK);
  if (fd < 0) {
    perror(dev_path);
    return TEST_ERROR;
  }
  errno = 0;
  ssize_t ret = read(fd, &byte, 1);
  int err = errno;
  if (close(fd) != 0) {
    perror("close probe");
    return TEST_ERROR;
  }
  if (ret == -1 && err == EAGAIN)
    return TEST_PASS;
  fprintf(stderr, "[PROBE] %s khong rong (ret=%zd, errno=%d)\n", dev_path, ret,
          err);
  return TEST_ERROR;
}
/* Doc /proc/<pid>/stat va /proc/<pid>/syscall de xac nhan tien trinh dang ngu
 * trong dung system call. Truyen expected_fd >= 0 voi read/write, va -1 voi
 * poll. */
static inline int wait_proc_sleeping(pid_t pid, long expected_sys,
                                     int expected_fd, int timeout_ms) {
  char path[64], buf[256];

  for (int elapsed = 0; elapsed < timeout_ms; elapsed += 5) {
    snprintf(path, sizeof(path), "/proc/%d/stat", (int)pid);
    FILE *f = fopen(path, "r");
    if (!f)
      return TEST_ERROR;
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';

    char *rparen = strrchr(buf, ')');
    if (!rparen || rparen[1] != ' ')
      return TEST_ERROR;
    char state = rparen[2];
    if (state == 'Z' || state == 'X')
      return TEST_FAIL;

    if (state == 'S') {
      snprintf(path, sizeof(path), "/proc/%d/syscall", (int)pid);
      f = fopen(path, "r");
      if (!f)
        return TEST_ERROR;
      n = fread(buf, 1, sizeof(buf) - 1, f);
      fclose(f);
      buf[n] = '\0';

      long sys_nr = -1;
      unsigned long arg0 = 0;
      if (sscanf(buf, "%ld %lx", &sys_nr, &arg0) == 2 &&
          sys_nr == expected_sys) {
        bool arg0_ok =
            (expected_fd >= 0) ? ((int)arg0 == expected_fd) : (arg0 != 0UL);
        if (arg0_ok) {
          sleep_ms(15); /* Dam bao da vao han wait_queue */
          return TEST_PASS;
        }
      }
    }
    sleep_ms(5);
  }
  fprintf(stderr, "[HELPER] Tien trinh %d khong ngu trong syscall %ld\n",
          (int)pid, expected_sys);
  return TEST_FAIL;
}
/* Cho tien trinh con thoat trong khoang thoi gian gioi han. */
static inline int reap_child_timeout(pid_t *pid, int timeout_ms,
                                     int *exit_code) {
  if (*pid <= 0)
    return TEST_ERROR;

  for (int elapsed = 0; elapsed < timeout_ms; elapsed += 5) {
    int wstatus = 0;
    pid_t r = waitpid(*pid, &wstatus, WNOHANG);
    if (r == *pid) {
      *pid = 0;
      if (WIFEXITED(wstatus)) {
        *exit_code = WEXITSTATUS(wstatus);
        return TEST_PASS;
      }
      return TEST_FAIL;
    }
    if (r < 0) {
      *pid = 0;
      return TEST_ERROR;
    }
    sleep_ms(5);
  }

  kill(*pid, SIGKILL);
  waitpid(*pid, NULL, 0);
  *pid = 0;
  fprintf(stderr, "[HELPER] Tien trinh con bi treo qua thoi gian cho\n");
  return TEST_FAIL;
}

static inline void cleanup_child_proc(pid_t *pid) {
  if (*pid > 0) {
    kill(*pid, SIGKILL);
    waitpid(*pid, NULL, 0);
    *pid = 0;
  }
}

static inline void print_verdict(const char *id, int status) {
  const char *label = (status == TEST_PASS)   ? "PASS"
                      : (status == TEST_FAIL) ? "FAIL"
                                              : "ERROR";
  printf("[%s] %s\n", id, label);
}

#endif /* SBPIPE_TEST_HELPER_H */
