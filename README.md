# SBPIPE — Trình điều khiển thiết bị ký tự trên Linux

Bài tập lớn môn Lập trình điều khiển thiết bị. SBPIPE tạo hai thiết bị ký tự `/dev/sbpipe0` và `/dev/sbpipe1`. Mỗi thiết bị có một bộ đệm vòng FIFO độc lập, mặc định 4.096 byte. Một lần ghi từ 1 đến 64 byte phải giữ nguyên cả khối khi nhiều tiến trình cùng ghi.

[14 ca kiểm thử](test_cases.md) · [Kết quả nghiệm thu](logs/run-20261216-100936/summary.log) · [Mã thoát từng ca](logs/run-20261216-100936/results.txt)

## 1. Cấu trúc dự án

| Thành phần | Chức năng |
| --- | --- |
| [driver/](driver/) | Driver chuẩn, biên dịch thành `sbpipe.ko` |
| [faulty/](faulty/) | Driver đối chứng, cố ý nhả mutex sớm khi nhiều bên cùng ghi, biên dịch thành `sbpipe_faulty.ko` |
| [tests/](tests/) | 11 ca hành vi, 3 ca kiểm tra tính đúng đắn, `test_helper.h` và Makefile |
| [run_tests.sh](run_tests.sh) | Biên dịch, nạp và gỡ mô-đun, chạy hai phiên bản, kiểm tra nhật ký nhân và tổng hợp kết quả |
| [test_cases.md](test_cases.md) | Đối chiếu đặc tả, trình tự và tiêu chí đánh giá từng ca |
| [logs/](logs/) | Minh chứng nghiệm thu và các thư mục do script tạo cho những lần chạy sau |

## 2. Biên dịch và chạy

Lần nghiệm thu sử dụng VMware Workstation, Ubuntu 26.04.1 LTS, Linux `7.0.0-48-generic`, kiến trúc x86_64, 4 CPU ảo, GCC 15.2.0 và GNU Make 4.4.1.

Chạy trên máy ảo thử nghiệm vì driver đối chứng cố ý gây sai lệch dữ liệu. Cần tài khoản có quyền `sudo` để nạp, gỡ mô-đun và đọc `dmesg`. Mở Bash ở thư mục gốc `sbpipe_project`.

### Chuẩn bị môi trường Ubuntu

```bash
uname -r
uname -m
nproc
readlink -e "/lib/modules/$(uname -r)/build"
```

Nếu thiếu công cụ hoặc bộ tiêu đề tương ứng với nhân đang chạy, cài bằng các lệnh sau.

```bash
sudo apt update
sudo apt install build-essential linux-headers-$(uname -r) kmod dwarves
```

### Chạy toàn bộ kiểm thử

Đóng các chương trình đang dùng thiết bị. Kiểm tra bằng `lsmod | grep sbpipe`. Nếu đã nạp thử mô-đun, gỡ đúng mô-đun đó trước khi chạy.

```bash
bash run_tests.sh
echo "Ma thoat = $?"
```

Script tự biên dịch cả ba thư mục, kiểm tra `capacity` mặc định, chạy pha `standard` rồi `faulty`. Mỗi pha có một lượt DD01 khoảng 65 giây. DD03 theo dõi chung cả hai pha. Lệnh `echo` phải chạy ngay sau script để lấy đúng mã thoát.

### Biên dịch và nạp thử riêng

Có thể kiểm tra từng bước bằng các lệnh dưới đây. Tham số `capacity` tính theo byte cho mỗi thiết bị và phải từ 64 trở lên.

```bash
make -C driver
make -C faulty
make -C tests
sudo insmod driver/sbpipe.ko capacity=1024
ls -l /dev/sbpipe0 /dev/sbpipe1
cat /sys/module/sbpipe/parameters/capacity
sudo rmmod sbpipe
```

Khi bỏ `capacity=1024`, giá trị mặc định là `4096`. Hai phiên bản dùng chung tên thiết bị nên chỉ nạp một phiên bản tại một thời điểm.

## 3. Kết quả nghiệm thu ngày 16/12/2026

Lượt [run-20261216-100936](logs/run-20261216-100936/) đạt `[OVERALL] PASS`. [Mã thoát](logs/trang-thai.txt) của script và `tee` đều bằng 0.

| Hạng mục | Kết quả đã ghi nhận |
| --- | --- |
| Dung lượng mặc định | `DEFAULT_CAP PASS`, 4.096 byte |
| Driver chuẩn | Cả 13 ca của pha chuẩn đều đạt |
| Driver đối chứng | 11 ca đạt, [HV06](logs/run-20261216-100936/faulty/HV06.log) và [DD01](logs/run-20261216-100936/faulty/DD01.log) phát hiện lỗi |
| [DD03](logs/run-20261216-100936/DD03.log) | Không thấy `Oops`, `BUG` hay `WARNING` trong [50 dòng nhật ký nhân của lượt kiểm thử](logs/run-20261216-100936/dmesg-window.log) |

### DD01 với 4 luồng ghi và 4 luồng đọc

| Phiên bản | Thời gian | Bản ghi gửi | Bản ghi nhận | Thiếu | Trùng | Sai nội dung |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [Chuẩn](logs/run-20261216-100936/standard/DD01.log) | 65,37 s | 49.070.078 | 49.070.078 | 0 | 0 | 0 |
| [Đối chứng](logs/run-20261216-100936/faulty/DD01.log) | 65,27 s | 125.847 | 125.847 | 37.149 | 37.149 | 0 |

Trên bản đối chứng, mỗi bản ghi bị mất được bù về số lượng bởi một bản ghi trùng. Vì vậy tổng gửi và nhận vẫn bằng nhau. DD01 phát hiện lỗi bằng cách kiểm tra từng cặp `writer_id` và `sequence`. Các số đếm có thể thay đổi giữa các lần chạy.

Script chỉ công nhận `DETECTED` khi DD01 của bản đối chứng trả mã 1 và có đúng một dòng kết luận `[DD01] FAIL - Sai lech du lieu`. HV06 có thể đạt hoặc phát hiện lỗi tùy lịch chạy. Các ca còn lại của pha đối chứng phải đạt. Kết quả chung còn yêu cầu dung lượng mặc định đúng, pha chuẩn đạt và DD03 đạt.

## 4. Đọc lại minh chứng

- [build.log](logs/build.log) ghi quá trình biên dịch. [terminal-run.log](logs/terminal-run.log) ghi đầu ra của script.
- Mỗi lần chạy tạo thư mục `logs/run-YYYYMMDD-HHMMSS/`. Mở `summary.log` để xem tổng kết và `results.txt` để xem mã thoát từng ca theo pha.
- Hai thư mục `standard/` và `faulty/` chứa log từng chương trình. DD03 dùng chung nên `DD03.log` nằm ở thư mục cha.
- `dmesg-before.log` và `dmesg-full.log` lưu hai lần chụp nhật ký nhân. `dmesg-window.log` chứa phần phát sinh trong lượt kiểm thử. Hai bản chụp toàn hệ thống có thể chứa thông tin máy ảo ngoài phạm vi bài tập.
