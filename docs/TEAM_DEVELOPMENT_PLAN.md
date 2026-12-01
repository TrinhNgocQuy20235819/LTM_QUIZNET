# Báo Cáo Phân Chia Nhiệm Vụ & Hợp Nhất Mã Nguồn (Merged 3 Thành Viên)

Tài liệu này tổng hợp cấu trúc phân chia nhiệm vụ của 3 thành viên trong nhóm sau khi đã hoàn thành và hợp nhất (merge) toàn bộ mã nguồn vào nhánh chính với đầy đủ cơ chế phân quyền **Sinh viên (`student`) — Giảng viên (`teacher`) — Quản trị viên (`admin`)**.

---

## 🗂️ 1. Cấu trúc Mã nguồn Sau Khi Hợp Nhất (Merged)

```text
LTM_QUIZNET/
├── c_backend/                   # Toàn bộ Máy chủ Mạng 100% Ngôn ngữ C (Port 8000)
│   ├── cJSON.h / cJSON.c        # [Thành viên 1] Thư viện phân tích & đóng gói JSON
│   ├── sqlite3.h                # [Thành viên 1] Header giao tiếp SQLite3 C API
│   ├── stream_io.h / .c         # [Thành viên 1] Truyền dòng TCP (extract_line) & HTTP/WebSocket RFC 6455
│   ├── auth_question.h / .c     # [Thành viên 1] CSDL, Auth, Ngân hàng đề (GV), Phân quyền & Khôi phục CSDL (Admin)
│   ├── server_core.c            # [Thành viên 1] Master Socket, select(), điều phối trung tâm đã gắn hook TV2 & TV3
│   ├── logger.h / .c            # [Thành viên 2] Ghi log hoạt động mạng vào network.log & bảng activity_logs
│   ├── room_manager.h / .c      # [Thành viên 2] Quản lý phòng thi (GV), Random đề riêng cho từng SV, Timer, Luyện tập
│   ├── exam_engine.h / .c       # [Thành viên 3] Đổi đáp án (Mutex), Nộp bài, Chấm điểm theo đề riêng & Leaderboard
│   ├── analytics.h / .c         # [Thành viên 3] Lịch sử thi, 3 Đồ thị cá nhân SV & Thống kê toàn bộ SV cho Giảng viên
│   └── Makefile                 # Biên dịch hợp nhất 8 file .c thành thực thi quiznet_server
├── static/                      # Giao diện Web SPA phân quyền theo 3 vai trò (Student / Teacher / Admin)
├── docs/                        # Tài liệu kiến trúc & phân công nhóm
├── backups/                     # Thư mục lưu các bản sao lưu CSDL (.db) của Admin
├── quiz_system.db               # Cơ sở dữ liệu SQLite 3 (6 bảng)
├── run.bat                      # Script tự động biên dịch và khởi chạy C Server
└── test_system.py               # Kịch bản kiểm thử tự động toàn diện các phân quyền và tính năng
```

---

## 👤 2. CHI TIẾT PHẦN VIỆC ĐÃ HOÀN THÀNH — THÀNH VIÊN 1
**Phụ trách:** `server_core.c`, `stream_io.h/.c`, `auth_question.h/.c`, `cJSON.h/.c`

1. **Hạ tầng TCP Socket & I/O Multiplexing (`server_core.c`, `stream_io.c`)**:
   * Khởi tạo Master Socket với `SO_REUSEADDR`, vòng lặp `select()` không chặn (non-blocking multiplexing) phục vụ tối đa 128 kết nối đồng thời.
   * Xử lý bộ đệm `recv_buf` tách dòng `extract_line()` chống dính gói/phân mảnh gói cho giao thức dòng `CMD|JSON\n`, đồng thời cài đặt SHA-1 + Base64 Handshake và bộ giải mã Frame cho giao thức WebSocket RFC 6455.
2. **Xác thực & Quản lý Ngân hàng câu hỏi (`auth_question.c`)**:
   * Khởi tạo 6 bảng SQLite (`users`, `questions`, `exam_rooms`, `room_participants`, `exam_history`, `activity_logs`) và nạp tự động 30 câu hỏi mẫu cùng tài khoản 3 vai trò.
   * Xử lý Đăng ký (`REGISTER` / `/api/auth/register`), Đăng nhập (`LOGIN` / `/api/auth/login`) và đá phiên cũ khi đăng nhập trùng (`FORCE_LOGOUT`).
   * Bảo vệ Ngân hàng câu hỏi: Chỉ **Giảng viên (`teacher`)** mới được xem danh sách câu hỏi, thêm câu hỏi mới và xóa câu hỏi; **Sinh viên (`student`)** bị chặn hoàn toàn (`403 Forbidden`).
