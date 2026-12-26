/* [TV1] admin.c - Quản trị Admin: phân quyền Giảng viên/Sinh viên, tài khoản & sao lưu/khôi phục CSDL */
#include "admin.h"
#include "auth.h"
#include "db_init.h"
#include "logger.h"
#include "room.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>

// Đá phiên đang online của tài khoản bị đổi quyền hoặc bị xóa (bắt đăng nhập lại)
static void force_logout_target_sessions(sqlite3 *db, ClientSession all_clients[], int max_clients,
                                       int skip_fd, int target_uid, const char *target_uname, const char *reason_msg) {
    if (!all_clients || max_clients <= 0) return;
    char body[256];
    snprintf(body, sizeof(body), "{\"message\":\"%s\"}", reason_msg ? reason_msg : "Phien dang nhap da het hieu luc!");

    for (int i = 0; i < max_clients; i++) {
        if (all_clients[i].sock_fd >= 0 && all_clients[i].sock_fd != skip_fd && all_clients[i].is_logged_in) {
            int match_id = (target_uid > 0 && all_clients[i].user_id == target_uid);
            int match_name = (target_uname && *target_uname && strcmp(all_clients[i].username, target_uname) == 0);
            if (match_id || match_name) {
                int old_fd = all_clients[i].sock_fd;
                handle_client_disconnect_from_rooms(db, old_fd);
                send_line(old_fd, "FORCE_LOGOUT", body);
                close(old_fd);
                init_client_session(&all_clients[i]);
            }
        }
    }
}

static int require_admin(ClientSession *client, const char *err_msg) {
    if (!client->is_logged_in || strcmp(client->role, "admin") != 0) {
        char buf[160];
        snprintf(buf, sizeof(buf), "{\"message\":\"%s\"}", err_msg);
        send_line(client->sock_fd, "FORBIDDEN", buf);
        return 0;
    }
    return 1;
}

static int query_count(sqlite3 *db, const char *table_name) {
    char sql[128];
    snprintf(sql, sizeof(sql), "SELECT COUNT(*) FROM %s;", table_name);
    sqlite3_stmt *stmt = NULL;
    int cnt = 0;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) cnt = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
    }
    return cnt;
}

// Kiểm tra xem tài khoản mục tiêu có phải Admin gốc ('admin') hay không
static int is_root_admin_target(sqlite3 *db, int uid, const char *uname) {
    if (uname && strcmp(uname, "admin") == 0) return 1;
    if (uid <= 0) return 0;
    sqlite3_stmt *stmt = NULL;
    int res = 0;
    if (sqlite3_prepare_v2(db, "SELECT username FROM users WHERE id = ?;", -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, uid);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *u = (const char *)sqlite3_column_text(stmt, 0);
            if (u && strcmp(u, "admin") == 0) res = 1;
        }
        sqlite3_finalize(stmt);
    }
    return res;
}

// Dùng SQLite Online Backup API để sao lưu (dir_to_bak=1) hoặc khôi phục (dir_to_bak=0)
static int run_backup_transfer(sqlite3 *db, const char *filepath, int dir_to_bak) {
    sqlite3 *ext = NULL;
    int rc = dir_to_bak
        ? sqlite3_open(filepath, &ext)
        : sqlite3_open_v2(filepath, &ext, SQLITE_OPEN_READONLY, NULL);
    if (rc != SQLITE_OK) {
        if (ext) sqlite3_close(ext);
        return -1;
    }

    sqlite3 *dest = dir_to_bak ? ext : db;
    sqlite3 *src  = dir_to_bak ? db  : ext;
    sqlite3_backup *pBk = sqlite3_backup_init(dest, "main", src, "main");
    if (pBk) {
        sqlite3_backup_step(pBk, -1);
        sqlite3_backup_finish(pBk);
    }
    int res = sqlite3_errcode(dest);
    sqlite3_close(ext);
    return (res == SQLITE_OK) ? 0 : -1;
}

