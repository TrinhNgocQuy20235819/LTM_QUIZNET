#include "exam_engine.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

typedef struct {
    char username[64];
    int is_host;
    int is_submitted;
    double score;
    int correct_count;
    int total_questions;
    int time_taken_seconds;
    int tab_switches;
} LeaderboardEntry;

static ExamRoom* find_room(ExamRoom rooms[], int max_rooms, const char *code) {
    if (!code) return NULL;
    for (int i = 0; i < max_rooms; i++) {
        if (rooms[i].active && strcmp(rooms[i].room_code, code) == 0) {
            return &rooms[i];
        }
    }
    return NULL;
}

static int cmp_leaderboard(const void *a, const void *b) {
    const LeaderboardEntry *pa = (const LeaderboardEntry *)a;
    const LeaderboardEntry *pb = (const LeaderboardEntry *)b;
    if (pb->score > pa->score) return 1;
    if (pb->score < pa->score) return -1;
    return pa->time_taken_seconds - pb->time_taken_seconds;
}

// Cham diem 1 thi sinh trong phong (da giu room->lock ben ngoai)
static cJSON* grade_single_participant(sqlite3 *db, ExamRoom *room, RoomParticipant *p) {
    int correct = 0;
    cJSON *details_arr = cJSON_CreateArray();

    for (int i = 0; i < room->num_questions; i++) {
        QuestionItem *q = &room->questions[i];
        char u_ans = p->answers[i];
        char c_ans = (char)toupper((unsigned char)q->correct_answer[0]);
        int is_ok = (u_ans != '\0' && toupper((unsigned char)u_ans) == c_ans) ? 1 : 0;
        if (is_ok) correct++;

        char u_str[2] = { u_ans ? (char)toupper((unsigned char)u_ans) : '\0', '\0' };
        cJSON *item = cJSON_CreateObject();
        cJSON_AddNumberToObject(item, "question_id", q->id);
        cJSON_AddStringToObject(item, "content", q->content);
        cJSON_AddStringToObject(item, "option_a", q->option_a);
        cJSON_AddStringToObject(item, "option_b", q->option_b);
        cJSON_AddStringToObject(item, "option_c", q->option_c);
        cJSON_AddStringToObject(item, "option_d", q->option_d);
        cJSON_AddStringToObject(item, "user_answer", u_str);
        cJSON_AddStringToObject(item, "correct_answer", q->correct_answer);
        cJSON_AddBoolToObject(item, "is_correct", is_ok);
        cJSON_AddStringToObject(item, "difficulty", q->difficulty);
        cJSON_AddStringToObject(item, "category", q->category);
        cJSON_AddStringToObject(item, "explanation", q->explanation);
        cJSON_AddItemToArray(details_arr, item);
    }

    int total = room->num_questions;
    double score = (total > 0) ? ((double)correct / total) * 10.0 : 0.0;
    score = (int)(score * 100 + 0.5) / 100.0;

    p->correct_count = correct;
    p->total_questions = total;
    p->score = score;
    p->is_submitted = 1;
    if (p->submitted_at == 0) p->submitted_at = time(NULL);

    int duration = (int)(p->submitted_at - room->started_at);
    if (duration < 0) duration = 0;

    cJSON *ans_obj = cJSON_CreateObject();
    for (int i = 0; i < total; i++) {
        if (p->answers[i] != '\0') {
            char k[16], v[2] = { p->answers[i], '\0' };
            snprintf(k, sizeof(k), "%d", room->questions[i].id);
            cJSON_AddStringToObject(ans_obj, k, v);
        }
    }
    char *ans_json_str = cJSON_PrintUnformatted(ans_obj);

    cJSON *hist_details = cJSON_CreateObject();
    cJSON_AddItemToObject(hist_details, "questions", details_arr);
    cJSON_AddStringToObject(hist_details, "room_code", room->room_code);
    cJSON_AddStringToObject(hist_details, "room_name", room->room_name);
    char *details_json_str = cJSON_PrintUnformatted(hist_details);

    const char *sql_rp =
        "INSERT OR REPLACE INTO room_participants "
        "(room_code, user_name, submitted_at, is_submitted, score, correct_count, total_questions, answers_json) "
        "VALUES (?, ?, datetime('now'), 1, ?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql_rp, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, room->room_code, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, p->username, -1, SQLITE_STATIC);
        sqlite3_bind_double(stmt, 3, score);
        sqlite3_bind_int(stmt, 4, correct);
        sqlite3_bind_int(stmt, 5, total);
        sqlite3_bind_text(stmt, 6, ans_json_str, -1, SQLITE_STATIC);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    const char *etype = (strlen(room->room_type) > 0) ? room->room_type : "exam";
    char title[192];
    snprintf(title, sizeof(title), "Phòng thi: %s (%s)", room->room_name, room->room_code);
    const char *sql_hist =
        "INSERT INTO exam_history (user_name, exam_type, room_code, title, total_questions, "
        "correct_count, score, duration_seconds, details_json) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);";
    if (sqlite3_prepare_v2(db, sql_hist, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, p->username, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, etype, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, room->room_code, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 4, title, -1, SQLITE_STATIC);
        sqlite3_bind_int(stmt, 5, total);
        sqlite3_bind_int(stmt, 6, correct);
        sqlite3_bind_double(stmt, 7, score);
        sqlite3_bind_int(stmt, 8, duration);
        sqlite3_bind_text(stmt, 9, details_json_str, -1, SQLITE_STATIC);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    free(ans_json_str);
    free(details_json_str);
    cJSON_Delete(ans_obj);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "score", score);
    cJSON_AddNumberToObject(res, "correct_count", correct);
    cJSON_AddNumberToObject(res, "total_questions", total);
    cJSON_AddItemReferenceToObject(res, "details", details_arr);
    cJSON_Delete(hist_details);
    return res;
}

