/*
 * Ma so            : DD01
 * Yeu cau dac ta   : Tinh dung dan — Khi nhieu tien trinh doc va ghi chay dong
 *                    thoi (toi thieu 4 writer, 4 reader, >= 60 giay), moi byte
 *                    duoc ghi phai duoc doc dung mot lan, khong mat/trung/tron.
 * Dieu kien ban dau: Module nap voi capacity=4096, /dev/sbpipe0 rong.
 * Cac buoc thuc hien:
 *   1. Khoi tao 4 luong writer va 4 luong reader dong bo qua pthread_barrier.
 *   2. Chay lien tuc 65 giay; moi ban ghi 64 byte gom magic (0x53425031),
 *      writer_id, sequence, payload SplitMix64 va checksum 64-bit.
 *   3. Reader kiem chung hash/checksum va danh dau bitmap theo tung writer.
 * Ket qua mong doi : sent == received, missing == 0, duplicate == 0,
 *                    invalid == 0, short_reads == 0, short_writes == 0.
 * Tieu chi dat     : Ma thoat 0 va in "[DD01] PASS" (hoac 1 neu sai lech du
 *                    lieu).
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { TEST_PASS = 0, TEST_FAIL = 1, TEST_ERROR = 2 };

#define DEVICE_PATH "/dev/sbpipe0"
#define WRITER_COUNT 4
#define READER_COUNT 4
#define MIN_SECONDS 60
#define RUN_SECONDS 65
#define RECORD_SIZE 64
#define RECORD_MAGIC UINT32_C(0x53425031)

struct record {
  uint32_t magic;
  uint32_t writer_id;
  uint64_t sequence;
  uint64_t payload[5];
  uint64_t checksum;
};

_Static_assert(sizeof(struct record) == RECORD_SIZE,
               "Record phai dung 64 byte");

struct writer_ctx {
  uint32_t id;
  int fd;
  atomic_uint_fast64_t issued;
  uint64_t sent;
  bool short_write;
  bool io_error;
  double duration;

  pthread_mutex_t lock;
  uint8_t *bitmap;
  size_t bitmap_cap;
  uint64_t unique;
  uint64_t duplicate;
};

struct reader_ctx {
  int fd;
  uint64_t received;
  uint64_t invalid;
  uint64_t short_reads;
  bool early_eof;
  bool io_error;
  double duration;
};

static struct writer_ctx writers[WRITER_COUNT];
static struct reader_ctx readers[READER_COUNT];
static pthread_barrier_t barrier;
static atomic_bool stop_flag;
static atomic_uint writers_done;

static uint64_t splitmix64(uint64_t x) {
  x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
  x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
  return x ^ (x >> 31);
}

static void fill_record(struct record *rec, uint32_t wid, uint64_t seq) {
  uint64_t seed = seq * WRITER_COUNT + wid;
  uint64_t acc = splitmix64(seed ^ RECORD_MAGIC);

  rec->magic = RECORD_MAGIC;
  rec->writer_id = wid;
  rec->sequence = seq;
  for (size_t i = 0; i < 5; i++) {
    rec->payload[i] = splitmix64(seed + (i + 1) * UINT64_C(0x9e3779b97f4a7c15));
    acc ^= splitmix64(rec->payload[i] + i);
  }
  rec->checksum = acc;
}

static void record_seen(struct writer_ctx *w, uint64_t seq) {
  size_t idx = (size_t)(seq / 8);
  uint8_t mask = (uint8_t)(1u << (seq % 8));

  pthread_mutex_lock(&w->lock);
  if (idx >= w->bitmap_cap) {
    size_t new_cap = w->bitmap_cap ? w->bitmap_cap : 4096;
    while (new_cap <= idx)
      new_cap *= 2;
    uint8_t *nb = realloc(w->bitmap, new_cap);
    if (!nb) {
      perror("realloc");
      exit(TEST_ERROR);
    }
    memset(nb + w->bitmap_cap, 0, new_cap - w->bitmap_cap);
    w->bitmap = nb;
    w->bitmap_cap = new_cap;
  }
  if (w->bitmap[idx] & mask)                    /* Kiểm tra bit của bản vừa đọc */
    w->duplicate++;                             /* Đã thấy, tăng số lần lặp */
  else {
    w->bitmap[idx] |= mask;                     /* Ghi nhận lần đầu */
    w->unique++;                                /* Thêm một bản khác biệt */
  }
  pthread_mutex_unlock(&w->lock);               /* Cho luồng đọc khác vào */
}

