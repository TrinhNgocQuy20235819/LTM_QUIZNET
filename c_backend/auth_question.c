/* [TV1] auth_question.c - CSDL SQLite, xác thực, ngân hàng đề (GV) & quản trị Admin */
#include "auth_question.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <time.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>

sqlite3 *g_db = NULL;
char g_db_path[512] = "quiz_system.db";

typedef struct {
    const char *content;
    const char *opt_a;
    const char *opt_b;
    const char *opt_c;
    const char *opt_d;
    const char *correct;
    const char *difficulty;
    const char *category;
    const char *explanation;
} SeedQuestion;

static const SeedQuestion SEED_QUESTIONS[] = {
    /* ===== DỄ (EASY) ===== */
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
    /* ===== TRUNG BÌNH (MEDIUM) ===== */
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
    /* ===== KHÓ (HARD) ===== */
    {"Trong quá trình đóng kết nối TCP (4-way termination), trạng thái TIME_WAIT ở bên chủ động đóng nhằm mục đích gì?", "Đợi server khởi động lại", "Đảm bảo gói tin ACK cuối cùng đến đích và ngăn các gói tin cũ gây nhầm lẫn cho kết nối mới", "Giải phóng ngay bộ nhớ RAM", "Mã hóa lại dữ liệu trước khi ngắt", "B", "hard", "Lập trình Socket & TCP", "TIME_WAIT kéo dài 2*MSL để đảm bảo ACK cuối đến được phía kia và triệt tiêu các gói tin trễ trên mạng."},
    {"Thuật toán điều khiển tắc nghẽn (Congestion Control) cổ điển của TCP gồm các giai đoạn nào theo trình tự?", "Fast Retransmit -> Slow Start -> Stop and Wait", "Slow Start -> Congestion Avoidance -> Fast Retransmit / Fast Recovery", "Round Robin -> Priority Queue -> Token Bucket", "Selective Repeat -> Go-Back-N -> Stop", "B", "hard", "Giao thức Mạng", "TCP bắt đầu từ Slow Start, chuyển sang Congestion Avoidance khi đạt ssthresh và Fast Recovery khi nhận 3 DUP ACK."},
    {"Trong lập trình Socket, hiện tượng 'TCP Segmentation / Packet Framing' (hoặc Sticky Packets) có nghĩa là gì?", "Các gói tin TCP luôn có kích thước cố định 512 bytes", "TCP là byte stream không có ranh giới tin nhắn, dữ liệu của 2 lệnh send() có thể dính vào nhau hoặc bị phân mảnh trong 1 lệnh recv()", "Gói tin TCP bị kẹt ở card mạng", "Giao thức TCP tự động chèn '\\n' vào cuối mỗi frame", "B", "hard", "Lập trình Socket", "Vì TCP là giao thức truyền dòng byte liên tục, ứng dụng phải tự định nghĩa delimiter hoặc length-prefix để tách gói."},
    {"Tùy chọn Socket 'SO_REUSEADDR' thường được đặt trước hàm bind() nhằm giải quyết vấn đề gì?", "Tự động phân phát địa chỉ IP qua DHCP", "Cho phép bind lại ngay vào cổng vừa đóng dù socket cũ còn ở trạng thái TIME_WAIT ('Address already in use')", "Tăng tốc độ truyền tải lên gấp đôi", "Cho phép hai server khác nhau cùng nhận dữ liệu trên 1 port", "B", "hard", "Lập trình Socket", "Khi restart server, cổng có thể vẫn ở trạng thái TIME_WAIT. SO_REUSEADDR cho phép tái sử dụng cổng này ngay lập tức."},
    {"Mạng 172.16.0.0/16 được chia thành các mạng con có kích thước /22. Có tối đa bao nhiêu mạng con và mỗi mạng con có bao nhiêu host khả dụng?", "64 mạng con, mỗi mạng 1022 host khả dụng", "32 mạng con, mỗi mạng 2046 host khả dụng", "128 mạng con, mỗi mạng 510 host khả dụng", "16 mạng con, mỗi mạng 4094 host khả dụng", "A", "hard", "Địa chỉ IP & Subnetting", "Số bit mượn: 22 - 16 = 6 bit -> 64 mạng con. Số bit host: 32 - 22 = 10 bit -> 2^10 - 2 = 1022 host."},
    {"Giao thức BGP (Border Gateway Protocol) dùng trong định tuyến Internet liên vùng thuộc loại giao thức nào?", "Link-State Routing Protocol", "Distance-Vector Routing Protocol thuần túy", "Path-Vector Routing Protocol", "Interior Gateway Protocol", "C", "hard", "Định tuyến Mạng", "BGP là giao thức Path-Vector, lưu giữ đường dẫn các AS (AS-Path) để ngăn ngừa vòng lặp định tuyến."},
    {"Trong lập trình mạng đa luồng, mô hình 'Thread Pool' mang lại ưu điểm vượt trội nào so với 'Thread-per-connection'?", "Không cần sử dụng bộ đệm mạng", "Hạn chế chi phí tạo/hủy thread liên tục và giới hạn số lượng luồng tối đa để tránh cạn kiệt tài nguyên", "Tự động chuyển đổi TCP sang UDP", "Không cần đồng bộ hóa dữ liệu dùng chung", "B", "hard", "Kiến trúc Server Mạng", "Thread Pool duy trì số lượng worker ổn định, tránh quá tải context-switch và cạn kiệt bộ nhớ stack."},
    {"Tấn công SYN Flood khai thác điểm yếu nào trong giao thức TCP?", "Lỗ hổng tràn bộ đệm trong hàm send()", "Hàng đợi nửa mở (Half-open / SYN queue) của server bị lấp đầy do kẻ tấn công gửi liên tục SYN mà không gửi lại ACK", "Giải mã khóa bí mật SSL/TLS", "Giả mạo bảng định tuyến ARP", "B", "hard", "An toàn Mạng", "Kẻ tấn công gửi hàng loạt gói SYN giả mạo làm đầy SYN queue khiến server không thể tiếp nhận kết nối hợp lệ."}
};

