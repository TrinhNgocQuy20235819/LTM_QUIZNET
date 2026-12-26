#include "room.h"
#include "logger.h"
#include "exam_engine.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


ExamRoom g_rooms[MAX_ROOMS];
int g_room_count = 0;
pthread_mutex_t g_rooms_mutex = PTHREAD_MUTEX_INITIALIZER;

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
    if (status == ROOM_CLOSED) return "closed";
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

        int my_sub = 0;
        for (int p = 0; p < r->participant_count; p++) {
            if (r->participants[p].user_id == client->user_id && r->participants[p].is_submitted) {
                my_sub = 1;
                break;
            }
        }
        cJSON_AddBoolToObject(obj, "my_submitted", my_sub);
        cJSON_AddBoolToObject(obj, "scores_published", r->scores_published);
        cJSON_AddBoolToObject(obj, "details_published", r->details_published);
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

/**
 * Selective Broadcast: Chỉ đẩy cập nhật danh sách phòng `LOBBY_ROOMS_UPDATE`
 * tới những socket đang online có quyền truy cập vào `target_room`.
 */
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

/**
 * Nạp danh sách các phòng từ SQLite lên RAM (`g_rooms[]`) khi Server khởi động.
 */
void init_rooms_from_db(sqlite3 *db) {
    const char *sql =
        "SELECT r.id, r.room_name, r.host_id, IFNULL(u.username, 'unknown'), r.room_type, "
        "       r.question_category, r.duration_minutes, r.easy_count, r.medium_count, r.hard_count, "
        "       r.status, IFNULL(r.started_at, ''), IFNULL(r.ended_at, ''), IFNULL(r.allowed_users_json, '[]'), r.is_public, IFNULL(r.scores_published, 0), IFNULL(r.details_published, 0) "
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
        else if (strcmp(st, "closed") == 0) r->status = ROOM_CLOSED;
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
        r->scores_published = sqlite3_column_int(stmt, 15);
        r->details_published = sqlite3_column_int(stmt, 16);
        g_room_count++;
    }
    pthread_mutex_unlock(&g_rooms_mutex);
    sqlite3_finalize(stmt);

    printf("[ROOMS] Da nap %d phong thi tu SQLite vao RAM.\n", g_room_count);
}

/**
 * Tạo phòng thi hoặc phòng luyện tập mới (CMD: CREATE_ROOM).
 * Phân quyền RBAC: Teacher/Admin tạo phòng `exam` (Whitelist, không công khai);
 * Student chỉ tạo phòng `practice` riêng tư. Kiểm tra đủ câu hỏi trước khi tạo.
 */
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

    // Phân quyền RBAC: Student luôn tạo 'practice'; Teacher/Admin mặc định 'exam' (hoặc 'practice' nếu yêu cầu)
    const char *req_type = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "room_type"));
    const char *room_type = "practice";
    if (strcmp(client->role, "teacher") == 0 || strcmp(client->role, "admin") == 0) {
        room_type = (req_type && strcmp(req_type, "practice") == 0) ? "practice" : "exam";
    }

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

    int pub_default = (strcmp(room_type, "practice") == 0) ? 1 : 0;

    const char *sql =
        "INSERT INTO rooms (room_name, host_id, room_type, question_category, duration_minutes, "
        "                   easy_count, medium_count, hard_count, status, started_at, ended_at, allowed_users_json, is_public, scores_published, details_published) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, 'waiting', ?, ?, ?, ?, ?, ?);";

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
    sqlite3_bind_int(stmt, 13, pub_default);
    sqlite3_bind_int(stmt, 14, pub_default);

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
        r->scores_published = pub_default;
        r->details_published = pub_default;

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

/**
 * Lấy danh sách phòng mà người dùng hiện tại được phép thấy (CMD: LIST_ROOMS).
 * Hỗ trợ lọc riêng giữa danh sách phòng thi (`exam`) và phòng luyện tập (`practice`).
 */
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

// Tìm phòng theo room_id trong RAM
ExamRoom *find_room_by_id(int room_id) {
    for (int i = 0; i < g_room_count; i++) {
        if (g_rooms[i].room_id == room_id) return &g_rooms[i];
    }
    return NULL;
}

// Bốc ngẫu nhiên ID câu hỏi theo 1 mức độ khó (easy / medium / hard)
static void pick_ids_by_diff(sqlite3 *db, const char *purpose, const char *category,
                             const char *diff, int limit, int out_ids[], int *cur_count) {
    if (limit <= 0) return;
    const char *sql =
        "SELECT id FROM questions "
        "WHERE purpose = ? AND (? = 'all' OR category = ?) AND difficulty = ? AND is_active = 1 "
        "ORDER BY RANDOM() LIMIT ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, purpose, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, category, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, category, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 4, diff, -1, SQLITE_STATIC);
        sqlite3_bind_int(stmt, 5, limit);
        while (sqlite3_step(stmt) == SQLITE_ROW && *cur_count < MAX_ROOM_Q) {
            out_ids[(*cur_count)++] = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }
}

// Bốc đủ bộ đề riêng cho 1 thí sinh và lưu vào bảng participants trong SQLite
static void assign_questions_for_participant(sqlite3 *db, const ExamRoom *room, Participant *p) {
    if (p->num_questions > 0) return; // Đã bốc đề rồi thì giữ nguyên

    p->num_questions = 0;
    pick_ids_by_diff(db, room->room_type, room->question_category, "easy", room->easy_count, p->question_ids, &p->num_questions);
    pick_ids_by_diff(db, room->room_type, room->question_category, "medium", room->medium_count, p->question_ids, &p->num_questions);
    pick_ids_by_diff(db, room->room_type, room->question_category, "hard", room->hard_count, p->question_ids, &p->num_questions);

    // Tạo chuỗi JSON danh sách ID: [1, 5, 12]
    cJSON *id_arr = cJSON_CreateIntArray(p->question_ids, p->num_questions);
    char *ids_json = cJSON_PrintUnformatted(id_arr);
    cJSON_Delete(id_arr);

    const char *sql =
        "INSERT INTO participants (room_id, user_id, question_ids_json, total_questions, joined_at) "
        "VALUES (?, ?, ?, ?, datetime('now', 'localtime')) "
        "ON CONFLICT(room_id, user_id) DO UPDATE SET question_ids_json=excluded.question_ids_json, total_questions=excluded.total_questions;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, room->room_id);
        sqlite3_bind_int(stmt, 2, p->user_id);
        sqlite3_bind_text(stmt, 3, ids_json ? ids_json : "[]", -1, SQLITE_STATIC);
        sqlite3_bind_int(stmt, 4, p->num_questions);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
    if (ids_json) free(ids_json);
}

