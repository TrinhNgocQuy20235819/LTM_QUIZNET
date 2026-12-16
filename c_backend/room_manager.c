/* [TV2] room_manager.c - Quản lý phòng thi (Giảng viên), random đề riêng/SV & WebSocket */
#include "room_manager.h"
#include "auth_question.h"
#include "exam_engine.h"
#include "logger.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

ExamRoom g_rooms[MAX_ROOMS];
static ClientSession *g_all_clients = NULL;
static int g_max_clients = 0;

static void free_participant(RoomParticipant *p) {
    if (p->answers) {
        cJSON_Delete(p->answers);
        p->answers = NULL;
    }
    if (p->assigned_questions) {
        cJSON_Delete(p->assigned_questions);
        p->assigned_questions = NULL;
    }
    memset(p, 0, sizeof(RoomParticipant));
    p->ws_fd = -1;
}

static void free_room(ExamRoom *r) {
    for (int i = 0; i < MAX_PARTICIPANTS; i++) {
        if (r->participants[i].used) {
            free_participant(&r->participants[i]);
        }
    }
    memset(r, 0, sizeof(ExamRoom));
}

void rooms_init(ClientSession *all_clients, int max_clients) {
    g_all_clients = all_clients;
    g_max_clients = max_clients;
    memset(g_rooms, 0, sizeof(g_rooms));
    rooms_load_from_db();
}

void rooms_clear_all_ram(void) {
    for (int i = 0; i < MAX_ROOMS; i++) {
        if (g_rooms[i].used) {
            free_room(&g_rooms[i]);
        }
    }
}

ExamRoom *room_find(const char *room_code) {
    if (!room_code) return NULL;
    for (int i = 0; i < MAX_ROOMS; i++) {
        if (g_rooms[i].used && strcasecmp(g_rooms[i].room_code, room_code) == 0) {
            return &g_rooms[i];
        }
    }
    return NULL;
}

RoomParticipant *room_find_or_add_participant(ExamRoom *r, const char *user_name, int is_host) {
    for (int i = 0; i < MAX_PARTICIPANTS; i++) {
        if (r->participants[i].used && strcmp(r->participants[i].user_name, user_name) == 0) {
            return &r->participants[i];
        }
    }
    for (int i = 0; i < MAX_PARTICIPANTS; i++) {
        if (!r->participants[i].used) {
            RoomParticipant *p = &r->participants[i];
            memset(p, 0, sizeof(RoomParticipant));
            p->used = 1;
            snprintf(p->user_name, sizeof(p->user_name), "%s", user_name);
            p->is_host = is_host;
            p->ws_fd = -1;
            p->joined_at = time(NULL);
            p->answers = cJSON_CreateObject();
            p->assigned_questions = NULL;
            p->total_questions = r->num_questions;
            r->participant_count++;
            return p;
        }
    }
    return NULL;
}

/* ================= RANDOM ĐỀ THI ĐỘC LẬP CHO TỪNG SINH VIÊN ================= */
static void append_question_row_to_array(sqlite3_stmt *stmt, cJSON *arr) {
    cJSON *q = cJSON_CreateObject();
    cJSON_AddNumberToObject(q, "id", sqlite3_column_int(stmt, 0));
    cJSON_AddStringToObject(q, "content", (const char *)sqlite3_column_text(stmt, 1));
    cJSON_AddStringToObject(q, "option_a", (const char *)sqlite3_column_text(stmt, 2));
    cJSON_AddStringToObject(q, "option_b", (const char *)sqlite3_column_text(stmt, 3));
    cJSON_AddStringToObject(q, "option_c", (const char *)sqlite3_column_text(stmt, 4));
    cJSON_AddStringToObject(q, "option_d", (const char *)sqlite3_column_text(stmt, 5));
    cJSON_AddStringToObject(q, "correct_answer", (const char *)sqlite3_column_text(stmt, 6));
    cJSON_AddStringToObject(q, "difficulty", (const char *)sqlite3_column_text(stmt, 7));
    cJSON_AddStringToObject(q, "category", (const char *)sqlite3_column_text(stmt, 8));
    const char *expl = (const char *)sqlite3_column_text(stmt, 9);
    cJSON_AddStringToObject(q, "explanation", expl ? expl : "");
    cJSON_AddItemToArray(arr, q);
}

static int question_already_selected(cJSON *arr, int q_id) {
    cJSON *item = NULL;
    cJSON_ArrayForEach(item, arr) {
        cJSON *id_obj = cJSON_GetObjectItemCaseSensitive(item, "id");
        if (cJSON_IsNumber(id_obj) && id_obj->valueint == q_id) return 1;
    }
    return 0;
}