// Tạo cấu trúc 6 bảng SQLite nếu chưa tồn tại và nâng cấp cột mới
static void create_tables(void) {
    const char *schema_sql =
        "PRAGMA foreign_keys = ON;"
        "CREATE TABLE IF NOT EXISTS users ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  username TEXT UNIQUE NOT NULL,"
        "  password_hash TEXT NOT NULL,"
        "  full_name TEXT DEFAULT '',"
        "  role TEXT NOT NULL DEFAULT 'student',"
        "  created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
        ");"
        "CREATE TABLE IF NOT EXISTS questions ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  content TEXT NOT NULL,"
        "  option_a TEXT NOT NULL,"
        "  option_b TEXT NOT NULL,"
        "  option_c TEXT NOT NULL,"
        "  option_d TEXT NOT NULL,"
        "  correct_answer TEXT NOT NULL,"
        "  difficulty TEXT NOT NULL,"
        "  category TEXT NOT NULL,"
        "  explanation TEXT,"
        "  created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
        ");"
        "CREATE TABLE IF NOT EXISTS exam_rooms ("
        "  room_code TEXT PRIMARY KEY,"
        "  room_name TEXT NOT NULL,"
        "  host_name TEXT NOT NULL,"
        "  duration_minutes INTEGER NOT NULL,"
        "  num_questions INTEGER NOT NULL,"
        "  easy_count INTEGER DEFAULT 0,"
        "  medium_count INTEGER DEFAULT 0,"
        "  hard_count INTEGER DEFAULT 0,"
        "  status TEXT NOT NULL DEFAULT 'waiting',"
        "  question_ids_json TEXT,"
        "  created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
        "  started_at TIMESTAMP,"
        "  ended_at TIMESTAMP"
        ");"
        "CREATE TABLE IF NOT EXISTS room_participants ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  room_code TEXT NOT NULL,"
        "  user_name TEXT NOT NULL,"
        "  joined_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
        "  submitted_at TIMESTAMP,"
        "  is_submitted BOOLEAN DEFAULT 0,"
        "  score REAL DEFAULT 0,"
        "  correct_count INTEGER DEFAULT 0,"
        "  total_questions INTEGER DEFAULT 0,"
        "  answers_json TEXT,"
        "  assigned_questions_json TEXT,"
        "  FOREIGN KEY (room_code) REFERENCES exam_rooms(room_code) ON DELETE CASCADE,"
        "  UNIQUE(room_code, user_name)"
        ");"
        "CREATE TABLE IF NOT EXISTS exam_history ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  user_name TEXT NOT NULL,"
        "  exam_type TEXT NOT NULL,"
        "  room_code TEXT,"
        "  title TEXT NOT NULL,"
        "  total_questions INTEGER NOT NULL,"
        "  correct_count INTEGER NOT NULL,"
        "  score REAL NOT NULL,"
        "  duration_seconds INTEGER NOT NULL,"
        "  completed_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
        "  details_json TEXT"
        ");"
        "CREATE TABLE IF NOT EXISTS activity_logs ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  client_ip TEXT,"
        "  client_port INTEGER,"
        "  sock_fd INTEGER,"
        "  username TEXT,"
        "  command TEXT,"
        "  detail TEXT,"
        "  created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP"
        ");";

    char *errmsg = NULL;
    if (sqlite3_exec(g_db, schema_sql, NULL, NULL, &errmsg) != SQLITE_OK) {
        sqlite3_free(errmsg);
    }
    sqlite3_exec(g_db, "ALTER TABLE users ADD COLUMN full_name TEXT DEFAULT '';", NULL, NULL, NULL);
    sqlite3_exec(g_db, "ALTER TABLE room_participants ADD COLUMN assigned_questions_json TEXT;", NULL, NULL, NULL);
}

int db_init(const char *db_path) {
    if (db_path && strlen(db_path) > 0) {
        snprintf(g_db_path, sizeof(g_db_path), "%s", db_path);
    }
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
    if (g_db) {
        sqlite3_close(g_db);
        g_db = NULL;
    }
}

static void insert_default_user(const char *username, const char *password, const char *full_name, const char *role) {
    const char *sql = "INSERT OR IGNORE INTO users (username, password_hash, full_name, role) VALUES (?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, username, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, password, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, full_name, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 4, role, -1, SQLITE_STATIC);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
}