// Lấy danh sách toàn bộ tài khoản kèm họ tên và số bài thi đã nộp
void handle_get_all_users(sqlite3 *db, ClientSession *client) {
    if (!require_admin(client, "Chi Admin moi duoc xem danh sach tai khoan!")) return;

    const char *sql =
        "SELECT u.id, u.username, IFNULL(s.full_name, u.username), u.role, "
        "  (SELECT COUNT(*) FROM participants p WHERE p.user_id = u.id AND p.is_submitted = 1), "
        "  IFNULL(u.created_at, '') "
        "FROM users u LEFT JOIN students s ON u.id = s.user_id ORDER BY u.id ASC;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Loi truy van danh sach tai khoan!\"}");
        return;
    }

    cJSON *arr = cJSON_CreateArray();
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        cJSON *u = cJSON_CreateObject();
        cJSON_AddNumberToObject(u, "id", sqlite3_column_int(stmt, 0));
        cJSON_AddStringToObject(u, "username", (const char *)sqlite3_column_text(stmt, 1));
        cJSON_AddStringToObject(u, "full_name", (const char *)sqlite3_column_text(stmt, 2));
        cJSON_AddStringToObject(u, "role", (const char *)sqlite3_column_text(stmt, 3));
        cJSON_AddNumberToObject(u, "exam_count", sqlite3_column_int(stmt, 4));
        cJSON_AddStringToObject(u, "created_at", (const char *)sqlite3_column_text(stmt, 5));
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

// Cập nhật vai trò (student/teacher/admin) theo user_id hoặc username và bắt đăng nhập lại nếu đang online
void handle_set_user_role(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload) {
    if (!require_admin(client, "Chi Admin moi co quyen phan quyen!")) return;

    cJSON *root = cJSON_Parse(payload);
    cJSON *j_uid = root ? cJSON_GetObjectItemCaseSensitive(root, "user_id") : NULL;
    int uid = cJSON_IsNumber(j_uid) ? j_uid->valueint : 0;
    const char *target = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "username")) : NULL;
    const char *role = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "role")) : NULL;

    if ((!target && uid <= 0) || !role ||
        (strcmp(role, "student") != 0 && strcmp(role, "teacher") != 0 && strcmp(role, "admin") != 0)) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Thong tin hoac vai tro khong hop le!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    if (is_root_admin_target(db, uid, target)) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Khong the thay doi quyen cua Admin goc!\"}");
        cJSON_Delete(root);
        return;
    }

    const char *sql = (uid > 0) ? "UPDATE users SET role = ? WHERE id = ?;" : "UPDATE users SET role = ? WHERE username = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, role, -1, SQLITE_STATIC);
        if (uid > 0) sqlite3_bind_int(stmt, 2, uid);
        else sqlite3_bind_text(stmt, 2, target, -1, SQLITE_STATIC);

        if (sqlite3_step(stmt) == SQLITE_DONE && sqlite3_changes(db) > 0) {
            force_logout_target_sessions(
                db, all_clients, max_clients, client->sock_fd, uid, target,
                "Quyen tai khoan cua ban vua duoc Admin cap nhat. Vui long dang nhap lai!"
            );
            send_line(client->sock_fd, "SET_ROLE_OK", "{\"message\":\"Cap nhat phan quyen thanh cong!\"}");
            log_network_event(db, client, "SET_USER_ROLE", "OK", target ? target : "by_id");
        } else {
            send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay tai khoan!\"}");
        }
        sqlite3_finalize(stmt);
    }
    cJSON_Delete(root);
}

// Admin tạo tài khoản mới với vai trò tùy chọn (student/teacher/admin) và băm mật khẩu SHA-256
void handle_admin_create_user(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!require_admin(client, "Chi Admin moi co quyen tao tai khoan!")) return;

    cJSON *root = cJSON_Parse(payload);
    const char *uname = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "username")) : NULL;
    const char *pass = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "password")) : NULL;
    const char *fname = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "full_name")) : NULL;
    const char *email = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "email")) : NULL;
    const char *role = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "role")) : NULL;

    if (!uname || !pass || strlen(uname) < 2 || strlen(pass) < 3) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Username >= 2 va Password >= 3 ky tu!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    if (!role || (strcmp(role, "student") != 0 && strcmp(role, "teacher") != 0 && strcmp(role, "admin") != 0))
        role = "student";

    char pw_hash[65];
    sha256_hex(pass, pw_hash);

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, "INSERT INTO users (username, password_hash, email, role) VALUES (?, ?, ?, ?);", -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Loi CSDL!\"}");
        cJSON_Delete(root);
        return;
    }
    sqlite3_bind_text(stmt, 1, uname, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, pw_hash, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, email ? email : "", -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 4, role, -1, SQLITE_STATIC);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    if (rc == SQLITE_DONE) {
        sqlite3_int64 new_uid = sqlite3_last_insert_rowid(db);
        sqlite3_stmt *st_s = NULL;
        if (sqlite3_prepare_v2(db, "INSERT OR IGNORE INTO students (user_id, full_name) VALUES (?, ?);", -1, &st_s, NULL) == SQLITE_OK) {
            sqlite3_bind_int64(st_s, 1, new_uid);
            sqlite3_bind_text(st_s, 2, (fname && *fname) ? fname : uname, -1, SQLITE_STATIC);
            sqlite3_step(st_s);
            sqlite3_finalize(st_s);
        }
        send_line(client->sock_fd, "ADMIN_CREATE_USER_OK", "{\"message\":\"Da tao tai khoan moi thanh cong!\"}");
        log_network_event(db, client, "ADMIN_CREATE_USER", "OK", uname);
    } else {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Ten dang nhap da ton tai!\"}");
    }
    cJSON_Delete(root);
}