// Bốc ngẫu nhiên câu hỏi theo cấu hình Dễ/TB/Khó và bổ sung nếu kho thiếu độ khó chỉ định
cJSON *db_pick_random_questions(int easy_count, int medium_count, int hard_count, const char *category) {
    cJSON *selected = cJSON_CreateArray();
    const char *diffs[3] = {"easy", "medium", "hard"};
    int counts[3] = {easy_count, medium_count, hard_count};
    const char *cat = (category && strlen(category) > 0) ? category : "all";

    const char *sql =
        "SELECT id, content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, explanation "
        "FROM questions "
        "WHERE difficulty = ? AND (? = 'all' OR category = ?) "
        "ORDER BY RANDOM() LIMIT ?;";

    for (int i = 0; i < 3; i++) {
        if (counts[i] <= 0) continue;
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, diffs[i], -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 2, cat, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 3, cat, -1, SQLITE_STATIC);
            sqlite3_bind_int(stmt, 4, counts[i]);
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                append_question_row_to_array(stmt, selected);
            }
            sqlite3_finalize(stmt);
        }
    }

    int total_requested = easy_count + medium_count + hard_count;
    if (cJSON_GetArraySize(selected) < total_requested) {
        const char *fallback_sql =
            "SELECT id, content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, explanation "
            "FROM questions ORDER BY RANDOM();";
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(g_db, fallback_sql, -1, &stmt, NULL) == SQLITE_OK) {
            while (sqlite3_step(stmt) == SQLITE_ROW && cJSON_GetArraySize(selected) < total_requested) {
                int qid = sqlite3_column_int(stmt, 0);
                if (!question_already_selected(selected, qid)) {
                    append_question_row_to_array(stmt, selected);
                }
            }
            sqlite3_finalize(stmt);
        }
    }
    return selected;
}

// Ẩn đáp án đúng và lời giải trước khi phát đề về trình duyệt sinh viên
cJSON *db_strip_question_answers(cJSON *full_questions) {
    cJSON *pub = cJSON_CreateArray();
    cJSON *q = NULL;
    cJSON_ArrayForEach(q, full_questions) {
        cJSON *item = cJSON_CreateObject();
        cJSON *id = cJSON_GetObjectItemCaseSensitive(q, "id");
        cJSON_AddNumberToObject(item, "id", id ? id->valueint : 0);
        cJSON_AddStringToObject(item, "content", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "content")));
        cJSON_AddStringToObject(item, "option_a", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "option_a")));
        cJSON_AddStringToObject(item, "option_b", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "option_b")));
        cJSON_AddStringToObject(item, "option_c", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "option_c")));
        cJSON_AddStringToObject(item, "option_d", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "option_d")));
        cJSON_AddStringToObject(item, "difficulty", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "difficulty")));
        cJSON_AddStringToObject(item, "category", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "category")));
        cJSON_AddItemToArray(pub, item);
    }
    return pub;
}

// Tạo bộ câu hỏi random độc lập cho từng sinh viên và lưu xuống SQLite
void assign_random_questions_to_participant(ExamRoom *r, RoomParticipant *p) {
    if (p->assigned_questions && cJSON_GetArraySize(p->assigned_questions) > 0) {
        return;
    }
    if (p->assigned_questions) cJSON_Delete(p->assigned_questions);
    p->assigned_questions = db_pick_random_questions(r->easy_count, r->medium_count, r->hard_count, "all");
    p->total_questions = cJSON_GetArraySize(p->assigned_questions);

    char *q_json = cJSON_PrintUnformatted(p->assigned_questions);
    if (q_json) {
        const char *sql = "UPDATE room_participants SET assigned_questions_json = ?, total_questions = ? WHERE room_code = ? AND user_name = ?;";
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, q_json, -1, SQLITE_STATIC);
            sqlite3_bind_int(stmt, 2, p->total_questions);
            sqlite3_bind_text(stmt, 3, r->room_code, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 4, p->user_name, -1, SQLITE_STATIC);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
        free(q_json);
    }
}