// Nạp sẵn tài khoản mặc định cho 3 vai trò và 30 câu hỏi mẫu nếu kho đang rỗng
void db_seed_defaults(void) {
    insert_default_user("admin", "admin123", "Quản trị viên Hệ thống", "admin");
    insert_default_user("giangvien", "gv123", "GV. Nguyễn Văn A", "teacher");
    insert_default_user("giangvien2", "gv123", "GV. Trần Thị B", "teacher");
    insert_default_user("sinhvien1", "sv123", "SV. Lê Hoàng Nam", "student");
    insert_default_user("sinhvien2", "sv123", "SV. Phạm Minh Tuấn", "student");
    insert_default_user("sinhvien3", "sv123", "SV. Vũ Thu Hà", "student");

    sqlite3_stmt *stmt = NULL;
    int count = 0;
    if (sqlite3_prepare_v2(g_db, "SELECT COUNT(*) FROM questions;", -1, &stmt, NULL) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            count = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }

    if (count == 0) {
        size_t total_seed = sizeof(SEED_QUESTIONS) / sizeof(SEED_QUESTIONS[0]);
        const char *ins_sql =
            "INSERT INTO questions (content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, explanation) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);";
        sqlite3_exec(g_db, "BEGIN TRANSACTION;", NULL, NULL, NULL);
        for (size_t i = 0; i < total_seed; i++) {
            if (sqlite3_prepare_v2(g_db, ins_sql, -1, &stmt, NULL) == SQLITE_OK) {
                sqlite3_bind_text(stmt, 1, SEED_QUESTIONS[i].content, -1, SQLITE_STATIC);
                sqlite3_bind_text(stmt, 2, SEED_QUESTIONS[i].opt_a, -1, SQLITE_STATIC);
                sqlite3_bind_text(stmt, 3, SEED_QUESTIONS[i].opt_b, -1, SQLITE_STATIC);
                sqlite3_bind_text(stmt, 4, SEED_QUESTIONS[i].opt_c, -1, SQLITE_STATIC);
                sqlite3_bind_text(stmt, 5, SEED_QUESTIONS[i].opt_d, -1, SQLITE_STATIC);
                sqlite3_bind_text(stmt, 6, SEED_QUESTIONS[i].correct, -1, SQLITE_STATIC);
                sqlite3_bind_text(stmt, 7, SEED_QUESTIONS[i].difficulty, -1, SQLITE_STATIC);
                sqlite3_bind_text(stmt, 8, SEED_QUESTIONS[i].category, -1, SQLITE_STATIC);
                sqlite3_bind_text(stmt, 9, SEED_QUESTIONS[i].explanation, -1, SQLITE_STATIC);
                sqlite3_step(stmt);
                sqlite3_finalize(stmt);
            }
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
        const char *sql = "SELECT role FROM users WHERE username = ?;";
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, out_user, -1, SQLITE_STATIC);
            if (sqlite3_step(stmt) == SQLITE_ROW) {
                const char *r = (const char *)sqlite3_column_text(stmt, 0);
                if (r) snprintf(out_role, role_max, "%s", r);
            }
            sqlite3_finalize(stmt);
        }
    }

    if (strlen(out_role) == 0) {
        get_http_header(headers, "X-User-Role", out_role, role_max);
    }
}

int verify_admin_access(int fd, const char *headers, cJSON *body_json) {
    char user[64], role[32];
    lookup_user_role(headers, body_json, user, sizeof(user), role, sizeof(role));
    if (strcmp(role, "admin") != 0) {
        http_send_error(fd, 403, "Truy cập bị từ chối! Chỉ Quản trị viên (Admin) mới được phép thực hiện chức năng này.");
        return 0;
    }
    return 1;
}

// Đăng ký tài khoản Sinh viên qua lệnh TCP dòng
void handle_register(sqlite3 *db, ClientSession *client, const char *payload) {
    cJSON *root = cJSON_Parse(payload);
    if (!root) {
        send_line(client->sock_fd, "REGISTER_ERR", "{\"message\":\"Dinh dang JSON khong hop le\"}");
        return;
    }

    cJSON *j_user = cJSON_GetObjectItemCaseSensitive(root, "username");
    cJSON *j_pass = cJSON_GetObjectItemCaseSensitive(root, "password");

    if (!cJSON_IsString(j_user) || !cJSON_IsString(j_pass) ||
        strlen(j_user->valuestring) < 2 || strlen(j_pass->valuestring) < 3) {
        send_line(client->sock_fd, "REGISTER_ERR", "{\"message\":\"Username >= 2 ky tu, Password >= 3 ky tu\"}");
        cJSON_Delete(root);
        return;
    }

    const char *sql = "INSERT INTO users (username, password_hash, full_name, role) VALUES (?, ?, ?, 'student');";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "REGISTER_ERR", "{\"message\":\"Loi truy van CSDL\"}");
        cJSON_Delete(root);
        return;
    }

    sqlite3_bind_text(stmt, 1, j_user->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, j_pass->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, j_user->valuestring, -1, SQLITE_STATIC);

    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    if (rc == SQLITE_DONE) {
        send_line(client->sock_fd, "REGISTER_OK", "{\"message\":\"Dang ky tai khoan Sinh vien thanh cong! Hay dang nhap.\"}");
        printf("[AUTH] Dang ky moi: %s\n", j_user->valuestring);
    } else {
        send_line(client->sock_fd, "REGISTER_ERR", "{\"message\":\"Ten dang nhap da ton tai!\"}");
    }
    cJSON_Delete(root);
}

