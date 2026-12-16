/* [TV3] exam_engine.c - Engine làm bài (Mutex), chấm điểm theo đề riêng & Leaderboard */
#include "exam_engine.h"
#include "auth_question.h"
#include "logger.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <pthread.h>

// Khóa mutex khi cập nhật đáp án và ghi lịch sử làm bài đa luồng
static pthread_mutex_t g_exam_mutex = PTHREAD_MUTEX_INITIALIZER;

// Chấm điểm dựa trên bộ câu hỏi đã random riêng cho từng thí sinh
cJSON *exam_grade_participant(ExamRoom *r, RoomParticipant *p, int save_to_db) {
    pthread_mutex_lock(&g_exam_mutex);

    if (!p->assigned_questions) {
        assign_random_questions_to_participant(r, p);
    }

    int correct_count = 0;
    int total_q = cJSON_GetArraySize(p->assigned_questions);
    cJSON *details = cJSON_CreateArray();

    cJSON *q = NULL;
    cJSON_ArrayForEach(q, p->assigned_questions) {
        int qid = cJSON_GetObjectItemCaseSensitive(q, "id")->valueint;
        char qid_str[32];
        snprintf(qid_str, sizeof(qid_str), "%d", qid);

        const char *user_ans = "";
        if (p->answers) {
            cJSON *ua = cJSON_GetObjectItemCaseSensitive(p->answers, qid_str);
            if (cJSON_IsString(ua) && ua->valuestring) user_ans = ua->valuestring;
        }
        const char *correct_ans = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "correct_answer"));
        if (!correct_ans) correct_ans = "A";

        int is_corr = (strcasecmp(user_ans, correct_ans) == 0);
        if (is_corr) correct_count++;

        cJSON *d = cJSON_CreateObject();
        cJSON_AddNumberToObject(d, "question_id", qid);
        cJSON_AddStringToObject(d, "content", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "content")));
        cJSON_AddStringToObject(d, "option_a", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "option_a")));
        cJSON_AddStringToObject(d, "option_b", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "option_b")));
        cJSON_AddStringToObject(d, "option_c", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "option_c")));
        cJSON_AddStringToObject(d, "option_d", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "option_d")));
        cJSON_AddStringToObject(d, "user_answer", user_ans);
        cJSON_AddStringToObject(d, "correct_answer", correct_ans);
        cJSON_AddBoolToObject(d, "is_correct", is_corr);
        cJSON_AddStringToObject(d, "difficulty", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "difficulty")));
        cJSON_AddStringToObject(d, "category", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "category")));
        const char *expl = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "explanation"));
        cJSON_AddStringToObject(d, "explanation", expl ? expl : "");
        cJSON_AddItemToArray(details, d);
    }

    double score = (total_q > 0) ? ((double)correct_count / (double)total_q) * 10.0 : 0.0;
    score = ((int)(score * 100.0 + 0.5)) / 100.0;

    p->score = score;
    p->correct_count = correct_count;
    p->total_questions = total_q;
    if (!p->is_submitted) {
        p->is_submitted = 1;
        p->submitted_at = time(NULL);
    }

    if (save_to_db) {
        char *ans_json = p->answers ? cJSON_PrintUnformatted(p->answers) : strdup("{}");
        char *q_json = p->assigned_questions ? cJSON_PrintUnformatted(p->assigned_questions) : strdup("[]");

        const char *up_sql =
            "INSERT OR REPLACE INTO room_participants "
            "(room_code, user_name, submitted_at, is_submitted, score, correct_count, total_questions, answers_json, assigned_questions_json) "
            "VALUES (?, ?, datetime('now', 'localtime'), 1, ?, ?, ?, ?, ?);";
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(g_db, up_sql, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, r->room_code, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 2, p->user_name, -1, SQLITE_STATIC);
            sqlite3_bind_double(stmt, 3, p->score);
            sqlite3_bind_int(stmt, 4, p->correct_count);
            sqlite3_bind_int(stmt, 5, p->total_questions);
            sqlite3_bind_text(stmt, 6, ans_json, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 7, q_json, -1, SQLITE_STATIC);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
        free(ans_json);
        free(q_json);

        int ans_count = p->answers ? cJSON_GetArraySize(p->answers) : 0;
        if (!p->is_host || ans_count > 0) {
            int dur = (r->started_at > 0 && p->submitted_at >= r->started_at)
                      ? (int)(p->submitted_at - r->started_at)
                      : r->duration_seconds;
            if (dur <= 0) dur = 1;

            char title[256];
            snprintf(title, sizeof(title), "Phòng thi: %s (%s)", r->room_name, r->room_code);

            cJSON *hist_detail = cJSON_CreateObject();
            cJSON_AddItemToObject(hist_detail, "questions", cJSON_Duplicate(details, 1));
            cJSON_AddStringToObject(hist_detail, "room_code", r->room_code);
            cJSON_AddStringToObject(hist_detail, "room_name", r->room_name);
            char *detail_str = cJSON_PrintUnformatted(hist_detail);

            const char *hsql =
                "INSERT INTO exam_history (user_name, exam_type, room_code, title, total_questions, correct_count, score, duration_seconds, details_json) "
                "VALUES (?, 'room', ?, ?, ?, ?, ?, ?, ?);";
            if (sqlite3_prepare_v2(g_db, hsql, -1, &stmt, NULL) == SQLITE_OK) {
                sqlite3_bind_text(stmt, 1, p->user_name, -1, SQLITE_STATIC);
                sqlite3_bind_text(stmt, 2, r->room_code, -1, SQLITE_STATIC);
                sqlite3_bind_text(stmt, 3, title, -1, SQLITE_STATIC);
                sqlite3_bind_int(stmt, 4, p->total_questions);
                sqlite3_bind_int(stmt, 5, p->correct_count);
                sqlite3_bind_double(stmt, 6, p->score);
                sqlite3_bind_int(stmt, 7, dur);
                sqlite3_bind_text(stmt, 8, detail_str ? detail_str : "{}", -1, SQLITE_STATIC);
                sqlite3_step(stmt);
                sqlite3_finalize(stmt);
            }
            if (detail_str) free(detail_str);
            cJSON_Delete(hist_detail);
        }
    }

    pthread_mutex_unlock(&g_exam_mutex);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "score", p->score);
    cJSON_AddNumberToObject(res, "correct_count", p->correct_count);
    cJSON_AddNumberToObject(res, "total_questions", p->total_questions);
    cJSON_AddItemToObject(res, "details", details);
    return res;
}

