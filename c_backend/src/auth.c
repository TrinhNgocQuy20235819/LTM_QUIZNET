/* [TV1] auth.c - Băm mật khẩu SHA-256, Đăng ký, Đăng nhập (Single Session) & Hồ sơ cá nhân */
#include "auth.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>
#include <unistd.h>

// Băm mật khẩu một chiều chuẩn SHA-256 thuần C (không cần thư viện ngoài)
void sha256_hex(const char *input, char out_hex[65]) {
    static const uint32_t k[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
    };
    #define ROR32(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
    uint32_t state[8] = {
        0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
        0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19
    };

    const uint8_t *msg = (const uint8_t *)(input ? input : "");
    size_t len = strlen((const char *)msg);
    size_t padded_len = ((len + 9 + 63) / 64) * 64;
    uint8_t *buf = (uint8_t *)calloc(1, padded_len);
    if (!buf) { memset(out_hex, 0, 65); return; }

    memcpy(buf, msg, len);
    buf[len] = 0x80;
    uint64_t bit_len = (uint64_t)len * 8ULL;
    for (int i = 0; i < 8; i++) buf[padded_len - 1 - i] = (uint8_t)(bit_len >> (i * 8));

    for (size_t off = 0; off < padded_len; off += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++) {
            w[i] = ((uint32_t)buf[off + i*4] << 24) | ((uint32_t)buf[off + i*4 + 1] << 16) |
                   ((uint32_t)buf[off + i*4 + 2] << 8) | (uint32_t)buf[off + i*4 + 3];
        }
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = ROR32(w[i-15], 7) ^ ROR32(w[i-15], 18) ^ (w[i-15] >> 3);
            uint32_t s1 = ROR32(w[i-2], 17) ^ ROR32(w[i-2], 19) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint32_t a=state[0],b=state[1],c=state[2],d=state[3],e=state[4],f=state[5],g=state[6],h=state[7];
        for (int i = 0; i < 64; i++) {
            uint32_t S1 = ROR32(e, 6) ^ ROR32(e, 11) ^ ROR32(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t t1 = h + S1 + ch + k[i] + w[i];
            uint32_t S0 = ROR32(a, 2) ^ ROR32(a, 13) ^ ROR32(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
        }
        state[0]+=a; state[1]+=b; state[2]+=c; state[3]+=d;
        state[4]+=e; state[5]+=f; state[6]+=g; state[7]+=h;
    }
    free(buf);
    #undef ROR32

    for (int i = 0; i < 8; i++) sprintf(out_hex + i * 8, "%08x", state[i]);
    out_hex[64] = '\0';
}

static int is_strong_password(const char *pw) {
    if (!pw || strlen(pw) < 6) return 0;
    int has_alpha = 0, has_digit = 0;
    for (const char *p = pw; *p; p++) {
        if (isalpha((unsigned char)*p)) has_alpha = 1;
        if (isdigit((unsigned char)*p)) has_digit = 1;
    }
    return has_alpha && has_digit;
}

static int is_valid_email_or_empty(const char *email) {
    if (!email || !*email) return 1;
    const char *at = strchr(email, '@');
    if (!at || at == email) return 0;
    const char *dot = strchr(at + 1, '.');
    return (dot && dot > at + 1 && dot[1] != '\0');
}

// Kiểm tra mật khẩu khớp với hash SHA-256 (tương thích nâng cấp nếu bản ghi cũ còn text thường)
static int verify_password(sqlite3 *db, int uid, const char *plain, const char *stored) {
    if (!plain || !stored) return 0;
    char digest[65];
    sha256_hex(plain, digest);
    if (strcmp(digest, stored) == 0) return 1;

    if (strlen(stored) != 64 && strcmp(plain, stored) == 0) {
        sqlite3_stmt *up = NULL;
        if (sqlite3_prepare_v2(db, "UPDATE users SET password_hash = ? WHERE id = ?;", -1, &up, NULL) == SQLITE_OK) {
            sqlite3_bind_text(up, 1, digest, -1, SQLITE_STATIC);
            sqlite3_bind_int(up, 2, uid);
            sqlite3_step(up);
            sqlite3_finalize(up);
        }
        return 1;
    }
    return 0;
}

// Đăng ký tài khoản sinh viên mới (kiểm tra email, độ mạnh mật khẩu & băm SHA-256)
void handle_register(sqlite3 *db, ClientSession *client, const char *payload) {
    cJSON *root = cJSON_Parse(payload);
    if (!root) {
        send_line(client->sock_fd, "REGISTER_ERR", "{\"message\":\"Dinh dang JSON khong hop le\"}");
        return;
    }

    const char *uname = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "username"));
    const char *pass = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "password"));
    const char *email = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "email"));
    int strict = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "strict_strength"));

    if (!uname || !pass || strlen(uname) < 2 || strlen(pass) < 3) {
        send_line(client->sock_fd, "REGISTER_ERR", "{\"message\":\"Username >= 2 ky tu, Password >= 3 ky tu\"}");
        cJSON_Delete(root);
        return;
    }
    if (strict && !is_strong_password(pass)) {
        send_line(client->sock_fd, "REGISTER_ERR", "{\"message\":\"Mat khau phai co it nhat 6 ky tu, gom ca chu cai va chu so!\"}");
        cJSON_Delete(root);
        return;
    }
    if (!is_valid_email_or_empty(email)) {
        send_line(client->sock_fd, "REGISTER_ERR", "{\"message\":\"Dia chi Email khong hop le!\"}");
        cJSON_Delete(root);
        return;
    }

    char pw_hash[65];
    sha256_hex(pass, pw_hash);

    const char *sql = "INSERT INTO users (username, password_hash, email, role) VALUES (?, ?, ?, 'student');";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "REGISTER_ERR", "{\"message\":\"Loi truy van CSDL\"}");
        cJSON_Delete(root);
        return;
    }

    sqlite3_bind_text(stmt, 1, uname, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, pw_hash, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, email ? email : "", -1, SQLITE_STATIC);

    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    if (rc == SQLITE_DONE) {
        sqlite3_int64 new_uid = sqlite3_last_insert_rowid(db);
        const char *s_code = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "student_code"));
        const char *f_name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "full_name"));
        const char *c_name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "class_name"));
        const char *course = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "course"));

        const char *sql_st = "INSERT INTO students (user_id, student_code, full_name, class_name, course) VALUES (?, ?, ?, ?, ?);";
        sqlite3_stmt *stmt_st = NULL;
        if (sqlite3_prepare_v2(db, sql_st, -1, &stmt_st, NULL) == SQLITE_OK) {
            sqlite3_bind_int64(stmt_st, 1, new_uid);
            if (s_code && strlen(s_code) > 0) sqlite3_bind_text(stmt_st, 2, s_code, -1, SQLITE_STATIC);
            else sqlite3_bind_null(stmt_st, 2);
            sqlite3_bind_text(stmt_st, 3, (f_name && *f_name) ? f_name : uname, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt_st, 4, c_name ? c_name : "", -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt_st, 5, course ? course : "", -1, SQLITE_STATIC);
            sqlite3_step(stmt_st);
            sqlite3_finalize(stmt_st);
        }

        send_line(client->sock_fd, "REGISTER_OK", "{\"message\":\"Dang ky thanh cong! Hay dang nhap.\"}");
        printf("[AUTH] Dang ky tai khoan moi (SHA-256): %s (%s:%d)\n", uname, client->ip_addr, client->port);
    } else {
        send_line(client->sock_fd, "REGISTER_ERR", "{\"message\":\"Ten dang nhap hoac MSSV da ton tai!\"}");
    }

    cJSON_Delete(root);
}

