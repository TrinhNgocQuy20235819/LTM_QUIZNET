#include "exam_engine.h"
#include "logger.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

typedef struct {
    char username[MAX_USERNAME];
    double score;
    int correct_count;
    int wrong_count;
    int unanswered_count;
    int total_questions;
    int duration_seconds;
    int tab_switches;
} LeaderboardEntry;

static int cmp_leaderboard(const void *a, const void *b) {
    const LeaderboardEntry *pa = (const LeaderboardEntry *)a;
    const LeaderboardEntry *pb = (const LeaderboardEntry *)b;
    if (pb->score > pa->score) return 1;
    if (pb->score < pa->score) return -1;
    return pa->duration_seconds - pb->duration_seconds; // Cùng điểm -> ai làm nhanh hơn xếp trên
}

// Chấm điểm 1 thí sinh theo danh sách question_ids[] riêng của thí sinh đó (đã khóa room_lock bên ngoài)
static cJSON *grade_single_participant(sqlite3 *db, ExamRoom *room, Participant *p) {
    time_t now = time(NULL);
    if (p->submitted_at == 0) p->submitted_at = now;

    int duration = (p->started_at > 0) ? (int)(p->submitted_at - p->started_at) : 0;
    if (duration < 0) duration = 0;

    int correct = 0, wrong = 0, unanswered = 0;
    cJSON *details_arr = cJSON_CreateArray();
    cJSON *ans_obj = cJSON_CreateObject();

    const char *sql_q =
        "SELECT id, content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, IFNULL(explanation, '') "
        "FROM questions WHERE id = ?;";
    sqlite3_stmt *stmt_q = NULL;

    if (sqlite3_prepare_v2(db, sql_q, -1, &stmt_q, NULL) == SQLITE_OK) {
        for (int i = 0; i < p->num_questions; i++) {
            sqlite3_reset(stmt_q);
            sqlite3_bind_int(stmt_q, 1, p->question_ids[i]);
            if (sqlite3_step(stmt_q) == SQLITE_ROW) {
                int qid = sqlite3_column_int(stmt_q, 0);
                const char *c_ans_str = (const char *)sqlite3_column_text(stmt_q, 6);
                char c_ans = c_ans_str ? (char)toupper((unsigned char)c_ans_str[0]) : 'A';
                char u_ans = p->answers[i][0] ? (char)toupper((unsigned char)p->answers[i][0]) : '\0';

                int is_ok = 0;
                if (u_ans == '\0') {
                    unanswered++;
                } else if (u_ans == c_ans) {
                    correct++;
                    is_ok = 1;
                } else {
                    wrong++;
                }

                char u_str[2] = { u_ans, '\0' };
                if (u_ans != '\0') {
                    char key[16];
                    snprintf(key, sizeof(key), "%d", qid);
                    cJSON_AddStringToObject(ans_obj, key, u_str);
                }

                cJSON *item = cJSON_CreateObject();
                cJSON_AddNumberToObject(item, "question_id", qid);
                cJSON_AddStringToObject(item, "content", (const char *)sqlite3_column_text(stmt_q, 1));
                cJSON_AddStringToObject(item, "option_a", (const char *)sqlite3_column_text(stmt_q, 2));
                cJSON_AddStringToObject(item, "option_b", (const char *)sqlite3_column_text(stmt_q, 3));
                cJSON_AddStringToObject(item, "option_c", (const char *)sqlite3_column_text(stmt_q, 4));
                cJSON_AddStringToObject(item, "option_d", (const char *)sqlite3_column_text(stmt_q, 5));
                cJSON_AddStringToObject(item, "user_answer", u_str);
                cJSON_AddStringToObject(item, "correct_answer", c_ans_str ? c_ans_str : "");
                cJSON_AddBoolToObject(item, "is_correct", is_ok);
                cJSON_AddStringToObject(item, "difficulty", (const char *)sqlite3_column_text(stmt_q, 7));
                cJSON_AddStringToObject(item, "category", (const char *)sqlite3_column_text(stmt_q, 8));
                cJSON_AddStringToObject(item, "explanation", (const char *)sqlite3_column_text(stmt_q, 9));
                cJSON_AddItemToArray(details_arr, item);
            }
        }
        sqlite3_finalize(stmt_q);
    }

    int total = p->num_questions;
    double score = (total > 0) ? ((double)correct / total) * 10.0 : 0.0;
    score = (int)(score * 100 + 0.5) / 100.0;

    p->correct_count = correct;
    p->wrong_count = wrong;
    p->unanswered_count = unanswered;
    p->score = score;
    p->duration_seconds = duration;
    p->is_submitted = 1;

    struct tm tm_info;
    localtime_r(&p->submitted_at, &tm_info);
    char sub_str[32];
    strftime(sub_str, sizeof(sub_str), "%Y-%m-%d %H:%M:%S", &tm_info);

    char *ans_json = cJSON_PrintUnformatted(ans_obj);
    cJSON_Delete(ans_obj);

    const char *sql_up =
        "UPDATE participants "
        "SET answers_json=?, score=?, correct_count=?, wrong_count=?, unanswered_count=?, "
        "    total_questions=?, is_submitted=1, duration_seconds=?, submitted_at=? "
        "WHERE room_id=? AND user_id=?;";
    sqlite3_stmt *stmt_up = NULL;
    if (sqlite3_prepare_v2(db, sql_up, -1, &stmt_up, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt_up, 1, ans_json ? ans_json : "{}", -1, SQLITE_STATIC);
        sqlite3_bind_double(stmt_up, 2, score);
        sqlite3_bind_int(stmt_up, 3, correct);
        sqlite3_bind_int(stmt_up, 4, wrong);
        sqlite3_bind_int(stmt_up, 5, unanswered);
        sqlite3_bind_int(stmt_up, 6, total);
        sqlite3_bind_int(stmt_up, 7, duration);
        sqlite3_bind_text(stmt_up, 8, sub_str, -1, SQLITE_STATIC);
        sqlite3_bind_int(stmt_up, 9, room->room_id);
        sqlite3_bind_int(stmt_up, 10, p->user_id);
        sqlite3_step(stmt_up);
        sqlite3_finalize(stmt_up);
    }
    if (ans_json) free(ans_json);

    return details_arr;
}

