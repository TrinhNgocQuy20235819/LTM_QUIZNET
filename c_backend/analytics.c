/* [TV3] analytics.c - Truy vấn lịch sử, dữ liệu 3 đồ thị & thống kê SV cho Giảng viên */
#include "analytics.h"
#include "auth_question.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

// Tổng hợp KPI, xu hướng điểm và tỷ lệ đúng theo độ khó (theo user hoặc toàn bộ SV)
cJSON *build_analytics_json(const char *filter_user) {
    int is_all = (!filter_user || strlen(filter_user) == 0 || strcmp(filter_user, "all") == 0);
    const char *sql = is_all
        ? "SELECT id, user_name, title, total_questions, correct_count, score, completed_at, details_json FROM exam_history ORDER BY completed_at ASC;"
        : "SELECT id, user_name, title, total_questions, correct_count, score, completed_at, details_json FROM exam_history WHERE user_name = ? ORDER BY completed_at ASC;";

    sqlite3_stmt *stmt = NULL;
    int total_exams = 0;
    double sum_score = 0.0;
    double highest_score = 0.0;
    int total_correct = 0;
    int total_q = 0;

    int easy_corr = 0, easy_tot = 0;
    int med_corr = 0, med_tot = 0;
    int hard_corr = 0, hard_tot = 0;

    cJSON *score_trend = cJSON_CreateArray();

    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        if (!is_all) {
            sqlite3_bind_text(stmt, 1, filter_user, -1, SQLITE_STATIC);
        }
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            int hid = sqlite3_column_int(stmt, 0);
            const char *uname = (const char *)sqlite3_column_text(stmt, 1);
            const char *title = (const char *)sqlite3_column_text(stmt, 2);
            int tq = sqlite3_column_int(stmt, 3);
            int cc = sqlite3_column_int(stmt, 4);
            double sc = sqlite3_column_double(stmt, 5);
            const char *cat = (const char *)sqlite3_column_text(stmt, 6);
            const char *djson = (const char *)sqlite3_column_text(stmt, 7);

            total_exams++;
            sum_score += sc;
            if (sc > highest_score) highest_score = sc;
            total_correct += cc;
            total_q += tq;

            cJSON *t_item = cJSON_CreateObject();
            cJSON_AddNumberToObject(t_item, "id", hid);
            char full_title[256];
            if (is_all && uname) snprintf(full_title, sizeof(full_title), "[%s] %s", uname, title ? title : "");
            else snprintf(full_title, sizeof(full_title), "%s", title ? title : "");
            cJSON_AddStringToObject(t_item, "title", full_title);
            cJSON_AddStringToObject(t_item, "date", cat ? cat : "");
            cJSON_AddNumberToObject(t_item, "score", sc);
            cJSON_AddNumberToObject(t_item, "correct_count", cc);
            cJSON_AddNumberToObject(t_item, "total_questions", tq);
            cJSON_AddItemToArray(score_trend, t_item);

            if (djson) {
                cJSON *parsed = cJSON_Parse(djson);
                if (parsed) {
                    cJSON *qarr = cJSON_GetObjectItemCaseSensitive(parsed, "questions");
                    cJSON *q = NULL;
                    cJSON_ArrayForEach(q, qarr) {
                        const char *diff = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "difficulty"));
                        const char *ua = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "user_answer"));
                        const char *ca = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "correct_answer"));
                        int ok = (ua && ca && strcasecmp(ua, ca) == 0);
                        if (diff && strcasecmp(diff, "easy") == 0) {
                            easy_tot++; if (ok) easy_corr++;
                        } else if (diff && strcasecmp(diff, "hard") == 0) {
                            hard_tot++; if (ok) hard_corr++;
                        } else {
                            med_tot++; if (ok) med_corr++;
                        }
                    }
                    cJSON_Delete(parsed);
                }
            }
        }
        sqlite3_finalize(stmt);
    }

    double avg_score = (total_exams > 0) ? (sum_score / total_exams) : 0.0;
    avg_score = ((int)(avg_score * 100.0 + 0.5)) / 100.0;
    double accuracy = (total_q > 0) ? ((double)total_correct / (double)total_q * 100.0) : 0.0;
    accuracy = ((int)(accuracy * 10.0 + 0.5)) / 10.0;

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "total_exams", total_exams);
    cJSON_AddNumberToObject(res, "avg_score", avg_score);
    cJSON_AddNumberToObject(res, "highest_score", highest_score);
    cJSON_AddNumberToObject(res, "overall_accuracy", accuracy);
    cJSON_AddItemToObject(res, "score_trend", score_trend);

    cJSON *diff_stats = cJSON_CreateObject();
    cJSON *e_obj = cJSON_CreateObject(); cJSON_AddNumberToObject(e_obj, "correct", easy_corr); cJSON_AddNumberToObject(e_obj, "total", easy_tot);
    cJSON *m_obj = cJSON_CreateObject(); cJSON_AddNumberToObject(m_obj, "correct", med_corr);  cJSON_AddNumberToObject(m_obj, "total", med_tot);
    cJSON *h_obj = cJSON_CreateObject(); cJSON_AddNumberToObject(h_obj, "correct", hard_corr); cJSON_AddNumberToObject(h_obj, "total", hard_tot);
    cJSON_AddItemToObject(diff_stats, "easy", e_obj);
    cJSON_AddItemToObject(diff_stats, "medium", m_obj);
    cJSON_AddItemToObject(diff_stats, "hard", h_obj);
    cJSON_AddItemToObject(res, "difficulty_stats", diff_stats);

    cJSON *dist = cJSON_CreateObject();
    cJSON_AddNumberToObject(dist, "correct", total_correct);
    cJSON_AddNumberToObject(dist, "wrong", total_q - total_correct);
    cJSON_AddItemToObject(res, "results_distribution", dist);

    return res;
}

