#include "analytics.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/**
 * Lấy danh sách lịch sử các bài thi / luyện tập đã nộp của người dùng (CMD: GET_HISTORY).
 * Truy vấn trực tiếp từ `participants JOIN rooms` (hỗ trợ lọc room_type: all/exam/practice).
 */
void handle_get_history(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    const char *type_filter = "all";
    cJSON *root = cJSON_Parse(payload);
    if (root) {
        const char *t = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "room_type"));
        if (t && strlen(t) > 0) type_filter = t;
    }

    const char *sql =
        "SELECT p.id, p.room_id, r.room_name, r.room_type, r.question_category, "
        "       p.score, p.correct_count, p.wrong_count, p.unanswered_count, p.total_questions, "
        "       p.duration_seconds, IFNULL(p.submitted_at, '') "
        "FROM participants p "
        "JOIN rooms r ON p.room_id = r.id "
        "WHERE p.user_id = ? AND p.is_submitted = 1 "
        "  AND (? = 'all' OR r.room_type = ?) "
        "ORDER BY p.submitted_at DESC;";

    sqlite3_stmt *stmt = NULL;
    cJSON *arr = cJSON_CreateArray();

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, client->user_id);
        sqlite3_bind_text(stmt, 2, type_filter, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, type_filter, -1, SQLITE_STATIC);

        while (sqlite3_step(stmt) == SQLITE_ROW) {
            cJSON *item = cJSON_CreateObject();
            cJSON_AddNumberToObject(item, "participant_id", sqlite3_column_int(stmt, 0));
            cJSON_AddNumberToObject(item, "room_id", sqlite3_column_int(stmt, 1));
            cJSON_AddStringToObject(item, "room_name", (const char *)sqlite3_column_text(stmt, 2));
            cJSON_AddStringToObject(item, "room_type", (const char *)sqlite3_column_text(stmt, 3));
            cJSON_AddStringToObject(item, "question_category", (const char *)sqlite3_column_text(stmt, 4));
            cJSON_AddNumberToObject(item, "score", sqlite3_column_double(stmt, 5));
            cJSON_AddNumberToObject(item, "correct_count", sqlite3_column_int(stmt, 6));
            cJSON_AddNumberToObject(item, "wrong_count", sqlite3_column_int(stmt, 7));
            cJSON_AddNumberToObject(item, "unanswered_count", sqlite3_column_int(stmt, 8));
            cJSON_AddNumberToObject(item, "total_questions", sqlite3_column_int(stmt, 9));
            cJSON_AddNumberToObject(item, "duration_seconds", sqlite3_column_int(stmt, 10));
            cJSON_AddStringToObject(item, "submitted_at", (const char *)sqlite3_column_text(stmt, 11));
            cJSON_AddItemToArray(arr, item);
        }
        sqlite3_finalize(stmt);
    }

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "total", cJSON_GetArraySize(arr));
    cJSON_AddItemToObject(res, "history", arr);

    char *out = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "HISTORY_LIST", out);
    free(out);
    cJSON_Delete(res);
    if (root) cJSON_Delete(root);
}

/**
 * Xem chi tiết từng câu hỏi, đáp án đã chọn, đáp án đúng và giải thích của 1 bài đã nộp (CMD: GET_HISTORY_DETAIL).
 * Kiểm tra p.user_id = client->user_id AND p.is_submitted = 1 để đảm bảo không xem lén bài chưa nộp.
 */
