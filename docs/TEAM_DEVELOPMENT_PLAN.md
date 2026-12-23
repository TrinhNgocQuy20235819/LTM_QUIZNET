# Kế Hoạch Triển Khai Chi Tiết Theo Từng Thành Viên (C Backend + RBAC + Web Client)

Tài liệu này phản ánh đúng kiến trúc thực tế của dự án: **C TCP Socket Server (Port 9000)**, **CSDL SQLite 6 bảng chuẩn 3NF**, **Phân quyền RBAC 3 vai trò (`admin`, `teacher`, `student`)** và tiến độ hiện tại của từng thành viên.

---

## 🔐 1. Ma Trận Phân Quyền RBAC (3 Vai Trò)

| Chức năng / Quyền hạn | Admin (`admin`) | Giảng viên (`teacher`) | Sinh viên (`student`) |
| :--- | :---: | :---: | :---: |
| **Phân quyền người dùng (`SET_USER_ROLE`, `GET_ALL_USERS`)** | ✅ | ❌ | ❌ |
| **Sao lưu & Khôi phục CSDL (`DB_BACKUP`, `DB_RESTORE`)** | ✅ | ❌ | ❌ |
| **Xem & Xây dựng kho đề thi (`GET_QUESTIONS`, `ADD_QUESTION`)** | ✅ | ✅ | ❌ *(Bị chặn `FORBIDDEN`)* |
| **Lấy danh sách sinh viên lọc theo lớp/khóa (`GET_STUDENTS_LIST`)** | ✅ | ✅ | ❌ *(Bị chặn `FORBIDDEN`)* |
| **Tạo phòng thi chính thức (`room_type='exam'`, dùng kho `purpose='exam'`)** | ✅ | ✅ | ❌ |
| **Tạo phòng luyện tập riêng tư (`room_type='practice'`, dùng kho `purpose='practice'`)** | ✅ | ✅ | ✅ |
| **Tham gia phòng thi chính thức (theo Whitelist `allowed_users`)** | ❌ | ❌ | ✅ |
| **Xem kết quả thi, Lịch sử & 3 biểu đồ thống kê cá nhân** | ✅ | ✅ | ✅ |

---

## 🗂️ 2. Cấu Trúc Mã Nguồn & CSDL 6 Bảng Chuẩn 3NF

```text
LTM_QUIZNET/
├── c_backend/                   # Máy chủ Mạng viết bằng Ngôn ngữ C (Port 9000)
│   ├── include/                 # Toàn bộ file Header (.h)
│   │   ├── stream_io.h          # [TV1] ClientSession & truyền dòng TCP
│   │   ├── db_init.h            # [TV1] Tự động khởi tạo & đồng bộ schema 6 bảng
│   │   ├── auth.h               # [TV1] REGISTER, LOGIN, LOGOUT, GET_STUDENTS_LIST
│   │   ├── question.h           # [TV1] GET_QUESTIONS, ADD_QUESTION, GET_CATEGORIES
│   │   ├── logger.h             # [TV2] Ghi log mạng ra network.log & activity_logs
│   │   ├── room.h               # [TV2] Quản lý vòng đời phòng thi, Whitelist, Timer
│   │   ├── exam_engine.h        # [TV3] Đổi đáp án (Mutex), Nộp bài, Chấm điểm & Leaderboard
│   │   └── analytics.h          # [TV3] Lịch sử bài làm & tổng hợp dữ liệu 3 đồ thị
│   ├── src/                     # Mã nguồn C (.c) tương ứng với include/
│   ├── lib/                     # Thư viện ngoài (cJSON.h / cJSON.c)
│   ├── build/                   # File đối tượng biên dịch (*.o) - nằm trong .gitignore
│   ├── tests/                   # Kịch bản kiểm thử tự động TCP Socket
│   │   ├── test_phase1_2.py     # Test TV1 + Chặng 1 & 2 TV2 (9/9 PASS)
│   │   └── test_phase3.py       # Test Chặng 3 TV2 (7/7 PASS)
│   └── Makefile                 # Tự động quét src/*.c và lib/*.c biên dịch ra quiznet_server
├── backups/                     # Thư mục lưu các bản sao lưu quiz_system.db của Admin
├── bridge.py                    # [Cả nhóm] Cầu nối trung gian WebSocket (8000) <-> TCP C (9000)
├── static/                      # Giao diện Client SPA (HTML5/CSS3/JS + Chart.js)
├── docs/                        # Tài liệu kỹ thuật & kế hoạch dự án
└── quiz_system.db               # SQLite 3 (6 bảng: users, students, questions, rooms, participants, activity_logs)
```

