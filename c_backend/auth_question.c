/* [TV1] auth_question.c - CSDL SQLite, xác thực, ngân hàng đề (GV) & quản trị Admin */
#include "auth_question.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>

sqlite3 *g_db = NULL;
char g_db_path[512] = "quiz_system.db";

typedef struct {
    const char *content, *opt_a, *opt_b, *opt_c, *opt_d, *correct, *difficulty, *category, *explanation;
} SeedQuestion;

static const SeedQuestion SEED_QUESTIONS[] = {
    /* Dễ */
    {"Mô hình OSI (Open Systems Interconnection) có bao nhiêu tầng?", "4 tầng", "5 tầng", "7 tầng", "6 tầng", "C", "easy", "Mô hình OSI & TCP/IP", "Mô hình OSI gồm 7 tầng chuẩn: Vật lý, Liên kết dữ liệu, Mạng, Giao vận, Phiên, Trình diễn và Ứng dụng."},
    {"Giao thức nào sau đây hoạt động ở tầng Giao vận (Transport Layer) và cung cấp dịch vụ tin cậy, có kết nối?", "UDP", "TCP", "IP", "ICMP", "B", "easy", "Giao thức Mạng", "TCP (Transmission Control Protocol) là giao thức hướng kết nối, đảm bảo truyền dữ liệu tin cậy."},
    {"Cổng mặc định (Default Port) của giao thức HTTP là bao nhiêu?", "21", "80", "443", "8080", "B", "easy", "Giao thức Ứng dụng", "HTTP sử dụng cổng mặc định là 80, trong khi HTTPS sử dụng cổng 443."},
    {"Cổng mặc định (Default Port) của giao thức HTTPS (bảo mật) là cổng nào?", "80", "22", "443", "25", "C", "easy", "Giao thức Ứng dụng", "HTTPS mã hoá dữ liệu qua SSL/TLS và sử dụng cổng TCP chuẩn 443."},
    {"Địa chỉ IPv4 chuẩn có độ dài bao nhiêu bit?", "32 bit", "64 bit", "128 bit", "16 bit", "A", "easy", "Địa chỉ IP", "Địa chỉ IPv4 gồm 32 bit, được chia thành 4 octet cách nhau bởi dấu chấm."},
    {"Địa chỉ IPv6 chuẩn có độ dài bao nhiêu bit?", "32 bit", "64 bit", "128 bit", "256 bit", "C", "easy", "Địa chỉ IP", "Địa chỉ IPv6 được thiết kế với độ dài 128 bit để mở rộng không gian địa chỉ toàn cầu."},
    {"Giao thức nào có nhiệm vụ phân giải tên miền (Domain Name) thành địa chỉ IP?", "DHCP", "DNS", "ARP", "FTP", "B", "easy", "Giao thức Ứng dụng", "DNS (Domain Name System) chuyển đổi tên miền thân thiện sang địa chỉ IP máy chủ."},
    {"Địa chỉ IP nào sau đây là địa chỉ Loopback (Localhost)?", "192.168.1.1", "10.0.0.1", "127.0.0.1", "255.255.255.255", "C", "easy", "Địa chỉ IP", "127.0.0.1 là địa chỉ loopback tiêu chuẩn dùng để máy tính tự giao tiếp với chính nó."},
    {"Giao thức UDP khác TCP ở đặc điểm cơ bản nào sau đây?", "UDP có kết nối và đảm bảo không mất gói tin", "UDP không kết nối (connectionless) và tốc độ nhanh hơn", "UDP chỉ truyền được dữ liệu văn bản", "UDP hoạt động ở tầng Ứng dụng", "B", "easy", "Giao thức Mạng", "UDP là giao thức không hướng kết nối, không có cơ chế bắt tay 3 bước, giảm thiểu độ trễ."},
    {"Giao thức nào tự động cấp phát địa chỉ IP động cho các thiết bị trong mạng LAN?", "DNS", "DHCP", "SNMP", "SMTP", "B", "easy", "Giao thức Mạng", "DHCP tự động gán địa chỉ IP, Subnet Mask và Gateway cho client."},
    {"Lệnh dòng lệnh nào dùng để kiểm tra tính thông suốt và độ trễ tới một địa chỉ mạng?", "tracert", "ping", "ipconfig", "netstat", "B", "easy", "Công cụ Mạng", "Lệnh 'ping' sử dụng các gói tin ICMP Echo Request/Reply để đo độ trễ (RTT)."},
    {"Địa chỉ MAC (Media Access Control) có độ dài chuẩn là bao nhiêu bit?", "32 bit", "48 bit", "64 bit", "128 bit", "B", "easy", "Tầng Liên kết dữ liệu", "Địa chỉ MAC là địa chỉ vật lý của card mạng NIC, dài 48 bit (6 byte)."},
    /* Trung bình */
    {"Trong quá trình thiết lập kết nối TCP, quá trình bắt tay 3 bước (3-way handshake) diễn ra theo thứ tự các cờ nào?", "ACK -> SYN -> SYN-ACK", "SYN -> SYN-ACK -> ACK", "SYN -> ACK -> FIN", "RST -> SYN -> ACK", "B", "medium", "Lập trình Socket & TCP", "Client gửi SYN; Server phản hồi SYN-ACK; Client gửi lại ACK hoàn tất kết nối."},
    {"Trong lập trình Socket, hàm nào được gọi phía Server để liên kết một socket với một địa chỉ IP và Port cụ thể?", "listen()", "bind()", "connect()", "accept()", "B", "medium", "Lập trình Socket", "Hàm bind() gắn kết socket descriptor với cấu trúc địa chỉ mạng sockaddr gồm IP và Port."},
    {"Trong lập trình TCP Socket phía Server, hàm accept() có vai trò gì?", "Chấp nhận gói tin dữ liệu gửi đến socket", "Lắng nghe các yêu cầu kết nối trên cổng", "Chấp nhận một kết nối mới và trả về một socket riêng để trao đổi dữ liệu với client đó", "Đóng kết nối của client", "C", "medium", "Lập trình Socket", "accept() lấy yêu cầu kết nối đầu tiên trong hàng đợi và tạo một socket mới dành riêng cho client đó."},
    {"Subnet Mask /26 tương ứng với dạng thập phân (dotted-decimal) nào sau đây?", "255.255.255.128", "255.255.255.192", "255.255.255.224", "255.255.255.240", "B", "medium", "Địa chỉ IP & Subnetting", "Octet cuối cùng của /26 có 2 bit 1: 128 + 64 = 192 -> 255.255.255.192."},
    {"Trong một mạng con có tiền tố /28, có tối đa bao nhiêu địa chỉ IP khả dụng cho các thiết bị (host)?", "16", "14", "30", "6", "B", "medium", "Địa chỉ IP & Subnetting", "Số bit host là 32 - 28 = 4 bit. Số địa chỉ = 2^4 - 2 = 14 địa chỉ host khả dụng."},
    {"Giao thức ARP (Address Resolution Protocol) dùng để làm gì?", "Tìm địa chỉ IP khi biết địa chỉ MAC", "Tìm địa chỉ MAC khi biết địa chỉ IP trong mạng cục bộ", "Định tuyến gói tin qua Internet", "Mã hóa địa chỉ IP qua VPN", "B", "medium", "Giao thức Mạng", "ARP gửi gói tin broadcast trong mạng LAN để tìm địa chỉ vật lý MAC từ địa chỉ IP."},
    {"Công nghệ WebSocket khác biệt như thế nào so với HTTP thông thường?", "WebSocket chỉ hoạt động trên mạng nội bộ", "WebSocket cung cấp kênh truyền 2 chiều toàn song công (full-duplex) liên tục qua 1 kết nối TCP duy nhất", "WebSocket đóng kết nối ngay sau mỗi phản hồi", "WebSocket sử dụng UDP thay vì TCP", "B", "medium", "Lập trình Mạng Nâng cao", "WebSocket nâng cấp từ HTTP (handshake), duy trì kênh kết nối 2 chiều liên tục."},
    {"Mã trạng thái HTTP nào sau đây đại diện cho 'Internal Server Error' (Lỗi máy chủ nội bộ)?", "400", "404", "500", "502", "C", "medium", "Giao thức Ứng dụng", "Nhóm mã 5xx biểu thị lỗi từ phía máy chủ; trong đó 500 là Internal Server Error."},
    {"Kỹ thuật Non-blocking I/O hoặc I/O Multiplexing (select, poll, epoll) trong server mạng nhằm giải quyết vấn đề gì?", "Tự động mã hóa lưu lượng mạng", "Xử lý nhiều kết nối đồng thời trong cùng tiến trình mà không cần tạo 1 thread nặng nề cho mỗi client", "Tăng băng thông phần cứng của cáp mạng", "Bỏ qua tường lửa", "B", "medium", "Lập trình Socket", "I/O Multiplexing cho phép một vòng lặp sự kiện theo dõi và phục vụ nhiều socket descriptor cùng lúc."},
    {"Cơ chế kiểm soát luồng (Flow Control) trong giao thức TCP được thực hiện thông qua cơ chế nào?", "Cửa sổ trượt (Sliding Window)", "Khóa mutex", "Thuật toán Bellman-Ford", "Mã sửa sai Hamming", "A", "medium", "Giao thức Mạng", "TCP sử dụng trường Window Size trong TCP Header để thực hiện cơ chế Cửa sổ trượt (Sliding Window)."},
    /* Khó */
    {"Trong quá trình đóng kết nối TCP (4-way termination), trạng thái TIME_WAIT ở bên chủ động đóng nhằm mục đích gì?", "Đợi server khởi động lại", "Đảm bảo gói tin ACK cuối cùng đến đích và ngăn các gói tin cũ gây nhầm lẫn cho kết nối mới", "Giải phóng ngay bộ nhớ RAM", "Mã hóa lại dữ liệu trước khi ngắt", "B", "hard", "Lập trình Socket & TCP", "TIME_WAIT kéo dài 2*MSL để đảm bảo ACK cuối đến được phía kia và triệt tiêu các gói tin trễ trên mạng."},
    {"Thuật toán điều khiển tắc nghẽn (Congestion Control) cổ điển của TCP gồm các giai đoạn nào theo trình tự?", "Fast Retransmit -> Slow Start -> Stop and Wait", "Slow Start -> Congestion Avoidance -> Fast Retransmit / Fast Recovery", "Round Robin -> Priority Queue -> Token Bucket", "Selective Repeat -> Go-Back-N -> Stop", "B", "hard", "Giao thức Mạng", "TCP bắt đầu từ Slow Start, chuyển sang Congestion Avoidance khi đạt ssthresh và Fast Recovery khi nhận 3 DUP ACK."},
    {"Trong lập trình Socket, hiện tượng 'TCP Segmentation / Packet Framing' (hoặc Sticky Packets) có nghĩa là gì?", "Các gói tin TCP luôn có kích thước cố định 512 bytes", "TCP là byte stream không có ranh giới tin nhắn, dữ liệu của 2 lệnh send() có thể dính vào nhau hoặc bị phân mảnh trong 1 lệnh recv()", "Gói tin TCP bị kẹt ở card mạng", "Giao thức TCP tự động chèn '\\n' vào cuối mỗi frame", "B", "hard", "Lập trình Socket", "Vì TCP là giao thức truyền dòng byte liên tục, ứng dụng phải tự định nghĩa delimiter hoặc length-prefix để tách gói."},
    {"Tùy chọn Socket 'SO_REUSEADDR' thường được đặt trước hàm bind() nhằm giải quyết vấn đề gì?", "Tự động phân phát địa chỉ IP qua DHCP", "Cho phép bind lại ngay vào cổng vừa đóng dù socket cũ còn ở trạng thái TIME_WAIT ('Address already in use')", "Tăng tốc độ truyền tải lên gấp đôi", "Cho phép hai server khác nhau cùng nhận dữ liệu trên 1 port", "B", "hard", "Lập trình Socket", "Khi restart server, cổng có thể vẫn ở trạng thái TIME_WAIT. SO_REUSEADDR cho phép tái sử dụng cổng này ngay lập tức."},
    {"Mạng 172.16.0.0/16 được chia thành các mạng con có kích thước /22. Có tối đa bao nhiêu mạng con và mỗi mạng con có bao nhiêu host khả dụng?", "64 mạng con, mỗi mạng 1022 host khả dụng", "32 mạng con, mỗi mạng 2046 host khả dụng", "128 mạng con, mỗi mạng 510 host khả dụng", "16 mạng con, mỗi mạng 4094 host khả dụng", "A", "hard", "Địa chỉ IP & Subnetting", "Số bit mượn: 22 - 16 = 6 bit -> 64 mạng con. Số bit host: 32 - 22 = 10 bit -> 2^10 - 2 = 1022 host."},
    {"Giao thức BGP (Border Gateway Protocol) dùng trong định tuyến Internet liên vùng thuộc loại giao thức nào?", "Link-State Routing Protocol", "Distance-Vector Routing Protocol thuần túy", "Path-Vector Routing Protocol", "Interior Gateway Protocol", "C", "hard", "Định tuyến Mạng", "BGP là giao thức Path-Vector, lưu giữ đường dẫn các AS (AS-Path) để ngăn ngừa vòng lặp định tuyến."},
    {"Trong lập trình mạng đa luồng, mô hình 'Thread Pool' mang lại ưu điểm vượt trội nào so với 'Thread-per-connection'?", "Không cần sử dụng bộ đệm mạng", "Hạn chế chi phí tạo/hủy thread liên tục và giới hạn số lượng luồng tối đa để tránh cạn kiệt tài nguyên", "Tự động chuyển đổi TCP sang UDP", "Không cần đồng bộ hóa dữ liệu dùng chung", "B", "hard", "Kiến trúc Server Mạng", "Thread Pool duy trì số lượng worker ổn định, tránh quá tải context-switch và cạn kiệt bộ nhớ stack."},
    {"Tấn công SYN Flood khai thác điểm yếu nào trong giao thức TCP?", "Lỗ hổng tràn bộ đệm trong hàm send()", "Hàng đợi nửa mở (Half-open / SYN queue) của server bị lấp đầy do kẻ tấn công gửi liên tục SYN mà không gửi lại ACK", "Giải mã khóa bí mật SSL/TLS", "Giả mạo bảng định tuyến ARP", "B", "hard", "An toàn Mạng", "Kẻ tấn công gửi hàng loạt gói SYN giả mạo làm đầy SYN queue khiến server không thể tiếp nhận kết nối hợp lệ."}
};

