#include "room.h"
#include "logger.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static ExamRoom g_rooms[MAX_ROOMS];
static int g_room_count = 0;
static pthread_mutex_t g_rooms_mutex = PTHREAD_MUTEX_INITIALIZER;

// Chuyển chuỗi "YYYY-MM-DD HH:MM:SS" sang time_t (tránh lỗi implicit strptime trên C11)
static time_t parse_datetime_str(const char *str) {
    if (!str || strlen(str) < 16) return 0;
    struct tm tm_val;
    memset(&tm_val, 0, sizeof(tm_val));
    int sec = 0;
    int parsed = sscanf(str, "%d-%d-%d %d:%d:%d",
                        &tm_val.tm_year, &tm_val.tm_mon, &tm_val.tm_mday,
                        &tm_val.tm_hour, &tm_val.tm_min, &sec);
    if (parsed < 5) return 0;
    tm_val.tm_year -= 1900;
    tm_val.tm_mon -= 1;
    tm_val.tm_sec = sec;
    tm_val.tm_isdst = -1;
    return mktime(&tm_val);
}

static const char *status_to_str(int status) {
    if (status == ROOM_IN_PROGRESS) return "in_progress";
    if (status == ROOM_FINISHED) return "finished";
    return "waiting";
}

// Kiểm tra 1 client có quyền nhìn thấy / vào phòng hay không
static int is_client_allowed_in_room(const ExamRoom *room, const ClientSession *client) {
    if (!client || !client->is_logged_in) return 0;
    
    // Nếu là phòng luyện tập -> CHỈ DUY NHẤT người tạo được thấy và sử dụng
    if (strcmp(room->room_type, "practice") == 0) {
        return (room->host_id == client->user_id);
    }
    
    // Nếu là phòng thi chính thức ('exam') -> Host, Admin hoặc sinh viên trong Whitelist mới thấy
    if (room->host_id == client->user_id) return 1;
    if (strcmp(client->role, "admin") == 0) return 1;
    if (room->is_public) return 1;
    for (int i = 0; i < room->allowed_count; i++) {
        if (strcmp(room->allowed_users[i], client->username) == 0) return 1;
    }
    return 0;
}

// Đếm số câu hỏi khả dụng trong SQLite theo purpose + category + difficulty
static int count_available_questions(sqlite3 *db, const char *purpose, const char *category, const char *difficulty) {
    const char *sql =
        "SELECT COUNT(*) FROM questions "
        "WHERE purpose = ? AND is_active = 1 "
        "  AND (? = 'all' OR category = ?) "
        "  AND difficulty = ?;";
    sqlite3_stmt *stmt = NULL;
    int count = 0;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, purpose, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, category, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, category, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 4, difficulty, -1, SQLITE_STATIC);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            count = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }
    return count;
}

// Đóng gói JSON danh sách các phòng mà client cụ thể được phép nhìn thấy
static char *build_rooms_json_for_client(const ClientSession *client, const char *type_filter) {
    cJSON *arr = cJSON_CreateArray();

    pthread_mutex_lock(&g_rooms_mutex);
    for (int i = g_room_count - 1; i >= 0; i--) {
        ExamRoom *r = &g_rooms[i];

        if (!is_client_allowed_in_room(r, client)) continue;
        if (type_filter && strcmp(type_filter, "all") != 0 && strcmp(r->room_type, type_filter) != 0) continue;

        cJSON *obj = cJSON_CreateObject();
        cJSON_AddNumberToObject(obj, "room_id", r->room_id);
        cJSON_AddStringToObject(obj, "room_name", r->room_name);
        cJSON_AddStringToObject(obj, "host_name", r->host_name);
        cJSON_AddStringToObject(obj, "room_type", r->room_type);
        cJSON_AddStringToObject(obj, "question_category", r->question_category);
        cJSON_AddNumberToObject(obj, "duration_minutes", r->duration_minutes);
        cJSON_AddNumberToObject(obj, "total_questions", r->easy_count + r->medium_count + r->hard_count);
        cJSON_AddNumberToObject(obj, "participant_count", r->participant_count);
        cJSON_AddStringToObject(obj, "status", status_to_str(r->status));
        cJSON_AddStringToObject(obj, "started_at", r->started_str);
        cJSON_AddStringToObject(obj, "ended_at", r->ended_str);
        cJSON_AddBoolToObject(obj, "is_public", r->is_public);
        cJSON_AddItemToArray(arr, obj);
    }
    pthread_mutex_unlock(&g_rooms_mutex);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "total", cJSON_GetArraySize(arr));
    cJSON_AddItemToObject(res, "rooms", arr);

    char *out = cJSON_PrintUnformatted(res);
    cJSON_Delete(res);
    return out;
}