// Đăng nhập & gắn phiên vào Socket FD (đá socket cũ FORCE_LOGOUT nếu đăng nhập trùng)
void handle_login(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload) {
    cJSON *root = cJSON_Parse(payload);
    if (!root) {
        send_line(client->sock_fd, "LOGIN_ERR", "{\"message\":\"JSON khong hop le\"}");
        return;
    }

    const char *u_in = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "username"));
    const char *p_in = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "password"));
    if (!u_in || !p_in) {
        send_line(client->sock_fd, "LOGIN_ERR", "{\"message\":\"Thieu username hoac password\"}");
        cJSON_Delete(root);
        return;
    }

    const char *sql =
        "SELECT u.id, u.username, u.password_hash, u.role, IFNULL(u.email, ''), IFNULL(s.full_name, u.username) "
        "FROM users u "
        "LEFT JOIN students s ON u.id = s.user_id "
        "WHERE u.username = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "LOGIN_ERR", "{\"message\":\"Loi truy van CSDL\"}");
        cJSON_Delete(root);
        return;
    }
    sqlite3_bind_text(stmt, 1, u_in, -1, SQLITE_STATIC);

    int ok = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        int uid = sqlite3_column_int(stmt, 0);
        const char *uname = (const char *)sqlite3_column_text(stmt, 1);
        const char *stored_pw = (const char *)sqlite3_column_text(stmt, 2);
        const char *urole = (const char *)sqlite3_column_text(stmt, 3);
        const char *email = (const char *)sqlite3_column_text(stmt, 4);
        const char *fname = (const char *)sqlite3_column_text(stmt, 5);

        if (verify_password(db, uid, p_in, stored_pw)) {
            ok = 1;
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
            cJSON_AddStringToObject(res, "email", email ? email : "");
            cJSON_AddStringToObject(res, "full_name", fname ? fname : client->username);
            cJSON_AddStringToObject(res, "ip", client->ip_addr);
            cJSON_AddNumberToObject(res, "port", client->port);

            char *res_str = cJSON_PrintUnformatted(res);
            send_line(client->sock_fd, "LOGIN_OK", res_str);
            printf("[AUTH] Dang nhap thanh cong: %s (role=%s) tai %s:%d (FD=%d)\n",
                   client->username, client->role, client->ip_addr, client->port, client->sock_fd);
            free(res_str);
            cJSON_Delete(res);
        }
    }
    if (!ok) {
        send_line(client->sock_fd, "LOGIN_ERR", "{\"message\":\"Sai ten dang nhap hoac mat khau!\"}");
    }

    sqlite3_finalize(stmt);
    cJSON_Delete(root);
}