void handle_get_history_detail(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    cJSON *j_pid = root ? cJSON_GetObjectItemCaseSensitive(root, "participant_id") : NULL;
    if (!cJSON_IsNumber(j_pid)) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Thieu participant_id!\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    int pid = j_pid->valueint;
    cJSON_Delete(root);

    int is_staff = (strcmp(client->role, "teacher") == 0 || strcmp(client->role, "admin") == 0);

    const char *sql = is_staff
        ? "SELECT p.id, r.room_name, p.score, p.correct_count, p.wrong_count, p.unanswered_count, "
          "       p.total_questions, p.duration_seconds, p.question_ids_json, p.answers_json, "
          "       r.room_type, IFNULL(r.details_published, 0), u.username, IFNULL(s.full_name, u.username) "
          "FROM participants p "
          "JOIN rooms r ON p.room_id = r.id "
          "JOIN users u ON p.user_id = u.id "
          "LEFT JOIN students s ON u.id = s.user_id "
          "WHERE p.id = ? AND p.is_submitted = 1;"
        : "SELECT p.id, r.room_name, p.score, p.correct_count, p.wrong_count, p.unanswered_count, "
          "       p.total_questions, p.duration_seconds, p.question_ids_json, p.answers_json, "
          "       r.room_type, IFNULL(r.details_published, 0), u.username, IFNULL(s.full_name, u.username) "
          "FROM participants p "
          "JOIN rooms r ON p.room_id = r.id "
          "JOIN users u ON p.user_id = u.id "
          "LEFT JOIN students s ON u.id = s.user_id "
          "WHERE p.id = ? AND p.user_id = ? AND p.is_submitted = 1;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) return;

    sqlite3_bind_int(stmt, 1, pid);
    if (!is_staff) {
        sqlite3_bind_int(stmt, 2, client->user_id);
    }

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const char *rtype = (const char *)sqlite3_column_text(stmt, 10);
        int details_pub = sqlite3_column_int(stmt, 11);
        if (!is_staff && rtype && strcmp(rtype, "exam") == 0 && details_pub == 0) {
            sqlite3_finalize(stmt);
            send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Giang vien chua cong bo chi tiet bai lam!\"}");
            return;
        }
        const char *uname = (const char *)sqlite3_column_text(stmt, 12);
        const char *fname = (const char *)sqlite3_column_text(stmt, 13);
        cJSON *res = cJSON_CreateObject();
        cJSON_AddNumberToObject(res, "participant_id", sqlite3_column_int(stmt, 0));
        cJSON_AddStringToObject(res, "room_name", (const char *)sqlite3_column_text(stmt, 1));
        cJSON_AddStringToObject(res, "username", uname ? uname : "");
        cJSON_AddStringToObject(res, "full_name", fname ? fname : "");
        cJSON_AddNumberToObject(res, "score", sqlite3_column_double(stmt, 2));
        cJSON_AddNumberToObject(res, "correct_count", sqlite3_column_int(stmt, 3));
        cJSON_AddNumberToObject(res, "wrong_count", sqlite3_column_int(stmt, 4));
        cJSON_AddNumberToObject(res, "unanswered_count", sqlite3_column_int(stmt, 5));
        cJSON_AddNumberToObject(res, "total_questions", sqlite3_column_int(stmt, 6));
        cJSON_AddNumberToObject(res, "duration_seconds", sqlite3_column_int(stmt, 7));

        cJSON *qids_arr = cJSON_Parse((const char *)sqlite3_column_text(stmt, 8));
        cJSON *ans_obj = cJSON_Parse((const char *)sqlite3_column_text(stmt, 9));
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
        char *out = cJSON_PrintUnformatted(res);
        send_line(client->sock_fd, "HISTORY_DETAIL", out);
        free(out);
        cJSON_Delete(res);
    } else {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay bai thi!\"}");
    }
    sqlite3_finalize(stmt);
}

/**
 * Tổng hợp chỉ số KPI (điểm TB, cao nhất, % chính xác) và dữ liệu cho 3 biểu đồ Chart.js (CMD: GET_ANALYTICS):
 *  1. Line Chart: Biến động điểm số qua từng bài thi (`score_trend`)
 *  2. Bar Chart: Tỷ lệ làm đúng theo 3 mức độ khó (`difficulty_accuracy`)
 *  3. Doughnut Chart: Tổng số câu đúng / sai / chưa làm
 */
