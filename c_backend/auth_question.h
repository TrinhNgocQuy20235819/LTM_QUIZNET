/* [TV1] auth_question.h - CSDL, xác thực, ngân hàng đề (Giảng viên) & quản trị Admin */
#ifndef AUTH_QUESTION_H
#define AUTH_QUESTION_H

#include "sqlite3.h"
#include "cJSON.h"
#include "stream_io.h"

extern sqlite3 *g_db;
extern char g_db_path[512];

// Khởi tạo CSDL & dữ liệu mẫu
int db_init(const char *db_path);
void db_close(void);
void db_seed_defaults(void);

// Tra cứu vai trò người dùng trong SQLite
void lookup_user_role(const char *headers, cJSON *body_json, char *out_user, size_t user_max, char *out_role, size_t role_max);
int verify_admin_access(int fd, const char *headers, cJSON *body_json);

// Lệnh giao thức dòng TCP (CMD|JSON\n)
void handle_register(sqlite3 *db, ClientSession *client, const char *payload);
void handle_login(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload);
void handle_get_questions(sqlite3 *db, ClientSession *client, const char *payload);
void handle_add_question(sqlite3 *db, ClientSession *client, const char *payload);
void handle_get_categories(sqlite3 *db, ClientSession *client);
void handle_get_students_list(sqlite3 *db, ClientSession *client);

// API HTTP REST cho xác thực, ngân hàng câu hỏi & quản trị Admin
void api_auth_login(int fd, const char *body);
void api_auth_register(int fd, const char *body);
void api_get_categories(int fd);
void api_get_questions(int fd, const char *query, const char *headers);
void api_add_question(int fd, const char *headers, const char *body);
void api_delete_question(int fd, int q_id, const char *headers);
void api_admin_list_users(int fd, const char *headers);
void api_admin_update_role(int fd, const char *headers, const char *body);
void api_admin_create_user(int fd, const char *headers, const char *body);
void api_admin_delete_user(int fd, int user_id, const char *headers);
void api_admin_db_status(int fd, const char *headers);
void api_admin_db_backup(int fd, const char *headers);
void api_admin_db_restore(int fd, const char *headers, const char *body);
void api_admin_db_reset(int fd, const char *headers);

#endif