/**
 * Cập nhật đáp án tạm thời của thí sinh trên RAM trong lúc làm bài (CMD: UPDATE_ANSWER).
 * Sử dụng pthread_mutex_lock bảo vệ dữ liệu phòng và gửi gói xác nhận `ANSWER_ACK`.
 */
void handle_update_answer(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    if (!root) return;

    cJSON *j_rid = cJSON_GetObjectItemCaseSensitive(root, "room_id");
    cJSON *j_qid = cJSON_GetObjectItemCaseSensitive(root, "question_id");
    const char *ans = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "answer"));
    if (!ans) ans = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "option"));

    if (!cJSON_IsNumber(j_rid) || !cJSON_IsNumber(j_qid) || !ans || strlen(ans) == 0) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Thieu room_id, question_id hoac answer!\"}");
        cJSON_Delete(root);
        return;
    }

    int room_id = j_rid->valueint;
    int qid = j_qid->valueint;
    char ch = (char)toupper((unsigned char)ans[0]);
    cJSON_Delete(root);

    if (ch != 'A' && ch != 'B' && ch != 'C' && ch != 'D') {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Dap an chi duoc la A, B, C hoac D!\"}");
        return;
    }

    pthread_mutex_lock(&g_rooms_mutex);
    ExamRoom *room = find_room_by_id(room_id);
    pthread_mutex_unlock(&g_rooms_mutex);

    if (!room || room->status != ROOM_IN_PROGRESS) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Phong khong ton tai hoac khong trong thoi gian lam bai!\"}");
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

    if (!p || p->is_submitted || p->started_at == 0) {
        pthread_mutex_unlock(&room->room_lock);
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Ban chua bat dau lam bai hoac da nop bai!\"}");
        return;
    }

    int q_idx = -1;
    for (int i = 0; i < p->num_questions; i++) {
        if (p->question_ids[i] == qid) {
            q_idx = i;
            break;
        }
    }

    if (q_idx >= 0) {
        p->answers[q_idx][0] = ch;
        p->answers[q_idx][1] = '\0';
        char ack[128];
        snprintf(ack, sizeof(ack), "{\"room_id\":%d,\"question_id\":%d,\"answer\":\"%c\",\"status\":\"saved\"}",
                 room_id, qid, ch);
        send_line(client->sock_fd, "ANSWER_ACK", ack);
    } else {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Cau hoi khong thuoc de thi cua ban!\"}");
    }
    pthread_mutex_unlock(&room->room_lock);
    (void)db;
}