void handle_get_analytics(sqlite3 *db, ClientSession *client) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    const char *sql =
        "SELECT r.room_name, p.score, p.correct_count, p.wrong_count, p.unanswered_count, "
        "       p.total_questions, IFNULL(p.submitted_at, ''), p.question_ids_json, p.answers_json "
        "FROM participants p "
        "JOIN rooms r ON p.room_id = r.id "
        "WHERE p.user_id = ? AND p.is_submitted = 1 "
        "ORDER BY p.submitted_at ASC;";

    int total_exams = 0;
    double sum_score = 0.0, max_score = 0.0;
    int sum_correct = 0, sum_wrong = 0, sum_unanswered = 0, sum_questions = 0;

    int easy_total = 0, easy_ok = 0;
    int med_total = 0, med_ok = 0;
    int hard_total = 0, hard_ok = 0;

    cJSON *trend_arr = cJSON_CreateArray();
    sqlite3_stmt *stmt = NULL;
    sqlite3_stmt *st_q = NULL;
    sqlite3_prepare_v2(db, "SELECT difficulty, correct_answer FROM questions WHERE id = ?;", -1, &st_q, NULL);

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, client->user_id);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *rname = (const char *)sqlite3_column_text(stmt, 0);
            double sc = sqlite3_column_double(stmt, 1);
            int c_cnt = sqlite3_column_int(stmt, 2);
            int w_cnt = sqlite3_column_int(stmt, 3);
            int u_cnt = sqlite3_column_int(stmt, 4);
            int t_cnt = sqlite3_column_int(stmt, 5);
            const char *sub_at = (const char *)sqlite3_column_text(stmt, 6);

            total_exams++;
            sum_score += sc;
            if (sc > max_score) max_score = sc;
            sum_correct += c_cnt;
            sum_wrong += w_cnt;
            sum_unanswered += u_cnt;
            sum_questions += t_cnt;

            cJSON *pt = cJSON_CreateObject();
            cJSON_AddStringToObject(pt, "label", rname ? rname : "");
            cJSON_AddStringToObject(pt, "title", rname ? rname : "");
            cJSON_AddNumberToObject(pt, "score", sc);
            cJSON_AddNumberToObject(pt, "correct_count", c_cnt);
            cJSON_AddNumberToObject(pt, "total_questions", t_cnt);
            cJSON_AddStringToObject(pt, "date", sub_at ? sub_at : "");
            cJSON_AddItemToArray(trend_arr, pt);

            // Tính tỷ lệ chính xác theo từng độ khó cho Bar Chart
            cJSON *qids_arr = cJSON_Parse((const char *)sqlite3_column_text(stmt, 7));
            cJSON *ans_obj = cJSON_Parse((const char *)sqlite3_column_text(stmt, 8));
            if (st_q && cJSON_IsArray(qids_arr)) {
                int n = cJSON_GetArraySize(qids_arr);
                for (int i = 0; i < n; i++) {
                    int qid = cJSON_GetArrayItem(qids_arr, i)->valueint;
                    sqlite3_reset(st_q);
                    sqlite3_bind_int(st_q, 1, qid);
                    if (sqlite3_step(st_q) == SQLITE_ROW) {
                        const char *diff = (const char *)sqlite3_column_text(st_q, 0);
                        const char *c_ans = (const char *)sqlite3_column_text(st_q, 1);
                        char key[16];
                        snprintf(key, sizeof(key), "%d", qid);
                        const char *u_ans = ans_obj ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(ans_obj, key)) : NULL;
                        int is_ok = (u_ans && c_ans && toupper((unsigned char)u_ans[0]) == toupper((unsigned char)c_ans[0])) ? 1 : 0;

                        if (diff && strcmp(diff, "easy") == 0) { easy_total++; easy_ok += is_ok; }
                        else if (diff && strcmp(diff, "medium") == 0) { med_total++; med_ok += is_ok; }
                        else if (diff && strcmp(diff, "hard") == 0) { hard_total++; hard_ok += is_ok; }
                    }
                }
            }
            if (qids_arr) cJSON_Delete(qids_arr);
            if (ans_obj) cJSON_Delete(ans_obj);
        }
        sqlite3_finalize(stmt);
    }
    if (st_q) sqlite3_finalize(st_q);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "total_exams", total_exams);
    cJSON_AddNumberToObject(res, "avg_score", total_exams > 0 ? ((int)((sum_score / total_exams) * 100 + 0.5) / 100.0) : 0.0);
    cJSON_AddNumberToObject(res, "max_score", max_score);
    cJSON_AddNumberToObject(res, "highest_score", max_score);
    cJSON_AddNumberToObject(res, "overall_accuracy", sum_questions > 0 ? ((int)(((double)sum_correct / sum_questions) * 1000 + 0.5) / 10.0) : 0.0);
    cJSON_AddNumberToObject(res, "total_correct", sum_correct);
    cJSON_AddNumberToObject(res, "total_wrong", sum_wrong);
    cJSON_AddNumberToObject(res, "total_unanswered", sum_unanswered);

    cJSON *diff_acc = cJSON_CreateObject();
    cJSON_AddNumberToObject(diff_acc, "easy", easy_total > 0 ? ((int)(((double)easy_ok / easy_total) * 1000 + 0.5) / 10.0) : 0.0);
    cJSON_AddNumberToObject(diff_acc, "medium", med_total > 0 ? ((int)(((double)med_ok / med_total) * 1000 + 0.5) / 10.0) : 0.0);
    cJSON_AddNumberToObject(diff_acc, "hard", hard_total > 0 ? ((int)(((double)hard_ok / hard_total) * 1000 + 0.5) / 10.0) : 0.0);
    cJSON_AddItemToObject(res, "difficulty_accuracy", diff_acc);

    cJSON *diff_stats = cJSON_CreateObject();
    cJSON *ds_e = cJSON_CreateObject(); cJSON_AddNumberToObject(ds_e, "correct", easy_ok); cJSON_AddNumberToObject(ds_e, "total", easy_total); cJSON_AddItemToObject(diff_stats, "easy", ds_e);
    cJSON *ds_m = cJSON_CreateObject(); cJSON_AddNumberToObject(ds_m, "correct", med_ok); cJSON_AddNumberToObject(ds_m, "total", med_total); cJSON_AddItemToObject(diff_stats, "medium", ds_m);
    cJSON *ds_h = cJSON_CreateObject(); cJSON_AddNumberToObject(ds_h, "correct", hard_ok); cJSON_AddNumberToObject(ds_h, "total", hard_total); cJSON_AddItemToObject(diff_stats, "hard", ds_h);
    cJSON_AddItemToObject(res, "difficulty_stats", diff_stats);

    cJSON *dist_obj = cJSON_CreateObject();
    cJSON_AddNumberToObject(dist_obj, "correct", sum_correct);
    cJSON_AddNumberToObject(dist_obj, "wrong", sum_wrong + sum_unanswered);
    cJSON_AddNumberToObject(dist_obj, "unanswered", sum_unanswered);
    cJSON_AddItemToObject(res, "results_distribution", dist_obj);

    cJSON_AddItemToObject(res, "score_trend", trend_arr);

    char *out = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "ANALYTICS_DATA", out);
    free(out);
    cJSON_Delete(res);
}