// Xếp hạng thí sinh theo điểm giảm dần, bằng điểm thì thời gian nộp nhanh hơn xếp trên
cJSON *room_calculate_leaderboard_json(ExamRoom *r) {
    RoomParticipant *list[MAX_PARTICIPANTS];
    int count = 0;

    int non_host_count = 0;
    for (int i = 0; i < MAX_PARTICIPANTS; i++) {
        if (r->participants[i].used && !r->participants[i].is_host) {
            non_host_count++;
        }
    }

    for (int i = 0; i < MAX_PARTICIPANTS; i++) {
        if (!r->participants[i].used) continue;
        if (non_host_count > 0 && r->participants[i].is_host) {
            int ans_cnt = r->participants[i].answers ? cJSON_GetArraySize(r->participants[i].answers) : 0;
            if (ans_cnt == 0) continue;
        }
        list[count++] = &r->participants[i];
    }

    for (int i = 0; i < count - 1; i++) {
        for (int j = i + 1; j < count; j++) {
            int ti = (r->started_at > 0 && list[i]->submitted_at >= r->started_at) ? (int)(list[i]->submitted_at - r->started_at) : r->duration_seconds;
            int tj = (r->started_at > 0 && list[j]->submitted_at >= r->started_at) ? (int)(list[j]->submitted_at - r->started_at) : r->duration_seconds;
            if (list[j]->score > list[i]->score || (list[j]->score == list[i]->score && tj < ti)) {
                RoomParticipant *tmp = list[i];
                list[i] = list[j];
                list[j] = tmp;
            }
        }
    }

    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < count; i++) {
        RoomParticipant *p = list[i];
        int time_taken = (r->started_at > 0 && p->submitted_at >= r->started_at)
                         ? (int)(p->submitted_at - r->started_at)
                         : r->duration_seconds;
        if (time_taken < 0) time_taken = 0;

        cJSON *item = cJSON_CreateObject();
        cJSON_AddNumberToObject(item, "rank", i + 1);
        cJSON_AddStringToObject(item, "user_name", p->user_name);
        cJSON_AddBoolToObject(item, "is_host", p->is_host);
        cJSON_AddBoolToObject(item, "is_submitted", p->is_submitted);
        cJSON_AddNumberToObject(item, "score", p->score);
        cJSON_AddNumberToObject(item, "correct_count", p->correct_count);
        cJSON_AddNumberToObject(item, "total_questions", p->total_questions > 0 ? p->total_questions : r->num_questions);
        cJSON_AddNumberToObject(item, "time_taken_seconds", time_taken);
        cJSON_AddItemToArray(arr, item);
    }
    return arr;
}