/* ================= CÁC LỆNH TCP DÒNG CỦA THÀNH VIÊN 3 ================= */
void handle_get_history_cmd(ClientSession *client) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Chua dang nhap\"}");
        return;
    }
    const char *sql =
        "SELECT id, user_name, exam_type, room_code, title, total_questions, correct_count, score, duration_seconds, completed_at "
        "FROM exam_history WHERE user_name = ? ORDER BY completed_at DESC;";
    sqlite3_stmt *stmt = NULL;
    cJSON *arr = cJSON_CreateArray();
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, client->username, -1, SQLITE_STATIC);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            cJSON *item = cJSON_CreateObject();
            cJSON_AddNumberToObject(item, "id", sqlite3_column_int(stmt, 0));
            cJSON_AddStringToObject(item, "user_name", (const char *)sqlite3_column_text(stmt, 1));
            cJSON_AddStringToObject(item, "exam_type", (const char *)sqlite3_column_text(stmt, 2));
            cJSON_AddStringToObject(item, "title", (const char *)sqlite3_column_text(stmt, 4));
            cJSON_AddNumberToObject(item, "score", sqlite3_column_double(stmt, 7));
            cJSON_AddItemToArray(arr, item);
        }
        sqlite3_finalize(stmt);
    }
    cJSON *res = cJSON_CreateObject();
    cJSON_AddItemToObject(res, "history", arr);
    char *s = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "HISTORY_LIST", s);
    free(s);
    cJSON_Delete(res);
}

void handle_get_analytics_cmd(ClientSession *client) {
    const char *target = (client->is_logged_in && strcmp(client->role, "teacher") != 0) ? client->username : "all";
    cJSON *res = build_analytics_json(target);
    char *s = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "ANALYTICS_DATA", s);
    free(s);
    cJSON_Delete(res);
}

// Trả về danh sách bài thi đã làm của một người dùng
void api_get_user_history(int fd, const char *user_name) {
    const char *sql =
        "SELECT id, user_name, exam_type, room_code, title, total_questions, correct_count, score, duration_seconds, completed_at "
        "FROM exam_history WHERE user_name = ? ORDER BY completed_at DESC;";
    sqlite3_stmt *stmt = NULL;
    cJSON *arr = cJSON_CreateArray();
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, user_name, -1, SQLITE_STATIC);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            cJSON *item = cJSON_CreateObject();
            cJSON_AddNumberToObject(item, "id", sqlite3_column_int(stmt, 0));
            cJSON_AddStringToObject(item, "user_name", (const char *)sqlite3_column_text(stmt, 1));
            cJSON_AddStringToObject(item, "exam_type", (const char *)sqlite3_column_text(stmt, 2));
            const char *rc = (const char *)sqlite3_column_text(stmt, 3);
            if (rc) cJSON_AddStringToObject(item, "room_code", rc);
            else cJSON_AddNullToObject(item, "room_code");
            cJSON_AddStringToObject(item, "title", (const char *)sqlite3_column_text(stmt, 4));
            cJSON_AddNumberToObject(item, "total_questions", sqlite3_column_int(stmt, 5));
            cJSON_AddNumberToObject(item, "correct_count", sqlite3_column_int(stmt, 6));
            cJSON_AddNumberToObject(item, "score", sqlite3_column_double(stmt, 7));
            cJSON_AddNumberToObject(item, "duration_seconds", sqlite3_column_int(stmt, 8));
            cJSON_AddStringToObject(item, "completed_at", (const char *)sqlite3_column_text(stmt, 9));
            cJSON_AddItemToArray(arr, item);
        }
        sqlite3_finalize(stmt);
    }
    cJSON *res = cJSON_CreateObject();
    cJSON_AddItemToObject(res, "history", arr);
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

