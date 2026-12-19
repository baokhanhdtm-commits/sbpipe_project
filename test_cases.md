# Thiết kế và kết quả 14 ca kiểm thử SBPIPE

[Hướng dẫn chạy](README.md) · [Kết quả chung](logs/run-20261216-100936/summary.log) · [Mã thoát từng ca](logs/run-20261216-100936/results.txt)

## Đối chiếu đặc tả và kết quả

Các dòng và ý được đánh số theo thứ tự trong mục 2 của đề bài. Liên kết ở cột mã mở tệp C. Liên kết kết quả mở log gốc của ngày 16/12/2026.

| Mã | Yêu cầu chính | Nội dung kiểm tra | Chuẩn | Đối chứng |
| --- | --- | --- | --- | --- |
| [HV01](tests/HV01.c) | Hành vi, dòng 1 | [FIFO, hai thiết bị và quay vòng](#hv01) | [PASS](logs/run-20261216-100936/standard/HV01.log) | [PASS](logs/run-20261216-100936/faulty/HV01.log) |
| [HV02](tests/HV02.c) | Hành vi, dòng 2 | [Đọc chặn khi FIFO rỗng](#hv02) | [PASS](logs/run-20261216-100936/standard/HV02.log) | [PASS](logs/run-20261216-100936/faulty/HV02.log) |
| [HV03](tests/HV03.c) | Hành vi, dòng 3 | [EOF khi hết đầu ghi](#hv03) | [PASS](logs/run-20261216-100936/standard/HV03.log) | [PASS](logs/run-20261216-100936/faulty/HV03.log) |
| [HV04](tests/HV04.c) | Hành vi, dòng 4 | [Ghi một phần với yêu cầu lớn](#hv04) | [PASS](logs/run-20261216-100936/standard/HV04.log) | [PASS](logs/run-20261216-100936/faulty/HV04.log) |
| [HV05](tests/HV05.c) | Hành vi, dòng 5 | [Ghi chặn khi FIFO đầy](#hv05) | [PASS](logs/run-20261216-100936/standard/HV05.log) | [PASS](logs/run-20261216-100936/faulty/HV05.log) |
| [HV06](tests/HV06.c) | Hành vi, dòng 6 | [Ghi nguyên tử khi có nhiều bên ghi](#hv06) | [PASS](logs/run-20261216-100936/standard/HV06.log) | [FAIL](logs/run-20261216-100936/faulty/HV06.log) |
| [HV07](tests/HV07.c) | Hành vi, dòng 7 | [Đọc và ghi không chặn](#hv07) | [PASS](logs/run-20261216-100936/standard/HV07.log) | [PASS](logs/run-20261216-100936/faulty/HV07.log) |
| [HV08](tests/HV08.c) | Hành vi, dòng 8 | [Ngắt lời gọi đang ngủ bằng tín hiệu](#hv08) | [PASS](logs/run-20261216-100936/standard/HV08.log) | [PASS](logs/run-20261216-100936/faulty/HV08.log) |
| [HV09](tests/HV09.c) | Hành vi, dòng 9 | [Con trỏ không hợp lệ và lỗi một phần](#hv09) | [PASS](logs/run-20261216-100936/standard/HV09.log) | [PASS](logs/run-20261216-100936/faulty/HV09.log) |
| [HV10](tests/HV10.c) | Hành vi, dòng 10 | [Trạng thái sẵn sàng và đánh thức `poll()`](#hv10) | [PASS](logs/run-20261216-100936/standard/HV10.log) | [PASS](logs/run-20261216-100936/faulty/HV10.log) |
| [HV11](tests/HV11.c) | Hành vi, dòng 11 | [Từ chối gỡ khi bận và thu hồi tài nguyên](#hv11) | [PASS](logs/run-20261216-100936/standard/HV11.log) | [PASS](logs/run-20261216-100936/faulty/HV11.log) |
| [DD01](tests/DD01.c) | Tính đúng đắn, ý 1 | [Stress với 4 luồng ghi và 4 luồng đọc](#dd01) | [PASS](logs/run-20261216-100936/standard/DD01.log) | [FAIL](logs/run-20261216-100936/faulty/DD01.log) |
| [DD02](tests/DD02.c) | Tính đúng đắn, ý 2 | [Kiểm tra đường chờ và đánh thức qua log](#dd02) | [PASS](logs/run-20261216-100936/standard/DD02.log) | [PASS](logs/run-20261216-100936/faulty/DD02.log) |
| [DD03](tests/DD03.c) | Tính đúng đắn, ý 3 | [Giám sát nhật ký nhân cho cả lượt](#dd03) | [PASS chung](logs/run-20261216-100936/DD03.log) | [PASS chung](logs/run-20261216-100936/DD03.log) |

## Quy ước chạy và đánh giá

- [run_tests.sh](run_tests.sh) kiểm tra riêng dung lượng mặc định 4.096 byte trên driver chuẩn. Mỗi pha chạy HV01–HV11, DD01 và DD02. DD03 bao quát cả hai pha, nên có 14 chương trình và 27 kết luận kiểm thử.
- Mỗi ca HV bắt đầu bằng một lần nạp mới với `capacity=64`, FIFO rỗng trên `/dev/sbpipe0`. HV01 dùng thêm `/dev/sbpipe1`. Script gỡ mô-đun sau mỗi ca dùng thiết bị, riêng HV11 tự thực hiện thao tác gỡ. HV01–HV10 được giới hạn 20 giây mỗi ca, HV11 là 15 giây.
- [test_helper.h](tests/test_helper.h) kiểm tra trạng thái ngủ `S` ở `/proc/<pid>/stat` và lời gọi hệ thống ở `/proc/<pid>/syscall`. Với `read` và `write`, đối chiếu cả số hiệu tệp. Với `poll`, đối số đầu là con trỏ tới mảng `pollfd` nên kiểm tra con trỏ khác 0.
- Khi nêu một lỗi như `EAGAIN`, chương trình phải nhận giá trị trả về `-1` và đúng `errno`. Mỗi ca đạt khi thỏa tiêu chí, in `[MÃ] PASS` và trả 0. Mã 1 biểu thị `FAIL`, mã 2 biểu thị `ERROR`. Script xếp hết thời gian vào `ERROR`.

## Kiểm thử hành vi

<a id="hv01"></a>

### HV01 — FIFO, hai thiết bị và quay vòng

**Yêu cầu** · Mục 2, dòng 1 của bảng hành vi. Đọc tối đa số byte yêu cầu theo thứ tự vào trước, ra trước. Dữ liệu đã đọc phải được loại khỏi FIFO.

**Điều kiện ban đầu** · Hai FIFO rỗng. Mở cả hai bằng `O_RDWR | O_NONBLOCK` để mỗi thiết bị đều có đầu ghi.

**Các bước thực hiện**

1. Thử `lseek()` trên thiết bị 0. Ghi `ABCDEFGHIJ` vào thiết bị 0 rồi đọc một byte ở thiết bị 1.
2. Trên thiết bị 0, yêu cầu đọc 4 byte, tiếp theo 10 byte rồi thử đọc thêm một byte.
3. Ghi 56 ký tự `0`, đọc 48, ghi 26 chữ cái A–Z rồi yêu cầu đọc 64 byte. Thử đọc thêm một byte.

**Kết quả mong đợi** · `lseek()` báo `ESPIPE`. Thiết bị 1 báo `EAGAIN`. Hai lần đọc đầu ở thiết bị 0 trả `ABCD` và `EFGHIJ`. Lần đọc qua biên trả đúng 34 byte gồm 8 ký tự `0` nối A–Z.

**Tiêu chí đánh giá** · So sánh cả độ dài và nội dung ở từng lần đọc. Mỗi lần thử đọc khi đã cạn phải báo `EAGAIN`.

<a id="hv02"></a>

### HV02 — Đọc chặn khi FIFO rỗng

**Yêu cầu** · Mục 2, dòng 2 của bảng hành vi. Khi còn đầu ghi, tiến trình đọc phải ngủ cho đến khi có dữ liệu.

**Điều kiện ban đầu** · Cha giữ đầu ghi và mở thêm một đầu đọc ở chế độ chặn.

**Các bước thực hiện**

1. Tạo tiến trình con, đóng đầu ghi ở con rồi gọi `read()` lấy 4 byte.
2. Cha xác nhận con ngủ trong `SYS_read`, đóng bản sao đầu đọc của cha rồi ghi `ABCD`.
3. Chờ con thoát và thử đọc một byte ở chế độ không chặn.

**Kết quả mong đợi** · Con thức dậy, nhận đúng 4 byte `ABCD`. FIFO trở về trạng thái rỗng.

**Tiêu chí đánh giá** · Xác nhận được trạng thái ngủ, con thoát 0 và lần đọc cuối báo `EAGAIN`.

<a id="hv03"></a>

### HV03 — EOF khi hết đầu ghi

**Yêu cầu** · Mục 2, dòng 3 của bảng hành vi. FIFO rỗng và không còn đầu ghi thì `read()` trả 0. Dữ liệu còn lại phải được đọc hết trước EOF.

**Điều kiện ban đầu** · FIFO rỗng, ban đầu chỉ mở đầu đọc.

**Các bước thực hiện**

1. Gọi `read()` khi chưa có đầu ghi.
2. Mở một đầu ghi, cho con chờ đọc. Sau khi xác nhận con ngủ, cha đóng đầu ghi cuối cùng.
3. Ghi `ABCD`, đóng đầu ghi, mở đầu đọc không chặn và đọc hai lần.

**Kết quả mong đợi** · Lần đầu trả 0. Con đang chờ thức dậy và nhận 0. Trong tình huống còn dữ liệu, lần đọc đầu trả `ABCD`, lần sau mới trả 0.

**Tiêu chí đánh giá** · Cả ba tình huống đúng, con thoát 0. Trả `EAGAIN` thay cho EOF hoặc mất `ABCD` đều làm ca thất bại.

<a id="hv04"></a>

### HV04 — Ghi một phần với yêu cầu lớn

**Yêu cầu** · Mục 2, dòng 4 của bảng hành vi. Khi yêu cầu ghi lớn hơn 64 byte và FIFO còn chỗ, lưu được bao nhiêu thì trả đúng số byte đã lưu.

**Điều kiện ban đầu** · Đầu ghi chặn, đầu đọc không chặn. Chuẩn bị 80 byte theo mẫu A–Z lặp lại.

**Các bước thực hiện**

1. Thử đọc và ghi với độ dài 0.
2. Ghi 80 byte vào FIFO rỗng rồi đọc hết.
3. Ghi `12345678`, yêu cầu ghi thêm 80 byte, sau đó đọc lại toàn bộ và thử đọc thêm.

**Kết quả mong đợi** · Hai thao tác độ dài 0 trả 0. Hai lần ghi 80 byte lần lượt trả 64 và 56.

**Tiêu chí đánh giá** · Đối chiếu 64 byte lần đầu với đầu mẫu. Lần sau phải giữ nguyên 8 byte cũ nối 56 byte đầu của mẫu. Đọc khi cạn báo `EAGAIN`.

<a id="hv05"></a>

### HV05 — Ghi chặn khi FIFO đầy

**Yêu cầu** · Mục 2, dòng 5 của bảng hành vi. Tiến trình ghi phải ngủ khi hết chỗ và tiếp tục sau khi bên đọc giải phóng đủ chỗ.

**Điều kiện ban đầu** · Cha ghi đầy FIFO bằng 64 ký tự `0`. Con có đầu ghi ở chế độ chặn.

**Các bước thực hiện**

1. Cho con ghi `ABCD`.
2. Cha xác nhận con ngủ trong `SYS_write` rồi đọc 4 byte.
3. Chờ con thoát và đọc 64 byte còn lại.

**Kết quả mong đợi** · Cha đọc được `0000`. Con thức dậy và ghi đủ 4 byte.

**Tiêu chí đánh giá** · Con thoát 0. Khối cuối phải là 60 ký tự `0` nối `ABCD` theo đúng thứ tự.

<a id="hv06"></a>

### HV06 — Ghi nguyên tử khi có nhiều bên ghi

**Yêu cầu** · Mục 2, dòng 6 của bảng hành vi. Mỗi lần ghi tối đa 64 byte phải giữ trọn khối và không xen kẽ dữ liệu của bên ghi khác.

**Điều kiện ban đầu** · FIFO có một ký tự `#`, còn 63 byte trống. Các tiến trình con dùng đầu ghi chặn.

**Các bước thực hiện**

1. Cho con ghi 64 ký tự `0`. Xác nhận con ngủ. Cha đọc `#`, chờ con rồi đọc cả khối 64 byte.
2. Ghi đầy FIFO lần nữa. Tạo hai con, một con ghi 32 ký tự `A`, con kia ghi 32 ký tự `B`. Xác nhận cả hai đang chờ.
3. Cha đọc hết 64 byte cũ, chờ cả hai con rồi đọc lại 64 byte mới.

**Kết quả mong đợi** · Phần đầu in `[HV06] WAIT PASS`. Phần sau nhận 32 `A` nối 32 `B` hoặc ngược lại.

**Tiêu chí đánh giá** · Hai con phải ghi đủ 32 byte mỗi bên. Khối bị thiếu, lặp hoặc xen kẽ đều không đạt. `WAIT PASS` chỉ xác nhận phần đầu.

<a id="hv07"></a>

### HV07 — Đọc và ghi không chặn

**Yêu cầu** · Mục 2, dòng 7 của bảng hành vi. Với `O_NONBLOCK`, thao tác cần ngủ phải báo `EAGAIN`. Yêu cầu dài hơn 64 byte được phép ghi một phần.

**Điều kiện ban đầu** · Mở thiết bị bằng `O_RDWR | O_NONBLOCK`. Chuẩn bị 64 ký tự `A` và 80 ký tự `B`.

**Các bước thực hiện**

1. Thử đọc khi rỗng. Ghi 64 `A` rồi thử ghi thêm `Z`.
2. Đọc 4 byte, thử ghi `12345`, sau đó yêu cầu ghi 80 `B`.
3. Đọc 64 byte và thử đọc thêm một byte.

**Kết quả mong đợi** · Đọc rỗng, ghi khi đầy và ghi 5 byte lúc chỉ còn 4 chỗ đều báo `EAGAIN`. Yêu cầu ghi 80 byte trả 4.

**Tiêu chí đánh giá** · Lần đọc đầu có dữ liệu phải trả `AAAA`. Lần cuối nhận đúng 60 `A` nối 4 `B`, sau đó gặp `EAGAIN`.

<a id="hv08"></a>

### HV08 — Ngắt lời gọi đang ngủ bằng tín hiệu

**Yêu cầu** · Mục 2, dòng 8 của bảng hành vi. Khi nhận tín hiệu trong lúc chờ, driver trả `-ERESTARTSYS`. Ở chế độ thử này chương trình người dùng nhận `EINTR`.

**Điều kiện ban đầu** · Cài hàm xử lý `SIGUSR1` và tắt `SA_RESTART`. Cha giữ đầu ghi đang mở.

**Các bước thực hiện**

1. Xác nhận con đang ngủ khi đọc FIFO rỗng rồi gửi `SIGUSR1`.
2. Ghi đầy FIFO bằng 64 ký tự `Z`. Cho con khác chờ ghi `ABCD`, xác nhận con ngủ rồi gửi `SIGUSR1`.
3. Đọc lại toàn bộ dữ liệu.

**Kết quả mong đợi** · Cả `read()` và `write()` bị ngắt, trả `-1` với `errno = EINTR`.

**Tiêu chí đánh giá** · Cả hai con đều ghi nhận tín hiệu và thoát 0. Đọc lại đúng 64 ký tự `Z`.

<a id="hv09"></a>

### HV09 — Con trỏ không hợp lệ và lỗi một phần

**Yêu cầu** · Mục 2, dòng 9 của bảng hành vi. Khi sao chép dữ liệu qua con trỏ lỗi, thao tác phải báo `EFAULT` và giữ nguyên nội dung FIFO.

**Điều kiện ban đầu** · Dùng `mmap()` tạo hai trang liên tiếp. Đặt trang thứ hai thành `PROT_NONE`. Nạp `DATA` vào FIFO.

**Các bước thực hiện**

1. Thử ghi 4 byte từ vùng bị cấm rồi từ vị trí cách biên trang 2 byte.
2. Lặp lại hai trường hợp với thao tác đọc vào bộ nhớ người dùng.
3. Dùng vùng nhớ hợp lệ đọc lại dữ liệu và kiểm tra FIFO đã cạn.

**Kết quả mong đợi** · Cả bốn thao tác với vùng nhớ lỗi đều trả `-1` và `errno = EFAULT`.

**Tiêu chí đánh giá** · Sau bốn lỗi vẫn đọc được đúng 4 byte `DATA`. Lần đọc tiếp theo báo `EAGAIN`.

<a id="hv10"></a>

### HV10 — Trạng thái sẵn sàng và đánh thức `poll()`

**Yêu cầu** · Mục 2, dòng 10 của bảng hành vi. Báo đọc được khi có dữ liệu và ghi được khi còn chỗ. Đánh thức tiến trình đang đợi sự kiện tương ứng.

**Điều kiện ban đầu** · Giữ một đầu `O_RDWR | O_NONBLOCK` đang mở. Quan sát hai cờ `POLLIN` và `POLLOUT`.

**Các bước thực hiện**

1. Gọi `poll()` với thời gian chờ 0 khi FIFO rỗng, chứa một byte và đầy 64 byte.
2. Đọc cạn FIFO. Khi con đang chờ `POLLIN`, cha ghi một byte.
3. Ghi thêm 63 byte. Khi con khác chờ `POLLOUT`, cha đọc một byte.

**Kết quả mong đợi** · Trong hai cờ được xét, ba trạng thái lần lượt cho `POLLOUT`, cả hai cờ, rồi `POLLIN`. Hai con nhận đúng sự kiện đã đăng ký.

**Tiêu chí đánh giá** · Ba phép kiểm tra cờ đều đúng. Cả hai con phải ngủ trong `SYS_poll`, thức dậy khi FIFO thay đổi và thoát 0.

<a id="hv11"></a>

### HV11 — Từ chối gỡ khi bận và thu hồi tài nguyên

**Yêu cầu** · Mục 2, dòng 11 của bảng hành vi. Khi còn tệp mở, `rmmod` phải thất bại. Khi đóng hết tệp, mô-đun phải gỡ được và thu hồi đăng ký thiết bị.

**Điều kiện ban đầu** · Script truyền tên `sbpipe` hoặc `sbpipe_faulty` tương ứng với mô-đun đang nạp. Không có tiến trình bên ngoài giữ thiết bị.

**Các bước thực hiện**

1. Mở `/dev/sbpipe0` bằng `O_RDONLY | O_CLOEXEC`. Gọi `rmmod` và kiểm tra mô-đun vẫn tồn tại.
2. Đóng tệp rồi gọi lại `rmmod`.
3. Kiểm tra `/sys/module/<tên_mô_đun>`, hai nút trong `/dev`, `/sys/class/sbpipe` và mục `sbpipe` trong `/proc/devices`.

**Kết quả mong đợi** · Lệnh gỡ lần đầu chạy được nhưng trả mã khác 0. Lần thứ hai trả 0.

**Tiêu chí đánh giá** · Mọi tài nguyên được kiểm tra đều biến mất. Lỗi thực thi lệnh gỡ không được tính là bằng chứng thiết bị đang bận.

## Kiểm tra tính đúng đắn

<a id="dd01"></a>

### DD01 — Stress với 4 luồng ghi và 4 luồng đọc

**Yêu cầu** · Mục 2, ý 1 về tính đúng đắn. Khi nhiều luồng đọc, ghi đồng thời, mỗi byte đã ghi phải được đọc đúng một lần. Phần 3 yêu cầu tối thiểu 4 luồng mỗi phía và 60 giây.

**Điều kiện ban đầu** · Nạp mô-đun với `capacity=4096`, FIFO rỗng. Mỗi luồng có một đầu truy cập `/dev/sbpipe0`. Giới hạn ngoài của script là 120 giây.

**Các bước thực hiện**

1. Đồng bộ 4 luồng ghi, 4 luồng đọc và luồng chính bằng `pthread_barrier`. Chạy tải trong khoảng 65 giây.
2. Mỗi luồng ghi tạo bản ghi 64 byte gồm dấu nhận dạng, `writer_id`, `sequence`, dữ liệu sinh bằng SplitMix64 và checksum. Chỉ tăng số thứ tự khi ghi đủ.
3. Luồng đọc kiểm tra định dạng và số thứ tự, dựng lại bản ghi rồi so sánh đủ 64 byte. Với từng luồng ghi, dùng một bitmap để đánh dấu số thứ tự đã nhận. Nếu bit đã được đặt thì tăng bộ đếm trùng.
4. Dừng ghi, đọc hết dữ liệu và đối chiếu từng số thứ tự đã gửi. Số bản thiếu của một luồng bằng `sent - matched`.

**Kết quả mong đợi** · Mỗi luồng hoạt động ít nhất 60 giây, có truyền hoặc nhận dữ liệu, không lỗi I/O và không EOF sớm. Tổng gửi bằng tổng nhận. Các bộ đếm `missing`, `duplicate`, `invalid`, `short_reads`, `short_writes` đều bằng 0.

**Tiêu chí đánh giá** · Lượt hợp lệ, dữ liệu đúng thì `PASS` (0). Sai lệch dữ liệu cho `[DD01] FAIL - Sai lech du lieu` (1). Lỗi khởi tạo hoặc lượt chạy không đủ điều kiện cho `ERROR` (2). Chỉ lỗi dữ liệu đúng mẫu mới được tính là phát hiện lỗi đối chứng.

<a id="dd02"></a>

### DD02 — Kiểm tra đường chờ và đánh thức qua log

**Yêu cầu** · Mục 2, ý 2 về tính đúng đắn. Kiểm tra dấu hiệu bế tắc khi một bên chờ mà vẫn giữ khóa phía đánh thức cần. Kết hợp đọc mã nguồn để xét quy tắc không ngủ khi giữ spinlock.

**Điều kiện ban đầu** · Đã có log HV02, HV03, HV05 và HV06 của cùng một pha. DD02 đọc tệp, không nạp mô-đun. Thời gian tối đa 10 giây.

**Các bước thực hiện**

1. Đọc từng log, tìm dòng kết luận và dòng `Ma thoat = ...`.
2. Kiểm tra mỗi loại dòng xuất hiện đúng một lần và mã thoát khớp kết luận.
3. Xét riêng `[HV06] WAIT PASS` để tách phần chờ đủ chỗ khỏi phần tranh chấp hai bên ghi.

**Kết quả mong đợi** · HV02, HV03 và HV05 đạt. HV06 phải qua phần chờ. Nếu phần hai của HV06 thất bại sau `WAIT PASS`, DD02 vẫn có thể đạt.

**Tiêu chí đánh giá** · Trả 0 khi cả bốn đường chờ đạt. Thiếu bằng chứng đánh thức có thể làm ca thất bại. Log thiếu, mâu thuẫn, báo `ERROR` hoặc hết thời gian là lỗi kiểm thử. Cần xem thêm vị trí nhả mutex và chờ trong [driver chuẩn](driver/sbpipe.c) để đánh giá việc giữ khóa.

<a id="dd03"></a>

### DD03 — Giám sát nhật ký nhân cho cả lượt

**Yêu cầu** · Mục 2, ý 3 về tính đúng đắn. Trong lúc kiểm thử, nhật ký nhân không được phát sinh `Oops`, `BUG` hoặc `WARNING`.

**Điều kiện ban đầu** · Có quyền đọc `dmesg`. Đặt mốc trước lần nạp đầu tiên và kết thúc sau hai pha.

**Các bước thực hiện**

1. Chạy `DD03 start` với thư mục log, lưu `dmesg-before.log` và lấy dòng cuối có nội dung làm mốc.
2. Chạy `DD03 finish` với cùng thư mục, lưu `dmesg-full.log` và tìm lại mốc.
3. Ghi các dòng sau mốc vào `dmesg-window.log`. Tìm từng từ khóa theo ranh giới từ, không phân biệt chữ hoa, chữ thường.

**Kết quả mong đợi** · Mốc xuất hiện đúng một lần. Trong khoảng theo dõi không có từ khóa lỗi.

**Tiêu chí đánh giá** · Trả 0 khi kiểm tra hợp lệ và sạch. Có từ khóa lỗi thì trả 1. Mất hoặc trùng mốc, lỗi đọc hoặc ghi log thì trả 2. Kết luận này dùng chung cho hai pha.

## Giải thích hai ca không đạt ở bản đối chứng

Trong [sbpipe_faulty.c](faulty/sbpipe_faulty.c), khi có nhiều bên ghi đồng thời, một lần ghi chặn tối đa 64 byte có thể đi qua vùng tạm dùng chung `fault_slot`. Bên ghi thứ nhất nhả mutex và ngủ khoảng 1–2 ms trước khi lấy lại dữ liệu. Trong khoảng đó, bên thứ hai có thể ghi đè vùng tạm. Hai lần ghi có thể cùng đưa dữ liệu của bên thứ hai vào FIFO.

- [HV06](logs/run-20261216-100936/faulty/HV06.log) in `WAIT PASS` trước khi báo `FAIL`. Phần chờ đủ chỗ đã đạt, phần hai bên ghi không đạt. Vì vậy [DD02](logs/run-20261216-100936/faulty/DD02.log) vẫn đạt. Log HV06 không cho biết thứ tự byte thực nhận.
- [DD01](logs/run-20261216-100936/faulty/DD01.log) gửi và nhận cùng 125.847 bản ghi nhưng thiếu 37.149 và trùng 37.149. [Nhật ký nhân](logs/run-20261216-100936/dmesg-window.log) ghi `staging_collisions=37149` khi gỡ bản đối chứng sau lượt stress. [Cùng phép thử trên driver chuẩn](logs/run-20261216-100936/standard/DD01.log) có 49.070.078 bản ghi và không báo sai lệch.

Script bắt buộc DD01 đối chứng trả 1 với đúng một dòng mang nhãn `[DD01]`, có nội dung chính xác `[DD01] FAIL - Sai lech du lieu`. HV06 có thể đạt hoặc thất bại tùy lịch thực thi. Chỉ riêng HV06 thất bại chưa đủ để kết luận `DETECTED`. Lượt đã lưu có cả hai phát hiện, các ca còn lại đạt và [kết quả chung](logs/run-20261216-100936/summary.log) là `[OVERALL] PASS`.