void broadcast_lobby_for_room(const ExamRoom *target_room, ClientSession all_clients[], int max_clients) {
    for (int i = 0; i < max_clients; i++) {
        if (all_clients[i].sock_fd > 0 && all_clients[i].is_logged_in) {
            // Chỉ gửi cập nhật cho đúng những người có quyền thấy phòng mới tạo/vừa thay đổi này!
            if (target_room && !is_client_allowed_in_room(target_room, &all_clients[i])) {
                continue;
            }
            char *json_str = build_rooms_json_for_client(&all_clients[i], target_room ? target_room->room_type : "all");
            if (json_str) {
                send_line(all_clients[i].sock_fd, "LOBBY_ROOMS_UPDATE", json_str);
                free(json_str);
            }
        }
    }
}

void init_rooms_from_db(sqlite3 *db) {
    const char *sql =
        "SELECT r.id, r.room_name, r.host_id, IFNULL(u.username, 'unknown'), r.room_type, "
        "       r.question_category, r.duration_minutes, r.easy_count, r.medium_count, r.hard_count, "
        "       r.status, IFNULL(r.started_at, ''), IFNULL(r.ended_at, ''), IFNULL(r.allowed_users_json, '[]'), r.is_public "
        "FROM rooms r "
        "LEFT JOIN users u ON r.host_id = u.id "
        "ORDER BY r.id ASC LIMIT ?;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return;
    sqlite3_bind_int(stmt, 1, MAX_ROOMS);

    pthread_mutex_lock(&g_rooms_mutex);
    g_room_count = 0;

    while (sqlite3_step(stmt) == SQLITE_ROW && g_room_count < MAX_ROOMS) {
        ExamRoom *r = &g_rooms[g_room_count];
        memset(r, 0, sizeof(ExamRoom));
        pthread_mutex_init(&r->room_lock, NULL);

        r->room_id = sqlite3_column_int(stmt, 0);
        strncpy(r->room_name, (const char *)sqlite3_column_text(stmt, 1), sizeof(r->room_name) - 1);
        r->host_id = sqlite3_column_int(stmt, 2);
        strncpy(r->host_name, (const char *)sqlite3_column_text(stmt, 3), sizeof(r->host_name) - 1);
        strncpy(r->room_type, (const char *)sqlite3_column_text(stmt, 4), sizeof(r->room_type) - 1);
        strncpy(r->question_category, (const char *)sqlite3_column_text(stmt, 5), sizeof(r->question_category) - 1);
        r->duration_minutes = sqlite3_column_int(stmt, 6);
        r->easy_count = sqlite3_column_int(stmt, 7);
        r->medium_count = sqlite3_column_int(stmt, 8);
        r->hard_count = sqlite3_column_int(stmt, 9);

        const char *st = (const char *)sqlite3_column_text(stmt, 10);
        if (strcmp(st, "in_progress") == 0) r->status = ROOM_IN_PROGRESS;
        else if (strcmp(st, "finished") == 0) r->status = ROOM_FINISHED;
        else r->status = ROOM_WAITING;

        const char *st_str = (const char *)sqlite3_column_text(stmt, 11);
        snprintf(r->started_str, sizeof(r->started_str), "%s", st_str ? st_str : "");
        r->started_at = parse_datetime_str(r->started_str);

        const char *en_str = (const char *)sqlite3_column_text(stmt, 12);
        snprintf(r->ended_str, sizeof(r->ended_str), "%s", en_str ? en_str : "");
        r->ended_at = parse_datetime_str(r->ended_str);

        const char *allowed_json = (const char *)sqlite3_column_text(stmt, 13);
        cJSON *arr = cJSON_Parse(allowed_json);
        if (cJSON_IsArray(arr)) {
            int sz = cJSON_GetArraySize(arr);
            for (int k = 0; k < sz && r->allowed_count < MAX_ALLOWED_USERS; k++) {
                const char *u = cJSON_GetStringValue(cJSON_GetArrayItem(arr, k));
                if (u) {
                    strncpy(r->allowed_users[r->allowed_count++], u, MAX_USERNAME - 1);
                }
            }
        }
        if (arr) cJSON_Delete(arr);

        r->is_public = sqlite3_column_int(stmt, 14);
        g_room_count++;
    }
    pthread_mutex_unlock(&g_rooms_mutex);
    sqlite3_finalize(stmt);

    printf("[ROOMS] Da nap %d phong thi tu SQLite vao RAM.\n", g_room_count);
}