// Tạo cấu trúc 6 bảng SQLite nếu chưa tồn tại và nâng cấp cột bổ sung
static void create_tables(void) {
    const char *schema_sql =
        "PRAGMA foreign_keys = ON;"
        "CREATE TABLE IF NOT EXISTS users (id INTEGER PRIMARY KEY AUTOINCREMENT, username TEXT UNIQUE NOT NULL, password_hash TEXT NOT NULL, full_name TEXT DEFAULT '', role TEXT NOT NULL DEFAULT 'student', created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP);"
        "CREATE TABLE IF NOT EXISTS questions (id INTEGER PRIMARY KEY AUTOINCREMENT, content TEXT NOT NULL, option_a TEXT NOT NULL, option_b TEXT NOT NULL, option_c TEXT NOT NULL, option_d TEXT NOT NULL, correct_answer TEXT NOT NULL, difficulty TEXT NOT NULL, category TEXT NOT NULL, explanation TEXT, created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP);"
        "CREATE TABLE IF NOT EXISTS exam_rooms (room_code TEXT PRIMARY KEY, room_name TEXT NOT NULL, host_name TEXT NOT NULL, duration_minutes INTEGER NOT NULL, num_questions INTEGER NOT NULL, easy_count INTEGER DEFAULT 0, medium_count INTEGER DEFAULT 0, hard_count INTEGER DEFAULT 0, status TEXT NOT NULL DEFAULT 'waiting', question_ids_json TEXT, created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP, started_at TIMESTAMP, ended_at TIMESTAMP);"
        "CREATE TABLE IF NOT EXISTS room_participants (id INTEGER PRIMARY KEY AUTOINCREMENT, room_code TEXT NOT NULL, user_name TEXT NOT NULL, joined_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP, submitted_at TIMESTAMP, is_submitted BOOLEAN DEFAULT 0, score REAL DEFAULT 0, correct_count INTEGER DEFAULT 0, total_questions INTEGER DEFAULT 0, answers_json TEXT, assigned_questions_json TEXT, FOREIGN KEY (room_code) REFERENCES exam_rooms(room_code) ON DELETE CASCADE, UNIQUE(room_code, user_name));"
        "CREATE TABLE IF NOT EXISTS exam_history (id INTEGER PRIMARY KEY AUTOINCREMENT, user_name TEXT NOT NULL, exam_type TEXT NOT NULL, room_code TEXT, title TEXT NOT NULL, total_questions INTEGER NOT NULL, correct_count INTEGER NOT NULL, score REAL NOT NULL, duration_seconds INTEGER NOT NULL, completed_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP, details_json TEXT);"
        "CREATE TABLE IF NOT EXISTS activity_logs (id INTEGER PRIMARY KEY AUTOINCREMENT, client_ip TEXT, client_port INTEGER, sock_fd INTEGER, username TEXT, command TEXT, detail TEXT, created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP);";
    char *errmsg = NULL;
    if (sqlite3_exec(g_db, schema_sql, NULL, NULL, &errmsg) != SQLITE_OK) sqlite3_free(errmsg);
    sqlite3_exec(g_db, "ALTER TABLE users ADD COLUMN full_name TEXT DEFAULT '';", NULL, NULL, NULL);
    sqlite3_exec(g_db, "ALTER TABLE room_participants ADD COLUMN assigned_questions_json TEXT;", NULL, NULL, NULL);
}

