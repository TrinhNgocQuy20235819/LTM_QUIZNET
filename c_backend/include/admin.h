#ifndef ADMIN_H
#define ADMIN_H

#include <sqlite3.h>
#include "stream_io.h"

extern char g_db_path[512];

// Lấy danh sách toàn bộ tài khoản (kèm họ tên, số bài đã nộp) - chỉ Admin
void handle_get_all_users(sqlite3 *db, ClientSession *client);

// Thay đổi vai trò RBAC giữa student, teacher, admin (đá phiên online nếu đang đăng nhập) - chỉ Admin
void handle_set_user_role(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload);

// Tạo tài khoản mới với vai trò chỉ định - chỉ Admin
void handle_admin_create_user(sqlite3 *db, ClientSession *client, const char *payload);

// Xóa tài khoản (chặn xóa admin gốc hoặc chính mình, đá phiên online nếu có) - chỉ Admin
void handle_delete_user(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload);

// Trả về trạng thái CSDL, thống kê số bản ghi và danh sách tệp sao lưu trong backups/ - chỉ Admin
void handle_get_db_status(sqlite3 *db, ClientSession *client);

// Sao lưu nóng CSDL SQLite ra thư mục backups/ - chỉ Admin
void handle_db_backup(sqlite3 *db, ClientSession *client);

// Khôi phục CSDL từ tệp sao lưu trong backups/ và đồng bộ lại danh sách phòng - chỉ Admin
void handle_db_restore(sqlite3 *db, ClientSession *client, const char *payload);

// Tạo sao lưu an toàn rồi khôi phục toàn bộ CSDL về dữ liệu mẫu mặc định - chỉ Admin
void handle_db_reset(sqlite3 *db, ClientSession *client);

#endif