void handle_create_room(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    if (!root) {
        send_line(client->sock_fd, "CREATE_ROOM_ERR", "{\"message\":\"JSON khong hop le!\"}");
        return;
    }

    const char *room_name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "room_name"));
    const char *category = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "question_category"));
    if (!category || strlen(category) == 0) category = "all";

    cJSON *j_dur = cJSON_GetObjectItemCaseSensitive(root, "duration_minutes");
    cJSON *j_easy = cJSON_GetObjectItemCaseSensitive(root, "easy_count");
    cJSON *j_med = cJSON_GetObjectItemCaseSensitive(root, "medium_count");
    cJSON *j_hard = cJSON_GetObjectItemCaseSensitive(root, "hard_count");
    //cJSON *j_pub = cJSON_GetObjectItemCaseSensitive(root, "is_public");
    const char *start_time_str = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "started_at"));
    const char *end_time_str = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "ended_at"));

    int duration = cJSON_IsNumber(j_dur) ? j_dur->valueint : 15;
    int easy = cJSON_IsNumber(j_easy) ? j_easy->valueint : 2;
    int med = cJSON_IsNumber(j_med) ? j_med->valueint : 1;
    int hard = cJSON_IsNumber(j_hard) ? j_hard->valueint : 1;
    int total_q = easy + med + hard;

    if (!room_name || strlen(room_name) < 2 || duration < 1 || total_q < 1 || total_q > MAX_ROOM_Q) {
        send_line(client->sock_fd, "CREATE_ROOM_ERR", "{\"message\":\"Thong so phong khong hop le (Ten >= 2 ky tu, Tong cau 1..100)!\"}");
        cJSON_Delete(root);
        return;
    }

    // Phân quyền RBAC: Teacher/Admin tạo phòng 'exam', Student chỉ tạo phòng 'practice'
    const char *room_type = (strcmp(client->role, "teacher") == 0 || strcmp(client->role, "admin") == 0) ? "exam" : "practice";

    // Kiểm tra kho câu hỏi có đủ theo purpose + category + difficulty không
    if (count_available_questions(db, room_type, category, "easy") < easy ||
        count_available_questions(db, room_type, category, "medium") < med ||
        count_available_questions(db, room_type, category, "hard") < hard) {
        char err_msg[256];
        snprintf(err_msg, sizeof(err_msg),
                 "{\"message\":\"Kho '%s' (chu de: %s) khong du so luong cau hoi theo yeu cau!\"}",
                 room_type, category);
        send_line(client->sock_fd, "CREATE_ROOM_ERR", err_msg);
        cJSON_Delete(root);
        return;
    }

    int is_pub = 0;
    cJSON *j_allowed = NULL;
    char *allowed_json_str = NULL;
    if (strcmp(room_type, "exam") == 0) {
        is_pub = 0;
        j_allowed = cJSON_GetObjectItemCaseSensitive(root, "allowed_users");
        allowed_json_str = cJSON_IsArray(j_allowed) ? cJSON_PrintUnformatted(j_allowed) : strdup("[]");
    } else {
        // Phòng luyện tập: không công khai, không có danh sách sinh viên
        is_pub = 0;
        allowed_json_str = strdup("[]");
    }

    const char *sql =
        "INSERT INTO rooms (room_name, host_id, room_type, question_category, duration_minutes, "
        "                   easy_count, medium_count, hard_count, status, started_at, ended_at, allowed_users_json, is_public) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, 'waiting', ?, ?, ?, ?);";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "CREATE_ROOM_ERR", "{\"message\":\"Loi CSDL khi tao phong\"}");
        free(allowed_json_str);
        cJSON_Delete(root);
        return;
    }

    sqlite3_bind_text(stmt, 1, room_name, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 2, client->user_id);
    sqlite3_bind_text(stmt, 3, room_type, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 4, category, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 5, duration);
    sqlite3_bind_int(stmt, 6, easy);
    sqlite3_bind_int(stmt, 7, med);
    sqlite3_bind_int(stmt, 8, hard);
    sqlite3_bind_text(stmt, 9, start_time_str ? start_time_str : "", -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 10, end_time_str ? end_time_str : "", -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 11, allowed_json_str, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 12, is_pub);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        send_line(client->sock_fd, "CREATE_ROOM_ERR", "{\"message\":\"Khong the luu phong thi\"}");
        sqlite3_finalize(stmt);
        free(allowed_json_str);
        cJSON_Delete(root);
        return;
    }

    int new_room_id = (int)sqlite3_last_insert_rowid(db);
    sqlite3_finalize(stmt);

    // Đưa phòng mới vào RAM
    ExamRoom *created_room = NULL;

    pthread_mutex_lock(&g_rooms_mutex);
    if (g_room_count < MAX_ROOMS) {
        ExamRoom *r = &g_rooms[g_room_count++];
        created_room = r;
        memset(r, 0, sizeof(ExamRoom));
        pthread_mutex_init(&r->room_lock, NULL);

        r->room_id = new_room_id;
        strncpy(r->room_name, room_name, sizeof(r->room_name) - 1);
        r->host_id = client->user_id;
        snprintf(r->host_name, sizeof(r->host_name), "%s", client->username);
        strncpy(r->room_type, room_type, sizeof(r->room_type) - 1);
        strncpy(r->question_category, category, sizeof(r->question_category) - 1);
        r->duration_minutes = duration;
        r->easy_count = easy;
        r->medium_count = med;
        r->hard_count = hard;
        r->status = ROOM_WAITING;
        r->is_public = is_pub;

        if (start_time_str && strlen(start_time_str) > 0) {
            snprintf(r->started_str, sizeof(r->started_str), "%s", start_time_str);
            r->started_at = parse_datetime_str(start_time_str);
        }

        if (end_time_str && strlen(end_time_str) > 0) {
            snprintf(r->ended_str, sizeof(r->ended_str), "%s", end_time_str);
            r->ended_at = parse_datetime_str(end_time_str);
        }

        if (cJSON_IsArray(j_allowed)) {
            int sz = cJSON_GetArraySize(j_allowed);
            for (int k = 0; k < sz && r->allowed_count < MAX_ALLOWED_USERS; k++) {
                const char *u = cJSON_GetStringValue(cJSON_GetArrayItem(j_allowed, k));
                if (u) {
                    strncpy(r->allowed_users[r->allowed_count++], u, MAX_USERNAME - 1);
                }
            }
        }
    }
    pthread_mutex_unlock(&g_rooms_mutex);

    // Trả kết quả cho chủ phòng & ghi log mạng
    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "room_id", new_room_id);
    cJSON_AddStringToObject(res, "room_name", room_name);
    cJSON_AddStringToObject(res, "room_type", room_type);
    char *res_str = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "CREATE_ROOM_OK", res_str);

    char log_det[256];
    snprintf(log_det, sizeof(log_det), "RoomID=%d (%s) | Type=%s | Cat=%s", new_room_id, room_name, room_type, category);
    log_network_event(db, client, "CREATE_ROOM", "OK", log_det);

    free(res_str);
    cJSON_Delete(res);
    free(allowed_json_str);
    cJSON_Delete(root);

    // Đẩy danh sách phòng cập nhật có chọn lọc (Selective Broadcast)
    broadcast_lobby_for_room(created_room, all_clients, max_clients);
}

void handle_list_rooms(ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    const char *type_filter = "all";
    cJSON *root = cJSON_Parse(payload);
    if (root) {
        const char *t_val = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "room_type"));
        if (t_val && strlen(t_val) > 0) type_filter = t_val;
    }

    char *json_str = build_rooms_json_for_client(client, type_filter);
    if (json_str) {
        send_line(client->sock_fd, "ROOMS_LIST", json_str);
        free(json_str);
    }

    if (root) cJSON_Delete(root);
}