// Đăng nhập qua TCP dòng và ngắt phiên cũ nếu tài khoản đang online ở socket khác
void handle_login(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload) {
    cJSON *root = cJSON_Parse(payload);
    if (!root) {
        send_line(client->sock_fd, "LOGIN_ERR", "{\"message\":\"JSON khong hop le\"}");
        return;
    }

    cJSON *j_user = cJSON_GetObjectItemCaseSensitive(root, "username");
    cJSON *j_pass = cJSON_GetObjectItemCaseSensitive(root, "password");

    if (!cJSON_IsString(j_user) || !cJSON_IsString(j_pass)) {
        send_line(client->sock_fd, "LOGIN_ERR", "{\"message\":\"Thieu username hoac password\"}");
        cJSON_Delete(root);
        return;
    }

    const char *sql = "SELECT id, username, role FROM users WHERE username = ? AND password_hash = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "LOGIN_ERR", "{\"message\":\"Loi truy van CSDL\"}");
        cJSON_Delete(root);
        return;
    }

    sqlite3_bind_text(stmt, 1, j_user->valuestring, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, j_pass->valuestring, -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        int uid = sqlite3_column_int(stmt, 0);
        const char *uname = (const char *)sqlite3_column_text(stmt, 1);
        const char *urole = (const char *)sqlite3_column_text(stmt, 2);

        for (int i = 0; i < max_clients; i++) {
            if (all_clients[i].sock_fd != -1 &&
                all_clients[i].sock_fd != client->sock_fd &&
                all_clients[i].is_logged_in &&
                strcmp(all_clients[i].username, uname) == 0) {
                send_line(all_clients[i].sock_fd, "FORCE_LOGOUT",
                          "{\"message\":\"Tai khoan da dang nhap tu thiet bi khac!\"}");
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

        char *res_str = cJSON_PrintUnformatted(res);
        send_line(client->sock_fd, "LOGIN_OK", res_str);
        printf("[AUTH] Dang nhap: %s (%s)\n", client->username, client->role);

        free(res_str);
        cJSON_Delete(res);
    } else {
        send_line(client->sock_fd, "LOGIN_ERR", "{\"message\":\"Sai ten dang nhap hoac mat khau!\"}");
    }

    sqlite3_finalize(stmt);
    cJSON_Delete(root);
}

void handle_get_questions(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }
    /* Phân quyền mới: Sinh viên không được xem ngân hàng đề thi */
    if (strcmp(client->role, "teacher") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Sinh vien khong duoc phep xem ngan hang de thi! Chi Giang vien moi co quyen.\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    const char *difficulty = "all";
    const char *category = "all";

    if (root) {
        cJSON *j_diff = cJSON_GetObjectItemCaseSensitive(root, "difficulty");
        cJSON *j_cat = cJSON_GetObjectItemCaseSensitive(root, "category");
        if (cJSON_IsString(j_diff) && strlen(j_diff->valuestring) > 0) difficulty = j_diff->valuestring;
        if (cJSON_IsString(j_cat) && strlen(j_cat->valuestring) > 0) category = j_cat->valuestring;
    }

    const char *sql =
        "SELECT id, content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, explanation "
        "FROM questions "
        "WHERE (? = 'all' OR difficulty = ?) AND (? = 'all' OR category = ?) "
        "ORDER BY id DESC LIMIT 100;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Loi truy van cau hoi\"}");
        if (root) cJSON_Delete(root);
        return;
    }

    sqlite3_bind_text(stmt, 1, difficulty, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, difficulty, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, category, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 4, category, -1, SQLITE_STATIC);

    cJSON *arr = cJSON_CreateArray();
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

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "total", cJSON_GetArraySize(arr));
    cJSON_AddItemToObject(res, "questions", arr);

    char *res_str = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "QUESTIONS_LIST", res_str);

    free(res_str);
    cJSON_Delete(res);
    if (root) cJSON_Delete(root);
}

void handle_add_question(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Chua dang nhap!\"}");
        return;
    }
    /* Phân quyền mới: Chỉ Giảng viên (teacher) mới có quyền tạo ngân hàng câu hỏi */
    if (strcmp(client->role, "teacher") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Giang vien moi co quyen them cau hoi vao ngan hang de!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    if (!root) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"JSON khong hop le\"}");
        return;
    }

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
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Thieu thong tin cau hoi\"}");
        cJSON_Delete(root);
        return;
    }

    const char *sql =
        "INSERT INTO questions (content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, explanation) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, content, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, opt_a, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, opt_b, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 4, opt_c, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 5, opt_d, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 6, correct, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 7, diff, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 8, cat, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 9, expl ? expl : "", -1, SQLITE_STATIC);

        if (sqlite3_step(stmt) == SQLITE_DONE) {
            send_line(client->sock_fd, "ADD_QUESTION_OK", "{\"message\":\"Da them cau hoi moi vao CSDL!\"}");
            printf("[QUESTION] Da them cau hoi chu de: %s\n", cat);
        } else {
            send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong the luu cau hoi\"}");
        }
        sqlite3_finalize(stmt);
    }
    cJSON_Delete(root);
}

void handle_get_categories(sqlite3 *db, ClientSession *client) {
    const char *sql = "SELECT DISTINCT category FROM questions ORDER BY category ASC;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Loi truy van danh muc\"}");
        return;
    }

    cJSON *arr = cJSON_CreateArray();
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const char *cat = (const char *)sqlite3_column_text(stmt, 0);
        if (cat) cJSON_AddItemToArray(arr, cJSON_CreateString(cat));
    }
    sqlite3_finalize(stmt);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddItemToObject(res, "categories", arr);
    char *res_str = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "CATEGORIES_LIST", res_str);
    free(res_str);
    cJSON_Delete(res);
}