// Tạo mảng JSON nội dung câu hỏi để gửi cho thí sinh (ẨN HOÀN TOÀN correct_answer & explanation)
static cJSON *build_public_questions_json(sqlite3 *db, const Participant *p) {
    cJSON *arr = cJSON_CreateArray();
    const char *sql = "SELECT id, content, option_a, option_b, option_c, option_d, difficulty, category FROM questions WHERE id = ?;";
    sqlite3_stmt *stmt = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        for (int i = 0; i < p->num_questions; i++) {
            sqlite3_reset(stmt);
            sqlite3_bind_int(stmt, 1, p->question_ids[i]);
            if (sqlite3_step(stmt) == SQLITE_ROW) {
                cJSON *q = cJSON_CreateObject();
                cJSON_AddNumberToObject(q, "id", sqlite3_column_int(stmt, 0));
                cJSON_AddStringToObject(q, "content", (const char *)sqlite3_column_text(stmt, 1));
                cJSON_AddStringToObject(q, "option_a", (const char *)sqlite3_column_text(stmt, 2));
                cJSON_AddStringToObject(q, "option_b", (const char *)sqlite3_column_text(stmt, 3));
                cJSON_AddStringToObject(q, "option_c", (const char *)sqlite3_column_text(stmt, 4));
                cJSON_AddStringToObject(q, "option_d", (const char *)sqlite3_column_text(stmt, 5));
                cJSON_AddStringToObject(q, "difficulty", (const char *)sqlite3_column_text(stmt, 6));
                cJSON_AddStringToObject(q, "category", (const char *)sqlite3_column_text(stmt, 7));
                cJSON_AddItemToArray(arr, q);
            }
        }
        sqlite3_finalize(stmt);
    }
    return arr;
}

// Tạo mảng JSON danh sách thí sinh hiện có trong phòng
static cJSON *build_participants_array(const ExamRoom *room) {
    cJSON *p_arr = cJSON_CreateArray();
    for (int i = 0; i < room->participant_count; i++) {
        cJSON *po = cJSON_CreateObject();
        cJSON_AddStringToObject(po, "username", room->participants[i].username);
        cJSON_AddBoolToObject(po, "is_host", room->participants[i].is_host);
        cJSON_AddBoolToObject(po, "online", room->participants[i].sock_fd > 0);
        cJSON_AddItemToArray(p_arr, po);
    }
    return p_arr;
}

// Broadcast thông báo danh sách người trong phòng chờ cho mọi socket đang đứng trong phòng
static void broadcast_room_participants(const ExamRoom *room, const char *event_name, const char *actor_user) {
    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "room_id", room->room_id);
    if (actor_user) cJSON_AddStringToObject(res, "user", actor_user);
    cJSON_AddNumberToObject(res, "participant_count", room->participant_count);

    cJSON *p_arr = cJSON_CreateArray();
    for (int i = 0; i < room->participant_count; i++) {
        cJSON *po = cJSON_CreateObject();
        cJSON_AddStringToObject(po, "username", room->participants[i].username);
        cJSON_AddBoolToObject(po, "is_host", room->participants[i].is_host);
        cJSON_AddBoolToObject(po, "online", room->participants[i].sock_fd > 0);
        cJSON_AddItemToArray(p_arr, po);
    }
        cJSON_AddItemToObject(res, "participants", build_participants_array(room));

    char *str = cJSON_PrintUnformatted(res);
    cJSON_Delete(res);
    if (!str) return;

    for (int i = 0; i < room->participant_count; i++) {
        // Chỉ gửi thông báo cho Giảng viên (Host), không gửi cho Sinh viên
        if (room->participants[i].is_host && room->participants[i].sock_fd > 0) {
            send_line(room->participants[i].sock_fd, event_name, str);
        }
    }
    free(str);
}

/**
 * Tham gia vào phòng thi hoặc kết nối lại (CMD: JOIN_ROOM).
 * Chống lộ đề trước giờ thi: khi phòng ở trạng thái waiting, chỉ bốc sẵn ID câu hỏi ở DB
 * và trả về JOIN_ROOM_OK (chưa gửi nội dung câu hỏi). Hỗ trợ PARTICIPANT_RECONNECTED.
 */