// Trả về chi tiết từng câu hỏi, đáp án đã chọn và lời giải của 1 bài thi
void api_get_history_detail(int fd, int hist_id) {
    const char *sql =
        "SELECT id, user_name, exam_type, room_code, title, total_questions, correct_count, score, duration_seconds, completed_at, details_json "
        "FROM exam_history WHERE id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, hist_id);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            cJSON *res = cJSON_CreateObject();
            cJSON_AddNumberToObject(res, "id", sqlite3_column_int(stmt, 0));
            cJSON_AddStringToObject(res, "user_name", (const char *)sqlite3_column_text(stmt, 1));
            cJSON_AddStringToObject(res, "exam_type", (const char *)sqlite3_column_text(stmt, 2));
            const char *rc = (const char *)sqlite3_column_text(stmt, 3);
            cJSON_AddStringToObject(res, "room_code", rc ? rc : "");
            cJSON_AddStringToObject(res, "title", (const char *)sqlite3_column_text(stmt, 4));
            cJSON_AddNumberToObject(res, "total_questions", sqlite3_column_int(stmt, 5));
            cJSON_AddNumberToObject(res, "correct_count", sqlite3_column_int(stmt, 6));
            cJSON_AddNumberToObject(res, "score", sqlite3_column_double(stmt, 7));
            cJSON_AddNumberToObject(res, "duration_seconds", sqlite3_column_int(stmt, 8));
            cJSON_AddStringToObject(res, "completed_at", (const char *)sqlite3_column_text(stmt, 9));
            const char *d_str = (const char *)sqlite3_column_text(stmt, 10);
            cJSON *d_obj = d_str ? cJSON_Parse(d_str) : NULL;
            cJSON_AddItemToObject(res, "details", d_obj ? d_obj : cJSON_CreateObject());
            sqlite3_finalize(stmt);
            http_send_json(fd, 200, res);
            cJSON_Delete(res);
            return;
        }
        sqlite3_finalize(stmt);
    }
    http_send_error(fd, 404, "Không tìm thấy chi tiết bài thi này!");
}

void api_get_user_analytics(int fd, const char *user_name) {
    cJSON *res = build_analytics_json(user_name);
    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}

