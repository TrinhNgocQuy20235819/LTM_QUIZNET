/* [TV1] db_init.c - Khởi tạo 6 bảng SQLite, nâng cấp schema & nạp dữ liệu mẫu */
#include "db_init.h"
#include "auth.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    const char *content, *opt_a, *opt_b, *opt_c, *opt_d;
    const char *correct, *difficulty, *category, *explanation, *purpose;
} SeedQuestion;

// 30 câu hỏi chuẩn Mạng Máy Tính: 21 câu 'exam' (9 dễ, 7 TB, 5 khó) + 9 câu 'practice' (3 dễ, 3 TB, 3 khó)
static const SeedQuestion SEED_QUESTIONS[30] = {
    // 12 câu Dễ (9 exam + 3 practice)
    {"Mô hình OSI (Open Systems Interconnection) có bao nhiêu tầng?", "4 tầng", "5 tầng", "7 tầng", "6 tầng", "C", "easy", "Mô hình OSI & TCP/IP", "Mô hình OSI gồm 7 tầng chuẩn: Vật lý, Liên kết dữ liệu, Mạng, Giao vận, Phiên, Trình diễn và Ứng dụng.", "exam"},
    {"Giao thức nào sau đây hoạt động ở tầng Giao vận (Transport Layer) và cung cấp dịch vụ tin cậy, có kết nối?", "UDP", "TCP", "IP", "ICMP", "B", "easy", "Giao thức Mạng", "TCP là giao thức hướng kết nối, đảm bảo truyền dữ liệu tin cậy.", "exam"},
    {"Cổng mặc định (Default Port) của giao thức HTTP là bao nhiêu?", "21", "80", "443", "8080", "B", "easy", "Giao thức Ứng dụng", "HTTP sử dụng cổng mặc định 80, trong khi HTTPS sử dụng cổng 443.", "exam"},
    {"Cổng mặc định (Default Port) của giao thức HTTPS (bảo mật) là cổng nào?", "80", "22", "443", "25", "C", "easy", "Giao thức Ứng dụng", "HTTPS mã hoá dữ liệu qua SSL/TLS và sử dụng cổng TCP chuẩn 443.", "exam"},
    {"Địa chỉ IPv4 chuẩn có độ dài bao nhiêu bit?", "32 bit", "64 bit", "128 bit", "16 bit", "A", "easy", "Địa chỉ IP", "Địa chỉ IPv4 gồm 32 bit, chia thành 4 octet cách nhau bởi dấu chấm.", "exam"},
    {"Địa chỉ IPv6 chuẩn có độ dài bao nhiêu bit?", "32 bit", "64 bit", "128 bit", "256 bit", "C", "easy", "Địa chỉ IP", "Địa chỉ IPv6 dài 128 bit nhằm mở rộng không gian địa chỉ toàn cầu.", "exam"},
    {"Giao thức nào có nhiệm vụ phân giải tên miền (Domain Name) thành địa chỉ IP?", "DHCP", "DNS", "ARP", "FTP", "B", "easy", "Giao thức Ứng dụng", "DNS chuyển đổi tên miền thân thiện sang địa chỉ IP máy chủ.", "exam"},
    {"Địa chỉ IP nào sau đây là địa chỉ Loopback (Localhost)?", "192.168.1.1", "10.0.0.1", "127.0.0.1", "255.255.255.255", "C", "easy", "Địa chỉ IP", "127.0.0.1 là địa chỉ loopback tiêu chuẩn dùng để giao tiếp nội bộ.", "exam"},
    {"Giao thức UDP khác TCP ở đặc điểm cơ bản nào sau đây?", "UDP có kết nối và đảm bảo không mất gói tin", "UDP không kết nối (connectionless) và tốc độ nhanh hơn", "UDP chỉ truyền được dữ liệu văn bản", "UDP hoạt động ở tầng Ứng dụng", "B", "easy", "Giao thức Mạng", "UDP không hướng kết nối, không bắt tay 3 bước nên độ trễ thấp.", "exam"},
    {"Giao thức nào tự động cấp phát địa chỉ IP động cho các thiết bị trong mạng LAN?", "DNS", "DHCP", "SNMP", "SMTP", "B", "easy", "Giao thức Mạng", "DHCP tự động gán địa chỉ IP, Subnet Mask và Gateway cho client.", "practice"},
    {"Lệnh dòng lệnh nào dùng để kiểm tra tính thông suốt và độ trễ tới một địa chỉ mạng?", "tracert", "ping", "ipconfig", "netstat", "B", "easy", "Công cụ Mạng", "Lệnh ping sử dụng các gói tin ICMP Echo Request/Reply để đo RTT.", "practice"},
    {"Địa chỉ MAC (Media Access Control) có độ dài chuẩn là bao nhiêu bit?", "32 bit", "48 bit", "64 bit", "128 bit", "B", "easy", "Tầng Liên kết dữ liệu", "Địa chỉ MAC là địa chỉ vật lý của card mạng NIC, dài 48 bit (6 byte).", "practice"},
    // 10 câu Trung bình (7 exam + 3 practice)
    {"Trong quá trình thiết lập kết nối TCP, bắt tay 3 bước diễn ra theo thứ tự cờ nào?", "ACK -> SYN -> SYN-ACK", "SYN -> SYN-ACK -> ACK", "SYN -> ACK -> FIN", "RST -> SYN -> ACK", "B", "medium", "Lập trình Socket & TCP", "Client gửi SYN; Server phản hồi SYN-ACK; Client gửi lại ACK hoàn tất kết nối.", "exam"},
    {"Trong lập trình Socket, hàm nào gắn một socket với địa chỉ IP và Port cụ thể phía Server?", "listen()", "bind()", "connect()", "accept()", "B", "medium", "Lập trình Socket", "Hàm bind() gắn socket descriptor với cấu trúc sockaddr gồm IP và Port.", "exam"},
    {"Trong lập trình TCP Socket phía Server, hàm accept() có vai trò gì?", "Chấp nhận gói tin dữ liệu gửi đến socket", "Lắng nghe kết nối trên cổng", "Chấp nhận kết nối mới và trả về socket riêng để trao đổi dữ liệu với client", "Đóng kết nối của client", "C", "medium", "Lập trình Socket", "accept() lấy yêu cầu kết nối đầu tiên trong hàng đợi và tạo socket mới cho client.", "exam"},
    {"Subnet Mask /26 tương ứng với dạng thập phân nào sau đây?", "255.255.255.128", "255.255.255.192", "255.255.255.224", "255.255.255.240", "B", "medium", "Địa chỉ IP & Subnetting", "Octet cuối của /26 có 2 bit 1: 128 + 64 = 192 -> 255.255.255.192.", "exam"},
    {"Trong một mạng con tiền tố /28, có tối đa bao nhiêu địa chỉ IP khả dụng cho host?", "16", "14", "30", "6", "B", "medium", "Địa chỉ IP & Subnetting", "Số bit host = 32 - 28 = 4 bit -> 2^4 - 2 = 14 địa chỉ host khả dụng.", "exam"},
    {"Giao thức ARP (Address Resolution Protocol) dùng để làm gì?", "Tìm IP khi biết MAC", "Tìm địa chỉ MAC khi biết địa chỉ IP trong mạng cục bộ", "Định tuyến gói tin Internet", "Mã hóa địa chỉ IP qua VPN", "B", "medium", "Giao thức Mạng", "ARP gửi broadcast trong LAN để ánh xạ từ địa chỉ IP sang MAC.", "exam"},
    {"WebSocket khác biệt như thế nào so với HTTP thông thường?", "Chỉ hoạt động nội bộ", "Cung cấp kênh truyền 2 chiều toàn song công liên tục qua 1 kết nối TCP", "Đóng kết nối ngay sau mỗi phản hồi", "Sử dụng UDP thay TCP", "B", "medium", "Lập trình Mạng Nâng cao", "WebSocket nâng cấp từ HTTP để giữ kết nối TCP 2 chiều liên tục.", "exam"},
    {"Mã trạng thái HTTP nào đại diện cho 'Internal Server Error'?", "400", "404", "500", "502", "C", "medium", "Giao thức Ứng dụng", "Nhóm mã 5xx biểu thị lỗi máy chủ; 500 là Internal Server Error.", "practice"},
    {"Kỹ thuật I/O Multiplexing (select, poll, epoll) giải quyết vấn đề gì?", "Tự động mã hóa lưu lượng", "Xử lý nhiều kết nối đồng thời trong 1 luồng mà không cần 1 thread cho mỗi client", "Tăng băng thông phần cứng", "Bỏ qua tường lửa", "B", "medium", "Lập trình Socket", "I/O Multiplexing cho phép theo dõi nhiều socket descriptor đồng thời.", "practice"},
    {"Cơ chế kiểm soát luồng (Flow Control) trong TCP thực hiện qua cơ chế nào?", "Cửa sổ trượt (Sliding Window)", "Khóa mutex", "Thuật toán Bellman-Ford", "Mã sửa sai Hamming", "A", "medium", "Giao thức Mạng", "TCP dùng trường Window Size thực hiện Cửa sổ trượt.", "practice"},
    // 8 câu Khó (5 exam + 3 practice)
    {"Trạng thái TIME_WAIT khi đóng kết nối TCP nhằm mục đích gì?", "Đợi server khởi động lại", "Đảm bảo ACK cuối đến đích và triệt tiêu gói tin trễ tránh nhầm kết nối mới", "Giải phóng ngay RAM", "Mã hóa dữ liệu trước khi ngắt", "B", "hard", "Lập trình Socket & TCP", "TIME_WAIT kéo dài 2*MSL giúp đảm bảo ACK cuối và dọn gói tin cũ.", "exam"},
    {"Các giai đoạn điều khiển tắc nghẽn (Congestion Control) cổ điển của TCP theo thứ tự?", "Fast Retransmit -> Slow Start -> Stop and Wait", "Slow Start -> Congestion Avoidance -> Fast Retransmit / Fast Recovery", "Round Robin -> Priority Queue -> Token Bucket", "Selective Repeat -> Go-Back-N -> Stop", "B", "hard", "Giao thức Mạng", "TCP đi từ Slow Start -> Congestion Avoidance -> Fast Retransmit / Fast Recovery.", "exam"},
    {"Hiện tượng 'Sticky Packets / TCP Segmentation' trong Socket có nghĩa là gì?", "Gói TCP luôn cố định 512 bytes", "TCP là dòng byte liên tục, dữ liệu 2 lần send() có thể dính nhau hoặc phân mảnh khi recv()", "Gói TCP bị kẹt card mạng", "TCP tự chèn '\\n' cuối frame", "B", "hard", "Lập trình Socket", "Do TCP truyền dòng byte không ranh giới, ứng dụng cần delimiter hoặc length-prefix.", "exam"},
    {"Tùy chọn Socket 'SO_REUSEADDR' trước bind() giải quyết lỗi gì?", "Phân phát IP qua DHCP", "Cho phép bind lại ngay vào cổng đang TIME_WAIT ('Address already in use')", "Tăng gấp đôi băng thông", "Hai server cùng nghe 1 port", "B", "hard", "Lập trình Socket", "SO_REUSEADDR cho phép tái sử dụng cổng đang ở trạng thái TIME_WAIT khi restart.", "exam"},
    {"Mạng 172.16.0.0/16 chia thành các mạng con /22. Có bao nhiêu mạng con và host khả dụng?", "64 mạng con, mỗi mạng 1022 host khả dụng", "32 mạng con, mỗi mạng 2046 host khả dụng", "128 mạng con, mỗi mạng 510 host khả dụng", "16 mạng con, mỗi mạng 4094 host khả dụng", "A", "hard", "Địa chỉ IP & Subnetting", "Mượn 6 bit -> 64 mạng con; còn 10 bit host -> 2^10 - 2 = 1022 host.", "exam"},
    {"Giao thức BGP dùng trong định tuyến liên vùng thuộc loại giao thức nào?", "Link-State Routing Protocol", "Distance-Vector thuần túy", "Path-Vector Routing Protocol", "Interior Gateway Protocol", "C", "hard", "Định tuyến Mạng", "BGP là Path-Vector, lưu đường dẫn AS-Path để tránh vòng lặp.", "practice"},
    {"Mô hình 'Thread Pool' vượt trội gì so với 'Thread-per-connection'?", "Không cần bộ đệm mạng", "Giảm chi phí tạo/hủy thread liên tục và giới hạn số luồng tránh cạn kiệt tài nguyên", "Tự chuyển TCP sang UDP", "Không cần đồng bộ hóa", "B", "hard", "Kiến trúc Server Mạng", "Thread Pool tái sử dụng worker cố định, tránh quá tải context-switch.", "practice"},
    {"Tấn công SYN Flood khai thác điểm yếu nào của giao thức TCP?", "Tràn bộ đệm hàm send()", "Làm đầy hàng đợi nửa mở (SYN queue) bằng gói SYN giả mạo không gửi lại ACK", "Giải mã SSL/TLS", "Giả mạo bảng ARP", "B", "hard", "An toàn Mạng", "SYN Flood làm cạn SYN queue khiến server không nhận thêm kết nối hợp lệ.", "practice"}
};