void handle_join_room(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    cJSON *j_id = root ? cJSON_GetObjectItemCaseSensitive(root, "room_id") : NULL;
    if (!cJSON_IsNumber(j_id)) {
        send_line(client->sock_fd, "JOIN_ROOM_ERR", "{\"message\":\"Thieu room_id hop le!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    int room_id = j_id->valueint;
    cJSON_Delete(root);

    pthread_mutex_lock(&g_rooms_mutex);
    ExamRoom *room = find_room_by_id(room_id);
    pthread_mutex_unlock(&g_rooms_mutex);

    if (!room) {
        send_line(client->sock_fd, "JOIN_ROOM_ERR", "{\"message\":\"Khong tim thay phong thi!\"}");
        return;
    }

    if (!is_client_allowed_in_room(room, client)) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Ban khong co quyen tham gia phong nay!\"}");
        log_network_event(db, client, "JOIN_ROOM", "FORBIDDEN", "Khong nam trong Whitelist");
        return;
    }

    time_t now = time(NULL);
    int is_host_user = (room->host_id == client->user_id);
    if (room->status == ROOM_CLOSED) {
        send_line(client->sock_fd, "JOIN_ROOM_ERR", "{\"message\":\"Phong thi da dong!\"}");
        return;
    }
    if (!is_host_user && (room->status == ROOM_FINISHED || (room->ended_at > 0 && now >= room->ended_at))) {
        send_line(client->sock_fd, "JOIN_ROOM_ERR", "{\"message\":\"Ky thi da ket thuc!\"}");
        return;
    }

    pthread_mutex_lock(&room->room_lock);

    // Kiểm tra xem người dùng đã ở trong phòng chưa (trường hợp vào lại / reconnect)
    int is_reconnect = 0;
    Participant *p = NULL;
    for (int i = 0; i < room->participant_count; i++) {
        if (room->participants[i].user_id == client->user_id) {
            p = &room->participants[i];
            if (p->sock_fd == -1) is_reconnect = 1; // Trước đó vừa bị ngắt kết nối / rời phòng
            p->sock_fd = client->sock_fd;
            break;
        }
    }

    if (!p) {
        if (room->participant_count >= MAX_PARTICIPANTS) {
            pthread_mutex_unlock(&room->room_lock);
            send_line(client->sock_fd, "JOIN_ROOM_ERR", "{\"message\":\"Phong thi da day!\"}");
            return;
        }
        p = &room->participants[room->participant_count++];
        memset(p, 0, sizeof(Participant));
        p->user_id = client->user_id;
        snprintf(p->username, sizeof(p->username), "%s", client->username);
        p->sock_fd = client->sock_fd;
        p->is_host = (room->host_id == client->user_id);
        p->joined_at = now;
    }

    // Bốc sẵn ID câu hỏi riêng cho thí sinh (nếu không phải Host đi coi thi, hoặc bốc luôn cho đều)
    if (!p->is_host || strcmp(room->room_type, "practice") == 0) {
        assign_questions_for_participant(db, room, p);
    }

    if (room->status == ROOM_WAITING || (room->status == ROOM_FINISHED && p->is_host)) {
        // Phòng đang chờ hoặc Giảng viên vào lại phòng đã kết thúc để quản lý/công bố
        cJSON *res = cJSON_CreateObject();
        cJSON_AddNumberToObject(res, "room_id", room->room_id);
        cJSON_AddStringToObject(res, "room_name", room->room_name);
        cJSON_AddStringToObject(res, "host_name", room->host_name);
        cJSON_AddBoolToObject(res, "is_host", p->is_host);
        cJSON_AddStringToObject(res, "status", status_to_str(room->status));
        cJSON_AddStringToObject(res, "started_at", room->started_str);
        cJSON_AddStringToObject(res, "ended_at", room->ended_str);
        cJSON_AddNumberToObject(res, "duration_minutes", room->duration_minutes);
        cJSON_AddNumberToObject(res, "total_questions", room->easy_count + room->medium_count + room->hard_count);
        cJSON_AddNumberToObject(res, "participant_count", room->participant_count);
        cJSON_AddItemToObject(res, "participants", build_participants_array(room));
        char *res_str = cJSON_PrintUnformatted(res);
        send_line(client->sock_fd, "JOIN_ROOM_OK", res_str);
        free(res_str);
        cJSON_Delete(res);

        // Chỉ báo cho Giảng viên khi có Sinh viên vào (tránh tự báo cho chính Host)
        if (!p->is_host) {
            broadcast_room_participants(room, "PARTICIPANT_JOINED", client->username);
        }
    } else if (room->status == ROOM_IN_PROGRESS) {
        // Phòng đang thi -> Nếu thí sinh chưa bấm BEGIN_EXAM thì chưa gửi đề!
        if (p->is_submitted) {
            send_line(client->sock_fd, "JOIN_ROOM_ERR", "{\"message\":\"Ban da nop bai trong phong nay roi!\"}");
        } else if (p->started_at == 0) {
            cJSON *res = cJSON_CreateObject();
            cJSON_AddNumberToObject(res, "room_id", room->room_id);
            cJSON_AddStringToObject(res, "room_name", room->room_name);
            cJSON_AddStringToObject(res, "host_name", room->host_name);
            cJSON_AddBoolToObject(res, "is_host", p->is_host);
            cJSON_AddStringToObject(res, "status", "in_progress");
            cJSON_AddStringToObject(res, "started_at", room->started_str);
            cJSON_AddStringToObject(res, "ended_at", room->ended_str);
            cJSON_AddNumberToObject(res, "duration_minutes", room->duration_minutes);
            cJSON_AddNumberToObject(res, "total_questions", room->easy_count + room->medium_count + room->hard_count);
            cJSON_AddNumberToObject(res, "participant_count", room->participant_count);
            cJSON_AddItemToObject(res, "participants", build_participants_array(room));
            char *res_str = cJSON_PrintUnformatted(res);
            send_line(client->sock_fd, "JOIN_ROOM_OK", res_str);
            free(res_str);
            cJSON_Delete(res);
        } else {
            // Đã bấm bắt đầu trước đó (rớt mạng kết nối lại) -> Giữ nguyên started_at cũ & gửi lại đề
            int elapsed = (int)(now - p->started_at);
            int rem_sec = (room->duration_minutes * 60) - elapsed;
            if (room->ended_at > 0 && (room->ended_at - now) < rem_sec) {
                rem_sec = (int)(room->ended_at - now);
            }
            if (rem_sec < 0) rem_sec = 0;

            cJSON *saved_ans = cJSON_CreateObject();
            for (int k = 0; k < p->num_questions; k++) {
                if (p->answers[k][0] != '\0') {
                    char qkey[16];
                    snprintf(qkey, sizeof(qkey), "%d", p->question_ids[k]);
                    cJSON_AddStringToObject(saved_ans, qkey, p->answers[k]);
                }
            }

            cJSON *res = cJSON_CreateObject();
            cJSON_AddNumberToObject(res, "room_id", room->room_id);
            cJSON_AddStringToObject(res, "room_name", room->room_name);
            cJSON_AddNumberToObject(res, "remaining_seconds", rem_sec);
            cJSON_AddNumberToObject(res, "tab_switches", p->tab_switches);
            cJSON_AddItemToObject(res, "questions", build_public_questions_json(db, p));
            cJSON_AddItemToObject(res, "saved_answers", saved_ans);

            char *res_str = cJSON_PrintUnformatted(res);
            send_line(client->sock_fd, "BEGIN_EXAM_OK", res_str);
            free(res_str);
            cJSON_Delete(res);
        }

        if (is_reconnect) {
            broadcast_room_participants(room, "PARTICIPANT_RECONNECTED", client->username);
        } else if (!p->is_host) {
            broadcast_room_participants(room, "PARTICIPANT_JOINED", client->username);
        }
    }
    pthread_mutex_unlock(&room->room_lock);

    char log_det[128];
    snprintf(log_det, sizeof(log_det), "RoomID=%d | Status=%s", room->room_id, status_to_str(room->status));
    log_network_event(db, client, "JOIN_ROOM", "OK", log_det);
}