// Helper chạy câu lệnh SQL với danh sách tham số chuỗi (giảm lặp prepare/bind/step/finalize)
static int sql_exec_params(sqlite3 *db, const char *sql, const char **texts, int n_texts, int has_int_last, int int_val) {
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return SQLITE_ERROR;
    for (int i = 0; i < n_texts; i++) {
        sqlite3_bind_text(stmt, i + 1, texts[i] ? texts[i] : "", -1, SQLITE_STATIC);
    }
    if (has_int_last) sqlite3_bind_int(stmt, n_texts + 1, int_val);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc;
}

int db_init(const char *db_path) {
    if (db_path && strlen(db_path) > 0) snprintf(g_db_path, sizeof(g_db_path), "%s", db_path);
    if (sqlite3_open(g_db_path, &g_db) != SQLITE_OK) {
        fprintf(stderr, "[DB ERROR] Cannot open SQLite DB at '%s': %s\n", g_db_path, sqlite3_errmsg(g_db));
        return -1;
    }
    sqlite3_busy_timeout(g_db, 5000);
    create_tables();
    db_seed_defaults();
    mkdir("backups", 0755);
    return 0;
}

void db_close(void) {
    if (g_db) { sqlite3_close(g_db); g_db = NULL; }
}

// Nạp tài khoản mẫu 3 vai trò và 30 câu hỏi gốc nếu kho đang rỗng
void db_seed_defaults(void) {
    const char *u_sql = "INSERT OR IGNORE INTO users (username, password_hash, full_name, role) VALUES (?, ?, ?, ?);";
    const char *def_users[6][4] = {
        {"admin", "admin123", "Quản trị viên Hệ thống", "admin"},
        {"giangvien", "gv123", "GV. Nguyễn Văn A", "teacher"},
        {"giangvien2", "gv123", "GV. Trần Thị B", "teacher"},
        {"sinhvien1", "sv123", "SV. Lê Hoàng Nam", "student"},
        {"sinhvien2", "sv123", "SV. Phạm Minh Tuấn", "student"},
        {"sinhvien3", "sv123", "SV. Vũ Thu Hà", "student"}
    };
    for (int i = 0; i < 6; i++) sql_exec_params(g_db, u_sql, def_users[i], 4, 0, 0);

    sqlite3_stmt *stmt = NULL;
    int count = 0;
    if (sqlite3_prepare_v2(g_db, "SELECT COUNT(*) FROM questions;", -1, &stmt, NULL) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) count = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
    }
    if (count == 0) {
        const char *q_sql = "INSERT INTO questions (content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, explanation) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);";
        size_t total = sizeof(SEED_QUESTIONS) / sizeof(SEED_QUESTIONS[0]);
        sqlite3_exec(g_db, "BEGIN TRANSACTION;", NULL, NULL, NULL);
        for (size_t i = 0; i < total; i++) {
            const SeedQuestion *s = &SEED_QUESTIONS[i];
            const char *p[9] = {s->content, s->opt_a, s->opt_b, s->opt_c, s->opt_d, s->correct, s->difficulty, s->category, s->explanation};
            sql_exec_params(g_db, q_sql, p, 9, 0, 0);
        }
        sqlite3_exec(g_db, "COMMIT;", NULL, NULL, NULL);
    }
}