3. **Chức năng Quản trị viên (`admin`)**:
   * Quản lý danh sách người dùng và **phân quyền trực tiếp giữa Giảng viên (`teacher`) và Sinh viên (`student`)**.
   * **Sao lưu & Khôi phục CSDL**: Sử dụng SQLite Online Backup API (`sqlite3_backup_init`) để tạo bản sao lưu `.db`, khôi phục CSDL từ bản sao lưu hoặc reset CSDL về mặc định ban đầu.

---

## 👤 3. CHI TIẾT PHẦN VIỆC ĐÃ HOÀN THÀNH — THÀNH VIÊN 2
**Phụ trách:** `logger.h/.c`, `room_manager.h/.c`

1. **Module Ghi log mạng (`logger.c`)**:
   * Hàm `log_network_event()` ghi lại thời gian thực, `IP:Port`, `Socket FD`, `Username`, tên lệnh và chi tiết vào file `network.log` song song với bảng `activity_logs` trong SQLite.
2. **Quản lý Phòng thi dành cho Giảng viên (`room_manager.c`)**:
   * Kiểm tra phân quyền chỉ cho phép **Giảng viên (`teacher`)** tạo phòng thi mới (`CREATE_ROOM` / `POST /api/rooms`), bắt đầu thi (`HOST_START_EXAM`), kết thúc phòng thi (`HOST_END_EXAM`) và xóa phòng thi (`DELETE /api/rooms/{code}`). Sinh viên bị chặn tạo phòng.
   * Đồng bộ danh sách phòng tại sảnh (`/ws/lobby`) và danh sách thí sinh trong phòng chờ (`/ws/room/{code}/{user}`) theo thời gian thực.
3. **Random câu hỏi độc lập cho từng Sinh viên tham gia**:
   * Hàm `db_pick_random_questions()` và `assign_random_questions_to_participant()` sinh ngẫu nhiên một bộ đề riêng biệt từ kho câu hỏi cho **mỗi sinh viên** trong phòng theo đúng cấu hình số câu Dễ / Trung bình / Khó của Giảng viên, ẩn đáp án đúng trước khi gửi qua socket và lưu đề riêng vào cột `assigned_questions_json`.
   * Vận hành đồng hồ đếm ngược tập trung trên server (`rooms_tick_timers()`) tự động kết thúc phòng thi khi hết giờ.

---

## 👤 4. CHI TIẾT PHẦN VIỆC ĐÃ HOÀN THÀNH — THÀNH VIÊN 3
**Phụ trách:** `exam_engine.h/.c`, `analytics.h/.c`

1. **Engine Làm bài, Chấm điểm & Bảng xếp hạng (`exam_engine.c`)**:
   * Sử dụng `pthread_mutex_t` đồng bộ hóa khi thí sinh thay đổi đáp án (`exam_ws_update_answer`) và khi nộp bài (`exam_ws_submit_exam`).
   * Hàm `exam_grade_participant()` chấm điểm từng sinh viên dựa trên **đúng bộ đề random riêng** đã phát cho sinh viên đó, lưu vào `room_participants` và `exam_history`.
   * Tính toán bảng xếp hạng `room_calculate_leaderboard_json()` sắp xếp theo điểm số giảm dần và thời gian làm bài tăng dần (vinh danh Top 1-2-3 Podium).
2. **Lịch sử & Thống kê Đồ thị cho Sinh viên và Giảng viên (`analytics.c`)**:
   * Cung cấp lịch sử làm bài và xem lại chi tiết từng câu hỏi kèm giải thích (`api_get_user_history`, `api_get_history_detail`).
   * Tính toán dữ liệu cho 4 thẻ KPI và 3 biểu đồ Chart.js (Line chart xu hướng điểm, Bar chart tỷ lệ đúng theo độ khó Dễ/TB/Khó, Doughnut chart tỷ lệ đúng/sai).
   * **Thống kê toàn diện các sinh viên dự thi cho Giảng viên (`api_get_teacher_analytics`)**: Tổng hợp bảng xếp hạng năng lực của tất cả sinh viên đã tham gia các bài thi, hỗ trợ Giảng viên lọc biểu đồ theo từng sinh viên và xem chi tiết bài làm của bất kỳ sinh viên nào.
