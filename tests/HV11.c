/*
 * Ma so            : HV11
 * Yeu cau dac ta   : rmmod con file dang mo bi tu choi; sau khi dong het file,
 *                    go module khong de lai gi (/sys/module, /dev, /sys/class).
 * Dieu kien ban dau: Module (sbpipe hoac sbpipe_faulty) dang nap, chua co FD
 * mo. Cac buoc thuc hien:
 *   1. Mo /dev/sbpipe0 voi O_RDONLY|O_CLOEXEC.
 *   2. Goi rmmod <ten_module> khi FD dang mo -> phai that bai (khac 0).
 *   3. Dong FD, goi lai rmmod <ten_module> -> phai thanh cong (0).
 *   4. Kiem tra sach dau vet tai /sys/module, /dev/sbpipe*, /sys/class/sbpipe.
 * Ket qua mong doi : Tu choi go khi ban; go sach 100% tai nguyen sau khi dong.
 * Tieu chi dat     : Ma thoat 0 va in "[HV11] PASS".
 */
#include "test_helper.h"
/* Tra ve < 0 neu loi he thong (fork/exec/waitpid); tra ve ma thoat >= 0 cua
 * rmmod. */
static int run_rmmod(const char *mod_name) {
  pid_t pid = fork();
  if (pid < 0)
    return -1;
  if (pid == 0) {
    int nullfd = open("/dev/null", O_WRONLY);
    if (nullfd >= 0) {
      dup2(nullfd, STDERR_FILENO);
      close(nullfd);
    }
    execlp("rmmod", "rmmod", mod_name, (char *)NULL);
    _exit(127);
  }
  int wstatus = 0;
  if (waitpid(pid, &wstatus, 0) != pid)
    return -1;
  if (!WIFEXITED(wstatus))
    return -1;
  int code = WEXITSTATUS(wstatus);
  if (code == 126 || code == 127)
    return -1;
  return code;
}

static int proc_devices_has_sbpipe(bool *found) {
  FILE *f = fopen("/proc/devices", "r");
  char line[256];

  if (!f)
    return -1;
  *found = false;
  while (fgets(line, sizeof(line), f)) {
    line[strcspn(line, "\r\n")] = '\0';
    size_t len = strlen(line);
    if (len >= 7 && strcmp(line + len - 7, " sbpipe") == 0) {
      *found = true;
      break;
    }
  }
  fclose(f);
  return 0;
}

int main(int argc, char *argv[]) {
  const char *mod_name = (argc >= 2) ? argv[1] : "sbpipe";
  char sys_mod[128];
  int fd = -1, status = TEST_ERROR, rm_rc;
  bool dev_registered = false;

  snprintf(sys_mod, sizeof(sys_mod), "/sys/module/%s", mod_name);
  if (access(sys_mod, F_OK) != 0) {
    fprintf(stderr, "Module %s chua duoc nap\n", mod_name);
    goto done;
  }

  fd = open("/dev/sbpipe0", O_RDONLY | O_CLOEXEC);
  if (fd < 0) {
    perror("open /dev/sbpipe0");
    goto done;
  }

  /* 1. Con FD dang mo -> rmmod phai chay duoc nhung tra ve ma loi != 0. */
  rm_rc = run_rmmod(mod_name);
  if (rm_rc < 0) {
    fprintf(stderr, "Loi thuc thi lenh rmmod\n");
    status = TEST_ERROR;
    goto done;
  }
  if (rm_rc == 0 || access(sys_mod, F_OK) != 0) {
    fprintf(stderr, "rmmod khong tu choi khi file dang mo\n");
    status = TEST_FAIL;
    goto done;
  }

  /* 2. Dong FD -> rmmod phai thanh cong va xoa sach tai nguyen. */
  if (close(fd) != 0) {
    perror("close /dev/sbpipe0");
    fd = -1;
    status = TEST_ERROR;
    goto done;
  }
  fd = -1;

  rm_rc = run_rmmod(mod_name);
  if (rm_rc < 0) {
    status = TEST_ERROR;
    goto done;
  }
  if (rm_rc != 0) {
    fprintf(stderr, "rmmod that bai sau khi da dong het file (rc=%d)\n", rm_rc);
    status = TEST_FAIL;
    goto done;
  }

  if (proc_devices_has_sbpipe(&dev_registered) != 0) {
    status = TEST_ERROR;
    goto done;
  }

  if (access(sys_mod, F_OK) == 0 || access("/dev/sbpipe0", F_OK) == 0 ||
      access("/dev/sbpipe1", F_OK) == 0 ||
      access("/sys/class/sbpipe", F_OK) == 0 || dev_registered) {
    fprintf(stderr, "Van con sot tai nguyen sau khi rmmod\n");
    status = TEST_FAIL;
    goto done;
  }

  status = TEST_PASS;
done:
  if (fd >= 0)
    close(fd);
  print_verdict("HV11", status);
  return status;
}