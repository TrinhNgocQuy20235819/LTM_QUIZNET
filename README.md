# Hệ Thống Thi Trắc Nghiệm Trực Tuyến Mạng - QuizNet Pro (100% Pure C Backend)
> **Đề tài Bài Tập Lớn môn học Lập Trình Mạng (Network Programming)**

Hệ thống thi trắc nghiệm trực tuyến thời gian thực chạy trên **Máy chủ 100% thuần ngôn ngữ C** (`c_backend/quiznet_server`), đã hợp nhất (merge) đầy đủ các module của **3 Thành viên** theo đúng kiến trúc nhánh `feat/c-backend` và tích hợp phân quyền **Sinh viên (`student`) — Giảng viên (`teacher`) — Quản trị viên (`admin`)**.

---

## 👥 1. Phân Chia Module Mã Nguồn C Theo 3 Thành Viên (Đã Merge)

```text
d:\LapTrinhMang\BTLProject/
├── c_backend/                   # Toàn bộ Máy chủ Mạng viết bằng Ngôn ngữ C (Port 8000)
│   ├── server_core.c            # [Thành viên 1] Master TCP Socket, select() Event Loop, Điều phối lệnh & HTTP/WS
│   ├── stream_io.h / .c         # [Thành viên 1] Xử lý truyền dòng TCP (extract_line) & HTTP/1.1 + WebSocket RFC 6455
│   ├── auth_question.h / .c     # [Thành viên 1] CSDL SQLite, Đăng ký/Đăng nhập, Ngân hàng đề (GV), Phân quyền & Khôi phục CSDL (Admin)
│   ├── cJSON.h / .c             # [Thành viên 1] Thư viện phân tích và đóng gói JSON trong C
│   ├── sqlite3.h                # [Thành viên 1] Header giao tiếp SQLite3 C API
│   ├── logger.h / .c            # [Thành viên 2] Ghi log hoạt động mạng ra tệp network.log & bảng activity_logs
│   ├── room_manager.h / .c      # [Thành viên 2] Quản lý phòng thi (GV), Random đề riêng cho từng SV, Timer, Luyện tập
│   ├── exam_engine.h / .c       # [Thành viên 3] Đổi đáp án (Mutex), Nộp bài, Chấm điểm theo đề riêng & Leaderboard
│   ├── analytics.h / .c         # [Thành viên 3] Lịch sử thi, 3 Đồ thị cá nhân SV & Thống kê toàn bộ SV cho Giảng viên
│   └── Makefile                 # Biên dịch tất cả module của 3 thành viên thành file chạy quiznet_server
├── docs/
│   ├── 01_C_SOCKET_CORE_ARCHITECTURE.md  # Kiến trúc kỹ thuật C Socket Core & 3 module thành viên
│   └── TEAM_DEVELOPMENT_PLAN.md          # Báo cáo phân công nhiệm vụ & hợp nhất mã nguồn 3 thành viên
├── static/                      # Giao diện Web SPA phân quyền theo 3 vai trò (Student / Teacher / Admin)
├── backups/                     # Thư mục chứa các bản sao lưu CSDL (.db) của Admin
├── run.bat                      # Biên dịch và khởi chạy C Server 1-click trên Windows (qua WSL Ubuntu)
└── test_system.py               # Kịch bản kiểm thử tự động các API và phân quyền của C Server
```

---

## 🌟 2. Phân Quyền 3 Vai Trò & Tính Năng Hệ Thống

### 🎓 A. Sinh Viên (`student`)
- **Giới hạn quyền chặt chẽ (RBAC)**:
  - **Không được tạo phòng thi** (ẩn trên giao diện và bị chặn `403 Forbidden` tại `room_manager.c`).
  - **Không được xem hoặc chỉnh sửa ngân hàng đề thi** (ẩn tab Ngân hàng câu hỏi và bị chặn `403 Forbidden` tại `auth_question.c`).
- **Tham gia phòng thi trực tuyến**:
  - Tham gia phòng chờ thời gian thực qua WebSocket.
  - Khi Giảng viên bắt đầu thi, mỗi sinh viên nhận một **bộ câu hỏi được random độc lập** từ ngân hàng đề theo đúng cấu trúc độ khó của phòng (`assign_random_questions_to_participant` trong `room_manager.c`).
  - Tự do thay đổi đáp án khi còn giờ, nộp bài sớm hoặc tự động thu bài khi hết giờ, xem bảng xếp hạng Podium Top 1-2-3 và lời giải chi tiết.