// Hàm dùng chung chấm điểm, gửi kết quả nộp bài cho thí sinh và báo Giảng viên (đã khóa room_lock bên ngoài)
static void finalize_participant_submission(sqlite3 *db, ExamRoom *room, Participant *p,
                                            int target_fd, const char *uname,
                                            const char *resp_cmd, const char *reason) {
    cJSON *details = grade_single_participant(db, room, p);

    int can_show_scores = (strcmp(room->room_type, "practice") == 0 || room->scores_published);
    int can_show_details = (strcmp(room->room_type, "practice") == 0 || room->details_published);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "room_id", room->room_id);
    cJSON_AddStringToObject(res, "room_name", room->room_name);
    cJSON_AddNumberToObject(res, "total_questions", p->num_questions);
    cJSON_AddNumberToObject(res, "answered_count", p->num_questions - p->unanswered_count);
    cJSON_AddNumberToObject(res, "unanswered_count", p->unanswered_count);
    cJSON_AddNumberToObject(res, "duration_seconds", p->duration_seconds);
    cJSON_AddNumberToObject(res, "tab_switches", p->tab_switches);
    cJSON_AddBoolToObject(res, "scores_published", can_show_scores);
    cJSON_AddBoolToObject(res, "details_published", can_show_details);
    if (reason && *reason) cJSON_AddStringToObject(res, "reason", reason);

    if (can_show_scores) {
        cJSON_AddNumberToObject(res, "score", p->score);
        cJSON_AddNumberToObject(res, "correct_count", p->correct_count);
        cJSON_AddNumberToObject(res, "wrong_count", p->wrong_count);
    }
    if (can_show_details) {
        cJSON_AddItemToObject(res, "details", details);
    } else {
        cJSON_Delete(details);
    }

    if (target_fd > 0) {
        char *res_str = cJSON_PrintUnformatted(res);
        send_line(target_fd, resp_cmd, res_str);
        free(res_str);
    }
    cJSON_Delete(res);

    // Thông báo real-time cho Giảng viên đang mở Trang quản lý phòng thi
    for (int i = 0; i < room->participant_count; i++) {
        if (room->participants[i].is_host && room->participants[i].sock_fd > 0) {
            char notif[160];
            snprintf(notif, sizeof(notif), "{\"room_id\":%d,\"username\":\"%s\"}", room->room_id, uname ? uname : "");
            send_line(room->participants[i].sock_fd, "NEW_SUBMISSION", notif);
        }
    }

    // Nếu là phòng luyện tập cá nhân -> đánh dấu hoàn thành phòng luôn
    if (strcmp(room->room_type, "practice") == 0) {
        room->status = ROOM_FINISHED;
        const char *sql_fin = "UPDATE rooms SET status = 'finished' WHERE id = ?;";
        sqlite3_stmt *st = NULL;
        if (sqlite3_prepare_v2(db, sql_fin, -1, &st, NULL) == SQLITE_OK) {
            sqlite3_bind_int(st, 1, room->room_id);
            sqlite3_step(st);
            sqlite3_finalize(st);
        }
    }
}

/**
 * Xử lý thí sinh nộp bài sớm hoặc nộp bài luyện tập (CMD: SUBMIT_EXAM).
 * Chấm điểm ngay, lưu kết quả vào bảng `participants` và trả chi tiết đáp án + giải thích.
 */