// Đăng xuất chủ động (giữ nguyên kết nối socket để đăng nhập tài khoản khác)
void handle_logout(ClientSession *client) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Ban chua dang nhap!\"}");
        return;
    }
    client->is_logged_in = 0;
    client->user_id = -1;
    memset(client->username, 0, sizeof(client->username));
    memset(client->role, 0, sizeof(client->role));
    send_line(client->sock_fd, "LOGOUT_OK", "{\"message\":\"Dang xuat thanh cong!\"}");
}

// Xem hồ sơ cá nhân hiện tại (GET_PROFILE)
void handle_get_profile(sqlite3 *db, ClientSession *client) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    const char *sql =
        "SELECT u.username, u.role, IFNULL(u.email, ''), IFNULL(u.created_at, ''), "
        "       IFNULL(s.full_name, u.username), IFNULL(s.student_code, ''), IFNULL(s.class_name, ''), IFNULL(s.course, '') "
        "FROM users u LEFT JOIN students s ON u.id = s.user_id WHERE u.id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Loi truy van ho so!\"}");
        return;
    }
    sqlite3_bind_int(stmt, 1, client->user_id);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        cJSON *res = cJSON_CreateObject();
        cJSON_AddStringToObject(res, "username", (const char *)sqlite3_column_text(stmt, 0));
        cJSON_AddStringToObject(res, "role", (const char *)sqlite3_column_text(stmt, 1));
        cJSON_AddStringToObject(res, "email", (const char *)sqlite3_column_text(stmt, 2));
        cJSON_AddStringToObject(res, "created_at", (const char *)sqlite3_column_text(stmt, 3));
        cJSON_AddStringToObject(res, "full_name", (const char *)sqlite3_column_text(stmt, 4));
        cJSON_AddStringToObject(res, "student_code", (const char *)sqlite3_column_text(stmt, 5));
        cJSON_AddStringToObject(res, "class_name", (const char *)sqlite3_column_text(stmt, 6));
        cJSON_AddStringToObject(res, "course", (const char *)sqlite3_column_text(stmt, 7));
        char *out = cJSON_PrintUnformatted(res);
        send_line(client->sock_fd, "PROFILE_DATA", out);
        free(out);
        cJSON_Delete(res);
    } else {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay ho so!\"}");
    }
    sqlite3_finalize(stmt);
}