// Tra cứu vai trò thực tế của người dùng từ bảng users trong SQLite
void lookup_user_role(const char *headers, cJSON *body_json, char *out_user, size_t user_max, char *out_role, size_t role_max) {
    out_user[0] = '\0';
    out_role[0] = '\0';

    char raw_user[128] = "";
    if (!get_http_header(headers, "X-User-Name", raw_user, sizeof(raw_user)) || strlen(raw_user) == 0) {
        if (body_json) {
            const char *u = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(body_json, "user_name"));
            if (!u) u = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(body_json, "host_name"));
            if (!u) u = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(body_json, "username"));
            if (u) snprintf(raw_user, sizeof(raw_user), "%s", u);
        }
    } else {
        char decoded[128];
        url_decode(decoded, raw_user, sizeof(decoded));
        snprintf(raw_user, sizeof(raw_user), "%s", decoded);
    }

    if (strlen(raw_user) > 0) {
        snprintf(out_user, user_max, "%s", raw_user);
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(g_db, "SELECT role FROM users WHERE username = ?;", -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, out_user, -1, SQLITE_STATIC);
            if (sqlite3_step(stmt) == SQLITE_ROW) {
                const char *r = (const char *)sqlite3_column_text(stmt, 0);
                if (r) snprintf(out_role, role_max, "%s", r);
            }
            sqlite3_finalize(stmt);
        }
    }
    if (strlen(out_role) == 0) get_http_header(headers, "X-User-Role", out_role, role_max);
}

static int verify_role_access(int fd, const char *headers, cJSON *body_json, const char *req_role, const char *err_msg) {
    char user[64], role[32];
    lookup_user_role(headers, body_json, user, sizeof(user), role, sizeof(role));
    if (strcmp(role, req_role) != 0) {
        http_send_error(fd, 403, err_msg);
        return 0;
    }
    return 1;
}

int verify_admin_access(int fd, const char *headers, cJSON *body_json) {
    return verify_role_access(fd, headers, body_json, "admin",
        "Truy cập bị từ chối! Chỉ Quản trị viên (Admin) mới được phép thực hiện chức năng này.");
}

// Helper gửi JSON phản hồi thành công (kèm field tùy chọn nếu cần)
static void send_json_ok(int fd, const char *msg, const char *str_key, const char *str_val, const char *num_key, int num_val) {
    cJSON *res = cJSON_CreateObject();
    cJSON_AddBoolToObject(res, "success", 1);
    if (msg) cJSON_AddStringToObject(res, "message", msg);
    if (str_key && str_val) cJSON_AddStringToObject(res, str_key, str_val);
    if (num_key) cJSON_AddNumberToObject(res, num_key, num_val);
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

/* ================= NGHIỆP VỤ LÕI DÙNG CHUNG CHO CẢ TCP & HTTP ================= */

static int core_register_user(sqlite3 *db, const char *payload, cJSON **out_user, const char **err_msg) {
    cJSON *root = cJSON_Parse(payload);
    if (!root) { *err_msg = "Dữ liệu JSON không hợp lệ!"; return 400; }

    const char *username = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "username"));
    const char *password = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "password"));
    const char *full_name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "full_name"));

    if (!username || !password || strlen(username) < 2 || strlen(password) < 3) {
        cJSON_Delete(root);
        *err_msg = "Username >= 2 ký tự, Password >= 3 ký tự!";
        return 400;
    }

    const char *disp = (full_name && strlen(full_name) > 0) ? full_name : username;
    const char *params[3] = {username, password, disp};
    int rc = sql_exec_params(db, "INSERT INTO users (username, password_hash, full_name, role) VALUES (?, ?, ?, 'student');", params, 3, 0, 0);

    if (rc == SQLITE_DONE) {
        if (out_user) {
            *out_user = cJSON_CreateObject();
            cJSON_AddNumberToObject(*out_user, "id", (int)sqlite3_last_insert_rowid(db));
            cJSON_AddStringToObject(*out_user, "username", username);
            cJSON_AddStringToObject(*out_user, "full_name", disp);
            cJSON_AddStringToObject(*out_user, "role", "student");
        }
        cJSON_Delete(root);
        return 200;
    }
    cJSON_Delete(root);
    *err_msg = "Tên đăng nhập đã tồn tại!";
    return 400;
}