// Nạp lại danh sách phòng và đề riêng đã gán của thí sinh từ CSDL khi khởi động
void rooms_load_from_db(void) {
    rooms_clear_all_ram();
    const char *sql =
        "SELECT room_code, room_name, host_name, duration_minutes, easy_count, medium_count, hard_count, status "
        "FROM exam_rooms ORDER BY created_at DESC LIMIT 50;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return;

    int idx = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW && idx < MAX_ROOMS) {
        ExamRoom *r = &g_rooms[idx++];
        memset(r, 0, sizeof(ExamRoom));
        r->used = 1;
        snprintf(r->room_code, sizeof(r->room_code), "%s", (const char *)sqlite3_column_text(stmt, 0));
        snprintf(r->room_name, sizeof(r->room_name), "%s", (const char *)sqlite3_column_text(stmt, 1));
        snprintf(r->host_name, sizeof(r->host_name), "%s", (const char *)sqlite3_column_text(stmt, 2));
        r->duration_minutes = sqlite3_column_int(stmt, 3);
        r->duration_seconds = r->duration_minutes * 60;
        r->easy_count = sqlite3_column_int(stmt, 4);
        r->medium_count = sqlite3_column_int(stmt, 5);
        r->hard_count = sqlite3_column_int(stmt, 6);
        r->num_questions = r->easy_count + r->medium_count + r->hard_count;
        snprintf(r->status, sizeof(r->status), "%s", (const char *)sqlite3_column_text(stmt, 7));
        if (strcmp(r->status, "in_progress") == 0) {
            strcpy(r->status, "finished");
        }
        r->created_at = time(NULL) - (idx * 10);

        const char *psql =
            "SELECT user_name, is_submitted, score, correct_count, total_questions, answers_json, assigned_questions_json "
            "FROM room_participants WHERE room_code = ?;";
        sqlite3_stmt *pstmt = NULL;
        if (sqlite3_prepare_v2(g_db, psql, -1, &pstmt, NULL) == SQLITE_OK) {
            sqlite3_bind_text(pstmt, 1, r->room_code, -1, SQLITE_STATIC);
            while (sqlite3_step(pstmt) == SQLITE_ROW) {
                const char *uname = (const char *)sqlite3_column_text(pstmt, 0);
                if (!uname) continue;
                RoomParticipant *p = room_find_or_add_participant(r, uname, strcmp(uname, r->host_name) == 0);
                if (p) {
                    p->is_submitted = sqlite3_column_int(pstmt, 1);
                    p->score = sqlite3_column_double(pstmt, 2);
                    p->correct_count = sqlite3_column_int(pstmt, 3);
                    p->total_questions = sqlite3_column_int(pstmt, 4);
                    const char *ans_str = (const char *)sqlite3_column_text(pstmt, 5);
                    if (ans_str && strlen(ans_str) > 0) {
                        cJSON *parsed_ans = cJSON_Parse(ans_str);
                        if (parsed_ans) {
                            if (p->answers) cJSON_Delete(p->answers);
                            p->answers = parsed_ans;
                        }
                    }
                    const char *assigned_str = (const char *)sqlite3_column_text(pstmt, 6);
                    if (assigned_str && strlen(assigned_str) > 0) {
                        cJSON *parsed_q = cJSON_Parse(assigned_str);
                        if (parsed_q) {
                            if (p->assigned_questions) cJSON_Delete(p->assigned_questions);
                            p->assigned_questions = parsed_q;
                        }
                    }
                }
            }
            sqlite3_finalize(pstmt);
        }
    }
    sqlite3_finalize(stmt);
}