static cJSON* build_leaderboard_json(ExamRoom *room) {
    LeaderboardEntry entries[MAX_ROOM_PARTICIPANTS];
    int n = room->participant_count;
    for (int i = 0; i < n; i++) {
        RoomParticipant *p = &room->participants[i];
        strncpy(entries[i].username, p->username, 63);
        entries[i].username[63] = '\0';
        entries[i].is_host = p->is_host;
        entries[i].is_submitted = p->is_submitted;
        entries[i].score = p->score;
        entries[i].correct_count = p->correct_count;
        entries[i].total_questions = room->num_questions;
        entries[i].tab_switches = p->tab_switches;
        int t = (p->submitted_at > 0 && room->started_at > 0)
                ? (int)(p->submitted_at - room->started_at)
                : (room->duration_minutes * 60);
        entries[i].time_taken_seconds = (t < 0) ? 0 : t;
    }

    qsort(entries, (size_t)n, sizeof(LeaderboardEntry), cmp_leaderboard);

    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < n; i++) {
        cJSON *row = cJSON_CreateObject();
        cJSON_AddNumberToObject(row, "rank", i + 1);
        cJSON_AddStringToObject(row, "user_name", entries[i].username);
        cJSON_AddBoolToObject(row, "is_host", entries[i].is_host);
        cJSON_AddBoolToObject(row, "is_submitted", entries[i].is_submitted);
        cJSON_AddNumberToObject(row, "score", entries[i].score);
        cJSON_AddNumberToObject(row, "correct_count", entries[i].correct_count);
        cJSON_AddNumberToObject(row, "total_questions", entries[i].total_questions);
        cJSON_AddNumberToObject(row, "time_taken_seconds", entries[i].time_taken_seconds);
        cJSON_AddNumberToObject(row, "tab_switches", entries[i].tab_switches);
        cJSON_AddItemToArray(arr, row);
    }
    return arr;
}