void handle_submit_exam(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    cJSON *j_rid = root ? cJSON_GetObjectItemCaseSensitive(root, "room_id") : NULL;
    if (!cJSON_IsNumber(j_rid)) {
        send_line(client->sock_fd, "SUBMIT_ERR", "{\"message\":\"Thieu room_id hop le!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    int room_id = j_rid->valueint;

    pthread_mutex_lock(&g_rooms_mutex);
    ExamRoom *room = find_room_by_id(room_id);
    pthread_mutex_unlock(&g_rooms_mutex);

    if (!room || room->status != ROOM_IN_PROGRESS) {
        send_line(client->sock_fd, "SUBMIT_ERR", "{\"message\":\"Phong thi khong hop le hoac da dong!\"}");
        cJSON_Delete(root);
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

    if (!p || p->started_at == 0 || p->is_submitted) {
        pthread_mutex_unlock(&room->room_lock);
        send_line(client->sock_fd, "SUBMIT_ERR", "{\"message\":\"Chua bat dau lam bai hoac da nop bai roi!\"}");
        cJSON_Delete(root);
        return;
    }

    // Nếu client gửi kèm mảng answers cuối cùng lúc bấm nộp bài -> cập nhật nốt trước khi chấm
    cJSON *j_ans_map = cJSON_GetObjectItemCaseSensitive(root, "answers");
    if (cJSON_IsObject(j_ans_map)) {
        cJSON *item = NULL;
        cJSON_ArrayForEach(item, j_ans_map) {
            int qid = atoi(item->string);
            const char *val = cJSON_GetStringValue(item);
            if (val && strlen(val) > 0) {
                for (int k = 0; k < p->num_questions; k++) {
                    if (p->question_ids[k] == qid) {
                        p->answers[k][0] = (char)toupper((unsigned char)val[0]);
                        p->answers[k][1] = '\0';
                        break;
                    }
                }
            }
        }
    }
    cJSON_Delete(root);

    finalize_participant_submission(db, room, p, client->sock_fd, client->username, "SUBMIT_EXAM_OK", NULL);

    pthread_mutex_unlock(&room->room_lock);

    char log_det[128];
    snprintf(log_det, sizeof(log_det), "RoomID=%d | Score=%.2f | Correct=%d/%d",
             room_id, p->score, p->correct_count, p->num_questions);
    log_network_event(db, client, "SUBMIT_EXAM", "OK", log_det);
}

/**
 * Kết thúc phòng thi (khi tới giờ ended_at), tự động chấm điểm cho các thí sinh chưa nộp,
 * sắp xếp bảng xếp hạng Podium (Top 1-2-3) và broadcast gói tin `EXAM_FINISHED` cho cả phòng.
 */
void finish_and_broadcast_room(sqlite3 *db, ExamRoom *room) {
    pthread_mutex_lock(&room->room_lock);
    room->status = ROOM_FINISHED;

    const char *sql_fin = "UPDATE rooms SET status = 'finished' WHERE id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql_fin, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, room->room_id);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    LeaderboardEntry entries[MAX_PARTICIPANTS];
    int lb_count = 0;

    for (int i = 0; i < room->participant_count; i++) {
        Participant *p = &room->participants[i];
        if (p->is_host && strcmp(room->room_type, "exam") == 0) continue;

        if (!p->is_submitted && p->num_questions > 0) {
            cJSON *det = grade_single_participant(db, room, p);
            cJSON_Delete(det);
        }

        snprintf(entries[lb_count].username, sizeof(entries[lb_count].username), "%s", p->username);
        entries[lb_count].score = p->score;
        entries[lb_count].correct_count = p->correct_count;
        entries[lb_count].wrong_count = p->wrong_count;
        entries[lb_count].unanswered_count = p->unanswered_count;
        entries[lb_count].total_questions = p->num_questions;
        entries[lb_count].duration_seconds = p->duration_seconds;
        entries[lb_count].tab_switches = p->tab_switches;
        lb_count++;
    }

    qsort(entries, (size_t)lb_count, sizeof(LeaderboardEntry), cmp_leaderboard);

    int show_lb = (strcmp(room->room_type, "practice") == 0 || room->scores_published);
    cJSON *lb_arr = cJSON_CreateArray();
    if (show_lb) {
        for (int i = 0; i < lb_count; i++) {
            cJSON *e = cJSON_CreateObject();
            cJSON_AddNumberToObject(e, "rank", i + 1);
            cJSON_AddStringToObject(e, "username", entries[i].username);
            cJSON_AddNumberToObject(e, "score", entries[i].score);
            cJSON_AddNumberToObject(e, "correct_count", entries[i].correct_count);
            cJSON_AddNumberToObject(e, "wrong_count", entries[i].wrong_count);
            cJSON_AddNumberToObject(e, "unanswered_count", entries[i].unanswered_count);
            cJSON_AddNumberToObject(e, "total_questions", entries[i].total_questions);
            cJSON_AddNumberToObject(e, "duration_seconds", entries[i].duration_seconds);
            cJSON_AddNumberToObject(e, "tab_switches", entries[i].tab_switches);
            cJSON_AddItemToArray(lb_arr, e);
        }
    }

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "room_id", room->room_id);
    cJSON_AddStringToObject(res, "room_name", room->room_name);
    cJSON_AddBoolToObject(res, "scores_published", show_lb);
    cJSON_AddItemToObject(res, "leaderboard", lb_arr);

    char *res_str = cJSON_PrintUnformatted(res);
    cJSON_Delete(res);

    if (res_str) {
        for (int i = 0; i < room->participant_count; i++) {
            if (room->participants[i].sock_fd > 0) {
                send_line(room->participants[i].sock_fd, "EXAM_FINISHED", res_str);
            }
        }
        free(res_str);
    }
    pthread_mutex_unlock(&room->room_lock);
}

/**
 * Truy vấn bảng xếp hạng điểm số của một phòng thi từ SQLite (CMD: GET_ROOM_RESULTS).
 */
void handle_get_room_results(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    cJSON *j_rid = root ? cJSON_GetObjectItemCaseSensitive(root, "room_id") : NULL;
    if (!cJSON_IsNumber(j_rid)) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Thieu room_id!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    int room_id = j_rid->valueint;
    cJSON_Delete(root);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "room_id", room_id);

    // 1. Lấy thông tin phòng thi & sĩ số whitelist
    int whitelist_total = 0;
    const char *room_sql =
        "SELECT r.room_name, r.duration_minutes, (r.easy_count + r.medium_count + r.hard_count), "
        "       r.status, IFNULL(r.started_at, ''), IFNULL(r.ended_at, ''), IFNULL(r.allowed_users_json, '[]') "
        "FROM rooms r WHERE r.id = ?;";
    sqlite3_stmt *r_stmt = NULL;
    if (sqlite3_prepare_v2(db, room_sql, -1, &r_stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(r_stmt, 1, room_id);
        if (sqlite3_step(r_stmt) == SQLITE_ROW) {
            cJSON *room_obj = cJSON_CreateObject();
            cJSON_AddStringToObject(room_obj, "room_name", (const char *)sqlite3_column_text(r_stmt, 0));
            cJSON_AddNumberToObject(room_obj, "duration_minutes", sqlite3_column_int(r_stmt, 1));
            cJSON_AddNumberToObject(room_obj, "question_count", sqlite3_column_int(r_stmt, 2));
            cJSON_AddStringToObject(room_obj, "status", (const char *)sqlite3_column_text(r_stmt, 3));
            cJSON_AddStringToObject(room_obj, "started_at", (const char *)sqlite3_column_text(r_stmt, 4));
            cJSON_AddStringToObject(room_obj, "ended_at", (const char *)sqlite3_column_text(r_stmt, 5));

            const char *wl_json = (const char *)sqlite3_column_text(r_stmt, 6);
            cJSON *wl_arr = wl_json ? cJSON_Parse(wl_json) : NULL;
            if (cJSON_IsArray(wl_arr)) {
                whitelist_total = cJSON_GetArraySize(wl_arr);
            }
            if (wl_arr) cJSON_Delete(wl_arr);

            cJSON_AddItemToObject(res, "room", room_obj);
        }
        sqlite3_finalize(r_stmt);
    }

    // 2. Lấy bảng xếp hạng + tính thống kê
    const char *sql =
        "SELECT u.id, u.username, IFNULL(s.full_name, u.username), IFNULL(s.student_code, ''), "
        "       p.score, p.correct_count, p.wrong_count, p.unanswered_count, p.total_questions, "
        "       p.duration_seconds, p.is_submitted "
        "FROM participants p "
        "JOIN users u ON p.user_id = u.id "
        "LEFT JOIN students s ON u.id = s.user_id "
        "WHERE p.room_id = ? AND p.is_submitted = 1 "
        "ORDER BY p.score DESC, p.duration_seconds ASC;";

    sqlite3_stmt *stmt = NULL;
    cJSON *arr = cJSON_CreateArray();
    int rank = 1;
    int submitted_count = 0;
    double sum_score = 0.0, max_score = 0.0, min_score = 10.0;
    int pass_count = 0;
    int dist_excellent = 0, dist_good = 0, dist_average = 0, dist_weak = 0;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, room_id);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            double score = sqlite3_column_double(stmt, 4);
            if (submitted_count == 0 || score > max_score) max_score = score;
            if (submitted_count == 0 || score < min_score) min_score = score;
            sum_score += score;
            submitted_count++;

            if (score >= 5.0) pass_count++;
            if (score >= 8.5) dist_excellent++;
            else if (score >= 7.0) dist_good++;
            else if (score >= 5.0) dist_average++;
            else dist_weak++;

            cJSON *e = cJSON_CreateObject();
            cJSON_AddNumberToObject(e, "rank", rank++);
            cJSON_AddNumberToObject(e, "user_id", sqlite3_column_int(stmt, 0));
            cJSON_AddStringToObject(e, "username", (const char *)sqlite3_column_text(stmt, 1));
            cJSON_AddStringToObject(e, "full_name", (const char *)sqlite3_column_text(stmt, 2));
            cJSON_AddStringToObject(e, "student_code", (const char *)sqlite3_column_text(stmt, 3));
            cJSON_AddNumberToObject(e, "score", score);
            cJSON_AddNumberToObject(e, "correct_count", sqlite3_column_int(stmt, 5));
            cJSON_AddNumberToObject(e, "wrong_count", sqlite3_column_int(stmt, 6));
            cJSON_AddNumberToObject(e, "unanswered_count", sqlite3_column_int(stmt, 7));
            cJSON_AddNumberToObject(e, "total_questions", sqlite3_column_int(stmt, 8));
            cJSON_AddNumberToObject(e, "duration_seconds", sqlite3_column_int(stmt, 9));
            cJSON_AddNumberToObject(e, "is_submitted", sqlite3_column_int(stmt, 10));
            cJSON_AddItemToArray(arr, e);
        }
        sqlite3_finalize(stmt);
    }

    if (submitted_count == 0) {
        min_score = 0.0;
    }

    cJSON *stats = cJSON_CreateObject();
    cJSON_AddNumberToObject(stats, "total_whitelist", whitelist_total > submitted_count ? whitelist_total : submitted_count);
    cJSON_AddNumberToObject(stats, "submitted_count", submitted_count);
    cJSON_AddNumberToObject(stats, "avg_score", submitted_count > 0 ? (sum_score / submitted_count) : 0.0);
    cJSON_AddNumberToObject(stats, "max_score", max_score);
    cJSON_AddNumberToObject(stats, "min_score", min_score);
    cJSON_AddNumberToObject(stats, "pass_count", pass_count);

    cJSON *dist = cJSON_CreateObject();
    cJSON_AddNumberToObject(dist, "excellent", dist_excellent);
    cJSON_AddNumberToObject(dist, "good", dist_good);
    cJSON_AddNumberToObject(dist, "average", dist_average);
    cJSON_AddNumberToObject(dist, "weak", dist_weak);
    cJSON_AddItemToObject(stats, "distribution", dist);

    cJSON_AddItemToObject(res, "stats", stats);
    cJSON_AddItemToObject(res, "leaderboard", arr);

    char *out = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "ROOM_RESULTS_OK", out);
    free(out);
    cJSON_Delete(res);
}