static void generate_room_code(char *out_code) {
    static const char charset[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    while (1) {
        for (int i = 0; i < 6; i++) {
            out_code[i] = charset[rand() % 36];
        }
        out_code[6] = '\0';
        if (!room_find(out_code)) break;
    }
}

// Tạo phòng thi mới trên RAM + SQLite và thông báo cập nhật ra sảnh
ExamRoom *room_create(const char *room_name, const char *host_name, int duration_minutes, int easy_count, int medium_count, int hard_count) {
    ExamRoom *slot = NULL;
    for (int i = 0; i < MAX_ROOMS; i++) {
        if (!g_rooms[i].used) {
            slot = &g_rooms[i];
            break;
        }
    }
    if (!slot) {
        for (int i = MAX_ROOMS - 1; i >= 0; i--) {
            if (strcmp(g_rooms[i].status, "finished") == 0) {
                free_room(&g_rooms[i]);
                slot = &g_rooms[i];
                break;
            }
        }
    }
    if (!slot) return NULL;

    memset(slot, 0, sizeof(ExamRoom));
    generate_room_code(slot->room_code);
    slot->used = 1;
    snprintf(slot->room_name, sizeof(slot->room_name), "%s", room_name);
    snprintf(slot->host_name, sizeof(slot->host_name), "%s", host_name);
    slot->duration_minutes = duration_minutes;
    slot->duration_seconds = duration_minutes * 60;
    slot->easy_count = easy_count;
    slot->medium_count = medium_count;
    slot->hard_count = hard_count;
    slot->num_questions = easy_count + medium_count + hard_count;
    strcpy(slot->status, "waiting");
    slot->created_at = time(NULL);

    room_find_or_add_participant(slot, host_name, 1);

    const char *sql =
        "INSERT INTO exam_rooms (room_code, room_name, host_name, duration_minutes, num_questions, easy_count, medium_count, hard_count, status) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, 'waiting');";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, slot->room_code, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, slot->room_name, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, slot->host_name, -1, SQLITE_STATIC);
        sqlite3_bind_int(stmt, 4, slot->duration_minutes);
        sqlite3_bind_int(stmt, 5, slot->num_questions);
        sqlite3_bind_int(stmt, 6, slot->easy_count);
        sqlite3_bind_int(stmt, 7, slot->medium_count);
        sqlite3_bind_int(stmt, 8, slot->hard_count);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    const char *psql = "INSERT OR REPLACE INTO room_participants (room_code, user_name) VALUES (?, ?);";
    if (sqlite3_prepare_v2(g_db, psql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, slot->room_code, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, slot->host_name, -1, SQLITE_STATIC);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    rooms_broadcast_lobby_update();
    return slot;
}

int room_delete(const char *room_code) {
    ExamRoom *r = room_find(room_code);
    if (!r) return -1;

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, "DELETE FROM room_participants WHERE room_code = ?;", -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, r->room_code, -1, SQLITE_STATIC);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
    if (sqlite3_prepare_v2(g_db, "DELETE FROM exam_rooms WHERE room_code = ?;", -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, r->room_code, -1, SQLITE_STATIC);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    free_room(r);
    rooms_broadcast_lobby_update();
    return 0;
}

cJSON *room_to_summary_json(ExamRoom *r) {
    cJSON *obj = cJSON_CreateObject();
    cJSON_AddStringToObject(obj, "room_code", r->room_code);
    cJSON_AddStringToObject(obj, "room_name", r->room_name);
    cJSON_AddStringToObject(obj, "host_name", r->host_name);
    cJSON_AddNumberToObject(obj, "duration_minutes", r->duration_minutes);
    cJSON_AddNumberToObject(obj, "num_questions", r->num_questions);
    cJSON_AddNumberToObject(obj, "easy_count", r->easy_count);
    cJSON_AddNumberToObject(obj, "medium_count", r->medium_count);
    cJSON_AddNumberToObject(obj, "hard_count", r->hard_count);
    cJSON_AddStringToObject(obj, "status", r->status);
    cJSON_AddNumberToObject(obj, "participant_count", r->participant_count);
    cJSON_AddNumberToObject(obj, "created_at", (double)r->created_at);
    return obj;
}

cJSON *rooms_get_all_summary_json(void) {
    cJSON *arr = cJSON_CreateArray();
    ExamRoom *sorted[MAX_ROOMS];
    int count = 0;
    for (int i = 0; i < MAX_ROOMS; i++) {
        if (g_rooms[i].used) sorted[count++] = &g_rooms[i];
    }
    for (int i = 0; i < count - 1; i++) {
        for (int j = i + 1; j < count; j++) {
            if (sorted[j]->created_at > sorted[i]->created_at) {
                ExamRoom *tmp = sorted[i];
                sorted[i] = sorted[j];
                sorted[j] = tmp;
            }
        }
    }
    for (int i = 0; i < count; i++) {
        cJSON_AddItemToArray(arr, room_to_summary_json(sorted[i]));
    }
    return arr;
}

static cJSON *room_participants_list_json(ExamRoom *r) {
    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < MAX_PARTICIPANTS; i++) {
        if (r->participants[i].used) {
            RoomParticipant *p = &r->participants[i];
            cJSON *item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "user_name", p->user_name);
            cJSON_AddBoolToObject(item, "is_host", p->is_host);
            cJSON_AddBoolToObject(item, "is_submitted", p->is_submitted);
            cJSON_AddNumberToObject(item, "score", p->score);
            cJSON_AddNumberToObject(item, "correct_count", p->correct_count);
            cJSON_AddNumberToObject(item, "total_questions", p->total_questions);
            cJSON_AddItemToArray(arr, item);
        }
    }
    return arr;
}

void room_broadcast(ExamRoom *r, cJSON *msg) {
    for (int i = 0; i < MAX_PARTICIPANTS; i++) {
        if (r->participants[i].used && r->participants[i].ws_fd >= 0) {
            ws_send_json(r->participants[i].ws_fd, msg);
        }
    }
}

void rooms_broadcast_lobby_update(void) {
    if (!g_all_clients) return;
    cJSON *msg = cJSON_CreateObject();
    cJSON_AddStringToObject(msg, "type", "LOBBY_ROOMS_UPDATE");
    cJSON_AddItemToObject(msg, "rooms", rooms_get_all_summary_json());

    for (int i = 0; i < g_max_clients; i++) {
        if (g_all_clients[i].sock_fd >= 0 && g_all_clients[i].type == CONN_WS_LOBBY) {
            ws_send_json(g_all_clients[i].sock_fd, msg);
        }
    }
    cJSON_Delete(msg);
}

// Bắt đầu kỳ thi: random đề riêng cho từng sinh viên và phát gói EXAM_STARTED
void room_start_exam(ExamRoom *r) {
    if (!r || strcmp(r->status, "waiting") != 0) return;

    strcpy(r->status, "in_progress");
    r->started_at = time(NULL);
    r->ended_at = r->started_at + r->duration_seconds;

    sqlite3_stmt *stmt = NULL;
    const char *sql = "UPDATE exam_rooms SET status = 'in_progress', started_at = datetime('now', 'localtime') WHERE room_code = ?;";
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, r->room_code, -1, SQLITE_STATIC);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    /* Random bộ câu hỏi độc lập cho TỪNG sinh viên tham gia phòng thi */
    for (int i = 0; i < MAX_PARTICIPANTS; i++) {
        if (!r->participants[i].used) continue;
        RoomParticipant *p = &r->participants[i];
        assign_random_questions_to_participant(r, p);

        if (p->ws_fd >= 0) {
            cJSON *msg = cJSON_CreateObject();
            cJSON_AddStringToObject(msg, "type", "EXAM_STARTED");
            cJSON_AddStringToObject(msg, "room_code", r->room_code);
            cJSON_AddStringToObject(msg, "room_name", r->room_name);
            cJSON_AddItemToObject(msg, "questions", db_strip_question_answers(p->assigned_questions));
            cJSON_AddNumberToObject(msg, "duration_seconds", r->duration_seconds);
            cJSON_AddNumberToObject(msg, "started_at", (double)r->started_at);
            cJSON_AddNumberToObject(msg, "ends_at", (double)r->ended_at);
            ws_send_json(p->ws_fd, msg);
            cJSON_Delete(msg);
        }
    }

    rooms_broadcast_lobby_update();
}