static double now_sec(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static void *writer_thread(void *arg) {
  struct writer_ctx *w = arg;
  uint64_t seq = 0;

  pthread_barrier_wait(&barrier);               /* Chờ đủ cả nhóm */
  double t0 = now_sec();                        /* Mốc riêng của luồng */

  while (!atomic_load_explicit(&stop_flag, memory_order_relaxed)) {
    struct record rec;
    fill_record(&rec, w->id, seq);              /* Tạo bản cho số thứ tự hiện tại */
    atomic_store_explicit(&w->issued, seq + 1, memory_order_release);

    ssize_t n;
    do {
      n = write(w->fd, &rec, sizeof(rec));      /* Ghi một lần 64 byte */
    } while (n < 0 && errno == EINTR);          /* Chỉ thử lại khi bị ngắt */

    if (n != (ssize_t)sizeof(rec)) {            /* Chưa gửi đủ một bản */
      if (n >= 0)
        w->short_write = true;                  /* Ghi ngắn */
      else
        w->io_error = true;                     /* Lỗi hệ thống */
      atomic_store(&stop_flag, true);           /* Báo dừng cho các luồng khác */
      break;
    }
    seq++;                                      /* Chỉ tăng sau khi ghi đủ */
  }

  w->sent = seq;                                /* Số bản gửi thành công */
  w->duration = now_sec() - t0;                 /* Thời gian thực tế */
  atomic_fetch_add(&writers_done, 1);           /* Báo sắp đóng đầu ghi */
  if (close(w->fd) != 0)
    w->io_error = true;
  w->fd = -1;                                   /* Không đóng lại tệp này */
  return NULL;
}

static void *reader_thread(void *arg) {
  struct reader_ctx *r = arg;

  pthread_barrier_wait(&barrier);
  double t0 = now_sec();

  for (;;) {
    struct record rec, exp;
    ssize_t n = read(r->fd, &rec, sizeof(rec));
    if (n < 0) {
      if (errno == EINTR)
        continue;
      r->io_error = true;
      atomic_store(&stop_flag, true);
      break;
    }
    if (n == 0) {
      if (!atomic_load(&stop_flag) ||
          atomic_load(&writers_done) != WRITER_COUNT) {
        r->early_eof = true;
        atomic_store(&stop_flag, true);
      }
      break;
    }
    if (n != (ssize_t)sizeof(rec)) {
      r->short_reads++;
      continue;
    }

    r->received++;                              /* Đã đọc đủ 64 byte */
    if (rec.magic != RECORD_MAGIC || rec.writer_id >= WRITER_COUNT) {
      r->invalid++;                             /* Sai định dạng hoặc mã luồng */
      continue;
    }
    struct writer_ctx *w = &writers[rec.writer_id];  /* Chọn đúng bên gửi */
    if (rec.sequence >=
        atomic_load_explicit(&w->issued, memory_order_acquire)) {
      r->invalid++;                             /* Số thứ tự chưa được phát hành */
      continue;
    }
    fill_record(&exp, rec.writer_id, rec.sequence);  /* Dựng lại dữ liệu */
    if (memcmp(&rec, &exp, sizeof(exp)) != 0) {  /* So sánh cả 64 byte */
      r->invalid++;
      continue;
    }
    record_seen(w, rec.sequence);               /* Chỉ đánh dấu bản hợp lệ */
  }

  r->duration = now_sec() - t0;
  if (close(r->fd) != 0)
    r->io_error = true;
  r->fd = -1;
  return NULL;
}

int main(void) {
  pthread_t wt[WRITER_COUNT], rt[READER_COUNT];
  char probe;

  for (int i = 0; i < WRITER_COUNT; i++)
    writers[i].fd = -1;
  for (int i = 0; i < READER_COUNT; i++)
    readers[i].fd = -1;

  int pfd = open(DEVICE_PATH, O_RDWR | O_NONBLOCK);
  if (pfd < 0)
    goto err_init;
  errno = 0;
  ssize_t pr = read(pfd, &probe, 1);
  int perr = errno;
  close(pfd);
  if (pr != -1 || perr != EAGAIN)
    goto err_init;

  atomic_init(&stop_flag, false);
  atomic_init(&writers_done, 0);

  if (pthread_barrier_init(&barrier, NULL, WRITER_COUNT + READER_COUNT + 1) !=
      0)
    goto err_init;

  for (uint32_t i = 0; i < WRITER_COUNT; i++) {
    writers[i].id = i;
    atomic_init(&writers[i].issued, 0);
    if (pthread_mutex_init(&writers[i].lock, NULL) != 0)
      goto err_init;
    writers[i].fd = open(DEVICE_PATH, O_WRONLY);
    if (writers[i].fd < 0)
      goto err_init;
  }
  for (int i = 0; i < READER_COUNT; i++) {
    readers[i].fd = open(DEVICE_PATH, O_RDONLY);
    if (readers[i].fd < 0)
      goto err_init;
    if (pthread_create(&rt[i], NULL, reader_thread, &readers[i]) != 0)
      goto err_init;
  }
  for (int i = 0; i < WRITER_COUNT; i++) {
    if (pthread_create(&wt[i], NULL, writer_thread, &writers[i]) != 0)
      goto err_init;
  }

  pthread_barrier_wait(&barrier);
  double t_start = now_sec();

  for (int tick = 0; tick < RUN_SECONDS * 10 && !atomic_load(&stop_flag);
       tick++) {
    struct timespec ts = {.tv_sec = 0, .tv_nsec = 100000000L};
    nanosleep(&ts, NULL);
  }
  atomic_store(&stop_flag, true);
  double elapsed = now_sec() - t_start;

  for (int i = 0; i < WRITER_COUNT; i++) {
    if (pthread_join(wt[i], NULL) != 0) {
      fprintf(stderr, "[DD01] ERROR - Khong thu hoi duoc luong writer %d\n", i);
      fflush(stderr);
      _exit(TEST_ERROR);
    }
  }
  for (int i = 0; i < READER_COUNT; i++) {
    if (pthread_join(rt[i], NULL) != 0) {
      fprintf(stderr, "[DD01] ERROR - Khong thu hoi duoc luong reader %d\n", i);
      fflush(stderr);
      _exit(TEST_ERROR);
    }
  }

  uint64_t total_sent = 0, total_recv = 0, missing = 0;
  uint64_t duplicate = 0, invalid = 0, short_reads = 0, short_writes = 0;
  bool ok_env = (elapsed >= MIN_SECONDS);

  for (int i = 0; i < WRITER_COUNT; i++) {
    struct writer_ctx *w = &writers[i];
    uint64_t matched = 0;                       /* Bắt đầu cho từng luồng ghi */
    for (uint64_t s = 0; s < w->sent; s++) {    /* Chỉ xét bản đã gửi */
      size_t idx = (size_t)(s / 8);             /* Tìm byte chứa bit của s */
      if (idx < w->bitmap_cap && (w->bitmap[idx] & (1u << (s % 8))))
        matched++;                              /* Mỗi số chỉ tính một lần */
    }
    uint64_t lost = w->sent - matched;          /* Đếm số bản thiếu */
    printf("Writer %d: sent=%" PRIu64 ", matched=%" PRIu64 ", missing=%" PRIu64
           ", duplicate=%" PRIu64 ", short_write=%d, duration=%.2fs\n",
           i, w->sent, matched, lost, w->duplicate, (int)w->short_write,
           w->duration);
    total_sent += w->sent;
    missing += lost;
    duplicate += w->duplicate;
    if (w->short_write)
      short_writes++;
    if (w->sent == 0 || w->io_error || w->duration < (double)MIN_SECONDS)
      ok_env = false;
    free(w->bitmap);
    pthread_mutex_destroy(&w->lock);
  }
  for (int i = 0; i < READER_COUNT; i++) {
    struct reader_ctx *r = &readers[i];
    printf("Reader %d: received=%" PRIu64 ", invalid=%" PRIu64
           ", short_reads=%" PRIu64 ", early_eof=%d, duration=%.2fs\n",
           i, r->received, r->invalid, r->short_reads, (int)r->early_eof,
           r->duration);
    total_recv += r->received;
    invalid += r->invalid;
    short_reads += r->short_reads;
    if (r->received == 0 || r->early_eof || r->io_error ||
        r->duration < (double)MIN_SECONDS)
      ok_env = false;
  }

  printf("Tong (%.2fs): sent=%" PRIu64 ", received=%" PRIu64
         ", missing=%" PRIu64 ", duplicate=%" PRIu64 ", invalid=%" PRIu64
         ", short_reads=%" PRIu64 ", short_writes=%" PRIu64 "\n",
         elapsed, total_sent, total_recv, missing, duplicate, invalid,
         short_reads, short_writes);

  pthread_barrier_destroy(&barrier);

  int verdict;
  if (!ok_env) {
    verdict = TEST_ERROR;                       /* Lượt thử không hợp lệ */
    puts("[DD01] ERROR - Luot stress bi gian doan hoac chua du 60 giay");
  } else if (total_sent != total_recv || missing != 0 || duplicate != 0 ||
             invalid != 0 || short_reads != 0 || short_writes != 0) {
    verdict = TEST_FAIL;                        /* Phát hiện sai lệch */
    puts("[DD01] FAIL - Sai lech du lieu");
  } else {
    verdict = TEST_PASS;                        /* Đủ thời gian và dữ liệu đúng */
    puts("[DD01] PASS");
  }
  return verdict;                               /* Trả kết quả về script */

err_init:
  fprintf(stderr, "[DD01] ERROR - Khoi tao luong hoac thiet bi that bai\n");
  fflush(stderr);
  _exit(TEST_ERROR);
}