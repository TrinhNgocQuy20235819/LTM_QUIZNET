# Kiến Trúc C Socket Core & Phân Chia Module 3 Thành Viên (Đã Merge)

Tài liệu này mô tả chi tiết cấu trúc mã nguồn C trong thư mục `c_backend/` sau khi đã hoàn thiện và hợp nhất (merge) phần việc của cả **3 Thành viên** với mô hình phân quyền 3 vai trò (**Sinh viên - Giảng viên - Admin**).

---

## 1. Bảng Phân Chia Tập Tin Mã Nguồn Theo 3 Thành Viên

| Thành viên | Tập tin phụ trách | Chức năng & Nhiệm vụ đã hoàn thành |
| :--- | :--- | :--- |
| **Thành viên 1** | `server_core.c`<br>`stream_io.h` / `stream_io.c`<br>`auth_question.h` / `auth_question.c`<br>`cJSON.h` / `cJSON.c`<br>`sqlite3.h` | • **Hạ tầng Socket Core & `select()`**: Khởi tạo Master TCP Socket (Port `8000`), quản lý đa kết nối đồng thời bằng `select()`, hỗ trợ song song giao thức truyền dòng `CMD\|JSON_PAYLOAD\n` và giao thức Web HTTP/1.1 + WebSocket (RFC 6455).<br>• **Xử lý Truyền dòng & Framing (`stream_io.c`)**: Chống dính gói/phân mảnh gói TCP (`extract_line`, `send_line`, `ws_extract_frame`, `ws_perform_handshake`).<br>• **Xác thực & Ngân hàng câu hỏi (`auth_question.c`)**: Khởi tạo CSDL SQLite, Đăng ký/Đăng nhập, chống đăng nhập trùng (`FORCE_LOGOUT`), quản lý Ngân hàng câu hỏi dành riêng cho **Giảng viên** (`teacher`) và chặn quyền **Sinh viên** (`student`).<br>• **Quản trị Admin & Khôi phục CSDL**: Phân quyền giữa Giảng viên và Sinh viên (`api_admin_update_role`), Sao lưu (`sqlite3_backup_init`), Khôi phục (`Restore`) và Reset CSDL về mặc định. |
| **Thành viên 2** | `logger.h` / `logger.c`<br>`room_manager.h` / `room_manager.c` | • **Ghi Log hoạt động mạng (`logger.c`)**: Ghi nhật ký mọi sự kiện mạng (`Timestamp`, `IP:Port`, `Socket FD`, `Username`, `CMD`, `Detail`) ra file `network.log` và bảng `activity_logs` trong SQLite.<br>• **Quản lý Phòng thi cho Giảng viên (`room_manager.c`)**: Tạo phòng thi mới, xóa phòng thi (chặn Sinh viên tạo phòng `403 Forbidden`), quản lý phòng chờ thời gian thực qua WebSocket (`/ws/lobby`, `/ws/room/...`) và bộ đếm ngược tự động (`rooms_tick_timers`).<br>• **Random câu hỏi riêng cho từng Sinh viên**: Khi Giảng viên bắt đầu thi (`room_start_exam`), hệ thống bốc ngẫu nhiên một bộ đề độc lập từ ngân hàng câu hỏi cho **từng sinh viên tham gia** theo đúng số câu Dễ / Trung bình / Khó của phòng.<br>• **Chế độ Luyện tập**: Bốc đề luyện tập cá nhân theo chủ đề và độ khó. |
| **Thành viên 3** | `exam_engine.h` / `exam_engine.c`<br>`analytics.h` / `analytics.c` | • **Engine Làm bài & Chấm điểm (`exam_engine.c`)**: Cập nhật đáp án thời gian thực có khóa đồng bộ `pthread_mutex_t`, nộp bài sớm hoặc tự thu bài khi hết giờ, chấm điểm tự động theo **bộ đề riêng của từng sinh viên**, xếp hạng Podium Top 1-2-3 (`room_calculate_leaderboard_json`) và chấm bài luyện tập.<br>• **Lịch sử & Thống kê 3 Đồ thị (`analytics.c`)**: Lưu lịch sử vào `exam_history`, xem lại chi tiết đáp án/lời giải, tính toán 4 chỉ số KPI và dữ liệu 3 biểu đồ (Line, Bar theo độ khó, Doughnut).<br>• **Thống kê Sinh viên cho Giảng viên**: Tổng hợp bảng xếp hạng năng lực toàn bộ sinh viên đã tham gia các bài thi, cho phép Giảng viên lọc biểu đồ và xem bài làm của bất kỳ sinh viên nào. |

---

## 2. Hướng dẫn Biên dịch & Kiểm thử

### Biên dịch Server bằng GCC trên WSL Ubuntu:
```bash
cd /mnt/d/LapTrinhMang/BTLProject/c_backend
make clean && make
```

### Khởi chạy Máy chủ C:
```bash
cd /mnt/d/LapTrinhMang/BTLProject
./c_backend/quiznet_server quiz_system.db
```

### Kiểm thử bằng Trình duyệt Web hoặc Netcat:
1. **Giao diện Web**: Mở `http://127.0.0.1:8000`
2. **Giao thức dòng TCP thuần (`nc 127.0.0.1 8000`)**:
```text
PING|{}
LOGIN|{"username":"giangvien","password":"gv123"}
GET_QUESTIONS|{"difficulty":"easy","category":"all"}
CREATE_ROOM|{"room_name":"Thi Mang Ca 1","duration_minutes":15,"easy_count":3,"medium_count":2,"hard_count":1}
LIST_ROOMS|{}
```