// Kết thúc phòng thi: tự chấm các thí sinh chưa nộp và gửi bảng xếp hạng EXAM_FINISHED
// Kết thúc phòng thi: tự chấm các thí sinh chưa nộp và gửi bảng xếp hạng EXAM_FINISHED
void room_end_exam(ExamRoom *r, const char *reason) {
    if (!r || strcmp(r->status, "finished") == 0) return;

    strcpy(r->status, "finished");
    r->ended_at = time(NULL);

    for (int i = 0; i < MAX_PARTICIPANTS; i++) {
        if (r->participants[i].used && !r->participants[i].is_submitted) {
            cJSON *g = exam_grade_participant(r, &r->participants[i], 1);
            cJSON_Delete(g);
        }
    }

    sqlite3_stmt *stmt = NULL;
    const char *sql = "UPDATE exam_rooms SET status = 'finished', ended_at = datetime('now', 'localtime') WHERE room_code = ?;";
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, r->room_code, -1, SQLITE_STATIC);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    cJSON *leaderboard = room_calculate_leaderboard_json(r);

    for (int i = 0; i < MAX_PARTICIPANTS; i++) {
        if (r->participants[i].used && r->participants[i].ws_fd >= 0) {
            RoomParticipant *p = &r->participants[i];
            cJSON *g_info = exam_grade_participant(r, p, 0);
            cJSON *msg = cJSON_CreateObject();
            cJSON_AddStringToObject(msg, "type", "EXAM_FINISHED");
            cJSON_AddStringToObject(msg, "reason", reason ? reason : "HOST_ENDED");
            cJSON_AddStringToObject(msg, "room_code", r->room_code);
            cJSON_AddItemToObject(msg, "leaderboard", cJSON_Duplicate(leaderboard, 1));
            cJSON_AddItemToObject(msg, "personal_result", g_info);
            ws_send_json(p->ws_fd, msg);
            cJSON_Delete(msg);
        }
    }

    cJSON_Delete(leaderboard);
    rooms_broadcast_lobby_update();
}

// Quét định kỳ mỗi giây để tự kết thúc các phòng thi đã hết thời gian
void rooms_tick_timers(void) {
    time_t now = time(NULL);
    for (int i = 0; i < MAX_ROOMS; i++) {
        if (g_rooms[i].used && strcmp(g_rooms[i].status, "in_progress") == 0) {
            if (g_rooms[i].ended_at > 0 && now >= g_rooms[i].ended_at) {
                room_end_exam(&g_rooms[i], "TIME_UP");
            }
        }
    }
}

