# QuizNet Pro — Hệ thống Thi Trực Tuyến & Luyện Tập Mạng (C Server + Vanilla Web)

Ứng dụng thi trắc nghiệm trực tuyến thời gian thực xây dựng theo mô hình **Client–Server** thuần **C (POSIX Sockets, Epoll/Poll, Thread Pool, OpenSSL SHA-256, SQLite3)** kết hợp giao diện Web **HTML/CSS/JS** qua **HTTP + WebSocket (RFC 6455)** và giao thức **Raw TCP**.

---

## 1. Tính năng nổi bật

### Phân quyền 3 vai trò (RBAC chặt chẽ ở cả Backend & Frontend)
- **Sinh viên (`student`)**:
  - Tham gia phòng thi thời gian thực bằng mã phòng (`room_id`).
  - Luyện tập tự do từ ngân hàng câu hỏi `practice`, xem lịch sử làm bài và thống kê cá nhân.
  - Xem/cập nhật hồ sơ cá nhân (`GET_PROFILE`, `UPDATE_PROFILE`).
  - **Không** được xem ngân hàng đề thi chính thức (`exam`), tạo phòng thi hoặc xem thống kê phòng khác.
- **Giảng viên (`teacher`)**:
  - Quản lý ngân hàng câu hỏi (`exam` & `practice`): tạo/sửa/xóa, import hàng loạt từ JSON/CSV (`IMPORT_QUESTIONS`), tự nhập chủ đề câu hỏi tùy chỉnh (`GET_CATEGORIES`).
  - Tạo & quản lý phòng thi trực tuyến, random đề riêng cho từng thí sinh (`random_order`), theo dõi trạng thái thí sinh & cảnh báo gian lận theo thời gian thực.
  - Xem bảng thống kê phòng thi, phân bố kết quả & tỷ lệ đúng theo độ khó (`analytics`).
- **Quản trị viên (`admin`)**:
  - Quản lý tài khoản và phân quyền nhanh giữa `student` ↔ `teacher` ↔ `admin`.
  - Khi đổi quyền nhanh một tài khoản đang online, Server phát `FORCE_LOGOUT` qua WebSocket buộc phiên cũ thoát ngay lập tức để áp dụng quyền mới.
  - Sao lưu & khôi phục cơ sở dữ liệu SQLite (`BACKUP_DB`, `RESTORE_DB`) + xuất nhật ký mạng (`network.log`).

### Cơ chế Chống Gian Lận & Khôi Phục Phiên Thi (Exam Focus Mode)
- **Tự động bật Fullscreen & ẩn thanh điều hướng**: Khi vào màn hình làm bài phòng thi (`#view-exam`), giao diện tự động ẩn `.app-header` và yêu cầu Fullscreen.
- **Lớp che khóa màn hình (`#exam-fullscreen-lock-overlay`)**: Nếu thí sinh bấm `ESC`/`F11` thoát Fullscreen (hoặc vừa F5 reload trang), hệ thống hiển thị lớp che khóa đề bài yêu cầu quay lại Fullscreen hoặc nộp bài.
- **Khóa điều hướng & đổi tài khoản**: Khóa chuyển tab nội bộ, khóa nút **Đổi TK** (`#btn-logout`) và **Hồ sơ** (`#btn-user-profile`) khi đang thi.
- **Phát hiện rời màn hình toàn diện**: Kết hợp `visibilitychange`, `window.blur` (phát hiện chuyển sang cửa sổ thu gọn hoặc chia đôi màn hình) và `fullscreenchange`, vẫn bỏ qua sự kiện tải lại trang (`F5`).
- **Tự động nộp bài khi vi phạm quá 3 lần**: Server C ghi nhận `tab_switches` và gửi cảnh báo thời gian thực tới Giảng viên (`TAB_SWITCH_ALERT`) và thí sinh (`TAB_SWITCH_ACK`). Từ lần vi phạm thứ **4** (`tab_switches > 3`), Server tự động chấm điểm, khóa bài và phát `FORCE_AUTO_SUBMIT` (`reason: "MAX_TAB_SWITCH"`).
- **Khôi phục kết nối an toàn**: Nếu rớt mạng (`ws.onclose`) hoặc thí sinh reload (`F5`), bài làm đã lưu (`saved_answers`), đồng hồ đếm ngược (`remaining_seconds`) và số lần vi phạm (`tab_switches`) được khôi phục nguyên vẹn từ Server khi reconnect mà không tính oan lỗi chuyển tab.