void handle_get_students_list(sqlite3 *db, ClientSession *client) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    const char *sql = "SELECT id, username, full_name FROM users WHERE role = 'student' ORDER BY username ASC;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Loi truy van danh sach sinh vien\"}");
        return;
    }

    cJSON *arr = cJSON_CreateArray();
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        cJSON *u = cJSON_CreateObject();
        cJSON_AddNumberToObject(u, "id", sqlite3_column_int(stmt, 0));
        cJSON_AddStringToObject(u, "username", (const char *)sqlite3_column_text(stmt, 1));
        const char *fn = (const char *)sqlite3_column_text(stmt, 2);
        cJSON_AddStringToObject(u, "full_name", fn ? fn : "");
        cJSON_AddItemToArray(arr, u);
    }
    sqlite3_finalize(stmt);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "total", cJSON_GetArraySize(arr));
    cJSON_AddItemToObject(res, "students", arr);
    char *res_str = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "STUDENTS_LIST", res_str);
    free(res_str);
    cJSON_Delete(res);
}

// REST API xác thực, ngân hàng đề (chỉ Giảng viên) & quản trị Admin
void api_auth_login(int fd, const char *body) {
    cJSON *root = cJSON_Parse(body);
    if (!root) {
        http_send_error(fd, 400, "Dữ liệu JSON không hợp lệ!");
        return;
    }
    const char *username = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "username"));
    const char *password = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "password"));
    if (!username || !password || strlen(username) == 0 || strlen(password) == 0) {
        cJSON_Delete(root);
        http_send_error(fd, 400, "Vui lòng nhập đầy đủ tên đăng nhập và mật khẩu!");
        return;
    }

    const char *sql = "SELECT id, username, full_name, role FROM users WHERE username = ? AND password_hash = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        cJSON_Delete(root);
        http_send_error(fd, 500, "Lỗi truy vấn cơ sở dữ liệu!");
        return;
    }
    sqlite3_bind_text(stmt, 1, username, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, password, -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        cJSON *res = cJSON_CreateObject();
        cJSON_AddBoolToObject(res, "success", 1);
        cJSON *u = cJSON_CreateObject();
        cJSON_AddNumberToObject(u, "id", sqlite3_column_int(stmt, 0));
        cJSON_AddStringToObject(u, "username", (const char *)sqlite3_column_text(stmt, 1));
        const char *fname = (const char *)sqlite3_column_text(stmt, 2);
        cJSON_AddStringToObject(u, "full_name", (fname && strlen(fname) > 0) ? fname : (const char *)sqlite3_column_text(stmt, 1));
        cJSON_AddStringToObject(u, "role", (const char *)sqlite3_column_text(stmt, 3));
        cJSON_AddItemToObject(res, "user", u);
        http_send_json(fd, 200, res);
        cJSON_Delete(res);
    } else {
        http_send_error(fd, 401, "Sai tên đăng nhập hoặc mật khẩu!");
    }

    sqlite3_finalize(stmt);
    cJSON_Delete(root);
}

void api_auth_register(int fd, const char *body) {
    cJSON *root = cJSON_Parse(body);
    if (!root) {
        http_send_error(fd, 400, "Dữ liệu JSON không hợp lệ!");
        return;
    }
    const char *username = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "username"));
    const char *password = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "password"));
    const char *full_name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "full_name"));

    if (!username || !password || strlen(username) < 2 || strlen(password) < 3) {
        cJSON_Delete(root);
        http_send_error(fd, 400, "Tên đăng nhập phải từ 2 ký tự và mật khẩu từ 3 ký tự trở lên!");
        return;
    }

    const char *disp_name = (full_name && strlen(full_name) > 0) ? full_name : username;
    const char *sql = "INSERT INTO users (username, password_hash, full_name, role) VALUES (?, ?, ?, 'student');";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        cJSON_Delete(root);
        http_send_error(fd, 500, "Lỗi truy vấn CSDL!");
        return;
    }
    sqlite3_bind_text(stmt, 1, username, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, password, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, disp_name, -1, SQLITE_STATIC);

    int rc = sqlite3_step(stmt);
    int new_id = (int)sqlite3_last_insert_rowid(g_db);
    sqlite3_finalize(stmt);

    if (rc == SQLITE_DONE) {
        cJSON *res = cJSON_CreateObject();
        cJSON_AddBoolToObject(res, "success", 1);
        cJSON_AddStringToObject(res, "message", "Đăng ký tài khoản Sinh viên thành công!");
        cJSON *u = cJSON_CreateObject();
        cJSON_AddNumberToObject(u, "id", new_id);
        cJSON_AddStringToObject(u, "username", username);
        cJSON_AddStringToObject(u, "full_name", disp_name);
        cJSON_AddStringToObject(u, "role", "student");
        cJSON_AddItemToObject(res, "user", u);
        http_send_json(fd, 200, res);
        cJSON_Delete(res);
    } else {
        http_send_error(fd, 400, "Tên đăng nhập đã tồn tại, vui lòng chọn tên khác!");
    }
    cJSON_Delete(root);
}

void api_get_categories(int fd) {
    const char *sql = "SELECT DISTINCT category FROM questions ORDER BY category ASC;";
    sqlite3_stmt *stmt = NULL;
    cJSON *arr = cJSON_CreateArray();
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *c = (const char *)sqlite3_column_text(stmt, 0);
            if (c) cJSON_AddItemToArray(arr, cJSON_CreateString(c));
        }
        sqlite3_finalize(stmt);
    }
    cJSON *res = cJSON_CreateObject();
    cJSON_AddItemToObject(res, "categories", arr);
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