// Xử lý kết nối WebSocket vào phòng (chặn vào muộn, khôi phục đề riêng nếu F5)
void room_ws_on_connect(ClientSession *c, const char *room_code, const char *user_name) {
    ExamRoom *r = room_find(room_code);
    if (!r) {
        cJSON *err = cJSON_CreateObject();
        cJSON_AddStringToObject(err, "type", "ERROR");
        cJSON_AddStringToObject(err, "message", "Không tìm thấy phòng thi với mã này!");
        ws_send_json(c->sock_fd, err);
        cJSON_Delete(err);
        return;
    }

    if (strcmp(r->status, "finished") == 0) {
        cJSON *msg = cJSON_CreateObject();
        cJSON_AddStringToObject(msg, "type", "ROOM_ALREADY_FINISHED");
        cJSON_AddStringToObject(msg, "room_code", r->room_code);
        cJSON_AddItemToObject(msg, "leaderboard", room_calculate_leaderboard_json(r));
        ws_send_json(c->sock_fd, msg);
        cJSON_Delete(msg);
        return;
    }

    int is_existing = 0;
    for (int i = 0; i < MAX_PARTICIPANTS; i++) {
        if (r->participants[i].used && strcmp(r->participants[i].user_name, user_name) == 0) {
            is_existing = 1;
            break;
        }
    }

    if (strcmp(r->status, "in_progress") == 0 && !is_existing) {
        cJSON *err = cJSON_CreateObject();
        cJSON_AddStringToObject(err, "type", "ERROR");
        cJSON_AddStringToObject(err, "message", "Phòng thi đã bắt đầu, bạn không thể tham gia giữa chừng!");
        ws_send_json(c->sock_fd, err);
        cJSON_Delete(err);
        return;
    }

    int is_host = (strcmp(user_name, r->host_name) == 0);
    RoomParticipant *p = room_find_or_add_participant(r, user_name, is_host);
    if (!p) return;
    p->ws_fd = c->sock_fd;
    snprintf(c->username, sizeof(c->username), "%s", user_name);
    snprintf(c->room_code, sizeof(c->room_code), "%s", r->room_code);

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, "INSERT OR IGNORE INTO room_participants (room_code, user_name) VALUES (?, ?);", -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, r->room_code, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, user_name, -1, SQLITE_STATIC);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    log_network_event(c, "WS_JOIN_ROOM", r->room_code);

    cJSON *join_msg = cJSON_CreateObject();
    cJSON_AddStringToObject(join_msg, "type", "PARTICIPANT_JOINED");
    cJSON_AddStringToObject(join_msg, "user_name", user_name);
    cJSON_AddBoolToObject(join_msg, "is_host", is_host);
    cJSON_AddStringToObject(join_msg, "room_status", r->status);
    cJSON_AddItemToObject(join_msg, "participants", room_participants_list_json(r));
    room_broadcast(r, join_msg);
    cJSON_Delete(join_msg);

    rooms_broadcast_lobby_update();

    if (strcmp(r->status, "in_progress") == 0) {
        assign_random_questions_to_participant(r, p);
        int rem = (int)(r->ended_at - time(NULL));
        if (rem < 0) rem = 0;

        cJSON *rec = cJSON_CreateObject();
        cJSON_AddStringToObject(rec, "type", "EXAM_RECONNECTED");
        cJSON_AddItemToObject(rec, "questions", db_strip_question_answers(p->assigned_questions));
        cJSON_AddNumberToObject(rec, "remaining_seconds", rem);
        cJSON_AddItemToObject(rec, "saved_answers", p->answers ? cJSON_Duplicate(p->answers, 1) : cJSON_CreateObject());
        cJSON_AddBoolToObject(rec, "is_submitted", p->is_submitted);
        ws_send_json(c->sock_fd, rec);
        cJSON_Delete(rec);
    }
}

// Phân luồng thông điệp WebSocket trong phòng giữa Giảng viên và Sinh viên
void room_ws_on_message(ClientSession *c, const char *json_text) {
    ExamRoom *r = room_find(c->room_code);
    if (!r) return;

    RoomParticipant *p = NULL;
    for (int i = 0; i < MAX_PARTICIPANTS; i++) {
        if (r->participants[i].used &&
            (r->participants[i].ws_fd == c->sock_fd || strcmp(r->participants[i].user_name, c->username) == 0)) {
            p = &r->participants[i];
        break;
        }
    }
    if (!p) return;

    cJSON *root = cJSON_Parse(json_text);
    if (!root) return;

    const char *action = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "action"));
    if (!action) {
        cJSON_Delete(root);
        return;
    }

    if (strcmp(action, "HOST_START_EXAM") == 0) {
        if (!p->is_host) {
            cJSON *err = cJSON_CreateObject();
            cJSON_AddStringToObject(err, "type", "ERROR");
            cJSON_AddStringToObject(err, "message", "Chỉ Giảng viên (Chủ phòng) mới có quyền bắt đầu bài thi!");
            ws_send_json(c->sock_fd, err);
            cJSON_Delete(err);
        } else {
            log_network_event(c, "HOST_START_EXAM", r->room_code);
            room_start_exam(r);
        }
    } else if (strcmp(action, "HOST_END_EXAM") == 0) {
        if (!p->is_host) {
            cJSON *err = cJSON_CreateObject();
            cJSON_AddStringToObject(err, "type", "ERROR");
            cJSON_AddStringToObject(err, "message", "Chỉ Giảng viên (Chủ phòng) mới có quyền kết thúc phòng thi!");
            ws_send_json(c->sock_fd, err);
            cJSON_Delete(err);
        } else {
            log_network_event(c, "HOST_END_EXAM", r->room_code);
            room_end_exam(r, "HOST_ENDED");
        }
    } else if (strcmp(action, "UPDATE_ANSWER") == 0) {
        /* Gọi sang module Exam Engine của Thành viên 3 */
        exam_ws_update_answer(c, r, p, root);
    } else if (strcmp(action, "SUBMIT_EXAM") == 0) {
        /* Gọi sang module Exam Engine của Thành viên 3 */
        exam_ws_submit_exam(c, r, p, root);
    }

    cJSON_Delete(root);
}

void room_ws_on_disconnect(ClientSession *c) {
    ExamRoom *r = room_find(c->room_code);
    if (!r) return;
    for (int i = 0; i < MAX_PARTICIPANTS; i++) {
        if (r->participants[i].used && r->participants[i].ws_fd == c->sock_fd) {
            r->participants[i].ws_fd = -1;
            break;
        }
    }
    cJSON *disc = cJSON_CreateObject();
    cJSON_AddStringToObject(disc, "type", "PARTICIPANT_DISCONNECTED");
    cJSON_AddStringToObject(disc, "user_name", c->username);
    room_broadcast(r, disc);
    cJSON_Delete(disc);
}