> **Lưu ý về CSDL 6 bảng (đã bỏ `exam_history`):**
> Cả phòng thi chính thức (`exam`) và phòng luyện tập (`practice`) đều lưu vào cặp bảng `rooms` + `participants`. Do đó `participants JOIN rooms` đóng vai trò là **Lịch sử làm bài** duy nhất (lưu đủ `question_ids_json`, `answers_json`, `score`, `correct_count`, `wrong_count`, `unanswered_count`, `started_at`, `duration_seconds`, `submitted_at`).

---

## 👤 3. KẾ HOẠCH CHI TIẾT — THÀNH VIÊN 1
**Trọng tâm:** *Hạ tầng Socket Core, Xác thực RBAC, Hồ sơ sinh viên, Quản trị Admin & Kho đề thi.*

### ✅ Phần Backend C đã hoàn thành:
* `server_core.c` & `stream_io.c`: Master TCP Socket (Port `9000`), `SO_REUSEADDR`, I/O Multiplexing `select()`, bộ đệm tách dòng `\n` chống dính/phân mảnh TCP, Pretty-print JSON log trên Terminal Server.
* `db_init.c`: Tự động đồng bộ schema 6 bảng chuẩn 3NF (chế độ `WAL`), tự chia kho đề mẫu `purpose` (`exam` / `practice`) và nạp tài khoản mẫu.
* `auth.c`: `REGISTER` (lưu `users` + hồ sơ `students`), `LOGIN` (gắn phiên vào `ClientSession` + tự đá socket cũ `FORCE_LOGOUT` khi trùng), `LOGOUT` chủ động, `GET_STUDENTS_LIST` (chỉ `teacher`/`admin`, hỗ trợ lọc theo `class_name` và `course`).
* `question.c`: `GET_QUESTIONS` (chặn `student` `FORBIDDEN`), `ADD_QUESTION` (cho `teacher`/`admin`), `GET_CATEGORIES`.

### 📋 Công việc cần làm tiếp:
1. **Bổ sung Chức năng Quản trị Admin (`auth.c` hoặc `admin.c`)**:
   * `GET_ALL_USERS|{}`: Liệt kê toàn bộ tài khoản và vai trò (`student`, `teacher`, `admin`).
   * `SET_USER_ROLE|{"username":"sv1","role":"teacher"}`: Phân quyền cho tài khoản (chỉ `admin`).
   * `DB_BACKUP|{}` & `DB_RESTORE|{"filename":"..."}`: Sao lưu nóng bằng `sqlite3_backup_init()` vào thư mục `backups/` và khôi phục CSDL (chỉ `admin`).
2. **Cập nhật Giao diện Client (1/3 GUI - sau khi có `bridge.py`)**:
   * Màn hình **Đăng nhập & Đăng ký** (kèm nhập Mã SV, Họ tên, Lớp, Khóa).
   * **Menu động theo RBAC**: Ẩn hoàn toàn Tab *"Ngân Hàng Câu Hỏi"* với `student`; hiển thị Tab *"Quản Trị Hệ Thống"* riêng cho `admin`.

---