void handle_update_answer(ExamRoom rooms[], int max_rooms, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) return;
    cJSON *root = cJSON_Parse(payload);
    if (!root) return;

    const char *code = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "room_code"));
    cJSON *j_qid = cJSON_GetObjectItemCaseSensitive(root, "question_id");
    if (!j_qid) j_qid = cJSON_GetObjectItemCaseSensitive(root, "q_id");
    const char *opt = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "option"));
    if (!opt) opt = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "ans"));

    ExamRoom *room = find_room(rooms, max_rooms, code);
    if (!room || !opt || (!cJSON_IsNumber(j_qid) && !cJSON_IsString(j_qid))) {
        cJSON_Delete(root);
        return;
    }

    int q_id = cJSON_IsNumber(j_qid) ? j_qid->valueint : atoi(j_qid->valuestring);
    char chosen = (char)toupper((unsigned char)opt[0]);

    pthread_mutex_lock(&room->lock);
    if (strcmp(room->status, "in_progress") == 0) {
        int q_idx = -1;
        for (int i = 0; i < room->num_questions; i++) {
            if (room->questions[i].id == q_id) { q_idx = i; break; }
        }
        if (q_idx != -1 && (chosen >= 'A' && chosen <= 'D')) {
            for (int i = 0; i < room->participant_count; i++) {
                if (strcmp(room->participants[i].username, client->username) == 0 &&
                    !room->participants[i].is_submitted) {
                    room->participants[i].answers[q_idx] = chosen;
                    send_line(client->sock_fd, "ANSWER_ACK", "{\"status\":\"ok\"}");
                    break;
                }
            }
        }
    }
    pthread_mutex_unlock(&room->lock);
    cJSON_Delete(root);
}

void handle_submit_exam(sqlite3 *db, ExamRoom rooms[], int max_rooms, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) return;
    cJSON *root = cJSON_Parse(payload);
    if (!root) return;

    const char *code = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "room_code"));
    ExamRoom *room = find_room(rooms, max_rooms, code);
    if (!room) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Phong thi khong ton tai\"}");
        cJSON_Delete(root);
        return;
    }

    pthread_mutex_lock(&room->lock);
    RoomParticipant *target = NULL;
    for (int i = 0; i < room->participant_count; i++) {
        if (strcmp(room->participants[i].username, client->username) == 0) {
            target = &room->participants[i];
            break;
        }
    }

    if (!target || target->is_submitted) {
        pthread_mutex_unlock(&room->lock);
        cJSON_Delete(root);
        return;
    }

    cJSON *ans_map = cJSON_GetObjectItemCaseSensitive(root, "answers");
    if (cJSON_IsObject(ans_map)) {
        for (int i = 0; i < room->num_questions; i++) {
            char key[16];
            snprintf(key, sizeof(key), "%d", room->questions[i].id);
            const char *val = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(ans_map, key));
            if (val && val[0]) {
                target->answers[i] = (char)toupper((unsigned char)val[0]);
            }
        }
    }

    target->submitted_at = time(NULL);
    cJSON *personal_res = grade_single_participant(db, room, target);

    char *p_str = cJSON_PrintUnformatted(personal_res);
    send_line(client->sock_fd, "SUBMISSION_RESULT", p_str);
    free(p_str);
    cJSON_Delete(personal_res);

    // Live Leaderboard: Broadcast diem nhay truc tiep cho toan phong
    int submitted_cnt = 0;
    for (int i = 0; i < room->participant_count; i++) {
        if (room->participants[i].is_submitted) submitted_cnt++;
    }

    cJSON *live_msg = cJSON_CreateObject();
    cJSON_AddStringToObject(live_msg, "user_name", target->username);
    cJSON_AddNumberToObject(live_msg, "score", target->score);
    cJSON_AddNumberToObject(live_msg, "submitted_count", submitted_cnt);
    cJSON_AddNumberToObject(live_msg, "total_count", room->participant_count);
    cJSON_AddItemToObject(live_msg, "leaderboard", build_leaderboard_json(room));
    char *live_str = cJSON_PrintUnformatted(live_msg);

    for (int i = 0; i < room->participant_count; i++) {
        if (room->participants[i].sock_fd > 0) {
            send_line(room->participants[i].sock_fd, "LIVE_LEADERBOARD_UPDATE", live_str);
        }
    }
    free(live_str);
    cJSON_Delete(live_msg);

    int all_done = (submitted_cnt >= room->participant_count);
    pthread_mutex_unlock(&room->lock);

    if (all_done) {
        finish_and_broadcast_room(db, room);
    }
    cJSON_Delete(root);
}