/**
 * Ghi nhận hành vi thí sinh rời tab/cửa sổ trong lúc thi (CMD: TAB_SWITCH).
 * Tăng bộ đếm vi phạm và đẩy cảnh báo `TAB_SWITCH_ALERT` ngay tới màn hình Giảng viên (Host).
 */
void handle_tab_switch(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) return;
    cJSON *root = cJSON_Parse(payload);
    cJSON *j_rid = root ? cJSON_GetObjectItemCaseSensitive(root, "room_id") : NULL;
    if (!cJSON_IsNumber(j_rid)) {
        if (root) cJSON_Delete(root);
        return;
    }
    int room_id = j_rid->valueint;
    cJSON_Delete(root);

    pthread_mutex_lock(&g_rooms_mutex);
    ExamRoom *room = find_room_by_id(room_id);
    pthread_mutex_unlock(&g_rooms_mutex);
    if (!room || room->status != ROOM_IN_PROGRESS) return;

    pthread_mutex_lock(&room->room_lock);
    int host_fd = -1;
    int count = 0;
    int auto_submitted = 0;
    Participant *target_p = NULL;
    for (int i = 0; i < room->participant_count; i++) {
        if (room->participants[i].is_host) host_fd = room->participants[i].sock_fd;
        if (room->participants[i].user_id == client->user_id && !room->participants[i].is_host) {
            target_p = &room->participants[i];
        }
    }
    if (target_p && !target_p->is_submitted && target_p->started_at > 0) {
        target_p->tab_switches++;
        count = target_p->tab_switches;
        if (count > 3 && strcmp(room->room_type, "exam") == 0) {
            auto_submitted = 1;
        }
    }
    if (host_fd > 0 && count > 0) {
        char alert[240];
        snprintf(alert, sizeof(alert),
                 "{\"room_id\":%d,\"username\":\"%s\",\"tab_switches\":%d,\"auto_submitted\":%s}",
                 room_id, client->username, count, auto_submitted ? "true" : "false");
        send_line(host_fd, "TAB_SWITCH_ALERT", alert);
    }
    if (count > 0) {
        char ack[200];
        snprintf(ack, sizeof(ack),
                 "{\"room_id\":%d,\"tab_switches\":%d,\"max_allowed\":3,\"auto_submitted\":%s}",
                 room_id, count, auto_submitted ? "true" : "false");
        send_line(client->sock_fd, "TAB_SWITCH_ACK", ack);
    }
    if (auto_submitted && target_p) {
        finalize_participant_submission(db, room, target_p, client->sock_fd, client->username,
                                        "FORCE_AUTO_SUBMIT", "MAX_TAB_SWITCH");
    }
    pthread_mutex_unlock(&room->room_lock);

    char log_det[128];
    snprintf(log_det, sizeof(log_det), "RoomID=%d | TabSwitchCount=%d%s",
             room_id, count, auto_submitted ? " | AUTO_SUBMITTED" : "");
    log_network_event(db, client, auto_submitted ? "AUTO_SUBMIT_TAB_SWITCH" : "TAB_SWITCH", "WARN", log_det);
}