---

## 2. Kiến trúc thư mục

```text
BTLProject/
├── c_backend/
│   ├── Makefile
│   ├── include/
│   │   ├── admin.h          # Quản trị người dùng, phân quyền, backup/restore CSDL
│   │   ├── analytics.h      # Thống kê điểm, độ khó, phân bố kết quả & xu hướng
│   │   ├── auth.h           # Đăng nhập, đăng ký, SHA-256, hồ sơ cá nhân
│   │   ├── db_init.h        # Khởi tạo schema SQLite3 & seed dữ liệu mẫu
│   │   ├── exam_engine.h    # Nộp bài, chấm điểm tự động, auto-submit vi phạm
│   │   ├── logger.h         # Ghi nhận network.log an toàn đa luồng
│   │   ├── question.h       # CRUD câu hỏi, chủ đề tùy chỉnh, import JSON/CSV
│   │   ├── room.h           # Quản lý phòng thi, random đề, heartbeat, reconnect
│   │   ├── sqlite3.h        # Header SQLite3 nhúng
│   │   └── stream_io.h      # Đóng/gửi gói HTTP, WebSocket RFC 6455 & Raw TCP
│   ├── lib/
│   │   ├── cJSON.c          # Thư viện parse/serialize JSON
│   │   └── cJSON.h
│   ├── src/
│   │   ├── server_core.c    # TCP/HTTP/WS server đa luồng, router lệnh & PUSH
│   │   ├── stream_io.c      # Handshake WS, framing, xử lý HTTP static
│   │   ├── db_init.c        # Khởi tạo bảng SQLite & seed dữ liệu mặc định
│   │   ├── auth.c           # Xử lý AUTH, mật khẩu SHA-256 & policy mật khẩu mạnh
│   │   ├── question.c       # Ngân hàng câu hỏi & phân quyền exam/practice
│   │   ├── admin.c          # Phân quyền + FORCE_LOGOUT, backup/restore DB
│   │   ├── room.c           # Vòng đời phòng thi, trạng thái thí sinh & đồng hồ
│   │   ├── exam_engine.c    # Chấm điểm, lưu đáp án tạm, TAB_SWITCH > 3 auto-submit
│   │   ├── analytics.c      # API thống kê chi tiết cho sinh viên & giảng viên
│   │   └── logger.c         # Ghi log gói tin và sự kiện hệ thống
│   └── tests/               # Bộ test tự động cho backend
├── static/
│   ├── index.html           # Giao diện SPA (Login, Lobby, Exam, Bank, Analytics, Admin)
│   ├── css/style.css        # Thiết kế giao diện & lớp khóa Fullscreen thi
│   └── js/
│       ├── app.js           # Khởi tạo ứng dụng & điều hướng tab
│       ├── core/
│       │   ├── api.js       # Gọi HTTP/WS API
│       │   ├── utils.js     # Tiện ích định dạng & toast notification
│       │   ├── websocket.js # Quản lý kết nối WebSocket phòng thi & sự kiện push
│       │   └── ws_bridge.js # Cầu nối đồng bộ kết nối & xử lý rớt mạng
│       └── features/
│           ├── auth.js      # Đăng nhập/đăng ký, hồ sơ, khóa nút khi đang thi
│           ├── rooms.js     # Danh sách & tạo phòng thi
│           ├── room_lobby.js# Phòng chờ, bắt đầu thi & nhận FORCE_AUTO_SUBMIT
│           ├── exam.js      # Fullscreen Focus Mode, blur/visibilitychange, nộp bài
│           ├── practice.js  # Chế độ luyện tập tự do
│           ├── question_bank.js # Quản lý & import câu hỏi
│           ├── charts.js    # Biểu đồ thống kê kết quả & độ khó
│           ├── history.js   # Lịch sử làm bài
│           └── admin.js     # Giao diện quản trị & khôi phục CSDL
└── README.md
```

---

## 3. Cổng kết nối & Giao thức