// Hàm dùng chung: Rời phòng khi đang chờ (xóa khỏi sảnh) hoặc khi đang thi (giữ bài, đánh dấu Offline)
static int remove_or_offline_in_room(sqlite3 *db, ExamRoom *room, int sock_fd) {
    int found = 0;
    char left_user[MAX_USERNAME] = "";

    pthread_mutex_lock(&room->room_lock);
    for (int i = 0; i < room->participant_count; i++) {
        if (room->participants[i].sock_fd == sock_fd) {
            snprintf(left_user, sizeof(left_user), "%s", room->participants[i].username);
            int left_uid = room->participants[i].user_id;
            found = 1;

            if (room->status == ROOM_WAITING) {
                // Phòng chưa bắt đầu -> Xóa khỏi danh sách sảnh chờ trên RAM
                for (int j = i; j < room->participant_count - 1; j++) {
                    room->participants[j] = room->participants[j + 1];
                }
                room->participant_count--;

                // Xóa bản ghi chờ chưa thi trong SQLite
                const char *sql_del = "DELETE FROM participants WHERE room_id = ? AND user_id = ? AND started_at IS NULL;";
                sqlite3_stmt *stmt = NULL;
                if (sqlite3_prepare_v2(db, sql_del, -1, &stmt, NULL) == SQLITE_OK) {
                    sqlite3_bind_int(stmt, 1, room->room_id);
                    sqlite3_bind_int(stmt, 2, left_uid);
                    sqlite3_step(stmt);
                    sqlite3_finalize(stmt);
                }
            } else {
                // Phòng đang thi / đã xong -> TUYỆT ĐỐI KHÔNG xóa bài làm, chỉ đánh dấu mất kết nối (-1)
                room->participants[i].sock_fd = -1;
            }
            break;
        }
    }

    if (found) {
        broadcast_room_participants(room, "PARTICIPANT_LEFT", left_user);
    }
    pthread_mutex_unlock(&room->room_lock);
    return found;
}

/**
 * Rời phòng chủ động (CMD: LEAVE_ROOM).
 * Xóa khỏi sảnh chờ nếu phòng chưa bắt đầu; hoặc giữ nguyên bài làm (đánh dấu Offline) nếu đang thi.
 */
void handle_leave_room(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    cJSON *j_id = root ? cJSON_GetObjectItemCaseSensitive(root, "room_id") : NULL;
    if (!cJSON_IsNumber(j_id)) {
        send_line(client->sock_fd, "LEAVE_ROOM_ERR", "{\"message\":\"Thieu room_id hop le!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    int room_id = j_id->valueint;
    cJSON_Delete(root);

    pthread_mutex_lock(&g_rooms_mutex);
    ExamRoom *room = find_room_by_id(room_id);
    pthread_mutex_unlock(&g_rooms_mutex);

    if (!room) {
        send_line(client->sock_fd, "LEAVE_ROOM_ERR", "{\"message\":\"Khong tim thay phong!\"}");
        return;
    }

    if (remove_or_offline_in_room(db, room, client->sock_fd)) {
        send_line(client->sock_fd, "LEAVE_ROOM_OK", "{\"message\":\"Da roi phong thi!\"}");
        char log_det[64];
        snprintf(log_det, sizeof(log_det), "RoomID=%d", room_id);
        log_network_event(db, client, "LEAVE_ROOM", "OK", log_det);
    } else {
        send_line(client->sock_fd, "LEAVE_ROOM_ERR", "{\"message\":\"Ban khong co mat trong phong nay!\"}");
    }
}

void handle_client_disconnect_from_rooms(sqlite3 *db, int sock_fd) {
    if (sock_fd <= 0) return;
    pthread_mutex_lock(&g_rooms_mutex);
    for (int i = 0; i < g_room_count; i++) {
        remove_or_offline_in_room(db, &g_rooms[i], sock_fd);
    }
    pthread_mutex_unlock(&g_rooms_mutex);
}

// Hàm lõi thực hiện phát đề đồng loạt cho tất cả thí sinh đang chờ trong phòng
static void execute_start_exam(sqlite3 *db, ExamRoom *room, ClientSession all_clients[], int max_clients) {
    time_t now = time(NULL);
    struct tm tm_info;
    localtime_r(&now, &tm_info);
    char now_str[32];
    strftime(now_str, sizeof(now_str), "%Y-%m-%d %H:%M:%S", &tm_info);

    pthread_mutex_lock(&room->room_lock);
    if (room->status != ROOM_WAITING) {
        pthread_mutex_unlock(&room->room_lock);
        return;
    }

    room->status = ROOM_IN_PROGRESS;
    // Nếu Host bấm bắt đầu trước giờ hẹn -> cập nhật lại started_at thực tế là ngay lúc này
    if (room->started_at == 0 || now < room->started_at) {
        room->started_at = now;
        snprintf(room->started_str, sizeof(room->started_str), "%s", now_str);
    }

    // 1. Cập nhật trạng thái phòng trong SQLite
    const char *sql_room = "UPDATE rooms SET status = 'in_progress', started_at = ? WHERE id = ?;";
    sqlite3_stmt *stmt_r = NULL;
    if (sqlite3_prepare_v2(db, sql_room, -1, &stmt_r, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt_r, 1, room->started_str, -1, SQLITE_STATIC);
        sqlite3_bind_int(stmt_r, 2, room->room_id);
        sqlite3_step(stmt_r);
        sqlite3_finalize(stmt_r);
    }

    // 2. Bốc sẵn ID đề riêng ở Server và báo cho thí sinh phòng đã mở (CHƯA gửi câu hỏi, CHƯA tính giờ)
    for (int i = 0; i < room->participant_count; i++) {
        Participant *p = &room->participants[i];
        if (!p->is_host || strcmp(room->room_type, "practice") == 0) {
            assign_questions_for_participant(db, room, p);
        }
        if (p->sock_fd > 0) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "{\"room_id\":%d,\"room_name\":\"%s\",\"status\":\"in_progress\",\"duration_minutes\":%d,\"message\":\"Bai thi da mo! Hay bam Bat dau lam bai.\"}",
                     room->room_id, room->room_name, room->duration_minutes);
            send_line(p->sock_fd, "EXAM_OPENED", msg);
        }
    }
    pthread_mutex_unlock(&room->room_lock);

    printf("[ROOM %d] Da bat dau thi (%s)!\n", room->room_id, room->room_name);
    // Cập nhật trạng thái 'in_progress' ra sảnh chờ cho các client liên quan
    broadcast_lobby_for_room(room, all_clients, max_clients);
}

/**
 * Chủ phòng bấm mở phòng thi sớm trước giờ hẹn (CMD: START_EXAM).
 * Phát thông báo `EXAM_OPENED` cho thí sinh (chưa gửi đề cho tới khi thí sinh bấm BEGIN_EXAM).
 */