void finish_and_broadcast_room(sqlite3 *db, ExamRoom *room) {
    if (!room) return;
    pthread_mutex_lock(&room->lock);
    if (strcmp(room->status, "finished") == 0) {
        pthread_mutex_unlock(&room->lock);
        return;
    }

    strcpy(room->status, "finished");
    room->ended_at = time(NULL);

    cJSON *personal_cache[MAX_ROOM_PARTICIPANTS] = {0};
    for (int i = 0; i < room->participant_count; i++) {
        if (!room->participants[i].is_submitted) {
            room->participants[i].submitted_at = room->ended_at;
            personal_cache[i] = grade_single_participant(db, room, &room->participants[i]);
        }
    }

    const char *sql_up = "UPDATE exam_rooms SET status = 'finished', ended_at = datetime('now') WHERE room_code = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql_up, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, room->room_code, -1, SQLITE_STATIC);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    cJSON *lb = build_leaderboard_json(room);
    for (int i = 0; i < room->participant_count; i++) {
        if (room->participants[i].sock_fd > 0) {
            cJSON *msg = cJSON_CreateObject();
            cJSON_AddStringToObject(msg, "room_code", room->room_code);
            cJSON_AddItemReferenceToObject(msg, "leaderboard", lb);
            if (personal_cache[i]) {
                cJSON_AddItemReferenceToObject(msg, "personal_result", personal_cache[i]);
            }
            char *out = cJSON_PrintUnformatted(msg);
            send_line(room->participants[i].sock_fd, "EXAM_FINISHED", out);
            free(out);
            cJSON_Delete(msg);
        }
        if (personal_cache[i]) cJSON_Delete(personal_cache[i]);
    }
    cJSON_Delete(lb);
    pthread_mutex_unlock(&room->lock);
}