- **Chế độ Luyện tập & Thống kê cá nhân**:
  - Tự tạo bài luyện tập cá nhân theo chủ đề và độ khó.
  - Xem lịch sử làm bài và 3 biểu đồ thống kê năng lực cá nhân.

### 👨‍🏫 B. Giảng Viên (`teacher`)
- **Quản lý & Tạo phòng thi (`room_manager.c`)**:
  - Tạo phòng thi mới với cấu hình thời gian và số lượng câu hỏi theo từng mức độ khó (**Dễ**, **Trung bình**, **Khó**).
  - Điều phối phòng thi: Bắt đầu phát đề thi (`HOST_START_EXAM`), Kết thúc phòng thi sớm (`HOST_END_EXAM`), Xóa phòng thi.
- **Random câu hỏi riêng cho mỗi sinh viên tham gia (`room_manager.c` & `exam_engine.c`)**:
  - Khi kỳ thi bắt đầu, C Server tự động truy vấn `ORDER BY RANDOM()` độc lập cho từng sinh viên trong phòng, lưu đề riêng vào `room_participants.assigned_questions_json` và chấm điểm theo đúng đề riêng của từng sinh viên.
- **Tạo & Quản lý Ngân hàng câu hỏi (`auth_question.c`)**:
  - Xem toàn bộ ngân hàng câu hỏi, lọc theo độ khó, chủ đề, tìm kiếm từ khóa.
  - Thêm câu hỏi trắc nghiệm mới kèm lời giải thích hoặc xóa câu hỏi.
- **Thống kê toàn diện các sinh viên đã tham gia thi (`analytics.c`)**:
  - Xem bảng xếp hạng năng lực tổng hợp của tất cả sinh viên đã tham gia các bài thi (`api_get_teacher_analytics`).
  - Lọc biểu đồ thống kê (Line, Bar, Doughnut) theo toàn bộ sinh viên hoặc từng sinh viên cụ thể, và bấm xem chi tiết bài làm của bất kỳ sinh viên nào.

### 🛡️ C. Quản Trị Viên (`admin`)
- **Chỉ tập trung vào quản trị hệ thống (`auth_question.c`)**:
  - **Phân quyền giữa Giảng viên và Sinh viên**: Xem danh sách toàn bộ tài khoản, chuyển đổi vai trò trực tiếp giữa `student` (Sinh viên), `teacher` (Giảng viên) và `admin`, tạo tài khoản mới hoặc xóa tài khoản.
  - **Sao lưu & Khôi phục Cơ sở dữ liệu (CSDL)**:
    - Theo dõi trạng thái tệp `quiz_system.db` và số lượng bản ghi các bảng.
    - **Tạo bản sao lưu CSDL (Backup)** trực tiếp qua SQLite Online Backup C API (`sqlite3_backup_init`) vào thư mục `backups/`.
    - **Khôi phục CSDL (Restore)** từ bất kỳ bản sao lưu `.db` nào có sẵn.
    - **Khôi phục CSDL về mặc định ban đầu (Reset & Reseed)** kèm bản sao lưu an toàn tự động.

---

## 🔑 3. Tài Khoản Mặc Định Để Kiểm Thử

| Vai trò | Tên đăng nhập | Mật khẩu | Quyền hạn chính |
| :--- | :--- | :--- | :--- |
| **Sinh viên 1** | `sinhvien1` | `sv123` | Tham gia phòng thi (nhận đề random riêng), Luyện tập, Xem thống kê cá nhân |
| **Sinh viên 2** | `sinhvien2` | `sv123` | Tham gia phòng thi (nhận đề random riêng), Luyện tập, Xem thống kê cá nhân |
| **Giảng viên** | `giangvien` | `gv123` | Tạo & Quản lý phòng thi, Tạo ngân hàng câu hỏi, Xem thống kê toàn bộ sinh viên |
| **Admin** | `admin` | `admin123` | Phân quyền Giảng viên / Sinh viên, Sao lưu & Khôi phục / Reset CSDL |

---

## 🚀 4. Hướng Dẫn Biên Dịch & Chạy C Server

### Cách 1: Chạy bằng `run.bat`
```powershell
.\run.bat
```

### Cách 2: Biên dịch và chạy qua WSL Ubuntu
```powershell
wsl -d Ubuntu-24.04 --cd d:\LapTrinhMang\BTLProject\c_backend make
wsl -d Ubuntu-24.04 --cd d:\LapTrinhMang\BTLProject ./c_backend/quiznet_server quiz_system.db
```

Sau khi khởi động, mở trình duyệt truy cập: **[http://127.0.0.1:8000](http://127.0.0.1:8000)**
