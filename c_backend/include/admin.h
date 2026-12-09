#ifndef ADMIN_H
#define ADMIN_H

#include <sqlite3.h>
#include "stream_io.h"

/**
 * Lấy danh sách toàn bộ tài khoản trong hệ thống (chỉ Admin).
 * CMD: GET_ALL_USERS|{}
 */
void handle_get_all_users(sqlite3 *db, ClientSession *client);

/**
 * Thay đổi vai trò RBAC của một tài khoản giữa student, teacher và admin (chỉ Admin).
 * CMD: SET_USER_ROLE|{"username":"sinhvien1","role":"teacher"}
 */
void handle_set_user_role(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Sao lưu nóng cơ sở dữ liệu SQLite ra thư mục ../backups/ (chỉ Admin).
 * CMD: DB_BACKUP|{}
 */
void handle_db_backup(sqlite3 *db, ClientSession *client);

/**
 * Khôi phục cơ sở dữ liệu từ một file sao lưu trong ../backups/ (chỉ Admin).
 * CMD: DB_RESTORE|{"filename":"backup_1700000000.db"}
 */
void handle_db_restore(sqlite3 *db, ClientSession *client, const char *payload);

#endif