static int core_authenticate_user(sqlite3 *db, const char *payload, int *uid, char *uname, size_t umax, char *fname, size_t fmax, char *urole, size_t rmax, const char **err_msg) {
    cJSON *root = cJSON_Parse(payload);
    if (!root) { *err_msg = "JSON không hợp lệ!"; return 400; }

    const char *u = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "username"));
    const char *p = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "password"));
    if (!u || !p || strlen(u) == 0 || strlen(p) == 0) {
        cJSON_Delete(root);
        *err_msg = "Thiếu username hoặc password!";
        return 400;
    }

    sqlite3_stmt *stmt = NULL;
    const char *sql = "SELECT id, username, full_name, role FROM users WHERE username = ? AND password_hash = ?;";
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        cJSON_Delete(root);
        *err_msg = "Lỗi truy vấn CSDL!";
        return 500;
    }
    sqlite3_bind_text(stmt, 1, u, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, p, -1, SQLITE_STATIC);

    int status = 401;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        *uid = sqlite3_column_int(stmt, 0);
        snprintf(uname, umax, "%s", (const char *)sqlite3_column_text(stmt, 1));
        const char *fn = (const char *)sqlite3_column_text(stmt, 2);
        snprintf(fname, fmax, "%s", (fn && strlen(fn) > 0) ? fn : uname);
        snprintf(urole, rmax, "%s", (const char *)sqlite3_column_text(stmt, 3));
        status = 200;
    } else {
        *err_msg = "Sai tên đăng nhập hoặc mật khẩu!";
    }
    sqlite3_finalize(stmt);
    cJSON_Delete(root);
    return status;
}

static cJSON *core_query_questions(sqlite3 *db, const char *diff, const char *cat, const char *search) {
    char pattern[160];
    snprintf(pattern, sizeof(pattern), "%%%s%%", search ? search : "");
    const char *sql =
        "SELECT id, content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, explanation "
        "FROM questions WHERE (? = 'all' OR difficulty = ?) AND (? = 'all' OR category = ?) AND (? = '' OR content LIKE ?) ORDER BY id DESC;";
    cJSON *arr = cJSON_CreateArray();
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, diff, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, diff, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, cat, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 4, cat, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 5, search ? search : "", -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 6, pattern, -1, SQLITE_STATIC);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            cJSON *q = cJSON_CreateObject();
            cJSON_AddNumberToObject(q, "id", sqlite3_column_int(stmt, 0));
            cJSON_AddStringToObject(q, "content", (const char *)sqlite3_column_text(stmt, 1));
            cJSON_AddStringToObject(q, "option_a", (const char *)sqlite3_column_text(stmt, 2));
            cJSON_AddStringToObject(q, "option_b", (const char *)sqlite3_column_text(stmt, 3));
            cJSON_AddStringToObject(q, "option_c", (const char *)sqlite3_column_text(stmt, 4));
            cJSON_AddStringToObject(q, "option_d", (const char *)sqlite3_column_text(stmt, 5));
            cJSON_AddStringToObject(q, "correct_answer", (const char *)sqlite3_column_text(stmt, 6));
            cJSON_AddStringToObject(q, "difficulty", (const char *)sqlite3_column_text(stmt, 7));
            cJSON_AddStringToObject(q, "category", (const char *)sqlite3_column_text(stmt, 8));
            const char *expl = (const char *)sqlite3_column_text(stmt, 9);
            cJSON_AddStringToObject(q, "explanation", expl ? expl : "");
            cJSON_AddItemToArray(arr, q);
        }
        sqlite3_finalize(stmt);
    }
    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "total", cJSON_GetArraySize(arr));
    cJSON_AddItemToObject(res, "questions", arr);
    return res;
}

static int core_insert_question(sqlite3 *db, cJSON *root, int *new_id, const char **err_msg) {
    const char *content = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "content"));
    const char *opt_a = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "option_a"));
    const char *opt_b = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "option_b"));
    const char *opt_c = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "option_c"));
    const char *opt_d = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "option_d"));
    const char *correct = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "correct_answer"));
    const char *diff = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "difficulty"));
    const char *cat = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "category"));
    const char *expl = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "explanation"));

    if (!content || !opt_a || !opt_b || !opt_c || !opt_d || !correct || !diff || !cat) {
        *err_msg = "Thiếu thông tin câu hỏi hoặc đáp án!";
        return 400;
    }

    char upper_corr[4] = {(char)toupper((unsigned char)correct[0]), '\0'};
    const char *p[9] = {content, opt_a, opt_b, opt_c, opt_d, upper_corr, diff, cat, expl ? expl : ""};
    const char *sql = "INSERT INTO questions (content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, explanation) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);";
    if (sql_exec_params(db, sql, p, 9, 0, 0) == SQLITE_DONE) {
        if (new_id) *new_id = (int)sqlite3_last_insert_rowid(db);
        return 200;
    }
    *err_msg = "Không thể lưu câu hỏi vào CSDL!";
    return 500;
}

static cJSON *core_get_categories(sqlite3 *db) {
    cJSON *arr = cJSON_CreateArray();
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, "SELECT DISTINCT category FROM questions ORDER BY category ASC;", -1, &stmt, NULL) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *c = (const char *)sqlite3_column_text(stmt, 0);
            if (c) cJSON_AddItemToArray(arr, cJSON_CreateString(c));
        }
        sqlite3_finalize(stmt);
    }
    cJSON *res = cJSON_CreateObject();
    cJSON_AddItemToObject(res, "categories", arr);
    return res;
}

/* ================= CÁC LỆNH GIAO THỨC DÒNG TCP (THÀNH VIÊN 1) ================= */

void handle_register(sqlite3 *db, ClientSession *client, const char *payload) {
    const char *err = NULL;
    cJSON *u = NULL;
    if (core_register_user(db, payload, &u, &err) == 200) {
        cJSON *un = cJSON_GetObjectItemCaseSensitive(u, "username");
        send_line(client->sock_fd, "REGISTER_OK", "{\"message\":\"Dang ky thanh cong! Hay dang nhap.\"}");
        printf("[LOG][%s:%d] REGISTER: %s\n", client->ip_addr, client->port, un ? un->valuestring : "");
        cJSON_Delete(u);
    } else {
        char buf[256];
        snprintf(buf, sizeof(buf), "{\"message\":\"%s\"}", err ? err : "Loi dang ky");
        send_line(client->sock_fd, "REGISTER_ERR", buf);
    }
}