// Thống kê tổng hợp toàn bộ sinh viên đã tham gia thi dành riêng cho Giảng viên
void api_get_teacher_analytics(int fd, const char *query, const char *headers) {
    char user[64], role[32];
    lookup_user_role(headers, NULL, user, sizeof(user), role, sizeof(role));
    if (strcmp(role, "teacher") != 0) {
        http_send_error(fd, 403, "Chỉ Giảng viên mới có quyền xem thống kê tổng hợp các sinh viên!");
        return;
    }

    char student_filter[64] = "all";
    get_query_param(query, "student", student_filter, sizeof(student_filter));
    if (strlen(student_filter) == 0) strcpy(student_filter, "all");

    cJSON *res = build_analytics_json(student_filter);

    const char *st_sql =
        "SELECT h.user_name, COALESCE(u.full_name, h.user_name) AS full_name, "
        "       COUNT(h.id) AS total_exams, "
        "       SUM(CASE WHEN h.exam_type = 'room' THEN 1 ELSE 0 END) AS room_exams, "
        "       SUM(CASE WHEN h.exam_type = 'practice' THEN 1 ELSE 0 END) AS practice_exams, "
        "       ROUND(AVG(h.score), 2) AS avg_score, "
        "       MAX(h.score) AS highest_score, "
        "       SUM(h.correct_count) AS sum_correct, "
        "       SUM(h.total_questions) AS sum_questions, "
        "       MAX(h.completed_at) AS last_exam "
        "FROM exam_history h "
        "LEFT JOIN users u ON u.username = h.user_name "
        "GROUP BY h.user_name "
        "ORDER BY avg_score DESC, total_exams DESC;";

    sqlite3_stmt *stmt = NULL;
    cJSON *students_summary = cJSON_CreateArray();
    if (sqlite3_prepare_v2(g_db, st_sql, -1, &stmt, NULL) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            cJSON *s = cJSON_CreateObject();
            cJSON_AddStringToObject(s, "user_name", (const char *)sqlite3_column_text(stmt, 0));
            cJSON_AddStringToObject(s, "full_name", (const char *)sqlite3_column_text(stmt, 1));
            cJSON_AddNumberToObject(s, "total_exams", sqlite3_column_int(stmt, 2));
            cJSON_AddNumberToObject(s, "room_exams", sqlite3_column_int(stmt, 3));
            cJSON_AddNumberToObject(s, "practice_exams", sqlite3_column_int(stmt, 4));
            cJSON_AddNumberToObject(s, "avg_score", sqlite3_column_double(stmt, 5));
            cJSON_AddNumberToObject(s, "highest_score", sqlite3_column_double(stmt, 6));
            int sc = sqlite3_column_int(stmt, 7);
            int sq = sqlite3_column_int(stmt, 8);
            double acc = (sq > 0) ? ((double)sc / (double)sq * 100.0) : 0.0;
            acc = ((int)(acc * 10.0 + 0.5)) / 10.0;
            cJSON_AddNumberToObject(s, "accuracy", acc);
            cJSON_AddStringToObject(s, "last_completed_at", (const char *)sqlite3_column_text(stmt, 9));
            cJSON_AddItemToArray(students_summary, s);
        }
        sqlite3_finalize(stmt);
    }
    cJSON_AddNumberToObject(res, "total_students_participated", cJSON_GetArraySize(students_summary));
    cJSON_AddItemToObject(res, "students_summary", students_summary);

    const char *h_sql = (strcmp(student_filter, "all") == 0)
        ? "SELECT id, user_name, exam_type, room_code, title, total_questions, correct_count, score, duration_seconds, completed_at FROM exam_history ORDER BY completed_at DESC LIMIT 100;"
        : "SELECT id, user_name, exam_type, room_code, title, total_questions, correct_count, score, duration_seconds, completed_at FROM exam_history WHERE user_name = ? ORDER BY completed_at DESC LIMIT 100;";

    cJSON *submissions = cJSON_CreateArray();
    if (sqlite3_prepare_v2(g_db, h_sql, -1, &stmt, NULL) == SQLITE_OK) {
        if (strcmp(student_filter, "all") != 0) {
            sqlite3_bind_text(stmt, 1, student_filter, -1, SQLITE_STATIC);
        }
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            cJSON *item = cJSON_CreateObject();
            cJSON_AddNumberToObject(item, "id", sqlite3_column_int(stmt, 0));
            cJSON_AddStringToObject(item, "user_name", (const char *)sqlite3_column_text(stmt, 1));
            cJSON_AddStringToObject(item, "exam_type", (const char *)sqlite3_column_text(stmt, 2));
            const char *rc = (const char *)sqlite3_column_text(stmt, 3);
            cJSON_AddStringToObject(item, "room_code", rc ? rc : "");
            cJSON_AddStringToObject(item, "title", (const char *)sqlite3_column_text(stmt, 4));
            cJSON_AddNumberToObject(item, "total_questions", sqlite3_column_int(stmt, 5));
            cJSON_AddNumberToObject(item, "correct_count", sqlite3_column_int(stmt, 6));
            cJSON_AddNumberToObject(item, "score", sqlite3_column_double(stmt, 7));
            cJSON_AddNumberToObject(item, "duration_seconds", sqlite3_column_int(stmt, 8));
            cJSON_AddStringToObject(item, "completed_at", (const char *)sqlite3_column_text(stmt, 9));
            cJSON_AddItemToArray(submissions, item);
        }
        sqlite3_finalize(stmt);
    }
    cJSON_AddItemToObject(res, "submissions", submissions);

    http_send_json(fd, 200, res);
    cJSON_Delete(res);
}