void handle_start_exam(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    cJSON *j_id = root ? cJSON_GetObjectItemCaseSensitive(root, "room_id") : NULL;
    if (!cJSON_IsNumber(j_id)) {
        send_line(client->sock_fd, "START_EXAM_ERR", "{\"message\":\"Thieu room_id hop le!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    int room_id = j_id->valueint;
    cJSON_Delete(root);

    pthread_mutex_lock(&g_rooms_mutex);
    ExamRoom *room = find_room_by_id(room_id);
    pthread_mutex_unlock(&g_rooms_mutex);

    if (!room) {
        send_line(client->sock_fd, "START_EXAM_ERR", "{\"message\":\"Khong tim thay phong thi!\"}");
        return;
    }

    // Chỉ Chủ phòng (Host) mới có quyền bấm bắt đầu
    if (room->host_id != client->user_id) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Chu phong moi co quyen bat dau bai thi!\"}");
        return;
    }

    if (room->status != ROOM_WAITING) {
        send_line(client->sock_fd, "START_EXAM_ERR", "{\"message\":\"Phong thi da bat dau hoac da ket thuc!\"}");
        return;
    }

    execute_start_exam(db, room, all_clients, max_clients);

    char log_det[64];
    snprintf(log_det, sizeof(log_det), "RoomID=%d (Manual Start)", room_id);
    log_network_event(db, client, "START_EXAM", "OK", log_det);
}

/**
 * Hàm quét định kỳ 1 giây/lần trong vòng lặp select():
 * - Tự động mở phòng (`EXAM_OPENED`) khi đến mốc `started_at`.
 * - Tự động đóng phòng & chấm điểm toàn bộ thí sinh chưa nộp khi quá `ended_at`.
 */
void check_room_timers(sqlite3 *db, ClientSession all_clients[], int max_clients) {
    time_t now = time(NULL);

    for (int i = 0; i < g_room_count; i++) {
        ExamRoom *r = &g_rooms[i];

        // 1. Tự động bắt đầu thi khi đến giờ started_at
        if (r->status == ROOM_WAITING && r->started_at > 0 && now >= r->started_at) {
            execute_start_exam(db, r, all_clients, max_clients);
            char log_det[64];
            snprintf(log_det, sizeof(log_det), "RoomID=%d (Auto Start)", r->room_id);
            log_network_event(db, NULL, "AUTO_START_EXAM", "OK", log_det);
        }

        // 2. Tự động đóng phòng & chấm điểm toàn bộ thí sinh chưa nộp khi đến giờ ended_at
        if (r->status == ROOM_IN_PROGRESS && r->ended_at > 0 && now >= r->ended_at) {
            finish_and_broadcast_room(db, r);
            printf("[ROOM %d] Da tu dong dong phong & cham diem (ended_at).\n", r->room_id);
            broadcast_lobby_for_room(r, all_clients, max_clients);
            log_network_event(db, NULL, "AUTO_CLOSE_ROOM", "OK", "Room closed & graded");
        }
    }
}

/**
 * Thí sinh ấn "Bắt đầu làm bài" sau khi phòng đã mở (CMD: BEGIN_EXAM).
 * Ghi nhận thời điểm bắt đầu riêng (`participants.started_at`), tính thời gian còn lại
 * và phát đề thi đã ẩn hoàn toàn đáp án đúng & giải thích (`BEGIN_EXAM_OK`).
 */
void handle_begin_exam(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    cJSON *j_id = root ? cJSON_GetObjectItemCaseSensitive(root, "room_id") : NULL;
    if (!cJSON_IsNumber(j_id)) {
        send_line(client->sock_fd, "BEGIN_EXAM_ERR", "{\"message\":\"Thieu room_id hop le!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    int room_id = j_id->valueint;
    cJSON_Delete(root);

    pthread_mutex_lock(&g_rooms_mutex);
    ExamRoom *room = find_room_by_id(room_id);
    pthread_mutex_unlock(&g_rooms_mutex);

    if (!room) {
        send_line(client->sock_fd, "BEGIN_EXAM_ERR", "{\"message\":\"Khong tim thay phong!\"}");
        return;
    }

    time_t now = time(NULL);
    if (room->status != ROOM_IN_PROGRESS || (room->ended_at > 0 && now >= room->ended_at)) {
        send_line(client->sock_fd, "BEGIN_EXAM_ERR", "{\"message\":\"Phong thi chua mo hoac da ket thuc!\"}");
        return;
    }

    pthread_mutex_lock(&room->room_lock);
    Participant *p = NULL;
    for (int i = 0; i < room->participant_count; i++) {
        if (room->participants[i].user_id == client->user_id) {
            p = &room->participants[i];
            break;
        }
    }

    if (!p) {
        pthread_mutex_unlock(&room->room_lock);
        send_line(client->sock_fd, "BEGIN_EXAM_ERR", "{\"message\":\"Ban can vao phong (JOIN_ROOM) truoc!\"}");
        return;
    }
    if (p->is_submitted) {
        pthread_mutex_unlock(&room->room_lock);
        send_line(client->sock_fd, "BEGIN_EXAM_ERR", "{\"message\":\"Ban da nop bai roi!\"}");
        return;
    }
    if (p->is_host && strcmp(room->room_type, "exam") == 0) {
        pthread_mutex_unlock(&room->room_lock);
        send_line(client->sock_fd, "BEGIN_EXAM_ERR", "{\"message\":\"Giang vien khong lam bai thi!\"}");
        return;
    }

    // Bắt đầu tính giờ riêng cho thí sinh ngay tại giây phút bấm BEGIN_EXAM
    if (p->started_at == 0) {
        p->started_at = now;
        struct tm tm_info;
        localtime_r(&now, &tm_info);
        char now_str[32];
        strftime(now_str, sizeof(now_str), "%Y-%m-%d %H:%M:%S", &tm_info);

        const char *sql_p = "UPDATE participants SET started_at = ? WHERE room_id = ? AND user_id = ?;";
        sqlite3_stmt *stmt_p = NULL;
        if (sqlite3_prepare_v2(db, sql_p, -1, &stmt_p, NULL) == SQLITE_OK) {
            sqlite3_bind_text(stmt_p, 1, now_str, -1, SQLITE_STATIC);
            sqlite3_bind_int(stmt_p, 2, room->room_id);
            sqlite3_bind_int(stmt_p, 3, p->user_id);
            sqlite3_step(stmt_p);
            sqlite3_finalize(stmt_p);
        }
    }

    int elapsed = (int)(now - p->started_at);
    int rem_sec = (room->duration_minutes * 60) - elapsed;
    if (room->ended_at > 0 && (room->ended_at - now) < rem_sec) {
        rem_sec = (int)(room->ended_at - now);
    }
    if (rem_sec < 0) rem_sec = 0;

    cJSON *saved_ans = cJSON_CreateObject();
    for (int k = 0; k < p->num_questions; k++) {
        if (p->answers[k][0] != '\0') {
            char qkey[16];
            snprintf(qkey, sizeof(qkey), "%d", p->question_ids[k]);
            cJSON_AddStringToObject(saved_ans, qkey, p->answers[k]);
        }
    }

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "room_id", room->room_id);
    cJSON_AddStringToObject(res, "room_name", room->room_name);
    cJSON_AddNumberToObject(res, "remaining_seconds", rem_sec);
    cJSON_AddNumberToObject(res, "tab_switches", p->tab_switches);
    cJSON_AddItemToObject(res, "questions", build_public_questions_json(db, p));
    cJSON_AddItemToObject(res, "saved_answers", saved_ans);

    char *res_str = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "BEGIN_EXAM_OK", res_str);
    free(res_str);
    cJSON_Delete(res);

    pthread_mutex_unlock(&room->room_lock);

    char log_det[64];
    snprintf(log_det, sizeof(log_det), "RoomID=%d (Student started attempt)", room_id);
    log_network_event(db, client, "BEGIN_EXAM", "OK", log_det);
}