static int column_exists(sqlite3 *db, const char *table_name, const char *col_name) {
    char sql[256];
    snprintf(sql, sizeof(sql), "PRAGMA table_info(%s);", table_name);
    sqlite3_stmt *stmt = NULL;
    int found = 0;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *name = (const char *)sqlite3_column_text(stmt, 1);
            if (name && strcmp(name, col_name) == 0) { found = 1; break; }
        }
        sqlite3_finalize(stmt);
    }
    return found;
}

void init_database_schema(sqlite3 *db) {
    char *err_msg = NULL;
    sqlite3_exec(db, "PRAGMA foreign_keys = ON;", NULL, NULL, NULL);
    sqlite3_exec(db, "PRAGMA journal_mode = WAL;", NULL, NULL, NULL);

    // Dọn 3 bảng thiết kế cũ nếu còn sót lại
    sqlite3_exec(db, "DROP TABLE IF EXISTS exam_history; DROP TABLE IF EXISTS room_participants; DROP TABLE IF EXISTS exam_rooms;", NULL, NULL, NULL);

    // Tạo 6 bảng chuẩn của hệ thống
    const char *schema_sql =
        "CREATE TABLE IF NOT EXISTS users ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  username TEXT UNIQUE NOT NULL,"
        "  password_hash TEXT NOT NULL,"
        "  email TEXT DEFAULT '',"
        "  role TEXT NOT NULL DEFAULT 'student',"
        "  created_at TIMESTAMP DEFAULT (datetime('now', 'localtime'))"
        ");"
        "CREATE TABLE IF NOT EXISTS students ("
        "  user_id INTEGER PRIMARY KEY,"
        "  student_code TEXT UNIQUE,"
        "  full_name TEXT,"
        "  class_name TEXT,"
        "  course TEXT,"
        "  FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE"
        ");"
        "CREATE TABLE IF NOT EXISTS questions ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  content TEXT NOT NULL,"
        "  option_a TEXT NOT NULL, option_b TEXT NOT NULL,"
        "  option_c TEXT NOT NULL, option_d TEXT NOT NULL,"
        "  correct_answer TEXT NOT NULL,"
        "  difficulty TEXT NOT NULL,"
        "  category TEXT NOT NULL,"
        "  explanation TEXT,"
        "  created_by TEXT DEFAULT 'admin',"
        "  purpose TEXT NOT NULL DEFAULT 'practice',"
        "  is_active BOOLEAN NOT NULL DEFAULT 1,"
        "  created_at TIMESTAMP DEFAULT (datetime('now', 'localtime'))"
        ");"
        "CREATE TABLE IF NOT EXISTS rooms ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  room_name TEXT NOT NULL,"
        "  host_id INTEGER NOT NULL,"
        "  room_type TEXT NOT NULL DEFAULT 'exam',"
        "  question_category TEXT NOT NULL DEFAULT 'all',"
        "  duration_minutes INTEGER NOT NULL,"
        "  easy_count INTEGER DEFAULT 0,"
        "  medium_count INTEGER DEFAULT 0,"
        "  hard_count INTEGER DEFAULT 0,"
        "  status TEXT NOT NULL DEFAULT 'waiting',"
        "  allowed_users_json TEXT DEFAULT '[]',"
        "  is_public BOOLEAN DEFAULT 0,"
        "  scores_published BOOLEAN DEFAULT 0,"
        "  details_published BOOLEAN DEFAULT 0,"
        "  created_at TIMESTAMP DEFAULT (datetime('now', 'localtime')),"
        "  started_at TIMESTAMP,"
        "  ended_at TIMESTAMP,"
        "  FOREIGN KEY (host_id) REFERENCES users(id) ON DELETE CASCADE"
        ");"
        "CREATE TABLE IF NOT EXISTS participants ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  room_id INTEGER NOT NULL,"
        "  user_id INTEGER NOT NULL,"
        "  question_ids_json TEXT DEFAULT '[]',"
        "  answers_json TEXT DEFAULT '{}',"
        "  score REAL DEFAULT 0,"
        "  correct_count INTEGER DEFAULT 0,"
        "  wrong_count INTEGER DEFAULT 0,"
        "  unanswered_count INTEGER DEFAULT 0,"
        "  total_questions INTEGER DEFAULT 0,"
        "  is_submitted BOOLEAN DEFAULT 0,"
        "  joined_at TIMESTAMP DEFAULT (datetime('now', 'localtime')),"
        "  started_at TIMESTAMP,"
        "  duration_seconds INTEGER DEFAULT 0,"
        "  submitted_at TIMESTAMP,"
        "  FOREIGN KEY (room_id) REFERENCES rooms(id) ON DELETE CASCADE,"
        "  FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE,"
        "  UNIQUE(room_id, user_id)"
        ");"
        "CREATE TABLE IF NOT EXISTS activity_logs ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  timestamp TIMESTAMP DEFAULT (datetime('now', 'localtime')),"
        "  username TEXT,"
        "  ip_port TEXT,"
        "  socket_fd INTEGER,"
        "  event TEXT NOT NULL,"
        "  status TEXT,"
        "  details TEXT"
        ");";

    if (sqlite3_exec(db, schema_sql, NULL, NULL, &err_msg) != SQLITE_OK) {
        fprintf(stderr, "[DB INIT ERROR] %s\n", err_msg);
        sqlite3_free(err_msg);
    }

    // Nâng cấp cột còn thiếu nếu dùng từ DB cũ
    if (!column_exists(db, "questions", "created_by"))
        sqlite3_exec(db, "ALTER TABLE questions ADD COLUMN created_by TEXT DEFAULT 'admin';", NULL, NULL, NULL);
    if (!column_exists(db, "questions", "purpose")) {
        sqlite3_exec(db, "ALTER TABLE questions ADD COLUMN purpose TEXT NOT NULL DEFAULT 'practice';", NULL, NULL, NULL);
        sqlite3_exec(db, "UPDATE questions SET purpose = 'exam' WHERE id % 2 = 0;", NULL, NULL, NULL);
    }
    if (!column_exists(db, "questions", "is_active"))
        sqlite3_exec(db, "ALTER TABLE questions ADD COLUMN is_active BOOLEAN NOT NULL DEFAULT 1;", NULL, NULL, NULL);
    if (!column_exists(db, "rooms", "scores_published"))
        sqlite3_exec(db, "ALTER TABLE rooms ADD COLUMN scores_published BOOLEAN DEFAULT 0;", NULL, NULL, NULL);
    if (!column_exists(db, "users", "email"))
        sqlite3_exec(db, "ALTER TABLE users ADD COLUMN email TEXT DEFAULT '';", NULL, NULL, NULL);
    if (!column_exists(db, "rooms", "details_published"))
        sqlite3_exec(db, "ALTER TABLE rooms ADD COLUMN details_published BOOLEAN DEFAULT 0;", NULL, NULL, NULL);

    // Nạp tài khoản mẫu 3 vai trò với mật khẩu đã băm SHA-256
    char hash_adm[65], hash_123[65];
    sha256_hex("admin123", hash_adm);
    sha256_hex("123", hash_123);
    const char *def_accounts[5][4] = {
        {"admin", hash_adm, "admin@quiznet.edu.vn", "admin"},
        {"giangvien1", hash_123, "giangvien1@quiznet.edu.vn", "teacher"},
        {"sinhvien1", hash_123, "sinhvien1@quiznet.edu.vn", "student"},
        {"sinhvien2", hash_123, "sinhvien2@quiznet.edu.vn", "student"},
        {"sinhvien3", hash_123, "sinhvien3@quiznet.edu.vn", "student"}
    };
    sqlite3_stmt *u_ins = NULL;
    if (sqlite3_prepare_v2(db, "INSERT OR IGNORE INTO users (username, password_hash, email, role) VALUES (?, ?, ?, ?);", -1, &u_ins, NULL) == SQLITE_OK) {
        for (int i = 0; i < 5; i++) {
            sqlite3_reset(u_ins);
            sqlite3_bind_text(u_ins, 1, def_accounts[i][0], -1, SQLITE_STATIC);
            sqlite3_bind_text(u_ins, 2, def_accounts[i][1], -1, SQLITE_STATIC);
            sqlite3_bind_text(u_ins, 3, def_accounts[i][2], -1, SQLITE_STATIC);
            sqlite3_bind_text(u_ins, 4, def_accounts[i][3], -1, SQLITE_STATIC);
            sqlite3_step(u_ins);
        }
        sqlite3_finalize(u_ins);
    }

    // Nâng cấp các bản ghi cũ còn lưu text thường sang SHA-256
    sqlite3_stmt *u_up = NULL;
    if (sqlite3_prepare_v2(db, "UPDATE users SET password_hash = ?, email = CASE WHEN IFNULL(email,'')='' THEN ? ELSE email END WHERE username = ? AND LENGTH(password_hash) != 64;", -1, &u_up, NULL) == SQLITE_OK) {
        for (int i = 0; i < 5; i++) {
            sqlite3_reset(u_up);
            sqlite3_bind_text(u_up, 1, def_accounts[i][1], -1, SQLITE_STATIC);
            sqlite3_bind_text(u_up, 2, def_accounts[i][2], -1, SQLITE_STATIC);
            sqlite3_bind_text(u_up, 3, def_accounts[i][0], -1, SQLITE_STATIC);
            sqlite3_step(u_up);
        }
        sqlite3_finalize(u_up);
    }

    const char *seed_students_sql =
        "INSERT OR IGNORE INTO students (user_id, student_code, full_name, class_name, course) "
        "SELECT id, 'B21DCCN001', 'Nguyen Van A', 'D21CQCN01', 'K21' FROM users WHERE username = 'sinhvien1';"
        "INSERT OR IGNORE INTO students (user_id, student_code, full_name, class_name, course) "
        "SELECT id, 'B21DCCN002', 'Tran Thi B', 'D21CQCN02', 'K21' FROM users WHERE username = 'sinhvien2';"
        "INSERT OR IGNORE INTO students (user_id, student_code, full_name, class_name, course) "
        "SELECT id, 'B21DCCN003', 'Le Minh C', 'D21CQCN01', 'K21' FROM users WHERE username = 'sinhvien3';";
    sqlite3_exec(db, seed_students_sql, NULL, NULL, NULL);

    // Tự động nạp 30 câu hỏi mẫu nếu kho câu hỏi đang rỗng
    int q_count = 0;
    sqlite3_stmt *chk = NULL;
    if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM questions;", -1, &chk, NULL) == SQLITE_OK) {
        if (sqlite3_step(chk) == SQLITE_ROW) q_count = sqlite3_column_int(chk, 0);
        sqlite3_finalize(chk);
    }
    if (q_count == 0) {
        const char *q_sql =
            "INSERT INTO questions (content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, explanation, created_by, purpose, is_active) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, 'admin', ?, 1);";
        sqlite3_stmt *ins = NULL;
        if (sqlite3_prepare_v2(db, q_sql, -1, &ins, NULL) == SQLITE_OK) {
            sqlite3_exec(db, "BEGIN;", NULL, NULL, NULL);
            for (int i = 0; i < 30; i++) {
                sqlite3_reset(ins);
                sqlite3_bind_text(ins, 1, SEED_QUESTIONS[i].content, -1, SQLITE_STATIC);
                sqlite3_bind_text(ins, 2, SEED_QUESTIONS[i].opt_a, -1, SQLITE_STATIC);
                sqlite3_bind_text(ins, 3, SEED_QUESTIONS[i].opt_b, -1, SQLITE_STATIC);
                sqlite3_bind_text(ins, 4, SEED_QUESTIONS[i].opt_c, -1, SQLITE_STATIC);
                sqlite3_bind_text(ins, 5, SEED_QUESTIONS[i].opt_d, -1, SQLITE_STATIC);
                sqlite3_bind_text(ins, 6, SEED_QUESTIONS[i].correct, -1, SQLITE_STATIC);
                sqlite3_bind_text(ins, 7, SEED_QUESTIONS[i].difficulty, -1, SQLITE_STATIC);
                sqlite3_bind_text(ins, 8, SEED_QUESTIONS[i].category, -1, SQLITE_STATIC);
                sqlite3_bind_text(ins, 9, SEED_QUESTIONS[i].explanation, -1, SQLITE_STATIC);
                sqlite3_bind_text(ins, 10, SEED_QUESTIONS[i].purpose, -1, SQLITE_STATIC);
                sqlite3_step(ins);
            }
            sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL);
            sqlite3_finalize(ins);
            printf("[DB] Da tu dong nap 30 cau hoi mau (21 exam + 9 practice).\n");
        }
    }
    printf("[DB] Da dong bo 6 bang chuan SQLite thanh cong.\n");
}