/* ================= CÁC LỆNH TCP DÒNG CỦA THÀNH VIÊN 2 ================= */
void handle_create_room_cmd(ClientSession *client, const char *payload) {
    if (!client->is_logged_in || strcmp(client->role, "teacher") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Giang vien moi duoc phep tao phong thi!\"}");
        return;
    }
    cJSON *root = cJSON_Parse(payload);
    if (!root) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"JSON khong hop le\"}");
        return;
    }
    const char *rname = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "room_name"));
    int dur = cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(root, "duration_minutes")) ? cJSON_GetObjectItemCaseSensitive(root, "duration_minutes")->valueint : 15;
    int easy = cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(root, "easy_count")) ? cJSON_GetObjectItemCaseSensitive(root, "easy_count")->valueint : 5;
    int med = cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(root, "medium_count")) ? cJSON_GetObjectItemCaseSensitive(root, "medium_count")->valueint : 3;
    int hard = cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(root, "hard_count")) ? cJSON_GetObjectItemCaseSensitive(root, "hard_count")->valueint : 2;

    ExamRoom *room = room_create(rname ? rname : "Phong Thi Mang", client->username, dur, easy, med, hard);
    cJSON_Delete(root);
    if (!room) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong the tao phong thi\"}");
        return;
    }
    cJSON *sum = room_to_summary_json(room);
    char *s = cJSON_PrintUnformatted(sum);
    send_line(client->sock_fd, "CREATE_ROOM_OK", s);
    free(s);
    cJSON_Delete(sum);
}

void handle_list_rooms_cmd(ClientSession *client) {
    cJSON *res = cJSON_CreateObject();
    cJSON_AddItemToObject(res, "rooms", rooms_get_all_summary_json());
    char *s = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "ROOMS_LIST", s);
    free(s);
    cJSON_Delete(res);
}

void handle_join_room_cmd(ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }
    cJSON *root = cJSON_Parse(payload);
    const char *code = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "room_code")) : NULL;
    ExamRoom *r = room_find(code);
    if (!r) {
        if (root) cJSON_Delete(root);
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay phong thi\"}");
        return;
    }
    room_find_or_add_participant(r, client->username, strcmp(client->username, r->host_name) == 0);
    if (root) cJSON_Delete(root);
    send_line(client->sock_fd, "JOIN_ROOM_OK", "{\"message\":\"Da tham gia phong thi thanh cong\"}");
}

void handle_start_exam_cmd(ClientSession *client, const char *payload) {
    if (!client->is_logged_in || strcmp(client->role, "teacher") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Giang vien moi duoc bat dau phong thi!\"}");
        return;
    }
    cJSON *root = cJSON_Parse(payload);
    const char *code = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "room_code")) : NULL;
    ExamRoom *r = room_find(code);
    if (r) {
        room_start_exam(r);
        send_line(client->sock_fd, "START_EXAM_OK", "{\"message\":\"Da phat de random cho tung sinh vien va bat dau thi!\"}");
    } else {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay phong thi\"}");
    }
    if (root) cJSON_Delete(root);
}

void handle_start_practice_cmd(ClientSession *client, const char *payload) {
    cJSON *root = cJSON_Parse(payload);
    int easy = (root && cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(root, "easy_count"))) ? cJSON_GetObjectItemCaseSensitive(root, "easy_count")->valueint : 5;
    int med = (root && cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(root, "medium_count"))) ? cJSON_GetObjectItemCaseSensitive(root, "medium_count")->valueint : 3;
    int hard = (root && cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(root, "hard_count"))) ? cJSON_GetObjectItemCaseSensitive(root, "hard_count")->valueint : 2;
    const char *cat = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "category")) : "all";

    cJSON *full_q = db_pick_random_questions(easy, med, hard, cat ? cat : "all");
    cJSON *pub_q = db_strip_question_answers(full_q);
    cJSON_Delete(full_q);
    if (root) cJSON_Delete(root);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddItemToObject(res, "questions", pub_q);
    char *s = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "PRACTICE_QUESTIONS", s);
    free(s);
    cJSON_Delete(res);
}