/**
 * Thống kê tổng hợp kết quả sinh viên cho Giảng viên / Admin (CMD: GET_TEACHER_ANALYTICS).
 * Hỗ trợ lọc theo `student` ("all" hoặc username) và `room_type` ("all", "exam", "practice").
 */
void handle_get_teacher_analytics(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    if (strcmp(client->role, "teacher") != 0 && strcmp(client->role, "admin") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Giang vien hoac Admin moi co quyen xem thong ke sinh vien!\"}");
        return;
    }

    const char *student_filter = "all";
    const char *type_filter = "all";
    cJSON *root = cJSON_Parse(payload);
    if (root) {
        const char *st = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "student"));
        const char *rt = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "room_type"));
        if (st && strlen(st) > 0) student_filter = st;
        if (rt && strlen(rt) > 0) type_filter = rt;
    }

    // 1. Bảng tổng hợp theo từng sinh viên (chỉ lấy role = 'student')
    const char *sql_summary =
        "SELECT u.username, IFNULL(s.full_name, u.username), "
        "       COUNT(p.id) AS total_exams, "
        "       SUM(CASE WHEN r.room_type = 'exam' THEN 1 ELSE 0 END) AS room_exams, "
        "       SUM(CASE WHEN r.room_type = 'practice' THEN 1 ELSE 0 END) AS practice_exams, "
        "       AVG(p.score) AS avg_score, "
        "       MAX(p.score) AS highest_score, "
        "       SUM(p.correct_count) AS sum_correct, "
        "       SUM(p.total_questions) AS sum_total, "
        "       MAX(IFNULL(p.submitted_at, '')) AS last_at "
        "FROM participants p "
        "JOIN users u ON p.user_id = u.id "
        "LEFT JOIN students s ON u.id = s.user_id "
        "JOIN rooms r ON p.room_id = r.id "
        "WHERE p.is_submitted = 1 AND u.role = 'student' "
        "  AND (? = 'all' OR r.room_type = ?) "
        "GROUP BY u.id "
        "ORDER BY avg_score DESC, total_exams DESC;";

    cJSON *summary_arr = cJSON_CreateArray();
    sqlite3_stmt *st_sum = NULL;
    if (sqlite3_prepare_v2(db, sql_summary, -1, &st_sum, NULL) == SQLITE_OK) {
        sqlite3_bind_text(st_sum, 1, type_filter, -1, SQLITE_STATIC);
        sqlite3_bind_text(st_sum, 2, type_filter, -1, SQLITE_STATIC);
        while (sqlite3_step(st_sum) == SQLITE_ROW) {
            int s_correct = sqlite3_column_int(st_sum, 7);
            int s_total = sqlite3_column_int(st_sum, 8);
            double acc = s_total > 0 ? ((int)(((double)s_correct / s_total) * 1000 + 0.5) / 10.0) : 0.0;

            cJSON *item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "user_name", (const char *)sqlite3_column_text(st_sum, 0));
            cJSON_AddStringToObject(item, "full_name", (const char *)sqlite3_column_text(st_sum, 1));
            cJSON_AddNumberToObject(item, "total_exams", sqlite3_column_int(st_sum, 2));
            cJSON_AddNumberToObject(item, "room_exams", sqlite3_column_int(st_sum, 3));
            cJSON_AddNumberToObject(item, "practice_exams", sqlite3_column_int(st_sum, 4));
            cJSON_AddNumberToObject(item, "avg_score", sqlite3_column_double(st_sum, 5));
            cJSON_AddNumberToObject(item, "highest_score", sqlite3_column_double(st_sum, 6));
            cJSON_AddNumberToObject(item, "accuracy", acc);
            cJSON_AddStringToObject(item, "last_completed_at", (const char *)sqlite3_column_text(st_sum, 9));
            cJSON_AddItemToArray(summary_arr, item);
        }
        sqlite3_finalize(st_sum);
    }

    // 2. Chi tiết các bài đã nộp + KPI + 3 biểu đồ (lọc theo student_filter và type_filter)
    const char *sql_sub =
        "SELECT p.id, u.username, IFNULL(s.full_name, u.username), r.room_name, r.room_type, "
        "       p.score, p.correct_count, p.wrong_count, p.unanswered_count, p.total_questions, "
        "       p.duration_seconds, IFNULL(p.submitted_at, ''), p.question_ids_json, p.answers_json "
        "FROM participants p "
        "JOIN users u ON p.user_id = u.id "
        "LEFT JOIN students s ON u.id = s.user_id "
        "JOIN rooms r ON p.room_id = r.id "
        "WHERE p.is_submitted = 1 AND u.role = 'student' "
        "  AND (? = 'all' OR u.username = ?) "
        "  AND (? = 'all' OR r.room_type = ?) "
        "ORDER BY p.submitted_at ASC;";

    int total_exams = 0;
    double sum_score = 0.0, highest_score = 0.0;
    int sum_correct = 0, sum_wrong = 0, sum_unanswered = 0, sum_questions = 0;
    int easy_total = 0, easy_ok = 0, med_total = 0, med_ok = 0, hard_total = 0, hard_ok = 0;

    cJSON *trend_arr = cJSON_CreateArray();
    cJSON *submissions_arr = cJSON_CreateArray();

    sqlite3_stmt *st_sub = NULL;
    sqlite3_stmt *st_q = NULL;
    sqlite3_prepare_v2(db, "SELECT difficulty, correct_answer FROM questions WHERE id = ?;", -1, &st_q, NULL);

    if (sqlite3_prepare_v2(db, sql_sub, -1, &st_sub, NULL) == SQLITE_OK) {
        sqlite3_bind_text(st_sub, 1, student_filter, -1, SQLITE_STATIC);
        sqlite3_bind_text(st_sub, 2, student_filter, -1, SQLITE_STATIC);
        sqlite3_bind_text(st_sub, 3, type_filter, -1, SQLITE_STATIC);
        sqlite3_bind_text(st_sub, 4, type_filter, -1, SQLITE_STATIC);

        while (sqlite3_step(st_sub) == SQLITE_ROW) {
            int pid = sqlite3_column_int(st_sub, 0);
            const char *uname = (const char *)sqlite3_column_text(st_sub, 1);
            const char *fname = (const char *)sqlite3_column_text(st_sub, 2);
            const char *rname = (const char *)sqlite3_column_text(st_sub, 3);
            const char *rtype = (const char *)sqlite3_column_text(st_sub, 4);
            double sc = sqlite3_column_double(st_sub, 5);
            int c_cnt = sqlite3_column_int(st_sub, 6);
            int w_cnt = sqlite3_column_int(st_sub, 7);
            int u_cnt = sqlite3_column_int(st_sub, 8);
            int t_cnt = sqlite3_column_int(st_sub, 9);
            int dur = sqlite3_column_int(st_sub, 10);
            const char *sub_at = (const char *)sqlite3_column_text(st_sub, 11);

            total_exams++;
            sum_score += sc;
            if (sc > highest_score) highest_score = sc;
            sum_correct += c_cnt;
            sum_wrong += w_cnt;
            sum_unanswered += u_cnt;
            sum_questions += t_cnt;

            cJSON *pt = cJSON_CreateObject();
            char lbl[160];
            snprintf(lbl, sizeof(lbl), "%s (%s)", rname ? rname : "", uname ? uname : "");
            cJSON_AddStringToObject(pt, "label", lbl);
            cJSON_AddStringToObject(pt, "title", lbl);
            cJSON_AddNumberToObject(pt, "score", sc);
            cJSON_AddNumberToObject(pt, "correct_count", c_cnt);
            cJSON_AddNumberToObject(pt, "total_questions", t_cnt);
            cJSON_AddStringToObject(pt, "date", sub_at ? sub_at : "");
            cJSON_AddItemToArray(trend_arr, pt);

            cJSON *sub_item = cJSON_CreateObject();
            cJSON_AddNumberToObject(sub_item, "id", pid);
            cJSON_AddNumberToObject(sub_item, "participant_id", pid);
            cJSON_AddStringToObject(sub_item, "user_name", uname ? uname : "");
            cJSON_AddStringToObject(sub_item, "full_name", fname ? fname : "");
            cJSON_AddStringToObject(sub_item, "exam_type", (rtype && strcmp(rtype, "exam") == 0) ? "room" : "practice");
            cJSON_AddStringToObject(sub_item, "room_type", rtype ? rtype : "exam");
            cJSON_AddStringToObject(sub_item, "title", rname ? rname : "");
            cJSON_AddNumberToObject(sub_item, "score", sc);
            cJSON_AddNumberToObject(sub_item, "correct_count", c_cnt);
            cJSON_AddNumberToObject(sub_item, "total_questions", t_cnt);
            cJSON_AddNumberToObject(sub_item, "duration_seconds", dur);
            cJSON_AddStringToObject(sub_item, "completed_at", sub_at ? sub_at : "");
            cJSON_AddItemToArray(submissions_arr, sub_item);

            cJSON *qids_arr = cJSON_Parse((const char *)sqlite3_column_text(st_sub, 12));
            cJSON *ans_obj = cJSON_Parse((const char *)sqlite3_column_text(st_sub, 13));
            if (st_q && cJSON_IsArray(qids_arr)) {
                int n = cJSON_GetArraySize(qids_arr);
                for (int i = 0; i < n; i++) {
                    int qid = cJSON_GetArrayItem(qids_arr, i)->valueint;
                    sqlite3_reset(st_q);
                    sqlite3_bind_int(st_q, 1, qid);
                    if (sqlite3_step(st_q) == SQLITE_ROW) {
                        const char *diff = (const char *)sqlite3_column_text(st_q, 0);
                        const char *c_ans = (const char *)sqlite3_column_text(st_q, 1);
                        char key[16];
                        snprintf(key, sizeof(key), "%d", qid);
                        const char *u_ans = ans_obj ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(ans_obj, key)) : NULL;
                        int is_ok = (u_ans && c_ans && toupper((unsigned char)u_ans[0]) == toupper((unsigned char)c_ans[0])) ? 1 : 0;

                        if (diff && strcmp(diff, "easy") == 0) { easy_total++; easy_ok += is_ok; }
                        else if (diff && strcmp(diff, "medium") == 0) { med_total++; med_ok += is_ok; }
                        else if (diff && strcmp(diff, "hard") == 0) { hard_total++; hard_ok += is_ok; }
                    }
                }
            }
            if (qids_arr) cJSON_Delete(qids_arr);
            if (ans_obj) cJSON_Delete(ans_obj);
        }
        sqlite3_finalize(st_sub);
    }
    if (st_q) sqlite3_finalize(st_q);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "total_exams", total_exams);
    cJSON_AddNumberToObject(res, "avg_score", total_exams > 0 ? ((int)((sum_score / total_exams) * 100 + 0.5) / 100.0) : 0.0);
    cJSON_AddNumberToObject(res, "highest_score", highest_score);
    cJSON_AddNumberToObject(res, "max_score", highest_score);
    cJSON_AddNumberToObject(res, "overall_accuracy", sum_questions > 0 ? ((int)(((double)sum_correct / sum_questions) * 1000 + 0.5) / 10.0) : 0.0);
    cJSON_AddNumberToObject(res, "total_correct", sum_correct);
    cJSON_AddNumberToObject(res, "total_wrong", sum_wrong);
    cJSON_AddNumberToObject(res, "total_unanswered", sum_unanswered);

    cJSON *diff_acc = cJSON_CreateObject();
    cJSON_AddNumberToObject(diff_acc, "easy", easy_total > 0 ? ((int)(((double)easy_ok / easy_total) * 1000 + 0.5) / 10.0) : 0.0);
    cJSON_AddNumberToObject(diff_acc, "medium", med_total > 0 ? ((int)(((double)med_ok / med_total) * 1000 + 0.5) / 10.0) : 0.0);
    cJSON_AddNumberToObject(diff_acc, "hard", hard_total > 0 ? ((int)(((double)hard_ok / hard_total) * 1000 + 0.5) / 10.0) : 0.0);
    cJSON_AddItemToObject(res, "difficulty_accuracy", diff_acc);

    cJSON *diff_stats = cJSON_CreateObject();
    cJSON *ds_e = cJSON_CreateObject(); cJSON_AddNumberToObject(ds_e, "correct", easy_ok); cJSON_AddNumberToObject(ds_e, "total", easy_total); cJSON_AddItemToObject(diff_stats, "easy", ds_e);
    cJSON *ds_m = cJSON_CreateObject(); cJSON_AddNumberToObject(ds_m, "correct", med_ok); cJSON_AddNumberToObject(ds_m, "total", med_total); cJSON_AddItemToObject(diff_stats, "medium", ds_m);
    cJSON *ds_h = cJSON_CreateObject(); cJSON_AddNumberToObject(ds_h, "correct", hard_ok); cJSON_AddNumberToObject(ds_h, "total", hard_total); cJSON_AddItemToObject(diff_stats, "hard", ds_h);
    cJSON_AddItemToObject(res, "difficulty_stats", diff_stats);

    cJSON *dist_obj = cJSON_CreateObject();
    cJSON_AddNumberToObject(dist_obj, "correct", sum_correct);
    cJSON_AddNumberToObject(dist_obj, "wrong", sum_wrong + sum_unanswered);
    cJSON_AddNumberToObject(dist_obj, "unanswered", sum_unanswered);
    cJSON_AddItemToObject(res, "results_distribution", dist_obj);

    cJSON_AddItemToObject(res, "score_trend", trend_arr);
    cJSON_AddItemToObject(res, "students_summary", summary_arr);
    cJSON_AddItemToObject(res, "submissions", submissions_arr);

    char *out = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "TEACHER_ANALYTICS_DATA", out);
    free(out);
    cJSON_Delete(res);
    if (root) cJSON_Delete(root);
}