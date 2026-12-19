/*
 * Ma so            : DD03
 * Yeu cau dac ta   : Tinh dung dan — dmesg khong xuat hien oops, BUG hay
 *                    WARNING trong suot qua trinh kiem thu.
 * Dieu kien ban dau: Quyen doc dmesg (chay qua sudo trong run_tests.sh).
 * Cac buoc thuc hien:
 *   1. Chay "DD03 start <log_dir>" truoc khi nap module de luu dmesg-before.log
 *      va lay dong cuoi cung lam moc (anchor).
 *   2. Chay "DD03 finish <log_dir>" sau khi ket thuc hai pha de trich cua so
 *      log moi (dmesg-window.log) va quet tu khoa oops, BUG, WARNING.
 * Ket qua mong doi : Khong xuat hien bat ky dong loi kernel nao trong cua so.
 * Tieu chi dat     : Ma thoat 0 va in "[DD03] PASS".
 */
#include "test_helper.h"
#include <ctype.h>

static bool has_word_ci(const char *line, const char *word) {
  size_t len = strlen(word);
  for (const char *p = line; (p = strcasestr(p, word)) != NULL; p++) {
    bool left_ok =
        (p == line) || !(isalnum((unsigned char)p[-1]) || p[-1] == '_');
    bool right_ok = !(isalnum((unsigned char)p[len]) || p[len] == '_');
    if (left_ok && right_ok)
      return true;
  }
  return false;
}
static bool capture_dmesg(const char *outfile) {
  FILE *out = fopen(outfile, "wb");
  if (!out)
    return false;
  FILE *in = popen("LC_ALL=C dmesg", "r");
  if (!in) {
    fclose(out);
    return false;
  }

  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
    if (fwrite(buf, 1, n, out) != n || ferror(out)) {
      pclose(in);
      fclose(out);
      return false;
    }
  }
  bool read_err = ferror(in) != 0;
  int rc = pclose(in);
  if (fflush(out) != 0 || fclose(out) != 0 || read_err || rc != 0)
    return false;
  return true;
}

int main(int argc, char *argv[]) {
  char before_path[1024], full_path[1024], win_path[1024];
  char line[2048], anchor[2048] = {0};
  int status = TEST_ERROR;

  if (argc != 3 ||
      (strcmp(argv[1], "start") != 0 && strcmp(argv[1], "finish") != 0)) {
    fprintf(stderr, "Cach dung: %s start|finish <thu_muc_log>\n", argv[0]);
    goto done;
  }

  snprintf(before_path, sizeof(before_path), "%s/dmesg-before.log", argv[2]);
  snprintf(full_path, sizeof(full_path), "%s/dmesg-full.log", argv[2]);
  snprintf(win_path, sizeof(win_path), "%s/dmesg-window.log", argv[2]);

  if (strcmp(argv[1], "start") == 0) {
    if (!capture_dmesg(before_path))
      goto done;
    FILE *f = fopen(before_path, "r");
    if (!f)
      goto done;
    while (fgets(line, sizeof(line), f)) {
      if (strlen(line) > 1)
        strcpy(anchor, line);
    }
    bool err = ferror(f) != 0;
    fclose(f);
    if (err || anchor[0] == '\0')
      goto done;
    printf("[DD03] Da luu moc: %s", anchor);
    return TEST_PASS;
  }

  if (!capture_dmesg(full_path))
    goto done;

  FILE *fb = fopen(before_path, "r");
  if (!fb)
    goto done;
  while (fgets(line, sizeof(line), fb)) {
    if (strlen(line) > 1)
      strcpy(anchor, line);
  }
  bool fb_err = ferror(fb) != 0;
  fclose(fb);
  if (fb_err || anchor[0] == '\0')
    goto done;

  FILE *ff = fopen(full_path, "r");
  FILE *fw = fopen(win_path, "w");
  if (!ff || !fw) {
    if (ff)
      fclose(ff);
    if (fw)
      fclose(fw);
    goto done;
  }

  unsigned int anchor_hits = 0;
  bool found_issue = false;
  bool io_failed = false;

  while (fgets(line, sizeof(line), ff)) {
    if (strcmp(line, anchor) == 0) {            /* Tìm lại mốc */
      anchor_hits++;                            /* Cần đúng một lần */
      continue;
    }
    if (anchor_hits == 0)                       /* Bỏ qua phần trước mốc */
      continue;
    if (fputs(line, fw) == EOF) {               /* Lưu dòng mới */
      io_failed = true;
      break;
    }
    if (has_word_ci(line, "oops") || has_word_ci(line, "bug") ||
        has_word_ci(line, "warning")) {
      fputs(line, stderr);
      found_issue = true;                       /* Đã thấy lỗi nhân */
    }
  }
  if (ferror(ff))                               /* Lỗi khi đọc tệp */
    io_failed = true;
  fclose(ff);
  if (fflush(fw) != 0 || fclose(fw) != 0)
    io_failed = true;                           /* Không lưu được tệp */

  if (io_failed) {
    fprintf(stderr, "[DD03] Loi ghi tep nhat ky dmesg-window.log\n");
    status = TEST_ERROR;                        /* Không đủ bằng chứng */
  } else if (anchor_hits != 1) {
    fprintf(stderr, "[DD03] Moc dmesg bi mat hoac trung (%u)\n", anchor_hits);
    status = TEST_ERROR;                        /* Mốc không duy nhất */
  } else {
    status = found_issue ? TEST_FAIL : TEST_PASS;  /* Xét lỗi nhân */
  }
done:
  print_verdict("DD03", status);
  return status;
}