// Cập nhật thông tin cá nhân & đổi mật khẩu (UPDATE_PROFILE)
void handle_update_profile(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }
    cJSON *root = cJSON_Parse(payload);
    if (!root) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Payload JSON khong hop le!\"}");
        return;
    }

    const char *full_name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "full_name"));
    const char *email = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "email"));
    const char *s_code = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "student_code"));
    const char *c_name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "class_name"));
    const char *course = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "course"));
    const char *cur_pw = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "current_password"));
    const char *new_pw = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "new_password"));

    if (!is_valid_email_or_empty(email)) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Dia chi Email khong hop le!\"}");
        cJSON_Delete(root);
        return;
    }

    if (new_pw && *new_pw) {
        if (!cur_pw || !*cur_pw) {
            send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long nhap mat khau hien tai de doi mat khau!\"}");
            cJSON_Delete(root);
            return;
        }
        if (!is_strong_password(new_pw)) {
            send_line(client->sock_fd, "ERROR", "{\"message\":\"Mat khau moi phai >= 6 ky tu, gom ca chu va so!\"}");
            cJSON_Delete(root);
            return;
        }

        sqlite3_stmt *st_pw = NULL;
        int matched = 0;
        if (sqlite3_prepare_v2(db, "SELECT password_hash FROM users WHERE id = ?;", -1, &st_pw, NULL) == SQLITE_OK) {
            sqlite3_bind_int(st_pw, 1, client->user_id);
            if (sqlite3_step(st_pw) == SQLITE_ROW) {
                matched = verify_password(db, client->user_id, cur_pw, (const char *)sqlite3_column_text(st_pw, 0));
            }
            sqlite3_finalize(st_pw);
        }
        if (!matched) {
            send_line(client->sock_fd, "ERROR", "{\"message\":\"Mat khau hien tai khong dung!\"}");
            cJSON_Delete(root);
            return;
        }

        char new_hash[65];
        sha256_hex(new_pw, new_hash);
        sqlite3_stmt *up_pw = NULL;
        if (sqlite3_prepare_v2(db, "UPDATE users SET password_hash = ? WHERE id = ?;", -1, &up_pw, NULL) == SQLITE_OK) {
            sqlite3_bind_text(up_pw, 1, new_hash, -1, SQLITE_STATIC);
            sqlite3_bind_int(up_pw, 2, client->user_id);
            sqlite3_step(up_pw);
            sqlite3_finalize(up_pw);
        }
    }

    if (email) {
        sqlite3_stmt *up_em = NULL;
        if (sqlite3_prepare_v2(db, "UPDATE users SET email = ? WHERE id = ?;", -1, &up_em, NULL) == SQLITE_OK) {
            sqlite3_bind_text(up_em, 1, email, -1, SQLITE_STATIC);
            sqlite3_bind_int(up_em, 2, client->user_id);
            sqlite3_step(up_em);
            sqlite3_finalize(up_em);
        }
    }

    const char *upsert_st =
        "INSERT INTO students (user_id, student_code, full_name, class_name, course) VALUES (?, ?, ?, ?, ?) "
        "ON CONFLICT(user_id) DO UPDATE SET "
        "  student_code = COALESCE(NULLIF(excluded.student_code, ''), students.student_code), "
        "  full_name = COALESCE(NULLIF(excluded.full_name, ''), students.full_name), "
        "  class_name = COALESCE(excluded.class_name, students.class_name), "
        "  course = COALESCE(excluded.course, students.course);";
    sqlite3_stmt *st_up = NULL;
    if (sqlite3_prepare_v2(db, upsert_st, -1, &st_up, NULL) == SQLITE_OK) {
        sqlite3_bind_int(st_up, 1, client->user_id);
        if (s_code && *s_code) sqlite3_bind_text(st_up, 2, s_code, -1, SQLITE_STATIC);
        else sqlite3_bind_null(st_up, 2);
        sqlite3_bind_text(st_up, 3, (full_name && *full_name) ? full_name : client->username, -1, SQLITE_STATIC);
        sqlite3_bind_text(st_up, 4, c_name ? c_name : "", -1, SQLITE_STATIC);
        sqlite3_bind_text(st_up, 5, course ? course : "", -1, SQLITE_STATIC);
        if (sqlite3_step(st_up) != SQLITE_DONE) {
            sqlite3_finalize(st_up);
            send_line(client->sock_fd, "ERROR", "{\"message\":\"MSSV da trung hoac loi cap nhat ho so!\"}");
            cJSON_Delete(root);
            return;
        }
        sqlite3_finalize(st_up);
    }

    cJSON *res = cJSON_CreateObject();
    cJSON_AddStringToObject(res, "message", "Cap nhat thong tin ca nhan thanh cong!");
    cJSON_AddStringToObject(res, "full_name", (full_name && *full_name) ? full_name : client->username);
    cJSON_AddStringToObject(res, "email", email ? email : "");
    cJSON_AddBoolToObject(res, "password_changed", (new_pw && *new_pw) ? 1 : 0);
    char *out = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "UPDATE_PROFILE_OK", out);
    free(out);
    cJSON_Delete(res);
    cJSON_Delete(root);
}