// Cập nhật lựa chọn đáp án tạm trên RAM khi còn thời gian và gửi ANSWER_SAVED
void exam_ws_update_answer(ClientSession *c, ExamRoom *r, RoomParticipant *p, cJSON *root) {
    if (strcmp(r->status, "in_progress") != 0 || p->is_submitted) return;

    cJSON *qid_item = cJSON_GetObjectItemCaseSensitive(root, "question_id");
    const char *opt = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "option"));
    char qid_str[32] = "";
    if (cJSON_IsNumber(qid_item)) snprintf(qid_str, sizeof(qid_str), "%d", qid_item->valueint);
    else if (cJSON_IsString(qid_item)) snprintf(qid_str, sizeof(qid_str), "%s", qid_item->valuestring);

    if (strlen(qid_str) > 0 && opt && strlen(opt) > 0) {
        char upper_opt[4] = {(char)toupper((unsigned char)opt[0]), '\0'};

        pthread_mutex_lock(&g_exam_mutex);
        if (!p->answers) p->answers = cJSON_CreateObject();
        cJSON_DeleteItemFromObjectCaseSensitive(p->answers, qid_str);
        cJSON_AddStringToObject(p->answers, qid_str, upper_opt);
        pthread_mutex_unlock(&g_exam_mutex);

        cJSON *ack = cJSON_CreateObject();
        cJSON_AddStringToObject(ack, "type", "ANSWER_SAVED");
        cJSON_AddStringToObject(ack, "question_id", qid_str);
        cJSON_AddStringToObject(ack, "option", upper_opt);
        ws_send_json(c->sock_fd, ack);
        cJSON_Delete(ack);
    }
    
}

// Xử lý nộp bài sớm: chấm điểm ngay và tự kết thúc phòng nếu toàn bộ SV đã nộp
void exam_ws_submit_exam(ClientSession *c, ExamRoom *r, RoomParticipant *p, cJSON *root) {
    if (p->is_submitted) {
        cJSON *alr = cJSON_CreateObject();
        cJSON_AddStringToObject(alr, "type", "ALREADY_SUBMITTED");
        cJSON_AddStringToObject(alr, "message", "Bạn đã nộp bài rồi!");
        ws_send_json(c->sock_fd, alr);
        cJSON_Delete(alr);
        return;
    }

    cJSON *inc = cJSON_GetObjectItemCaseSensitive(root, "answers");
    if (cJSON_IsObject(inc)) {
        pthread_mutex_lock(&g_exam_mutex);
        if (!p->answers) p->answers = cJSON_CreateObject();
        cJSON *item = NULL;
        cJSON_ArrayForEach(item, inc) {
            if (item->string && cJSON_IsString(item) && item->valuestring) {
                char uopt[4] = {(char)toupper((unsigned char)item->valuestring[0]), '\0'};
                cJSON_DeleteItemFromObjectCaseSensitive(p->answers, item->string);
                cJSON_AddStringToObject(p->answers, item->string, uopt);
            }
        }
        pthread_mutex_unlock(&g_exam_mutex);
    }

    cJSON *grade_info = exam_grade_participant(r, p, 1);
    log_network_event(c, "SUBMIT_EXAM", r->room_code);

    cJSON *sub_res = cJSON_CreateObject();
    cJSON_AddStringToObject(sub_res, "type", "SUBMISSION_RESULT");
    cJSON_AddNumberToObject(sub_res, "score", p->score);
    cJSON_AddNumberToObject(sub_res, "correct_count", p->correct_count);
    cJSON_AddNumberToObject(sub_res, "total_questions", p->total_questions);
    cJSON_AddItemToObject(sub_res, "details", cJSON_Duplicate(cJSON_GetObjectItemCaseSensitive(grade_info, "details"), 1));
    char msg_buf[128];
    snprintf(msg_buf, sizeof(msg_buf), "Nộp bài thành công! Bạn trả lời đúng %d/%d câu.", p->correct_count, p->total_questions);
    cJSON_AddStringToObject(sub_res, "message", msg_buf);
    ws_send_json(c->sock_fd, sub_res);
    cJSON_Delete(sub_res);
    cJSON_Delete(grade_info);

    int submitted_students = 0;
    int total_students = 0;
    int submitted_all = 0;
    for (int i = 0; i < MAX_PARTICIPANTS; i++) {
        if (!r->participants[i].used) continue;
        if (r->participants[i].is_submitted) submitted_all++;
        if (!r->participants[i].is_host) {
            total_students++;
            if (r->participants[i].is_submitted) submitted_students++;
        }
    }

    cJSON *notif = cJSON_CreateObject();
    cJSON_AddStringToObject(notif, "type", "PARTICIPANT_SUBMITTED_NOTIFICATION");
    cJSON_AddStringToObject(notif, "user_name", c->username);
    cJSON_AddNumberToObject(notif, "submitted_count", total_students > 0 ? submitted_students : submitted_all);
    cJSON_AddNumberToObject(notif, "total_count", total_students > 0 ? total_students : r->participant_count);
    room_broadcast(r, notif);
    cJSON_Delete(notif);

    if ((total_students > 0 && submitted_students >= total_students) ||
        (total_students == 0 && submitted_all >= r->participant_count)) {
        room_end_exam(r, "ALL_SUBMITTED");
    }
}