- **Cổng `8000` (HTTP + WebSocket `/ws`)**: Phục vụ giao diện Web tĩnh trong `static/` và kênh WebSocket song công theo chuẩn RFC 6455.
- **Cổng `9000` (Raw TCP)**: Giao thức dòng văn bản `CMD|JSON\n` dành cho các client TCP thuần và công cụ kiểm thử tự động.

---

## 4. Hướng dẫn Biên dịch & Chạy Server (Windows + WSL Ubuntu)

> Mã nguồn C sử dụng các thư viện hệ thống POSIX (`pthread`, `sqlite3`, `openssl`/`libcrypto`). Trên Windows khuyến nghị biên dịch và chạy trong **WSL (Ubuntu 24.04)**.

### Bước 1: Cài đặt thư viện phụ thuộc (chạy 1 lần trong WSL)
```bash
sudo apt update
sudo apt install -y build-essential libsqlite3-dev libssl-dev python3
```

### Bước 2: Biên dịch và khởi động Server
```bash
cd c_backend
make clean && make
cd ..
./c_backend/quiznet_server
```
Hoặc chạy trực tiếp từ PowerShell / Command Prompt trên Windows:
```powershell
wsl -d Ubuntu-24.04 --cd d:\LapTrinhMang\BTLProject\c_backend make
wsl -d Ubuntu-24.04 --cd d:\LapTrinhMang\BTLProject ./c_backend/quiznet_server
```

---

## 5. Tài khoản mặc định (tự động Seed khi khởi tạo `quiz_system.db`)

Cơ sở dữ liệu mặc định khởi tạo **30 câu hỏi mẫu** (21 câu `exam`, 9 câu `practice`) và các tài khoản sau (mật khẩu lưu dạng **SHA-256 hex**):

| Tên đăng nhập | Mật khẩu | Vai trò | Ghi chú |
| :--- | :--- | :--- | :--- |
| `sinhvien1` | `123` | `student` | Sinh viên mẫu 1 |
| `sinhvien2` | `123` | `student` | Sinh viên mẫu 2 |
| `sinhvien3` | `123` | `student` | Sinh viên mẫu 3 |
| `giangvien1` | `123` | `teacher` | Giảng viên mẫu |
| `admin` | `admin123` | `admin` | Quản trị hệ thống |

> Ghi chú: Các tài khoản đăng ký mới qua màn hình Register bắt buộc đáp ứng chính sách mật khẩu mạnh (tối thiểu 8 ký tự, gồm chữ hoa, chữ thường, chữ số và ký tự đặc biệt).

---

## 6. Hướng dẫn kết nối nhiều máy qua mạng LAN / Wi-Fi Hotspot

1. **Máy Server (Windows + WSL)**:
   - Chạy `ipconfig` trên Windows để lấy địa chỉ IPv4 mạng LAN/Hotspot (ví dụ `192.168.137.1` khi bật Mobile Hotspot Windows, hoặc IP Wi-Fi cùng mạng LAN).
   - Nếu chạy server trong **WSL2**, mở chuyển tiếp cổng (Port Forwarding) từ Windows sang IP của WSL và mở Firewall cho cổng `8000`, `9000` (chạy PowerShell với quyền Administrator):
     ```powershell
     $wslIp = (wsl -d Ubuntu-24.04 hostname -I).Trim().Split(" ")[0]
     netsh interface portproxy add v4tov4 listenport=8000 listenaddress=0.0.0.0 connectport=8000 connectaddress=$wslIp
     netsh interface portproxy add v4tov4 listenport=9000 listenaddress=0.0.0.0 connectport=9000 connectaddress=$wslIp
     New-NetFirewallRule -DisplayName "QuizNet 8000-9000" -Direction Inbound -LocalPort 8000,9000 -Protocol TCP -Action Allow
     ```
2. **Máy Client (Laptop / Điện thoại cùng mạng)**:
   - Mở trình duyệt và truy cập `http://<IP_MÁY_SERVER>:8000` (ví dụ `http://192.168.137.1:8000`).
3. **Dọn dẹp Port Forwarding sau khi kết thúc demo**:
   ```powershell
   netsh interface portproxy delete v4tov4 listenport=8000 listenaddress=0.0.0.0
   netsh interface portproxy delete v4tov4 listenport=9000 listenaddress=0.0.0.0
   ```