void handle_login(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload) {
    int uid = -1;
    char uname[MAX_USERNAME], fname[128], urole[MAX_ROLE];
    const char *err = NULL;

    if (core_authenticate_user(db, payload, &uid, uname, sizeof(uname), fname, sizeof(fname), urole, sizeof(urole), &err) != 200) {
        char buf[256];
        snprintf(buf, sizeof(buf), "{\"message\":\"%s\"}", err ? err : "Dang nhap that bai");
        send_line(client->sock_fd, "LOGIN_ERR", buf);
        return;
    }

    // Ngắt kết nối cũ nếu tài khoản này đang online ở socket khác
    for (int i = 0; i < max_clients; i++) {
        if (all_clients[i].sock_fd != -1 && all_clients[i].sock_fd != client->sock_fd &&
            all_clients[i].is_logged_in && strcmp(all_clients[i].username, uname) == 0) {
            send_line(all_clients[i].sock_fd, "FORCE_LOGOUT", "{\"message\":\"Tai khoan da dang nhap tu thiet bi khac!\"}");
            close(all_clients[i].sock_fd);
            init_client_session(&all_clients[i]);
        }
    }

    client->is_logged_in = 1;
    client->user_id = uid;
    snprintf(client->username, sizeof(client->username), "%s", uname);
    snprintf(client->role, sizeof(client->role), "%s", urole);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddStringToObject(res, "username", client->username);
    cJSON_AddStringToObject(res, "role", client->role);
    cJSON_AddStringToObject(res, "ip", client->ip_addr);
    cJSON_AddNumberToObject(res, "port", client->port);

    char *s = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "LOGIN_OK", s);
    printf("[LOG][%s:%d] LOGIN (%s): %s\n", client->ip_addr, client->port, client->role, client->username);
    free(s);
    cJSON_Delete(res);
}

void handle_get_questions(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) { send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}"); return; }
    if (strcmp(client->role, "teacher") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Sinh vien khong duoc phep xem ngan hang de thi!\"}");
        return;
    }
    cJSON *root = cJSON_Parse(payload);
    const char *diff = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "difficulty")) : NULL;
    const char *cat = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "category")) : NULL;
    cJSON *res = core_query_questions(db, (diff && *diff) ? diff : "all", (cat && *cat) ? cat : "all", "");
    char *s = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "QUESTIONS_LIST", s);
    free(s);
    cJSON_Delete(res);
    if (root) cJSON_Delete(root);
}

void handle_add_question(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) { send_line(client->sock_fd, "ERROR", "{\"message\":\"Chua dang nhap!\"}"); return; }
    if (strcmp(client->role, "teacher") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Giang vien moi co quyen them cau hoi!\"}");
        return;
    }
    cJSON *root = cJSON_Parse(payload);
    if (!root) { send_line(client->sock_fd, "ERROR", "{\"message\":\"JSON khong hop le\"}"); return; }
    const char *err = NULL;
    int qid = 0;
    if (core_insert_question(db, root, &qid, &err) == 200) {
        send_line(client->sock_fd, "ADD_QUESTION_OK", "{\"message\":\"Da them cau hoi moi vao CSDL!\"}");
        printf("[LOG][%s:%d] ADD_QUESTION: OK (id=%d)\n", client->ip_addr, client->port, qid);
    } else {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Thieu thong tin hoac loi CSDL\"}");
    }
    cJSON_Delete(root);
}

void handle_get_categories(sqlite3 *db, ClientSession *client) {
    cJSON *res = core_get_categories(db);
    char *s = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "CATEGORIES_LIST", s);
    free(s);
    cJSON_Delete(res);
}

void handle_get_students_list(sqlite3 *db, ClientSession *client) {
    if (!client->is_logged_in) { send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}"); return; }
    cJSON *arr = cJSON_CreateArray();
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, "SELECT id, username, full_name FROM users WHERE role = 'student' ORDER BY username ASC;", -1, &stmt, NULL) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            cJSON *u = cJSON_CreateObject();
            cJSON_AddNumberToObject(u, "id", sqlite3_column_int(stmt, 0));
            cJSON_AddStringToObject(u, "username", (const char *)sqlite3_column_text(stmt, 1));
            const char *fn = (const char *)sqlite3_column_text(stmt, 2);
            cJSON_AddStringToObject(u, "full_name", fn ? fn : "");
            cJSON_AddItemToArray(arr, u);
        }
        sqlite3_finalize(stmt);
    }
    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "total", cJSON_GetArraySize(arr));
    cJSON_AddItemToObject(res, "students", arr);
    char *s = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "STUDENTS_LIST", s);
    free(s);
    cJSON_Delete(res);
}

/* ================= CÁC API HTTP REST (AUTH, NGÂN HÀNG ĐỀ, ADMIN & CSDL) ================= */