void handle_get_room_monitor(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    cJSON *j_id = root ? cJSON_GetObjectItemCaseSensitive(root, "room_id") : NULL;
    if (!cJSON_IsNumber(j_id)) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Thieu room_id hop le!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    int room_id = j_id->valueint;
    cJSON_Delete(root);

    pthread_mutex_lock(&g_rooms_mutex);
    ExamRoom *room = find_room_by_id(room_id);
    pthread_mutex_unlock(&g_rooms_mutex);

    if (!room) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay phong thi!\"}");
        return;
    }
    if (room->host_id != client->user_id && strcmp(client->role, "admin") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Giang vien chu phong moi co quyen xem giam sat!\"}");
        return;
    }

    pthread_mutex_lock(&room->room_lock);
    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "room_id", room->room_id);
    cJSON_AddStringToObject(res, "room_name", room->room_name);
    cJSON_AddStringToObject(res, "host_name", room->host_name);
    cJSON_AddStringToObject(res, "question_category", room->question_category);
    cJSON_AddNumberToObject(res, "duration_minutes", room->duration_minutes);
    cJSON_AddNumberToObject(res, "total_questions", room->easy_count + room->medium_count + room->hard_count);
    cJSON_AddStringToObject(res, "status", status_to_str(room->status));
    cJSON_AddStringToObject(res, "started_at", room->started_str);
    cJSON_AddStringToObject(res, "ended_at", room->ended_str);
    cJSON_AddBoolToObject(res, "scores_published", room->scores_published);
    cJSON_AddBoolToObject(res, "details_published", room->details_published);

    cJSON *arr = cJSON_CreateArray();
    int submitted_cnt = 0;

    // 1. Đưa các thí sinh đã vào phòng vào bảng trước
    for (int i = 0; i < room->participant_count; i++) {
        const Participant *p = &room->participants[i];
        if (p->is_host) continue;
        if (p->is_submitted) submitted_cnt++;

        char full_name[128] = "", student_code[64] = "", class_name[64] = "";
        const char *sql_st = "SELECT IFNULL(full_name,''), IFNULL(student_code,''), IFNULL(class_name,'') FROM students WHERE user_id = ?;";
        sqlite3_stmt *st = NULL;
        if (sqlite3_prepare_v2(db, sql_st, -1, &st, NULL) == SQLITE_OK) {
            sqlite3_bind_int(st, 1, p->user_id);
            if (sqlite3_step(st) == SQLITE_ROW) {
                snprintf(full_name, sizeof(full_name), "%s", (const char *)sqlite3_column_text(st, 0));
                snprintf(student_code, sizeof(student_code), "%s", (const char *)sqlite3_column_text(st, 1));
                snprintf(class_name, sizeof(class_name), "%s", (const char *)sqlite3_column_text(st, 2));
            }
            sqlite3_finalize(st);
        }

        const char *exam_status = "waiting";
        if (p->is_submitted) exam_status = "submitted";
        else if (p->started_at > 0) exam_status = "in_progress";

        cJSON *po = cJSON_CreateObject();
        cJSON_AddNumberToObject(po, "user_id", p->user_id);
        cJSON_AddStringToObject(po, "username", p->username);
        cJSON_AddStringToObject(po, "full_name", strlen(full_name) > 0 ? full_name : p->username);
        cJSON_AddStringToObject(po, "student_code", student_code);
        cJSON_AddStringToObject(po, "class_name", class_name);
        cJSON_AddBoolToObject(po, "online", p->sock_fd > 0);
        cJSON_AddStringToObject(po, "exam_status", exam_status);
        cJSON_AddBoolToObject(po, "is_submitted", p->is_submitted);
        cJSON_AddNumberToObject(po, "score", p->score);
        cJSON_AddNumberToObject(po, "correct_count", p->correct_count);
        cJSON_AddNumberToObject(po, "total_questions", p->num_questions);
        cJSON_AddNumberToObject(po, "duration_seconds", p->duration_seconds);
        cJSON_AddNumberToObject(po, "tab_switches", p->tab_switches);
        cJSON_AddItemToArray(arr, po);
    }

    // 2. Bổ sung các sinh viên có trong Whitelist nhưng CHƯA vào phòng
    for (int k = 0; k < room->allowed_count; k++) {
        const char *w_user = room->allowed_users[k];
        int already = 0;
        for (int i = 0; i < room->participant_count; i++) {
            if (strcmp(room->participants[i].username, w_user) == 0) {
                already = 1;
                break;
            }
        }
        if (already) continue;

        int uid = -1;
        char full_name[128] = "", student_code[64] = "", class_name[64] = "";
        const char *sql_w =
            "SELECT u.id, IFNULL(s.full_name, u.username), IFNULL(s.student_code,''), IFNULL(s.class_name,'') "
            "FROM users u LEFT JOIN students s ON u.id = s.user_id WHERE u.username = ?;";
        sqlite3_stmt *st = NULL;
        if (sqlite3_prepare_v2(db, sql_w, -1, &st, NULL) == SQLITE_OK) {
            sqlite3_bind_text(st, 1, w_user, -1, SQLITE_STATIC);
            if (sqlite3_step(st) == SQLITE_ROW) {
                uid = sqlite3_column_int(st, 0);
                snprintf(full_name, sizeof(full_name), "%s", (const char *)sqlite3_column_text(st, 1));
                snprintf(student_code, sizeof(student_code), "%s", (const char *)sqlite3_column_text(st, 2));
                snprintf(class_name, sizeof(class_name), "%s", (const char *)sqlite3_column_text(st, 3));
            }
            sqlite3_finalize(st);
        }

        cJSON *po = cJSON_CreateObject();
        cJSON_AddNumberToObject(po, "user_id", uid);
        cJSON_AddStringToObject(po, "username", w_user);
        cJSON_AddStringToObject(po, "full_name", strlen(full_name) > 0 ? full_name : w_user);
        cJSON_AddStringToObject(po, "student_code", student_code);
        cJSON_AddStringToObject(po, "class_name", class_name);
        cJSON_AddBoolToObject(po, "online", 0);
        cJSON_AddStringToObject(po, "exam_status", "not_joined");
        cJSON_AddBoolToObject(po, "is_submitted", 0);
        cJSON_AddNumberToObject(po, "score", 0);
        cJSON_AddNumberToObject(po, "correct_count", 0);
        cJSON_AddNumberToObject(po, "total_questions", 0);
        cJSON_AddNumberToObject(po, "duration_seconds", 0);
        cJSON_AddNumberToObject(po, "tab_switches", 0);
        cJSON_AddItemToArray(arr, po);
    }

    cJSON_AddNumberToObject(res, "whitelist_count", room->allowed_count);
    cJSON_AddNumberToObject(res, "submitted_count", submitted_cnt);
    cJSON *wl_arr = cJSON_CreateArray();
    for (int k = 0; k < room->allowed_count; k++) {
        cJSON_AddItemToArray(wl_arr, cJSON_CreateString(room->allowed_users[k]));
    }
    cJSON_AddItemToObject(res, "allowed_users", wl_arr);
    cJSON_AddItemToObject(res, "participants", arr);
    pthread_mutex_unlock(&room->room_lock);

    char *out = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "ROOM_MONITOR_OK", out);
    free(out);
    cJSON_Delete(res);
}