void handle_get_my_room_result(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    cJSON *j_rid = root ? cJSON_GetObjectItemCaseSensitive(root, "room_id") : NULL;
    cJSON *j_uid = root ? cJSON_GetObjectItemCaseSensitive(root, "user_id") : NULL;
    if (!cJSON_IsNumber(j_rid)) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Thieu room_id hop le!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    int room_id = j_rid->valueint;
    int req_uid = cJSON_IsNumber(j_uid) ? j_uid->valueint : client->user_id;
    if (root) cJSON_Delete(root);

    const char *sql =
        "SELECT r.room_name, r.host_id, r.room_type, IFNULL(r.scores_published, 0), IFNULL(r.details_published, 0), "
        "       p.score, p.correct_count, p.wrong_count, p.unanswered_count, p.total_questions, p.duration_seconds, "
        "       p.question_ids_json, p.answers_json, u.username, "
        "       r.status, IFNULL(h.username, ''), r.duration_minutes, IFNULL(r.started_at, ''), IFNULL(r.ended_at, '') "
        "FROM participants p "
        "JOIN rooms r ON p.room_id = r.id "
        "JOIN users u ON p.user_id = u.id "
        "LEFT JOIN users h ON r.host_id = h.id "
        "WHERE p.room_id = ? AND p.user_id = ? AND p.is_submitted = 1;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return;
    sqlite3_bind_int(stmt, 1, room_id);
    sqlite3_bind_int(stmt, 2, req_uid);

    if (sqlite3_step(stmt) != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Chua co du lieu bai nop trong phong nay!\"}");
        return;
    }

    int host_id = sqlite3_column_int(stmt, 1);
    int is_host_or_admin = (host_id == client->user_id || strcmp(client->role, "admin") == 0);
    if (req_uid != client->user_id && !is_host_or_admin) {
        sqlite3_finalize(stmt);
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Khong co quyen xem bai thi cua nguoi khac!\"}");
        return;
    }

    const char *room_name = (const char *)sqlite3_column_text(stmt, 0);
    const char *rtype = (const char *)sqlite3_column_text(stmt, 2);
    int scores_pub = (is_host_or_admin || strcmp(rtype, "practice") == 0 || sqlite3_column_int(stmt, 3) == 1);
    int details_pub = (is_host_or_admin || strcmp(rtype, "practice") == 0 || sqlite3_column_int(stmt, 4) == 1);

    int total_q = sqlite3_column_int(stmt, 9);
    int unans = sqlite3_column_int(stmt, 8);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "room_id", room_id);
    cJSON_AddStringToObject(res, "room_name", room_name ? room_name : "");
    cJSON_AddStringToObject(res, "status", (const char *)sqlite3_column_text(stmt, 14));
    cJSON_AddStringToObject(res, "host_name", (const char *)sqlite3_column_text(stmt, 15));
    cJSON_AddNumberToObject(res, "duration_minutes", sqlite3_column_int(stmt, 16));
    cJSON_AddStringToObject(res, "started_at", (const char *)sqlite3_column_text(stmt, 17));
    cJSON_AddStringToObject(res, "ended_at", (const char *)sqlite3_column_text(stmt, 18));
    cJSON_AddStringToObject(res, "username", (const char *)sqlite3_column_text(stmt, 13));
    cJSON_AddNumberToObject(res, "total_questions", total_q);
    cJSON_AddNumberToObject(res, "answered_count", total_q - unans);
    cJSON_AddNumberToObject(res, "unanswered_count", unans);
    cJSON_AddNumberToObject(res, "duration_seconds", sqlite3_column_int(stmt, 10));
    cJSON_AddBoolToObject(res, "scores_published", scores_pub);
    cJSON_AddBoolToObject(res, "details_published", details_pub);

    if (scores_pub) {
        cJSON_AddNumberToObject(res, "score", sqlite3_column_double(stmt, 5));
        cJSON_AddNumberToObject(res, "correct_count", sqlite3_column_int(stmt, 6));
        cJSON_AddNumberToObject(res, "wrong_count", sqlite3_column_int(stmt, 7));
    }

    if (details_pub) {
        cJSON *qids_arr = cJSON_Parse((const char *)sqlite3_column_text(stmt, 11));
        cJSON *ans_obj = cJSON_Parse((const char *)sqlite3_column_text(stmt, 12));
        cJSON *details = cJSON_CreateArray();

        if (cJSON_IsArray(qids_arr)) {
            const char *sql_q =
                "SELECT id, content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, IFNULL(explanation, '') "
                "FROM questions WHERE id = ?;";
            sqlite3_stmt *st_q = NULL;
            if (sqlite3_prepare_v2(db, sql_q, -1, &st_q, NULL) == SQLITE_OK) {
                int n = cJSON_GetArraySize(qids_arr);
                for (int i = 0; i < n; i++) {
                    int qid = cJSON_GetArrayItem(qids_arr, i)->valueint;
                    sqlite3_reset(st_q);
                    sqlite3_bind_int(st_q, 1, qid);
                    if (sqlite3_step(st_q) == SQLITE_ROW) {
                        char qid_key[16];
                        snprintf(qid_key, sizeof(qid_key), "%d", qid);
                        const char *u_ans = ans_obj ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(ans_obj, qid_key)) : NULL;
                        const char *c_ans = (const char *)sqlite3_column_text(st_q, 6);
                        int is_ok = (u_ans && c_ans && toupper((unsigned char)u_ans[0]) == toupper((unsigned char)c_ans[0])) ? 1 : 0;

                        cJSON *item = cJSON_CreateObject();
                        cJSON_AddNumberToObject(item, "question_id", qid);
                        cJSON_AddStringToObject(item, "content", (const char *)sqlite3_column_text(st_q, 1));
                        cJSON_AddStringToObject(item, "option_a", (const char *)sqlite3_column_text(st_q, 2));
                        cJSON_AddStringToObject(item, "option_b", (const char *)sqlite3_column_text(st_q, 3));
                        cJSON_AddStringToObject(item, "option_c", (const char *)sqlite3_column_text(st_q, 4));
                        cJSON_AddStringToObject(item, "option_d", (const char *)sqlite3_column_text(st_q, 5));
                        cJSON_AddStringToObject(item, "user_answer", u_ans ? u_ans : "");
                        cJSON_AddStringToObject(item, "correct_answer", c_ans ? c_ans : "");
                        cJSON_AddBoolToObject(item, "is_correct", is_ok);
                        cJSON_AddStringToObject(item, "difficulty", (const char *)sqlite3_column_text(st_q, 7));
                        cJSON_AddStringToObject(item, "category", (const char *)sqlite3_column_text(st_q, 8));
                        cJSON_AddStringToObject(item, "explanation", (const char *)sqlite3_column_text(st_q, 9));
                        cJSON_AddItemToArray(details, item);
                    }
                }
                sqlite3_finalize(st_q);
            }
        }
        if (qids_arr) cJSON_Delete(qids_arr);
        if (ans_obj) cJSON_Delete(ans_obj);
        cJSON_AddItemToObject(res, "details", details);
    }

    sqlite3_finalize(stmt);
    char *out = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "MY_ROOM_RESULT_OK", out);
    free(out);
    cJSON_Delete(res);
}