## 👤 4. KẾ HOẠCH CHI TIẾT — THÀNH VIÊN 2
**Trọng tâm:** *Quản lý Phòng thi (`exam`) & Phòng luyện tập (`practice`), Đồng bộ Realtime, Chống lộ đề 2 lớp & Ghi log mạng.*

### ✅ Phần Backend C đã hoàn thành 100% (Pass 9/9 `test_phase1_2.py` & 7/7 `test_phase3.py`):
1. **Module Ghi log mạng (`logger.h` / `logger.c`)**:
   * Ghi song song ra `network.log` (bảo vệ bằng `pthread_mutex_t`) và bảng `activity_logs` đủ `Timestamp` (giờ Việt Nam UTC+7), `FD`, `IP:Port`, `Username`, `Role`, `Event`, `Status`, `Details`.
2. **Module Quản lý Phòng thi (`room.h` / `room.c`)**:
   * `CREATE_ROOM`: `teacher` tạo phòng `exam` (chọn `question_category`, `duration_minutes`, số câu độ khó, `started_at`, `ended_at`, Whitelist `allowed_users`, ép `is_public = 0`); `student` tạo phòng `practice` riêng tư; kiểm tra đủ câu hỏi theo `purpose` + `category` trước khi tạo.
   * `LIST_ROOMS` & **Selective Broadcast (`broadcast_lobby_for_room`)**: Tách biệt danh sách `exam` và `practice`; chỉ đẩy `LOBBY_ROOMS_UPDATE` tới đúng các socket được phép.
   * `JOIN_ROOM` & `LEAVE_ROOM`: Sinh viên vào thẳng không cần mã, kiểm tra Whitelist; khi `ROOM_WAITING` thì dọn sạch nếu rời phòng; khi `ROOM_IN_PROGRESS` thì giữ nguyên bài làm (đánh dấu `sock_fd = -1`), hỗ trợ rớt mạng kết nối lại (`PARTICIPANT_RECONNECTED`). Chỉ gửi thông báo sĩ số tới Giảng viên (Host).
   * `START_EXAM`, `BEGIN_EXAM` & **Timer 1s (`select()` timeout)**:
     * Đúng `started_at` (hoặc Host bấm `START_EXAM` sớm): Phòng chuyển `in_progress`, bốc sẵn đề riêng cho từng thí sinh vào `participants.question_ids_json`, gửi `EXAM_OPENED` (**chưa gửi câu hỏi**).
     * Khi sinh viên bấm `BEGIN_EXAM`: Mới ghi nhận `participants.started_at`, tính thời gian còn lại và phát đề `BEGIN_EXAM_OK` đã **ẩn hoàn toàn `correct_answer` và `explanation`**.
     * Đúng `ended_at`: Tự động đóng phòng (`ROOM_CLOSED`) và cập nhật trạng thái `finished`.

### 📋 Công việc cần làm tiếp (Giao diện Client 1/3 GUI - sau khi có `bridge.py`):
* Form Tạo phòng: Giảng viên chọn chủ đề, giờ hẹn `started_at`/`ended_at`, lọc và tick chọn danh sách SV qua `GET_STUDENTS_LIST`; Sinh viên tạo phòng luyện tập cá nhân.
* Tách 2 màn hình danh sách **Phòng thi** (`exam`) và **Phòng luyện tập** (`practice`), vào phòng không cần nhập mã; màn hình Phòng chờ hiển thị đếm ngược và nút *"Bắt đầu làm bài"* (`BEGIN_EXAM`).

---

## 👤 5. KẾ HOẠCH CHI TIẾT — THÀNH VIÊN 3
**Trọng tâm:** *Engine Làm bài, Chấm điểm tự động, Bảng xếp hạng & Thống kê đồ thị.*