static void publish_room_flag(sqlite3 *db, ClientSession *client, const char *payload, int is_details) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    cJSON *j_id = root ? cJSON_GetObjectItemCaseSensitive(root, "room_id") : NULL;
    if (!cJSON_IsNumber(j_id)) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Thieu room_id hop le!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    int room_id = j_id->valueint;
    cJSON_Delete(root);

    pthread_mutex_lock(&g_rooms_mutex);
    ExamRoom *room = find_room_by_id(room_id);
    pthread_mutex_unlock(&g_rooms_mutex);

    if (!room) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay phong thi!\"}");
        return;
    }
    if (room->host_id != client->user_id && strcmp(client->role, "admin") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Giang vien chu phong moi co quyen cong bo!\"}");
        return;
    }
    if (room->status != ROOM_FINISHED) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Chi duoc cong bo ket qua sau khi ky thi da ket thuc!\"}");
        return;
    }

    pthread_mutex_lock(&room->room_lock);
    if (is_details) room->details_published = 1;
    else room->scores_published = 1;

    const char *sql = is_details
        ? "UPDATE rooms SET details_published = 1 WHERE id = ?;"
        : "UPDATE rooms SET scores_published = 1 WHERE id = ?;";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_int(st, 1, room_id);
        sqlite3_step(st);
        sqlite3_finalize(st);
    }

    char msg[128];
    snprintf(msg, sizeof(msg), "{\"room_id\":%d,\"scores_published\":%s,\"details_published\":%s}",
             room_id, room->scores_published ? "true" : "false", room->details_published ? "true" : "false");

    const char *ev_name = is_details ? "DETAILS_PUBLISHED" : "SCORES_PUBLISHED";
    for (int i = 0; i < room->participant_count; i++) {
        if (room->participants[i].sock_fd > 0 && !room->participants[i].is_host) {
            send_line(room->participants[i].sock_fd, ev_name, msg);
        }
    }
    pthread_mutex_unlock(&room->room_lock);

    send_line(client->sock_fd, is_details ? "PUBLISH_DETAILS_OK" : "PUBLISH_SCORES_OK", msg);
}

void handle_publish_scores(sqlite3 *db, ClientSession *client, const char *payload) {
    publish_room_flag(db, client, payload, 0);
}

void handle_publish_details(sqlite3 *db, ClientSession *client, const char *payload) {
    publish_room_flag(db, client, payload, 1);
}

void handle_publish_results(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    cJSON *j_id = root ? cJSON_GetObjectItemCaseSensitive(root, "room_id") : NULL;
    if (!cJSON_IsNumber(j_id)) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Thieu room_id hop le!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    int room_id = j_id->valueint;
    int pub_scores = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "publish_scores"));
    int pub_details = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "publish_details"));
    if (pub_details) pub_scores = 1;
    cJSON_Delete(root);

    pthread_mutex_lock(&g_rooms_mutex);
    ExamRoom *room = find_room_by_id(room_id);
    pthread_mutex_unlock(&g_rooms_mutex);

    if (!room) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay phong thi!\"}");
        return;
    }
    if (room->host_id != client->user_id && strcmp(client->role, "admin") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Giang vien chu phong moi co quyen cong bo!\"}");
        return;
    }
    if (room->status != ROOM_FINISHED) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Chi duoc cong bo ket qua sau khi ky thi da ket thuc!\"}");
        return;
    }

    pthread_mutex_lock(&room->room_lock);
    if (pub_scores) room->scores_published = 1;
    if (pub_details) room->details_published = 1;

    const char *sql = "UPDATE rooms SET scores_published = ?, details_published = ? WHERE id = ?;";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_int(st, 1, room->scores_published);
        sqlite3_bind_int(st, 2, room->details_published);
        sqlite3_bind_int(st, 3, room_id);
        sqlite3_step(st);
        sqlite3_finalize(st);
    }

    char msg[128];
    snprintf(msg, sizeof(msg), "{\"room_id\":%d,\"scores_published\":%s,\"details_published\":%s}",
             room_id, room->scores_published ? "true" : "false", room->details_published ? "true" : "false");

    const char *ev_name = pub_details ? "DETAILS_PUBLISHED" : "SCORES_PUBLISHED";
    for (int i = 0; i < max_clients; i++) {
        if (all_clients[i].sock_fd > 0 && all_clients[i].is_logged_in &&
            all_clients[i].user_id != room->host_id &&
            is_client_allowed_in_room(room, &all_clients[i])) {
            send_line(all_clients[i].sock_fd, ev_name, msg);
        }
    }
    pthread_mutex_unlock(&room->room_lock);

    broadcast_lobby_for_room(room, all_clients, max_clients);
    send_line(client->sock_fd, "PUBLISH_RESULTS_OK", msg);
}