void handle_submit_practice(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Chua dang nhap\"}");
        return;
    }
    cJSON *root = cJSON_Parse(payload);
    if (!root) return;

    cJSON *q_ids = cJSON_GetObjectItemCaseSensitive(root, "question_ids");
    cJSON *ans_map = cJSON_GetObjectItemCaseSensitive(root, "answers");
    cJSON *j_dur = cJSON_GetObjectItemCaseSensitive(root, "duration_seconds");
    int duration = cJSON_IsNumber(j_dur) ? j_dur->valueint : 0;

    if (!cJSON_IsArray(q_ids)) {
        cJSON_Delete(root);
        return;
    }

    int total = cJSON_GetArraySize(q_ids);
    int correct = 0;
    cJSON *details_arr = cJSON_CreateArray();

    const char *sql_q = "SELECT content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, explanation FROM questions WHERE id = ?;";
    sqlite3_stmt *stmt = NULL;

    for (int i = 0; i < total; i++) {
        cJSON *id_item = cJSON_GetArrayItem(q_ids, i);
        if (!cJSON_IsNumber(id_item)) continue;
        int qid = id_item->valueint;

        char key[16];
        snprintf(key, sizeof(key), "%d", qid);
        const char *u_ans_raw = cJSON_IsObject(ans_map)
                                ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(ans_map, key))
                                : NULL;
        char u_ans = (u_ans_raw && u_ans_raw[0]) ? (char)toupper((unsigned char)u_ans_raw[0]) : '\0';

        if (sqlite3_prepare_v2(db, sql_q, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, qid);
            if (sqlite3_step(stmt) == SQLITE_ROW) {
                const char *c_ans_str = (const char *)sqlite3_column_text(stmt, 5);
                char c_ans = c_ans_str ? (char)toupper((unsigned char)c_ans_str[0]) : '\0';
                int is_ok = (u_ans != '\0' && u_ans == c_ans) ? 1 : 0;
                if (is_ok) correct++;

                char u_str[2] = { u_ans, '\0' };
                cJSON *item = cJSON_CreateObject();
                cJSON_AddNumberToObject(item, "question_id", qid);
                cJSON_AddStringToObject(item, "content", (const char *)sqlite3_column_text(stmt, 0));
                cJSON_AddStringToObject(item, "option_a", (const char *)sqlite3_column_text(stmt, 1));
                cJSON_AddStringToObject(item, "option_b", (const char *)sqlite3_column_text(stmt, 2));
                cJSON_AddStringToObject(item, "option_c", (const char *)sqlite3_column_text(stmt, 3));
                cJSON_AddStringToObject(item, "option_d", (const char *)sqlite3_column_text(stmt, 4));
                cJSON_AddStringToObject(item, "user_answer", u_str);
                cJSON_AddStringToObject(item, "correct_answer", c_ans_str ? c_ans_str : "");
                cJSON_AddBoolToObject(item, "is_correct", is_ok);
                cJSON_AddStringToObject(item, "difficulty", (const char *)sqlite3_column_text(stmt, 6));
                cJSON_AddStringToObject(item, "category", (const char *)sqlite3_column_text(stmt, 7));
                const char *expl = (const char *)sqlite3_column_text(stmt, 8);
                cJSON_AddStringToObject(item, "explanation", expl ? expl : "");
                cJSON_AddItemToArray(details_arr, item);
            }
            sqlite3_finalize(stmt);
        }
    }

    double score = (total > 0) ? ((double)correct / total) * 10.0 : 0.0;
    score = (int)(score * 100 + 0.5) / 100.0;
    double pct = (total > 0) ? ((double)correct / total) * 100.0 : 0.0;
    pct = (int)(pct * 10 + 0.5) / 10.0;

    cJSON *hist_det = cJSON_CreateObject();
    cJSON_AddItemReferenceToObject(hist_det, "questions", details_arr);
    char *det_str = cJSON_PrintUnformatted(hist_det);

    const char *sql_ins =
        "INSERT INTO exam_history (user_name, exam_type, room_code, title, total_questions, "
        "correct_count, score, duration_seconds, details_json) "
        "VALUES (?, 'practice', NULL, 'Bài thi luyện tập cá nhân', ?, ?, ?, ?, ?);";
    if (sqlite3_prepare_v2(db, sql_ins, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, client->username, -1, SQLITE_STATIC);
        sqlite3_bind_int(stmt, 2, total);
        sqlite3_bind_int(stmt, 3, correct);
        sqlite3_bind_double(stmt, 4, score);
        sqlite3_bind_int(stmt, 5, duration);
        sqlite3_bind_text(stmt, 6, det_str, -1, SQLITE_STATIC);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
    free(det_str);
    cJSON_Delete(hist_det);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddBoolToObject(res, "success", 1);
    cJSON_AddNumberToObject(res, "score", score);
    cJSON_AddNumberToObject(res, "correct_count", correct);
    cJSON_AddNumberToObject(res, "total_questions", total);
    cJSON_AddNumberToObject(res, "percentage", pct);
    cJSON_AddItemToObject(res, "details", details_arr);

    char *out = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "PRACTICE_RESULT", out);
    free(out);
    cJSON_Delete(res);
    cJSON_Delete(root);
}