/* ================= CÁC LỆNH TCP DÒNG CỦA THÀNH VIÊN 3 ================= */
void handle_update_answer_cmd(ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Chua dang nhap\"}");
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
    RoomParticipant *p = room_find_or_add_participant(r, client->username, 0);
    if (p) exam_ws_update_answer(client, r, p, root);
    if (root) cJSON_Delete(root);
    send_line(client->sock_fd, "ANSWER_ACK", "{\"status\":\"saved\"}");
}

void handle_submit_exam_cmd(ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Chua dang nhap\"}");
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
    RoomParticipant *p = room_find_or_add_participant(r, client->username, 0);
    cJSON *g = exam_grade_participant(r, p, 1);
    char *s = cJSON_PrintUnformatted(g);
    send_line(client->sock_fd, "SUBMIT_EXAM_OK", s);
    free(s);
    cJSON_Delete(g);
    if (root) cJSON_Delete(root);
}

void handle_submit_practice_cmd(ClientSession *client, const char *payload) {
    send_line(client->sock_fd, "SUBMIT_PRACTICE_OK", payload ? payload : "{}");
}

void handle_get_room_results_cmd(ClientSession *client, const char *payload) {
    cJSON *root = cJSON_Parse(payload);
    const char *code = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "room_code")) : NULL;
    ExamRoom *r = room_find(code);
    if (!r) {
        if (root) cJSON_Delete(root);
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay phong thi\"}");
        return;
    }
    cJSON *lb = room_calculate_leaderboard_json(r);
    char *s = cJSON_PrintUnformatted(lb);
    send_line(client->sock_fd, "ROOM_RESULTS", s);
    free(s);
    cJSON_Delete(lb);
    if (root) cJSON_Delete(root);
}

