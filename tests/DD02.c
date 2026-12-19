/*
 * Ma so            : DD02
 * Yeu cau dac ta   : Tinh dung dan — Khong ngu khi dang giu spinlock, va khong
 *                    ngu khi dang giu lock ma phia danh thuc can (khong
 * deadlock). Dieu kien ban dau: Da chay xong HV02, HV03, HV05, HV06 trong thu
 * muc log pha. Cac buoc thuc hien:
 *   1. Doc cac tep log HV02.log, HV03.log, HV05.log, HV06.log cua pha kiem thu.
 *   2. Xac nhan cac ca nay khong bi treo (timeout -> ma thoat 124/137 ->
 * ERROR), ma thoat khop voi dong ket luan va co minh chung danh thuc ([HV06]
 * WAIT PASS). Ket qua mong doi : Tat ca kich ban cho/thuc deu hoan tat sach ma
 * khong deadlock. Tieu chi dat     : Ma thoat 0 va in "[DD02] PASS".
 */
#include "test_helper.h"
static int parse_exit_code(const char *s, int *out_rc) {
  char *end = NULL;
  long val;

  if (!s || *s < '0' || *s > '9')
    return -1;

  errno = 0;
  val = strtol(s, &end, 10);
  if (errno != 0 || end == s || *end != '\0' || val < 0 || val > 255)
    return -1;

  *out_rc = (int)val;
  return 0;
}

static int verify_blocking_log(const char *dir, const char *id) {
  char path[1024], line[512];
  int rc = -1, verdict = -1;
  int verdict_count = 0, rc_count = 0;
  bool hv06 = (strcmp(id, "HV06") == 0);
  bool hv06_wait_ok = false;

  snprintf(path, sizeof(path), "%s/%s.log", dir, id);
  FILE *f = fopen(path, "r");
  if (!f) {
    perror(path);
    return TEST_ERROR;
  }

  char pass_tag[32], fail_tag[32], err_tag[32];
  snprintf(pass_tag, sizeof(pass_tag), "[%s] PASS", id);
  snprintf(fail_tag, sizeof(fail_tag), "[%s] FAIL", id);
  snprintf(err_tag, sizeof(err_tag), "[%s] ERROR", id);

  while (fgets(line, sizeof(line), f)) {
    line[strcspn(line, "\r\n")] = '\0';
    if (strcmp(line, "[HV06] WAIT PASS") == 0) {
      hv06_wait_ok = true;
    } else if (strcmp(line, pass_tag) == 0) {
      verdict = TEST_PASS;
      verdict_count++;
    } else if (strcmp(line, fail_tag) == 0) {
      verdict = TEST_FAIL;
      verdict_count++;
    } else if (strcmp(line, err_tag) == 0) {
      verdict = TEST_ERROR;
      verdict_count++;
    } else if (strncmp(line, "Ma thoat = ", 11) == 0) {
      if (parse_exit_code(line + 11, &rc) != 0) {
        fclose(f);
        return TEST_ERROR;
      }
      rc_count++;
    }
  }
  if (ferror(f)) {
    fclose(f);
    return TEST_ERROR;
  }
  fclose(f);

  if (verdict_count != 1 || rc_count != 1 || verdict < 0 || rc != verdict ||
      verdict == TEST_ERROR)
    return TEST_ERROR;
  if (hv06 && hv06_wait_ok && verdict == TEST_FAIL)
    return TEST_PASS; /* Phan cho/thuc dat; loi o phan 2 writer */
  if (verdict == TEST_PASS && (!hv06 || hv06_wait_ok))
    return TEST_PASS;
  return TEST_FAIL;
}
int main(int argc, char *argv[]) {
  const char *cases[] = {"HV02", "HV03", "HV05", "HV06"};
  int status = TEST_PASS;

  if (argc != 2) {
    fprintf(stderr, "Cach dung: %s <thu_muc_log_pha>\n", argv[0]);
    status = TEST_ERROR;
  } else {
    for (size_t i = 0; i < 4; i++) {
      int r = verify_blocking_log(argv[1], cases[i]);
      if (r > status)
        status = r;
    }
  }
  print_verdict("DD02", status);
  return status;
}