void handle_get_room_results(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Chua dang nhap\"}");
        return;
    }
    cJSON *root = cJSON_Parse(payload);
    if (!root) return;
    const char *code = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "room_code"));
    if (!code) { cJSON_Delete(root); return; }

    // Kiem tra quyen xem ket qua phong (Host, Admin, hoac thi sinh co tham gia phong)
    if (strcmp(client->role, "admin") != 0) {
        const char *sql_chk =
            "SELECT 1 FROM exam_rooms WHERE room_code = ? AND host_name = ? "
            "UNION SELECT 1 FROM room_participants WHERE room_code = ? AND user_name = ?;";
        sqlite3_stmt *chk_stmt = NULL;
        int allowed = 0;
        if (sqlite3_prepare_v2(db, sql_chk, -1, &chk_stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_text(chk_stmt, 1, code, -1, SQLITE_STATIC);
            sqlite3_bind_text(chk_stmt, 2, client->username, -1, SQLITE_STATIC);
            sqlite3_bind_text(chk_stmt, 3, code, -1, SQLITE_STATIC);
            sqlite3_bind_text(chk_stmt, 4, client->username, -1, SQLITE_STATIC);
            if (sqlite3_step(chk_stmt) == SQLITE_ROW) allowed = 1;
            sqlite3_finalize(chk_stmt);
        }
        if (!allowed) {
            send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Ban khong co quyen xem ket qua phong nay!\"}");
            cJSON_Delete(root);
            return;
        }
    }

    const char *sql =
        "SELECT user_name, is_submitted, score, correct_count, total_questions "
        "FROM room_participants WHERE room_code = ? "
        "ORDER BY score DESC, submitted_at ASC;";
    sqlite3_stmt *stmt = NULL;
    cJSON *arr = cJSON_CreateArray();
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, code, -1, SQLITE_STATIC);
        int rank = 1;
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            cJSON *row = cJSON_CreateObject();
            cJSON_AddNumberToObject(row, "rank", rank++);
            cJSON_AddStringToObject(row, "user_name", (const char *)sqlite3_column_text(stmt, 0));
            cJSON_AddBoolToObject(row, "is_submitted", sqlite3_column_int(stmt, 1));
            cJSON_AddNumberToObject(row, "score", sqlite3_column_double(stmt, 2));
            cJSON_AddNumberToObject(row, "correct_count", sqlite3_column_int(stmt, 3));
            cJSON_AddNumberToObject(row, "total_questions", sqlite3_column_int(stmt, 4));
            cJSON_AddNumberToObject(row, "time_taken_seconds", 0);
            cJSON_AddItemToArray(arr, row);
        }
        sqlite3_finalize(stmt);
    }

    cJSON *res = cJSON_CreateObject();
    cJSON_AddStringToObject(res, "room_code", code);
    cJSON_AddItemToObject(res, "leaderboard", arr);
    char *out = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "ROOM_RESULTS", out);
    free(out);
    cJSON_Delete(res);
    cJSON_Delete(root);
}

void handle_tab_switch(ExamRoom rooms[], int max_rooms, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) return;
    cJSON *root = cJSON_Parse(payload);
    if (!root) return;
    const char *code = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "room_code"));
    ExamRoom *room = find_room(rooms, max_rooms, code);
    if (!room) { cJSON_Delete(root); return; }

    pthread_mutex_lock(&room->lock);
    int host_fd = -1;
    int switches = 0;
    for (int i = 0; i < room->participant_count; i++) {
        if (room->participants[i].is_host) host_fd = room->participants[i].sock_fd;
        if (strcmp(room->participants[i].username, client->username) == 0) {
            room->participants[i].tab_switches++;
            switches = room->participants[i].tab_switches;
        }
    }
    if (host_fd > 0 && switches > 0) {
        cJSON *warn = cJSON_CreateObject();
        cJSON_AddStringToObject(warn, "user_name", client->username);
        cJSON_AddNumberToObject(warn, "tab_switches", switches);
        char *w_str = cJSON_PrintUnformatted(warn);
        send_line(host_fd, "CHEAT_WARNING", w_str);
        free(w_str);
        cJSON_Delete(warn);
    }
    pthread_mutex_unlock(&room->lock);
    cJSON_Delete(root);
}