void api_get_questions(int fd, const char *query, const char *headers) {
    char user[64], role[32];
    lookup_user_role(headers, NULL, user, sizeof(user), role, sizeof(role));
    if (strcmp(role, "teacher") != 0) {
        http_send_error(fd, 403, "Sinh viên không có quyền xem ngân hàng đề thi! Chức năng này chỉ dành cho Giảng viên.");
        return;
    }

    char diff[32] = "all", cat[128] = "all", search[128] = "";
    get_query_param(query, "difficulty", diff, sizeof(diff));
    get_query_param(query, "category", cat, sizeof(cat));
    get_query_param(query, "search", search, sizeof(search));
    if (strlen(diff) == 0) strcpy(diff, "all");
    if (strlen(cat) == 0) strcpy(cat, "all");

    char search_pattern[160];
    snprintf(search_pattern, sizeof(search_pattern), "%%%s%%", search);

    const char *sql =
        "SELECT id, content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, explanation "
        "FROM questions "
        "WHERE (? = 'all' OR difficulty = ?) "
        "  AND (? = 'all' OR category = ?) "
        "  AND (? = '' OR content LIKE ?) "
        "ORDER BY id DESC;";

    sqlite3_stmt *stmt = NULL;
    cJSON *arr = cJSON_CreateArray();
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, diff, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, diff, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, cat, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 4, cat, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 5, search, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 6, search_pattern, -1, SQLITE_STATIC);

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
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

void api_add_question(int fd, const char *headers, const char *body) {
    cJSON *root = cJSON_Parse(body);
    char user[64], role[32];
    lookup_user_role(headers, root, user, sizeof(user), role, sizeof(role));
    if (strcmp(role, "teacher") != 0) {
        if (root) cJSON_Delete(root);
        http_send_error(fd, 403, "Chỉ Giảng viên mới có quyền thêm câu hỏi vào ngân hàng đề thi!");
        return;
    }
    if (!root) {
        http_send_error(fd, 400, "JSON không hợp lệ!");
        return;
    }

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
        cJSON_Delete(root);
        http_send_error(fd, 400, "Vui lòng điền đầy đủ thông tin câu hỏi và 4 đáp án!");
        return;
    }

    char upper_corr[4] = {(char)toupper((unsigned char)correct[0]), '\0'};
    const char *sql =
        "INSERT INTO questions (content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, explanation) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, content, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, opt_a, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, opt_b, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 4, opt_c, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 5, opt_d, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 6, upper_corr, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 7, diff, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 8, cat, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 9, expl ? expl : "", -1, SQLITE_STATIC);

        if (sqlite3_step(stmt) == SQLITE_DONE) {
            int new_id = (int)sqlite3_last_insert_rowid(g_db);
            sqlite3_finalize(stmt);
            cJSON *res = cJSON_CreateObject();
            cJSON_AddBoolToObject(res, "success", 1);
            cJSON_AddStringToObject(res, "message", "Đã thêm câu hỏi mới vào ngân hàng đề!");
            cJSON_AddNumberToObject(res, "question_id", new_id);
            http_send_json(fd, 200, res);
            cJSON_Delete(res);
            cJSON_Delete(root);
            return;
        }
        sqlite3_finalize(stmt);
    }
    cJSON_Delete(root);
    http_send_error(fd, 500, "Không thể lưu câu hỏi vào CSDL!");
}