/* ================= CÁC API HTTP REST CỦA THÀNH VIÊN 2 ================= */
void api_list_rooms(int fd) {
    cJSON *res = cJSON_CreateObject();
    cJSON_AddItemToObject(res, "rooms", rooms_get_all_summary_json());
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

// Tạo phòng qua HTTP REST (chỉ cho phép tài khoản Giảng viên)
void api_create_room(int fd, const char *headers, const char *body) {
    cJSON *root = cJSON_Parse(body);
    char user[64], role[32];
    lookup_user_role(headers, root, user, sizeof(user), role, sizeof(role));

    if (strcmp(role, "teacher") != 0) {
        if (root) cJSON_Delete(root);
        http_send_error(fd, 403, "Sinh viên không được phép tạo phòng thi! Chỉ Giảng viên mới có quyền tạo và quản lý phòng thi.");
        return;
    }
    if (!root) {
        http_send_error(fd, 400, "JSON không hợp lệ!");
        return;
    }

    const char *room_name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "room_name"));
    const char *host_name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "host_name"));
    if (!host_name || strlen(host_name) == 0) host_name = user;

    cJSON *j_dur = cJSON_GetObjectItemCaseSensitive(root, "duration_minutes");
    cJSON *j_easy = cJSON_GetObjectItemCaseSensitive(root, "easy_count");
    cJSON *j_med = cJSON_GetObjectItemCaseSensitive(root, "medium_count");
    cJSON *j_hard = cJSON_GetObjectItemCaseSensitive(root, "hard_count");

    int dur = cJSON_IsNumber(j_dur) ? j_dur->valueint : 15;
    int easy = cJSON_IsNumber(j_easy) ? j_easy->valueint : 5;
    int med = cJSON_IsNumber(j_med) ? j_med->valueint : 3;
    int hard = cJSON_IsNumber(j_hard) ? j_hard->valueint : 2;

    if (!room_name || strlen(room_name) < 2 || (easy + med + hard) <= 0) {
        cJSON_Delete(root);
        http_send_error(fd, 400, "Tên phòng không hợp lệ hoặc tổng số câu hỏi phải lớn hơn 0!");
        return;
    }

    ExamRoom *room = room_create(room_name, host_name, dur, easy, med, hard);
    cJSON_Delete(root);
    if (!room) {
        http_send_error(fd, 500, "Không thể khởi tạo phòng thi mới!");
        return;
    }

    cJSON *res = cJSON_CreateObject();
    cJSON_AddBoolToObject(res, "success", 1);
    cJSON_AddStringToObject(res, "message", "Tạo phòng thi thành công! Hệ thống sẽ tự động random đề riêng cho từng sinh viên tham gia.");
    cJSON_AddStringToObject(res, "room_code", room->room_code);
    cJSON_AddItemToObject(res, "room", room_to_summary_json(room));
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

void api_delete_room(int fd, const char *room_code, const char *headers) {
    char user[64], role[32];
    lookup_user_role(headers, NULL, user, sizeof(user), role, sizeof(role));
    if (strcmp(role, "teacher") != 0) {
        http_send_error(fd, 403, "Chỉ Giảng viên mới có quyền xóa phòng thi!");
        return;
    }
    if (room_delete(room_code) == 0) {
        cJSON *res = cJSON_CreateObject();
        cJSON_AddBoolToObject(res, "success", 1);
        cJSON_AddStringToObject(res, "message", "Đã xóa phòng thi thành công!");
        http_send_json(fd, 200, res);
        cJSON_Delete(res);
    } else {
        http_send_error(fd, 404, "Không tìm thấy phòng thi cần xóa!");
    }
}

void api_get_room_detail(int fd, const char *room_code) {
    ExamRoom *r = room_find(room_code);
    if (!r) {
        http_send_error(fd, 404, "Không tìm thấy phòng thi này!");
        return;
    }
    cJSON *res = cJSON_CreateObject();
    cJSON_AddItemToObject(res, "room", room_to_summary_json(r));
    cJSON_AddItemToObject(res, "participants", room_participants_list_json(r));
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

void api_practice_start(int fd, const char *body) {
    cJSON *root = cJSON_Parse(body);
    if (!root) {
        http_send_error(fd, 400, "JSON không hợp lệ!");
        return;
    }
    cJSON *j_dur = cJSON_GetObjectItemCaseSensitive(root, "duration_minutes");
    cJSON *j_easy = cJSON_GetObjectItemCaseSensitive(root, "easy_count");
    cJSON *j_med = cJSON_GetObjectItemCaseSensitive(root, "medium_count");
    cJSON *j_hard = cJSON_GetObjectItemCaseSensitive(root, "hard_count");
    const char *cat = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "category"));

    int dur = cJSON_IsNumber(j_dur) ? j_dur->valueint : 10;
    int easy = cJSON_IsNumber(j_easy) ? j_easy->valueint : 5;
    int med = cJSON_IsNumber(j_med) ? j_med->valueint : 3;
    int hard = cJSON_IsNumber(j_hard) ? j_hard->valueint : 2;

    cJSON *full_q = db_pick_random_questions(easy, med, hard, cat ? cat : "all");
    cJSON *pub_q = db_strip_question_answers(full_q);
    int total_q = cJSON_GetArraySize(pub_q);
    cJSON_Delete(full_q);
    cJSON_Delete(root);

    if (total_q == 0) {
        cJSON_Delete(pub_q);
        http_send_error(fd, 400, "Không có câu hỏi phù hợp trong ngân hàng đề!");
        return;
    }

    cJSON *res = cJSON_CreateObject();
    cJSON_AddBoolToObject(res, "success", 1);
    cJSON_AddNumberToObject(res, "total_questions", total_q);
    cJSON_AddNumberToObject(res, "duration_seconds", dur * 60);
    cJSON_AddItemToObject(res, "questions", pub_q);
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}