void api_auth_login(int fd, const char *body) {
    int uid = -1;
    char uname[MAX_USERNAME], fname[128], urole[MAX_ROLE];
    const char *err = NULL;
    int st = core_authenticate_user(g_db, body, &uid, uname, sizeof(uname), fname, sizeof(fname), urole, sizeof(urole), &err);
    if (st != 200) { http_send_error(fd, st, err); return; }

    cJSON *res = cJSON_CreateObject();
    cJSON_AddBoolToObject(res, "success", 1);
    cJSON *u = cJSON_CreateObject();
    cJSON_AddNumberToObject(u, "id", uid);
    cJSON_AddStringToObject(u, "username", uname);
    cJSON_AddStringToObject(u, "full_name", fname);
    cJSON_AddStringToObject(u, "role", urole);
    cJSON_AddItemToObject(res, "user", u);
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

void api_auth_register(int fd, const char *body) {
    cJSON *u = NULL;
    const char *err = NULL;
    int st = core_register_user(g_db, body, &u, &err);
    if (st != 200) { http_send_error(fd, st, err); return; }

    cJSON *res = cJSON_CreateObject();
    cJSON_AddBoolToObject(res, "success", 1);
    cJSON_AddStringToObject(res, "message", "Đăng ký tài khoản Sinh viên thành công!");
    cJSON_AddItemToObject(res, "user", u);
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

void api_get_categories(int fd) {
    cJSON *res = core_get_categories(g_db);
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

void api_get_questions(int fd, const char *query, const char *headers) {
    if (!verify_role_access(fd, headers, NULL, "teacher",
        "Sinh viên không có quyền xem ngân hàng đề thi! Chức năng này chỉ dành cho Giảng viên.")) return;

    char diff[32] = "all", cat[128] = "all", search[128] = "";
    get_query_param(query, "difficulty", diff, sizeof(diff));
    get_query_param(query, "category", cat, sizeof(cat));
    get_query_param(query, "search", search, sizeof(search));
    cJSON *res = core_query_questions(g_db, *diff ? diff : "all", *cat ? cat : "all", search);
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

void api_add_question(int fd, const char *headers, const char *body) {
    cJSON *root = cJSON_Parse(body);
    if (!verify_role_access(fd, headers, root, "teacher",
        "Chỉ Giảng viên mới có quyền thêm câu hỏi vào ngân hàng đề thi!")) {
        if (root) cJSON_Delete(root);
        return;
    }
    if (!root) { http_send_error(fd, 400, "JSON không hợp lệ!"); return; }

    int new_id = 0;
    const char *err = NULL;
    int st = core_insert_question(g_db, root, &new_id, &err);
    cJSON_Delete(root);
    if (st == 200) send_json_ok(fd, "Đã thêm câu hỏi mới vào ngân hàng đề!", NULL, NULL, "question_id", new_id);
    else http_send_error(fd, st, err);
}

void api_delete_question(int fd, int q_id, const char *headers) {
    if (!verify_role_access(fd, headers, NULL, "teacher", "Chỉ Giảng viên mới có quyền xóa câu hỏi!")) return;
    sql_exec_params(g_db, "DELETE FROM questions WHERE id = ?;", NULL, 0, 1, q_id);
    send_json_ok(fd, "Đã xóa câu hỏi khỏi ngân hàng đề!", NULL, NULL, NULL, 0);
}

/* ================= QUẢN TRỊ ADMIN: PHÂN QUYỀN & KHÔI PHỤC CSDL ================= */

// Hàm dùng chung sao chép toàn bộ trang CSDL qua SQLite Online Backup API
static int run_sqlite_backup(sqlite3 *dest_db, sqlite3 *src_db) {
    sqlite3_backup *pBackup = sqlite3_backup_init(dest_db, "main", src_db, "main");
    if (!pBackup) return -1;
    sqlite3_backup_step(pBackup, -1);
    sqlite3_backup_finish(pBackup);
    return (sqlite3_errcode(dest_db) == SQLITE_OK) ? 0 : -1;
}

static int db_create_backup_file(char *out_filename, size_t max_len) {
    mkdir("backups", 0755);
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    char fname[256], full_path[512];
    snprintf(fname, sizeof(fname), "quiz_backup_%04d%02d%02d_%02d%02d%02d.db",
             t->tm_year + 1900, t->tm_mon + 1, t->tm_mday, t->tm_hour, t->tm_min, t->tm_sec);
    snprintf(full_path, sizeof(full_path), "backups/%s", fname);

    sqlite3 *dest_db = NULL;
    if (sqlite3_open(full_path, &dest_db) != SQLITE_OK) return -1;
    int rc = run_sqlite_backup(dest_db, g_db);
    sqlite3_close(dest_db);
    if (rc == 0 && out_filename && max_len > 0) snprintf(out_filename, max_len, "%s", fname);
    return rc;
}

static int db_restore_from_backup_file(const char *backup_filename) {
    if (!backup_filename || !*backup_filename || strstr(backup_filename, "..")) return -1;
    char full_path[512];
    snprintf(full_path, sizeof(full_path), "backups/%s", backup_filename);
    struct stat st;
    if (stat(full_path, &st) != 0) return -1;

    sqlite3 *src_db = NULL;
    if (sqlite3_open(full_path, &src_db) != SQLITE_OK) return -1;
    int rc = run_sqlite_backup(g_db, src_db);
    sqlite3_close(src_db);
    if (rc == 0) { create_tables(); db_seed_defaults(); }
    return rc;
}

static int query_table_count(const char *table_name) {
    char sql[128];
    snprintf(sql, sizeof(sql), "SELECT COUNT(*) FROM %s;", table_name);
    sqlite3_stmt *stmt = NULL;
    int cnt = 0;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) cnt = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
    }
    return cnt;
}

void api_admin_list_users(int fd, const char *headers) {
    if (!verify_admin_access(fd, headers, NULL)) return;
    const char *sql =
        "SELECT u.id, u.username, u.full_name, u.role, u.created_at, "
        "       (SELECT COUNT(*) FROM exam_history h WHERE h.user_name = u.username) "
        "FROM users u ORDER BY CASE u.role WHEN 'admin' THEN 1 WHEN 'teacher' THEN 2 ELSE 3 END, u.id ASC;";
    cJSON *arr = cJSON_CreateArray();
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            cJSON *u = cJSON_CreateObject();
            cJSON_AddNumberToObject(u, "id", sqlite3_column_int(stmt, 0));
            const char *un = (const char *)sqlite3_column_text(stmt, 1);
            const char *fn = (const char *)sqlite3_column_text(stmt, 2);
            cJSON_AddStringToObject(u, "username", un);
            cJSON_AddStringToObject(u, "full_name", (fn && *fn) ? fn : un);
            cJSON_AddStringToObject(u, "role", (const char *)sqlite3_column_text(stmt, 3));
            cJSON_AddStringToObject(u, "created_at", (const char *)sqlite3_column_text(stmt, 4));
            cJSON_AddNumberToObject(u, "exam_count", sqlite3_column_int(stmt, 5));
            cJSON_AddItemToArray(arr, u);
        }
        sqlite3_finalize(stmt);
    }
    cJSON *res = cJSON_CreateObject();
    cJSON_AddItemToObject(res, "users", arr);
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

// Chặn hạ quyền hoặc xóa tài khoản admin gốc
static int is_root_admin_id(int user_id) {
    int is_root = 0;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, "SELECT username FROM users WHERE id = ?;", -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, user_id);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *uname = (const char *)sqlite3_column_text(stmt, 0);
            if (uname && strcmp(uname, "admin") == 0) is_root = 1;
        }
        sqlite3_finalize(stmt);
    }
    return is_root;
}

void api_admin_update_role(int fd, const char *headers, const char *body) {
    cJSON *root = cJSON_Parse(body);
    if (!verify_admin_access(fd, headers, root)) { if (root) cJSON_Delete(root); return; }
    if (!root) { http_send_error(fd, 400, "JSON không hợp lệ!"); return; }

    cJSON *j_uid = cJSON_GetObjectItemCaseSensitive(root, "user_id");
    const char *new_role = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "role"));
    if (!cJSON_IsNumber(j_uid) || !new_role ||
        (strcmp(new_role, "student") != 0 && strcmp(new_role, "teacher") != 0 && strcmp(new_role, "admin") != 0)) {
        cJSON_Delete(root);
        http_send_error(fd, 400, "Vai trò không hợp lệ!");
        return;
    }

    int target_id = j_uid->valueint;
    if (strcmp(new_role, "admin") != 0 && is_root_admin_id(target_id)) {
        cJSON_Delete(root);
        http_send_error(fd, 400, "Không thể hạ quyền của tài khoản Quản trị viên gốc (admin)!");
        return;
    }
    const char *p[1] = {new_role};
    sql_exec_params(g_db, "UPDATE users SET role = ? WHERE id = ?;", p, 1, 1, target_id);
    cJSON_Delete(root);
    send_json_ok(fd, "Đã cập nhật phân quyền tài khoản thành công!", NULL, NULL, NULL, 0);
}