void api_delete_question(int fd, int q_id, const char *headers) {
    char user[64], role[32];
    lookup_user_role(headers, NULL, user, sizeof(user), role, sizeof(role));
    if (strcmp(role, "teacher") != 0) {
        http_send_error(fd, 403, "Chỉ Giảng viên mới có quyền xóa câu hỏi!");
        return;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, "DELETE FROM questions WHERE id = ?;", -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, q_id);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
    cJSON *res = cJSON_CreateObject();
    cJSON_AddBoolToObject(res, "success", 1);
    cJSON_AddStringToObject(res, "message", "Đã xóa câu hỏi khỏi ngân hàng đề!");
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

// Sao lưu trực tuyến SQLite vào thư mục backups/ bằng sqlite3_backup_init
static int db_create_backup_file(char *out_filename, size_t max_len) {
    mkdir("backups", 0755);
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    char fname[256];
    snprintf(fname, sizeof(fname), "quiz_backup_%04d%02d%02d_%02d%02d%02d.db",
             t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
             t->tm_hour, t->tm_min, t->tm_sec);

    char full_path[512];
    snprintf(full_path, sizeof(full_path), "backups/%s", fname);

    sqlite3 *dest_db = NULL;
    if (sqlite3_open(full_path, &dest_db) != SQLITE_OK) return -1;

    sqlite3_backup *pBackup = sqlite3_backup_init(dest_db, "main", g_db, "main");
    if (!pBackup) {
        sqlite3_close(dest_db);
        return -1;
    }
    sqlite3_backup_step(pBackup, -1);
    sqlite3_backup_finish(pBackup);
    int rc = sqlite3_errcode(dest_db);
    sqlite3_close(dest_db);

    if (rc == SQLITE_OK) {
        if (out_filename && max_len > 0) {
            snprintf(out_filename, max_len, "%s", fname);
        }
        return 0;
    }
    return -1;
}

// Khôi phục toàn bộ dữ liệu từ tệp sao lưu .db trong backups/
static int db_restore_from_backup_file(const char *backup_filename) {
    if (!backup_filename || strlen(backup_filename) == 0 || strstr(backup_filename, "..") != NULL) return -1;
    char full_path[512];
    snprintf(full_path, sizeof(full_path), "backups/%s", backup_filename);

    struct stat st;
    if (stat(full_path, &st) != 0) return -1;

    sqlite3 *src_db = NULL;
    if (sqlite3_open(full_path, &src_db) != SQLITE_OK) return -1;

    sqlite3_backup *pBackup = sqlite3_backup_init(g_db, "main", src_db, "main");
    if (!pBackup) {
        sqlite3_close(src_db);
        return -1;
    }
    sqlite3_backup_step(pBackup, -1);
    sqlite3_backup_finish(pBackup);
    int rc = sqlite3_errcode(g_db);
    sqlite3_close(src_db);

    if (rc == SQLITE_OK) {
        create_tables();
        db_seed_defaults();
        return 0;
    }
    return -1;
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
        "       (SELECT COUNT(*) FROM exam_history h WHERE h.user_name = u.username) AS exam_count "
        "FROM users u ORDER BY CASE u.role WHEN 'admin' THEN 1 WHEN 'teacher' THEN 2 ELSE 3 END, u.id ASC;";
    sqlite3_stmt *stmt = NULL;
    cJSON *arr = cJSON_CreateArray();
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            cJSON *u = cJSON_CreateObject();
            cJSON_AddNumberToObject(u, "id", sqlite3_column_int(stmt, 0));
            cJSON_AddStringToObject(u, "username", (const char *)sqlite3_column_text(stmt, 1));
            const char *fn = (const char *)sqlite3_column_text(stmt, 2);
            cJSON_AddStringToObject(u, "full_name", (fn && strlen(fn) > 0) ? fn : (const char *)sqlite3_column_text(stmt, 1));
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

// Chuyển đổi phân quyền tài khoản giữa Sinh viên, Giảng viên và Admin
void api_admin_update_role(int fd, const char *headers, const char *body) {
    cJSON *root = cJSON_Parse(body);
    if (!verify_admin_access(fd, headers, root)) {
        if (root) cJSON_Delete(root);
        return;
    }
    if (!root) {
        http_send_error(fd, 400, "JSON không hợp lệ!");
        return;
    }

    cJSON *j_uid = cJSON_GetObjectItemCaseSensitive(root, "user_id");
    const char *new_role = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "role"));
    if (!cJSON_IsNumber(j_uid) || !new_role ||
        (strcmp(new_role, "student") != 0 && strcmp(new_role, "teacher") != 0 && strcmp(new_role, "admin") != 0)) {
        cJSON_Delete(root);
        http_send_error(fd, 400, "Vai trò không hợp lệ (chỉ chấp nhận 'student', 'teacher' hoặc 'admin')!");
        return;
    }

    int target_id = j_uid->valueint;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, "SELECT username FROM users WHERE id = ?;", -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, target_id);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *uname = (const char *)sqlite3_column_text(stmt, 0);
            if (uname && strcmp(uname, "admin") == 0 && strcmp(new_role, "admin") != 0) {
                sqlite3_finalize(stmt);
                cJSON_Delete(root);
                http_send_error(fd, 400, "Không thể hạ quyền của tài khoản Quản trị viên gốc (admin)!");
                return;
            }
        }
        sqlite3_finalize(stmt);
    }

    if (sqlite3_prepare_v2(g_db, "UPDATE users SET role = ? WHERE id = ?;", -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, new_role, -1, SQLITE_STATIC);
        sqlite3_bind_int(stmt, 2, target_id);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    cJSON_Delete(root);
    cJSON *res = cJSON_CreateObject();
    cJSON_AddBoolToObject(res, "success", 1);
    cJSON_AddStringToObject(res, "message", "Đã cập nhật phân quyền tài khoản thành công!");
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

void api_admin_create_user(int fd, const char *headers, const char *body) {
    cJSON *root = cJSON_Parse(body);
    if (!verify_admin_access(fd, headers, root)) {
        if (root) cJSON_Delete(root);
        return;
    }
    if (!root) {
        http_send_error(fd, 400, "JSON không hợp lệ!");
        return;
    }

    const char *username = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "username"));
    const char *password = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "password"));
    const char *full_name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "full_name"));
    const char *role = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "role"));

    if (!username || !password || strlen(username) < 2 || strlen(password) < 3) {
        cJSON_Delete(root);
        http_send_error(fd, 400, "Username >= 2 ký tự, Password >= 3 ký tự!");
        return;
    }
    if (!role || (strcmp(role, "student") != 0 && strcmp(role, "teacher") != 0 && strcmp(role, "admin") != 0)) {
        role = "student";
    }
    const char *disp = (full_name && strlen(full_name) > 0) ? full_name : username;

    sqlite3_stmt *stmt = NULL;
    const char *sql = "INSERT INTO users (username, password_hash, full_name, role) VALUES (?, ?, ?, ?);";
    int rc = SQLITE_ERROR;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, username, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, password, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, disp, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 4, role, -1, SQLITE_STATIC);
        rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
    cJSON_Delete(root);

    if (rc == SQLITE_DONE) {
        cJSON *res = cJSON_CreateObject();
        cJSON_AddBoolToObject(res, "success", 1);
        cJSON_AddStringToObject(res, "message", "Đã tạo tài khoản mới và phân quyền thành công!");
        http_send_json(fd, 200, res);
        cJSON_Delete(res);
    } else {
        http_send_error(fd, 400, "Tên đăng nhập đã tồn tại!");
    }
}

