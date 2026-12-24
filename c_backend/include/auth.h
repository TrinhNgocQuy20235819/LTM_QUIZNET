#ifndef AUTH_H
#define AUTH_H

#include <sqlite3.h>
#include "stream_io.h"

// Băm chuỗi đầu vào bằng thuật toán SHA-256 thuần C (trả về chuỗi hex 64 ký tự + '\0')
void sha256_hex(const char *input, char out_hex[65]);

// Đăng ký tài khoản sinh viên mới kèm email, kiểm tra độ mạnh & băm mật khẩu SHA-256
void handle_register(sqlite3 *db, ClientSession *client, const char *payload);

// Đăng nhập & gắn phiên vào Socket FD (tự đá socket cũ FORCE_LOGOUT nếu đăng nhập trùng)
void handle_login(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload);

// Đăng xuất chủ động, xóa thông tin phiên nhưng giữ nguyên kết nối Socket
void handle_logout(ClientSession *client);

// Lấy thông tin hồ sơ cá nhân hiện tại (CMD: GET_PROFILE)
void handle_get_profile(sqlite3 *db, ClientSession *client);

// Cập nhật thông tin cá nhân & đổi mật khẩu (CMD: UPDATE_PROFILE)
void handle_update_profile(sqlite3 *db, ClientSession *client, const char *payload);

#endif
