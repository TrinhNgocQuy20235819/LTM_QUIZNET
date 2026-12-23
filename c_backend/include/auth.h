#ifndef AUTH_H
#define AUTH_H

#include <sqlite3.h>
#include "stream_io.h"


/**
 * Đăng ký tài khoản sinh viên mới kèm hồ sơ lớp/khóa học.
 * CMD: REGISTER|{"username":"sv1","password":"123","student_code":"B21DCCN001","full_name":"Nguyen Van A","class_name":"D21CQCN01","course":"K21"}
 */
void handle_register(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Đăng nhập & gắn phiên vào Socket FD (tự đá socket cũ FORCE_LOGOUT nếu đăng nhập trùng).
 * CMD: LOGIN|{"username":"sinhvien1","password":"123"}
 */
void handle_login(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload);

/**
 * Đăng xuất chủ động, xóa thông tin phiên nhưng vẫn giữ nguyên kết nối Socket.
 * CMD: LOGOUT|{}
 */
void handle_logout(ClientSession *client);

#endif