void api_admin_create_user(int fd, const char *headers, const char *body) {
    cJSON *root = cJSON_Parse(body);
    if (!verify_admin_access(fd, headers, root)) { if (root) cJSON_Delete(root); return; }
    if (!root) { http_send_error(fd, 400, "JSON không hợp lệ!"); return; }

    const char *username = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "username"));
    const char *password = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "password"));
    const char *full_name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "full_name"));
    const char *role = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "role"));

    if (!username || !password || strlen(username) < 2 || strlen(password) < 3) {
        cJSON_Delete(root);
        http_send_error(fd, 400, "Username >= 2 ký tự, Password >= 3 ký tự!");
        return;
    }
    if (!role || (strcmp(role, "student") && strcmp(role, "teacher") && strcmp(role, "admin"))) role = "student";
    const char *p[4] = {username, password, (full_name && *full_name) ? full_name : username, role};
    int rc = sql_exec_params(g_db, "INSERT INTO users (username, password_hash, full_name, role) VALUES (?, ?, ?, ?);", p, 4, 0, 0);
    cJSON_Delete(root);

    if (rc == SQLITE_DONE) send_json_ok(fd, "Đã tạo tài khoản mới và phân quyền thành công!", NULL, NULL, NULL, 0);
    else http_send_error(fd, 400, "Tên đăng nhập đã tồn tại!");
}

void api_admin_delete_user(int fd, int user_id, const char *headers) {
    if (!verify_admin_access(fd, headers, NULL)) return;
    if (is_root_admin_id(user_id)) {
        http_send_error(fd, 400, "Không thể xóa tài khoản Quản trị viên gốc (admin)!");
        return;
    }
    sql_exec_params(g_db, "DELETE FROM users WHERE id = ?;", NULL, 0, 1, user_id);
    send_json_ok(fd, "Đã xóa tài khoản người dùng!", NULL, NULL, NULL, 0);
}

void api_admin_db_status(int fd, const char *headers) {
    if (!verify_admin_access(fd, headers, NULL)) return;
    struct stat st;
    cJSON *res = cJSON_CreateObject();
    cJSON_AddStringToObject(res, "db_path", g_db_path);
    cJSON_AddNumberToObject(res, "db_size_bytes", (stat(g_db_path, &st) == 0) ? (double)st.st_size : 0);
    cJSON_AddNumberToObject(res, "users_count", query_table_count("users"));
    cJSON_AddNumberToObject(res, "questions_count", query_table_count("questions"));
    cJSON_AddNumberToObject(res, "rooms_count", query_table_count("exam_rooms"));
    cJSON_AddNumberToObject(res, "history_count", query_table_count("exam_history"));

    cJSON *backups = cJSON_CreateArray();
    DIR *d = opendir("backups");
    if (d) {
        struct dirent *dir;
        while ((dir = readdir(d)) != NULL) {
            if (strstr(dir->d_name, ".db")) {
                char bpath[512], tbuf[64];
                snprintf(bpath, sizeof(bpath), "backups/%s", dir->d_name);
                struct stat bst;
                if (stat(bpath, &bst) == 0) {
                    cJSON *bitem = cJSON_CreateObject();
                    cJSON_AddStringToObject(bitem, "filename", dir->d_name);
                    cJSON_AddNumberToObject(bitem, "size_bytes", (double)bst.st_size);
                    strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M:%S", localtime(&bst.st_mtime));
                    cJSON_AddStringToObject(bitem, "created_at", tbuf);
                    cJSON_AddItemToArray(backups, bitem);
                }
            }
        }
        closedir(d);
    }
    cJSON_AddItemToObject(res, "backups", backups);
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

void api_admin_db_backup(int fd, const char *headers) {
    if (!verify_admin_access(fd, headers, NULL)) return;
    char fname[256] = "", msg[320];
    if (db_create_backup_file(fname, sizeof(fname)) == 0) {
        snprintf(msg, sizeof(msg), "Đã sao lưu CSDL thành công vào tệp: %s", fname);
        send_json_ok(fd, msg, "filename", fname, NULL, 0);
    } else {
        http_send_error(fd, 500, "Lỗi khi tạo bản sao lưu cơ sở dữ liệu!");
    }
}

void api_admin_db_restore(int fd, const char *headers, const char *body) {
    cJSON *root = cJSON_Parse(body);
    if (!verify_admin_access(fd, headers, root)) { if (root) cJSON_Delete(root); return; }
    const char *filename = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "filename")) : NULL;
    if (!filename || !*filename) {
        if (root) cJSON_Delete(root);
        http_send_error(fd, 400, "Vui lòng chọn tệp bản sao lưu (.db) để khôi phục!");
        return;
    }
    char msg[320];
    if (db_restore_from_backup_file(filename) == 0) {
        // Hook TV2: nap lai danh sach phong sau khi khoi phuc CSDL
        snprintf(msg, sizeof(msg), "Đã khôi phục CSDL thành công từ bản sao lưu '%s'!", filename);
        send_json_ok(fd, msg, NULL, NULL, NULL, 0);
    } else {
        http_send_error(fd, 500, "Không thể khôi phục CSDL từ tệp sao lưu đã chọn!");
    }
    if (root) cJSON_Delete(root);
}

void api_admin_db_reset(int fd, const char *headers) {
    if (!verify_admin_access(fd, headers, NULL)) return;
    char safety_bak[256] = "", msg[380];
    db_create_backup_file(safety_bak, sizeof(safety_bak));

    sqlite3_exec(g_db,
        "PRAGMA foreign_keys = OFF; DROP TABLE IF EXISTS room_participants; DROP TABLE IF EXISTS exam_rooms; "
        "DROP TABLE IF EXISTS exam_history; DROP TABLE IF EXISTS questions; DROP TABLE IF EXISTS users; PRAGMA foreign_keys = ON;",
        NULL, NULL, NULL);
    create_tables();
    db_seed_defaults();
    // Hook TV2: lam moi bo nho phong sau khi reset CSDL

    snprintf(msg, sizeof(msg), "Đã khôi phục CSDL về mặc định! Bản sao lưu tự động trước khi reset: %s", safety_bak);
    send_json_ok(fd, msg, "safety_backup", safety_bak, NULL, 0);
}
