#include "admin.h"
#include "logger.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>

/**
 * Lấy danh sách toàn bộ tài khoản (id, username, role, created_at) từ bảng `users`.
 * Kiểm tra quyền RBAC: bắt buộc `role == "admin"`.
 */
void handle_get_all_users(sqlite3 *db, ClientSession *client) {
    if (!client->is_logged_in || strcmp(client->role, "admin") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Admin moi duoc xem danh sach tai khoan!\"}");
        return;
    }

    const char *sql = "SELECT id, username, role, created_at FROM users ORDER BY id ASC;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return;

    cJSON *arr = cJSON_CreateArray();
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        cJSON *u = cJSON_CreateObject();
        cJSON_AddNumberToObject(u, "id", sqlite3_column_int(stmt, 0));
        cJSON_AddStringToObject(u, "username", (const char *)sqlite3_column_text(stmt, 1));
        cJSON_AddStringToObject(u, "role", (const char *)sqlite3_column_text(stmt, 2));
        cJSON_AddStringToObject(u, "created_at", (const char *)sqlite3_column_text(stmt, 3));
        cJSON_AddItemToArray(arr, u);
    }
    sqlite3_finalize(stmt);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddItemToObject(res, "users", arr);
    char *out = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "ALL_USERS_LIST", out);
    free(out);
    cJSON_Delete(res);
}

/**
 * Cập nhật vai trò (student / teacher / admin) cho một tài khoản theo username.
 * Ghi nhận nhật ký thay đổi phân quyền vào bảng activity_logs và file network.log.
 */
void handle_set_user_role(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in || strcmp(client->role, "admin") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Admin moi co quyen phan quyen!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    const char *target = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "username")) : NULL;
    const char *role = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "role")) : NULL;

    // Kiểm tra giá trị role hợp lệ theo 3 vai trò RBAC
    if (!target || !role || (strcmp(role, "student") != 0 && strcmp(role, "teacher") != 0 && strcmp(role, "admin") != 0)) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Role khong hop le (student/teacher/admin)!\"}");
        if (root) cJSON_Delete(root);
        return;
    }

    const char *sql = "UPDATE users SET role = ? WHERE username = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, role, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, target, -1, SQLITE_STATIC);
        if (sqlite3_step(stmt) == SQLITE_DONE && sqlite3_changes(db) > 0) {
            send_line(client->sock_fd, "SET_ROLE_OK", "{\"message\":\"Cap nhat phan quyen thanh cong!\"}");
            log_network_event(db, client, "SET_USER_ROLE", "OK", target);
        } else {
            send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay tai khoan!\"}");
        }
        sqlite3_finalize(stmt);
    }
    cJSON_Delete(root);
}

/**
 * Sao lưu nóng toàn bộ CSDL đang chạy ra file `../backups/backup_<timestamp>.db`.
 * Sử dụng SQLite Online Backup API (`sqlite3_backup_init`) để đảm bảo an toàn dữ liệu khi nhiều client đang kết nối.
 */
void handle_db_backup(sqlite3 *db, ClientSession *client) {
    if (!client->is_logged_in || strcmp(client->role, "admin") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Admin moi duoc sao luu CSDL!\"}");
        return;
    }
    mkdir("../backups", 0755); // Tạo thư mục chứa bản sao lưu nếu chưa tồn tại

    char filename[128], filepath[256];
    snprintf(filename, sizeof(filename), "backup_%ld.db", (long)time(NULL));
    snprintf(filepath, sizeof(filepath), "../backups/%s", filename);

    sqlite3 *bk = NULL;
    if (sqlite3_open(filepath, &bk) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong the tao file backup!\"}");
        return;
    }

    // Thực hiện sao chép toàn bộ trang dữ liệu từ DB chính sang DB backup
    sqlite3_backup *pBk = sqlite3_backup_init(bk, "main", db, "main");
    if (pBk) { sqlite3_backup_step(pBk, -1); sqlite3_backup_finish(pBk); }
    int rc = sqlite3_errcode(bk);
    sqlite3_close(bk);

    if (rc == SQLITE_OK) {
        char msg[256];
        snprintf(msg, sizeof(msg), "{\"message\":\"Sao luu thanh cong!\",\"file\":\"%s\"}", filename);
        send_line(client->sock_fd, "DB_BACKUP_OK", msg);
        log_network_event(db, client, "DB_BACKUP", "OK", filename);
    } else {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Loi sao luu CSDL!\"}");
    }
}

/**
 * Khôi phục dữ liệu từ file backup đã chọn về thẳng DB chính đang mở.
 * Chặn lỗ hổng Path Traversal (`..`) trên tên file trước khi mở đọc.
 */
void handle_db_restore(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in || strcmp(client->role, "admin") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Admin moi duoc khoi phuc CSDL!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    const char *filename = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "filename")) : NULL;

    // Bảo mật: không cho phép chứa ".." hoặc dấu gạch chéo để tránh đọc trộm file ngoài thư mục backups
    if (!filename || strstr(filename, "..") != NULL || strchr(filename, '/') != NULL) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Ten file backup khong hop le!\"}");
        if (root) cJSON_Delete(root);
        return;
    }

    char filepath[256];
    snprintf(filepath, sizeof(filepath), "../backups/%s", filename);
    sqlite3 *src = NULL;
    if (sqlite3_open_v2(filepath, &src, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay file backup!\"}");
        cJSON_Delete(root);
        return;
    }

    // Ghi đè toàn bộ dữ liệu từ file backup vào DB chính đang hoạt động
    sqlite3_backup *pBk = sqlite3_backup_init(db, "main", src, "main");
    if (pBk) { sqlite3_backup_step(pBk, -1); sqlite3_backup_finish(pBk); }
    int rc = sqlite3_errcode(db);
    sqlite3_close(src);
    cJSON_Delete(root);

    if (rc == SQLITE_OK) {
        send_line(client->sock_fd, "DB_RESTORE_OK", "{\"message\":\"Khoi phuc CSDL thanh cong!\"}");
        log_network_event(db, client, "DB_RESTORE", "OK", filename);
    } else {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khoi phuc CSDL that bai!\"}");
    }
}