void api_admin_delete_user(int fd, int user_id, const char *headers) {
    if (!verify_admin_access(fd, headers, NULL)) return;

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, "SELECT username FROM users WHERE id = ?;", -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, user_id);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *uname = (const char *)sqlite3_column_text(stmt, 0);
            if (uname && strcmp(uname, "admin") == 0) {
                sqlite3_finalize(stmt);
                http_send_error(fd, 400, "Không thể xóa tài khoản Quản trị viên gốc (admin)!");
                return;
            }
        }
        sqlite3_finalize(stmt);
    }

    if (sqlite3_prepare_v2(g_db, "DELETE FROM users WHERE id = ?;", -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, user_id);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    cJSON *res = cJSON_CreateObject();
    cJSON_AddBoolToObject(res, "success", 1);
    cJSON_AddStringToObject(res, "message", "Đã xóa tài khoản người dùng!");
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

void api_admin_db_status(int fd, const char *headers) {
    if (!verify_admin_access(fd, headers, NULL)) return;

    cJSON *res = cJSON_CreateObject();
    struct stat st;
    long db_size = 0;
    if (stat(g_db_path, &st) == 0) db_size = (long)st.st_size;

    cJSON_AddStringToObject(res, "db_path", g_db_path);
    cJSON_AddNumberToObject(res, "db_size_bytes", (double)db_size);
    cJSON_AddNumberToObject(res, "users_count", query_table_count("users"));
    cJSON_AddNumberToObject(res, "questions_count", query_table_count("questions"));
    cJSON_AddNumberToObject(res, "rooms_count", query_table_count("exam_rooms"));
    cJSON_AddNumberToObject(res, "history_count", query_table_count("exam_history"));

    cJSON *backups = cJSON_CreateArray();
    DIR *d = opendir("backups");
    if (d) {
        struct dirent *dir;
        while ((dir = readdir(d)) != NULL) {
            if (strstr(dir->d_name, ".db") != NULL) {
                char bpath[512];
                snprintf(bpath, sizeof(bpath), "backups/%s", dir->d_name);
                struct stat bst;
                if (stat(bpath, &bst) == 0) {
                    cJSON *bitem = cJSON_CreateObject();
                    cJSON_AddStringToObject(bitem, "filename", dir->d_name);
                    cJSON_AddNumberToObject(bitem, "size_bytes", (double)bst.st_size);
                    char tbuf[64];
                    struct tm *tm_info = localtime(&bst.st_mtime);
                    strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M:%S", tm_info);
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
    char fname[256] = "";
    if (db_create_backup_file(fname, sizeof(fname)) == 0) {
        cJSON *res = cJSON_CreateObject();
        cJSON_AddBoolToObject(res, "success", 1);
        cJSON_AddStringToObject(res, "filename", fname);
        char msg[320];
        snprintf(msg, sizeof(msg), "Đã sao lưu CSDL thành công vào tệp: %s", fname);
        cJSON_AddStringToObject(res, "message", msg);
        http_send_json(fd, 200, res);
        cJSON_Delete(res);
    } else {
        http_send_error(fd, 500, "Lỗi khi tạo bản sao lưu cơ sở dữ liệu!");
    }
}

void api_admin_db_restore(int fd, const char *headers, const char *body) {
    cJSON *root = cJSON_Parse(body);
    if (!verify_admin_access(fd, headers, root)) {
        if (root) cJSON_Delete(root);
        return;
    }
    const char *filename = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "filename")) : NULL;
    if (!filename || strlen(filename) == 0) {
        if (root) cJSON_Delete(root);
        http_send_error(fd, 400, "Vui lòng chọn tệp bản sao lưu (.db) để khôi phục!");
        return;
    }

    if (db_restore_from_backup_file(filename) == 0) {
        // Khi ghep voi TV2 (room_manager.c) se goi rooms_load_from_db() va broadcast lai sanh
        cJSON *res = cJSON_CreateObject();
        cJSON_AddBoolToObject(res, "success", 1);
        char msg[320];
        snprintf(msg, sizeof(msg), "Đã khôi phục CSDL thành công từ bản sao lưu '%s'!", filename);
        cJSON_AddStringToObject(res, "message", msg);
        http_send_json(fd, 200, res);
        cJSON_Delete(res);
    } else {
        http_send_error(fd, 500, "Không thể khôi phục CSDL từ tệp sao lưu đã chọn!");
    }
    if (root) cJSON_Delete(root);
}

// Xóa toàn bộ bảng và khôi phục CSDL về dữ liệu mặc định (tạo sẵn 1 bản backup an toàn)
void api_admin_db_reset(int fd, const char *headers) {
    if (!verify_admin_access(fd, headers, NULL)) return;
    char safety_bak[256] = "";
    db_create_backup_file(safety_bak, sizeof(safety_bak));

    const char *drop_sql =
        "PRAGMA foreign_keys = OFF;"
        "DROP TABLE IF EXISTS room_participants;"
        "DROP TABLE IF EXISTS exam_rooms;"
        "DROP TABLE IF EXISTS exam_history;"
        "DROP TABLE IF EXISTS questions;"
        "DROP TABLE IF EXISTS users;"
        "PRAGMA foreign_keys = ON;";
    sqlite3_exec(g_db, drop_sql, NULL, NULL, NULL);
    create_tables();
    db_seed_defaults();
    // Khi ghep voi TV2 (room_manager.c) se goi rooms_load_from_db() va broadcast lai sanh

    cJSON *res = cJSON_CreateObject();
    cJSON_AddBoolToObject(res, "success", 1);
    cJSON_AddStringToObject(res, "safety_backup", safety_bak);
    char msg[380];
    snprintf(msg, sizeof(msg), "Đã khôi phục CSDL về trạng thái mặc định ban đầu (30 câu hỏi gốc & tài khoản chuẩn)! Bản sao lưu tự động trước khi reset: %s", safety_bak);
    cJSON_AddStringToObject(res, "message", msg);
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}