// Xóa tài khoản người dùng (bảo vệ admin gốc và chính mình, đá phiên đang online nếu có)
void handle_delete_user(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload) {
    if (!require_admin(client, "Chi Admin moi co quyen xoa tai khoan!")) return;

    cJSON *root = cJSON_Parse(payload);
    cJSON *j_uid = root ? cJSON_GetObjectItemCaseSensitive(root, "user_id") : NULL;
    int uid = cJSON_IsNumber(j_uid) ? j_uid->valueint : 0;
    const char *uname = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "username")) : NULL;

    if ((uid > 0 && uid == client->user_id) || is_root_admin_target(db, uid, uname)) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Khong the xoa tai khoan Admin goc hoac chinh minh!\"}");
        if (root) cJSON_Delete(root);
        return;
    }

    const char *sql = (uid > 0) ? "DELETE FROM users WHERE id = ?;" : "DELETE FROM users WHERE username = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        if (uid > 0) sqlite3_bind_int(stmt, 1, uid);
        else sqlite3_bind_text(stmt, 1, uname ? uname : "", -1, SQLITE_STATIC);

        if (sqlite3_step(stmt) == SQLITE_DONE && sqlite3_changes(db) > 0) {
            force_logout_target_sessions(
                db, all_clients, max_clients, client->sock_fd, uid, uname,
                "Tai khoan cua ban da bi Admin xoa khoi he thong!"
            );
            send_line(client->sock_fd, "DELETE_USER_OK", "{\"message\":\"Da xoa tai khoan thanh cong!\"}");
            log_network_event(db, client, "DELETE_USER", "OK", uname ? uname : "by_id");
        } else {
            send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay tai khoan can xoa!\"}");
        }
        sqlite3_finalize(stmt);
    }
    if (root) cJSON_Delete(root);
}

// Trả về trạng thái CSDL, số bản ghi các bảng và danh sách tệp sao lưu trong backups/
void handle_get_db_status(sqlite3 *db, ClientSession *client) {
    if (!require_admin(client, "Chi Admin moi co quyen xem trang thai CSDL!")) return;

    mkdir("backups", 0755);
    struct stat st_db;
    long long db_size = (stat(g_db_path, &st_db) == 0) ? (long long)st_db.st_size : 0;

    cJSON *res = cJSON_CreateObject();
    cJSON_AddStringToObject(res, "db_path", g_db_path);
    cJSON_AddNumberToObject(res, "db_size_bytes", (double)db_size);
    cJSON_AddNumberToObject(res, "users_count", query_count(db, "users"));
    cJSON_AddNumberToObject(res, "questions_count", query_count(db, "questions"));
    cJSON_AddNumberToObject(res, "rooms_count", query_count(db, "rooms"));
    cJSON_AddNumberToObject(res, "history_count", query_count(db, "participants"));

    cJSON *backups = cJSON_CreateArray();
    DIR *dir = opendir("backups");
    if (dir) {
        struct dirent *ent;
        while ((ent = readdir(dir)) != NULL) {
            size_t len = strlen(ent->d_name);
            if (len < 4 || strcmp(ent->d_name + len - 3, ".db") != 0) continue;
            char fpath[512];
            snprintf(fpath, sizeof(fpath), "backups/%s", ent->d_name);
            struct stat st_bak;
            if (stat(fpath, &st_bak) != 0) continue;
            struct tm tm_info;
            localtime_r(&st_bak.st_mtime, &tm_info);
            char tbuf[32];
            strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M:%S", &tm_info);

            cJSON *b = cJSON_CreateObject();
            cJSON_AddStringToObject(b, "filename", ent->d_name);
            cJSON_AddStringToObject(b, "created_at", tbuf);
            cJSON_AddNumberToObject(b, "size_bytes", (double)st_bak.st_size);
            cJSON_AddItemToArray(backups, b);
        }
        closedir(dir);
    }
    cJSON_AddItemToObject(res, "backups", backups);

    char *out = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "DB_STATUS_DATA", out);
    free(out);
    cJSON_Delete(res);
}