/* ================= CÁC API HTTP REST CỦA THÀNH VIÊN 3 ================= */
void api_get_room_results(int fd, const char *room_code) {
    ExamRoom *r = room_find(room_code);
    if (!r) {
        http_send_error(fd, 404, "Không tìm thấy phòng thi này!");
        return;
    }
    if (strcmp(r->status, "finished") != 0) {
        http_send_error(fd, 400, "Phòng thi chưa kết thúc, chưa thể xem bảng kết quả chính thức!");
        return;
    }
    cJSON *res = cJSON_CreateObject();
    cJSON_AddStringToObject(res, "room_code", r->room_code);
    cJSON_AddStringToObject(res, "room_name", r->room_name);
    cJSON_AddNumberToObject(res, "duration_minutes", r->duration_minutes);
    cJSON_AddNumberToObject(res, "total_questions", r->num_questions);
    cJSON_AddItemToObject(res, "leaderboard", room_calculate_leaderboard_json(r));
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

// Chấm bài thi luyện tập cá nhân và lưu kết quả vào bảng exam_history
void api_practice_submit(int fd, const char *body) {
    cJSON *root = cJSON_Parse(body);
    if (!root) {
        http_send_error(fd, 400, "JSON không hợp lệ!");
        return;
    }
    const char *user_name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "user_name"));
    cJSON *q_ids = cJSON_GetObjectItemCaseSensitive(root, "question_ids");
    cJSON *answers = cJSON_GetObjectItemCaseSensitive(root, "answers");
    cJSON *j_dur = cJSON_GetObjectItemCaseSensitive(root, "duration_seconds");
    int dur_sec = cJSON_IsNumber(j_dur) ? j_dur->valueint : 60;

    if (!cJSON_IsArray(q_ids) || cJSON_GetArraySize(q_ids) == 0) {
        cJSON_Delete(root);
        http_send_error(fd, 400, "Danh sách câu hỏi trống!");
        return;
    }

    int total_q = cJSON_GetArraySize(q_ids);
    int correct_count = 0;
    cJSON *details = cJSON_CreateArray();

    const char *sql = "SELECT id, content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, explanation FROM questions WHERE id = ?;";
    cJSON *qid_item = NULL;
    cJSON_ArrayForEach(qid_item, q_ids) {
        int qid = qid_item->valueint;
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, qid);
            if (sqlite3_step(stmt) == SQLITE_ROW) {
                char qid_str[32];
                snprintf(qid_str, sizeof(qid_str), "%d", qid);
                const char *user_ans = "";
                if (cJSON_IsObject(answers)) {
                    cJSON *ua = cJSON_GetObjectItemCaseSensitive(answers, qid_str);
                    if (cJSON_IsString(ua) && ua->valuestring) user_ans = ua->valuestring;
                }
                const char *corr_ans = (const char *)sqlite3_column_text(stmt, 6);
                int is_corr = (corr_ans && strcasecmp(user_ans, corr_ans) == 0);
                if (is_corr) correct_count++;

                cJSON *d = cJSON_CreateObject();
                cJSON_AddNumberToObject(d, "question_id", qid);
                cJSON_AddStringToObject(d, "content", (const char *)sqlite3_column_text(stmt, 1));
                cJSON_AddStringToObject(d, "option_a", (const char *)sqlite3_column_text(stmt, 2));
                cJSON_AddStringToObject(d, "option_b", (const char *)sqlite3_column_text(stmt, 3));
                cJSON_AddStringToObject(d, "option_c", (const char *)sqlite3_column_text(stmt, 4));
                cJSON_AddStringToObject(d, "option_d", (const char *)sqlite3_column_text(stmt, 5));
                cJSON_AddStringToObject(d, "user_answer", user_ans);
                cJSON_AddStringToObject(d, "correct_answer", corr_ans ? corr_ans : "A");
                cJSON_AddBoolToObject(d, "is_correct", is_corr);
                cJSON_AddStringToObject(d, "difficulty", (const char *)sqlite3_column_text(stmt, 7));
                cJSON_AddStringToObject(d, "category", (const char *)sqlite3_column_text(stmt, 8));
                const char *expl = (const char *)sqlite3_column_text(stmt, 9);
                cJSON_AddStringToObject(d, "explanation", expl ? expl : "");
                cJSON_AddItemToArray(details, d);
            }
            sqlite3_finalize(stmt);
        }
    }

    double score = (total_q > 0) ? ((double)correct_count / (double)total_q) * 10.0 : 0.0;
    score = ((int)(score * 100.0 + 0.5)) / 100.0;
    double pct = (total_q > 0) ? ((double)correct_count / (double)total_q) * 100.0 : 0.0;
    pct = ((int)(pct * 10.0 + 0.5)) / 10.0;

    char title[128];
    snprintf(title, sizeof(title), "Luyện tập (%d câu hỏi)", total_q);
    cJSON *hist_detail = cJSON_CreateObject();
    cJSON_AddItemToObject(hist_detail, "questions", cJSON_Duplicate(details, 1));
    char *detail_str = cJSON_PrintUnformatted(hist_detail);

    const char *ins_sql =
        "INSERT INTO exam_history (user_name, exam_type, room_code, title, total_questions, correct_count, score, duration_seconds, details_json) "
        "VALUES (?, 'practice', NULL, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, ins_sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, user_name ? user_name : "sinhvien1", -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, title, -1, SQLITE_STATIC);
        sqlite3_bind_int(stmt, 3, total_q);
        sqlite3_bind_int(stmt, 4, correct_count);
        sqlite3_bind_double(stmt, 5, score);
        sqlite3_bind_int(stmt, 6, dur_sec);
        sqlite3_bind_text(stmt, 7, detail_str ? detail_str : "{}", -1, SQLITE_STATIC);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
    if (detail_str) free(detail_str);
    cJSON_Delete(hist_detail);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddBoolToObject(res, "success", 1);
    cJSON_AddNumberToObject(res, "score", score);
    cJSON_AddNumberToObject(res, "correct_count", correct_count);
    cJSON_AddNumberToObject(res, "total_questions", total_q);
    cJSON_AddNumberToObject(res, "percentage", pct);
    cJSON_AddItemToObject(res, "details", details);
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
    cJSON_Delete(root);
}