### 📋 Công việc cần làm (Backend C):
1. **Xây dựng Engine Làm bài & Chấm điểm (`exam_engine.h` / `exam_engine.c`)**:
   * `UPDATE_ANSWER|{"room_id":1,"q_id":5,"ans":"B"}`: Dùng `pthread_mutex_lock(&room->room_lock)` cập nhật đáp án tạm của thí sinh trong `Participant` trên RAM và cột `participants.answers_json`, gửi trả gói tin xác nhận `ANSWER_ACK`.
   * `SUBMIT_EXAM|{"room_id":1}` & **Cơ chế tự chấm khi hết giờ**:
     * Khi thí sinh nộp bài sớm, hết `duration_minutes` cá nhân, hoặc phòng đóng tại `ended_at` (gắn hook vào `check_room_timers` trong `room.c`):
     * Đối soát `question_ids[]` với `correct_answer` trong SQLite, tính `correct_count`, `wrong_count`, `unanswered_count`, `score` (thang 10) và `duration_seconds = submitted_at - started_at`, cập nhật vào bảng `participants`.
   * `GET_ROOM_RESULTS|{"room_id":1}` & Broadcast `EXAM_FINISHED`: Sắp xếp bảng xếp hạng Podium (Top 1, 2, 3 theo `score` giảm dần và `duration_seconds` tăng dần), trả chi tiết từng câu đúng/sai kèm `explanation`.
2. **Xây dựng Module Lịch sử & Đồ thị (`analytics.h` / `analytics.c`)**:
   * Truy vấn trực tiếp từ **`participants JOIN rooms`** (không cần `exam_history`):
   * `GET_HISTORY|{"room_type":"all"}`: Danh sách các bài thi/luyện tập mà `client->user_id` đã hoàn thành (`is_submitted = 1`).
   * `GET_HISTORY_DETAIL|{"participant_id":1}`: Xem lại chi tiết câu hỏi, đáp án đã chọn, đáp án đúng và giải thích của bài đã nộp.
   * `GET_ANALYTICS|{}`: Tính toán KPI (Tổng bài thi, Điểm TB, Điểm cao nhất, Tỷ lệ chính xác %) và dữ liệu cho **3 biểu đồ Chart.js** (Biến động điểm qua thời gian, % đúng theo độ khó Dễ/TB/Khó, Tỷ lệ đúng / sai / chưa làm).

### 📋 Công việc cần làm (Giao diện Client 1/3 GUI - sau khi có `bridge.py`):
* Cập nhật `exam.js` và `charts.js` nhận dữ liệu từ giao thức lệnh Socket để hiển thị màn hình làm bài (Question Palette, đồng hồ đồng bộ), bảng xếp hạng Podium, lịch sử và 3 biểu đồ Chart.js.

---

## 🔗 6. GIAI ĐOẠN TÍCH HỢP & KIỂM THỬ CUỐI CÙNG (CẢ NHÓM)
1. Dựng **`bridge.py`** (WebSocket 8000 $\leftrightarrow$ Raw TCP Server C 9000) và nối toàn bộ `static/js/api.js` + `websocket.js` đi qua 1 kênh Socket thống nhất.
2. Kiểm thử toàn diện 3 vai trò (`admin`, `teacher`, `student`), kiểm tra chặn quyền `FORBIDDEN` ở tầng Socket và chạy `valgrind --leak-check=full ./quiznet_server` trên WSL Ubuntu đảm bảo **0 bytes leaked**.
3. Chuẩn bị kịch bản Demo + Slide báo cáo tiến độ/bảo vệ đồ án.

---

## 🌿 7. QUY ƯỚC LÀM VIỆC GIT CHO NHÓM
* Nhánh chung ổn định: `feat/c-backend` (giữ `main` làm bản Python dự phòng).
* Mỗi thành viên tạo nhánh riêng (VD: `feat/room-manager`, `feat/exam-engine`), test pass hết rồi mới merge vào `feat/c-backend`.
* Chỉ commit file mã nguồn (`.c`, `.h`, `.py`, `.js`, `.html`, `.css`, `.md`, `Makefile`), không commit `quiznet_server`, `*.o`, `*.db*`, `network.log`, `backups/*.db`.