// Sao lưu nóng toàn bộ CSDL ra file backups/quiz_backup_<timestamp>.db
void handle_db_backup(sqlite3 *db, ClientSession *client) {
    if (!require_admin(client, "Chi Admin moi duoc sao luu CSDL!")) return;

    mkdir("backups", 0755);
    time_t now = time(NULL);
    struct tm tm_info;
    localtime_r(&now, &tm_info);
    char tstr[32], filename[128], filepath[256];
    strftime(tstr, sizeof(tstr), "%Y%m%d_%H%M%S", &tm_info);
    snprintf(filename, sizeof(filename), "quiz_backup_%s.db", tstr);
    snprintf(filepath, sizeof(filepath), "backups/%s", filename);

    if (run_backup_transfer(db, filepath, 1) == 0) {
        char msg[256];
        snprintf(msg, sizeof(msg), "{\"message\":\"Da tao ban sao luu CSDL thanh cong!\",\"file\":\"%s\"}", filename);
        send_line(client->sock_fd, "DB_BACKUP_OK", msg);
        log_network_event(db, client, "DB_BACKUP", "OK", filename);
    } else {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong the tao file backup!\"}");
    }
}

// Khôi phục dữ liệu từ file backup đã chọn về CSDL đang chạy và đồng bộ phòng thi
void handle_db_restore(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!require_admin(client, "Chi Admin moi duoc khoi phuc CSDL!")) return;

    cJSON *root = cJSON_Parse(payload);
    const char *filename = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "filename")) : NULL;
    if (!filename || !*filename || strstr(filename, "..") || strchr(filename, '/') || strchr(filename, '\\')) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Ten file backup khong hop le!\"}");
        if (root) cJSON_Delete(root);
        return;
    }

    char filepath[256];
    snprintf(filepath, sizeof(filepath), "backups/%s", filename);
    int rc = run_backup_transfer(db, filepath, 0);
    if (rc == 0) {
        init_database_schema(db);
        init_rooms_from_db(db);
        char msg[256];
        snprintf(msg, sizeof(msg), "{\"message\":\"Da khoi phuc CSDL thanh cong tu '%s'!\"}", filename);
        send_line(client->sock_fd, "DB_RESTORE_OK", msg);
        log_network_event(db, client, "DB_RESTORE", "OK", filename);
    } else {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay hoac khong the khoi phuc file backup!\"}");
    }
    cJSON_Delete(root);
}

// Sao lưu an toàn rồi reset toàn bộ CSDL về dữ liệu mẫu mặc định (30 câu hỏi + tài khoản gốc)
void handle_db_reset(sqlite3 *db, ClientSession *client) {
    if (!require_admin(client, "Chi Admin moi co quyen khoi phuc CSDL mac dinh!")) return;

    mkdir("backups", 0755);
    time_t now = time(NULL);
    struct tm tm_info;
    localtime_r(&now, &tm_info);
    char tstr[32], safety_name[128], safety_path[256];
    strftime(tstr, sizeof(tstr), "%Y%m%d_%H%M%S", &tm_info);
    snprintf(safety_name, sizeof(safety_name), "safety_before_reset_%s.db", tstr);
    snprintf(safety_path, sizeof(safety_path), "backups/%s", safety_name);
    run_backup_transfer(db, safety_path, 1);

    sqlite3_exec(db,
        "PRAGMA foreign_keys = OFF;"
        "DROP TABLE IF EXISTS activity_logs;"
        "DROP TABLE IF EXISTS participants;"
        "DROP TABLE IF EXISTS rooms;"
        "DROP TABLE IF EXISTS questions;"
        "DROP TABLE IF EXISTS students;"
        "DROP TABLE IF EXISTS users;"
        "PRAGMA foreign_keys = ON;",
        NULL, NULL, NULL);

    init_database_schema(db);
    init_rooms_from_db(db);

    char msg[512];
    snprintf(msg, sizeof(msg),
        "{\"message\":\"Da khoi phuc CSDL ve mac dinh! Sao luu an toan: %s\",\"safety_backup\":\"%s\"}",
        safety_name, safety_name);
    send_line(client->sock_fd, "DB_RESET_OK", msg);
    log_network_event(db, client, "DB_RESET", "OK", safety_name);
}