void handle_end_exam(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }
    cJSON *root = cJSON_Parse(payload);
    cJSON *j_id = root ? cJSON_GetObjectItemCaseSensitive(root, "room_id") : NULL;
    if (!cJSON_IsNumber(j_id)) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Thieu room_id hop le!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    int room_id = j_id->valueint;
    cJSON_Delete(root);

    pthread_mutex_lock(&g_rooms_mutex);
    ExamRoom *room = find_room_by_id(room_id);
    pthread_mutex_unlock(&g_rooms_mutex);

    if (!room) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay phong thi!\"}");
        return;
    }
    if (room->host_id != client->user_id && strcmp(client->role, "admin") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Chu phong moi co quyen ket thuc ky thi!\"}");
        return;
    }
    if (room->status != ROOM_IN_PROGRESS) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Phong thi khong o trang thai dang dien ra!\"}");
        return;
    }

    finish_and_broadcast_room(db, room);
    broadcast_lobby_for_room(room, all_clients, max_clients);
    send_line(client->sock_fd, "END_EXAM_OK", "{\"message\":\"Da ket thuc ky thi va thu bai toan bo thi sinh!\"}");
}

void handle_close_room(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }
    cJSON *root = cJSON_Parse(payload);
    cJSON *j_id = root ? cJSON_GetObjectItemCaseSensitive(root, "room_id") : NULL;
    if (!cJSON_IsNumber(j_id)) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Thieu room_id hop le!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    int room_id = j_id->valueint;
    cJSON_Delete(root);

    pthread_mutex_lock(&g_rooms_mutex);
    ExamRoom *room = find_room_by_id(room_id);
    pthread_mutex_unlock(&g_rooms_mutex);

    if (!room) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay phong thi!\"}");
        return;
    }
    if (room->host_id != client->user_id && strcmp(client->role, "admin") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Chu phong moi co quyen dong phong!\"}");
        return;
    }
    if (room->status == ROOM_IN_PROGRESS) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Hay ket thuc ky thi truoc khi dong phong!\"}");
        return;
    }

    pthread_mutex_lock(&room->room_lock);
    room->status = ROOM_CLOSED;
    const char *sql = "UPDATE rooms SET status = 'closed' WHERE id = ?;";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_int(st, 1, room_id);
        sqlite3_step(st);
        sqlite3_finalize(st);
    }
    pthread_mutex_unlock(&room->room_lock);

    broadcast_lobby_for_room(room, all_clients, max_clients);
    send_line(client->sock_fd, "CLOSE_ROOM_OK", "{\"message\":\"Da dong phong thi!\"}");
}

void handle_update_room(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    cJSON *j_id = root ? cJSON_GetObjectItemCaseSensitive(root, "room_id") : NULL;
    if (!cJSON_IsNumber(j_id)) {
        send_line(client->sock_fd, "UPDATE_ROOM_ERR", "{\"message\":\"Thieu room_id hop le!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    int room_id = j_id->valueint;

    pthread_mutex_lock(&g_rooms_mutex);
    ExamRoom *room = find_room_by_id(room_id);
    pthread_mutex_unlock(&g_rooms_mutex);

    if (!room) {
        send_line(client->sock_fd, "UPDATE_ROOM_ERR", "{\"message\":\"Khong tim thay phong thi!\"}");
        cJSON_Delete(root);
        return;
    }
    if (room->host_id != client->user_id && strcmp(client->role, "admin") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Chu phong moi co quyen chinh sua phong!\"}");
        cJSON_Delete(root);
        return;
    }
    if (room->status != ROOM_WAITING) {
        send_line(client->sock_fd, "UPDATE_ROOM_ERR", "{\"message\":\"Chi duoc chinh sua thong tin khi phong chua bat dau thi!\"}");
        cJSON_Delete(root);
        return;
    }

    const char *new_name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "room_name"));
    cJSON *j_dur = cJSON_GetObjectItemCaseSensitive(root, "duration_minutes");
    const char *new_start = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "started_at"));
    const char *new_end = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "ended_at"));
    cJSON *j_allowed = cJSON_GetObjectItemCaseSensitive(root, "allowed_users");

    int dur = cJSON_IsNumber(j_dur) ? j_dur->valueint : room->duration_minutes;
    if (!new_name || strlen(new_name) < 2 || dur < 1) {
        send_line(client->sock_fd, "UPDATE_ROOM_ERR", "{\"message\":\"Ten phong (>= 2 ky tu) hoac thoi luong khong hop le!\"}");
        cJSON_Delete(root);
        return;
    }

    char *allowed_json_str = cJSON_IsArray(j_allowed) ? cJSON_PrintUnformatted(j_allowed) : strdup("[]");

    pthread_mutex_lock(&room->room_lock);
    snprintf(room->room_name, sizeof(room->room_name), "%s", new_name);
    room->duration_minutes = dur;

    snprintf(room->started_str, sizeof(room->started_str), "%s", new_start ? new_start : "");
    room->started_at = parse_datetime_str(room->started_str);

    snprintf(room->ended_str, sizeof(room->ended_str), "%s", new_end ? new_end : "");
    room->ended_at = parse_datetime_str(room->ended_str);

    if (cJSON_IsArray(j_allowed)) {
        room->allowed_count = 0;
        int sz = cJSON_GetArraySize(j_allowed);
        for (int k = 0; k < sz && room->allowed_count < MAX_ALLOWED_USERS; k++) {
            const char *u = cJSON_GetStringValue(cJSON_GetArrayItem(j_allowed, k));
            if (u && strlen(u) > 0) {
                snprintf(room->allowed_users[room->allowed_count++], MAX_USERNAME, "%s", u);
            }
        }
    }

    const char *sql =
        "UPDATE rooms SET room_name = ?, duration_minutes = ?, started_at = ?, ended_at = ?, allowed_users_json = ? "
        "WHERE id = ?;";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_text(st, 1, room->room_name, -1, SQLITE_STATIC);
        sqlite3_bind_int(st, 2, room->duration_minutes);
        sqlite3_bind_text(st, 3, room->started_str, -1, SQLITE_STATIC);
        sqlite3_bind_text(st, 4, room->ended_str, -1, SQLITE_STATIC);
        sqlite3_bind_text(st, 5, allowed_json_str, -1, SQLITE_STATIC);
        sqlite3_bind_int(st, 6, room_id);
        sqlite3_step(st);
        sqlite3_finalize(st);
    }
    pthread_mutex_unlock(&room->room_lock);

    free(allowed_json_str);
    cJSON_Delete(root);

    broadcast_lobby_for_room(room, all_clients, max_clients);
    send_line(client->sock_fd, "UPDATE_ROOM_OK", "{\"message\":\"Da cap nhat thong tin phong thi!\"}");
}