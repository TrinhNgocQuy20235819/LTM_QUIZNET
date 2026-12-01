#include "analytics.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void handle_get_history(sqlite3 *db, ClientSession *client) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Chua dang nhap\"}");
        return;
    }

    const char *sql =
        "SELECT id, exam_type, room_code, title, total_questions, correct_count, score, duration_seconds, completed_at "
        "FROM exam_history WHERE user_name = ? ORDER BY completed_at DESC;";
    sqlite3_stmt *stmt = NULL;
    cJSON *arr = cJSON_CreateArray();

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, client->username, -1, SQLITE_STATIC);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            cJSON *item = cJSON_CreateObject();
            cJSON_AddNumberToObject(item, "id", sqlite3_column_int(stmt, 0));
            cJSON_AddStringToObject(item, "exam_type", (const char *)sqlite3_column_text(stmt, 1));
            const char *rc = (const char *)sqlite3_column_text(stmt, 2);
            if (rc) cJSON_AddStringToObject(item, "room_code", rc);
            cJSON_AddStringToObject(item, "title", (const char *)sqlite3_column_text(stmt, 3));
            cJSON_AddNumberToObject(item, "total_questions", sqlite3_column_int(stmt, 4));
            cJSON_AddNumberToObject(item, "correct_count", sqlite3_column_int(stmt, 5));
            cJSON_AddNumberToObject(item, "score", sqlite3_column_double(stmt, 6));
            cJSON_AddNumberToObject(item, "duration_seconds", sqlite3_column_int(stmt, 7));
            cJSON_AddStringToObject(item, "completed_at", (const char *)sqlite3_column_text(stmt, 8));
            cJSON_AddItemToArray(arr, item);
        }
        sqlite3_finalize(stmt);
    }

    cJSON *res = cJSON_CreateObject();
    cJSON_AddItemToObject(res, "history", arr);
    char *out = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "HISTORY_LIST", out);
    free(out);
    cJSON_Delete(res);
}

void handle_get_history_detail(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) return;
    cJSON *root = cJSON_Parse(payload);
    if (!root) return;
    cJSON *j_hid = cJSON_GetObjectItemCaseSensitive(root, "history_id");
    if (!cJSON_IsNumber(j_hid)) {
        cJSON_Delete(root);
        return;
    }
    int hid = j_hid->valueint;

    const char *sql = "SELECT id, title, score, correct_count, total_questions, details_json FROM exam_history WHERE id = ? AND user_name = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, hid);
        sqlite3_bind_text(stmt, 2, client->username, -1, SQLITE_STATIC);
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            cJSON *res = cJSON_CreateObject();
            cJSON_AddNumberToObject(res, "id", sqlite3_column_int(stmt, 0));
            cJSON_AddStringToObject(res, "title", (const char *)sqlite3_column_text(stmt, 1));
            cJSON_AddNumberToObject(res, "score", sqlite3_column_double(stmt, 2));
            cJSON_AddNumberToObject(res, "correct_count", sqlite3_column_int(stmt, 3));
            cJSON_AddNumberToObject(res, "total_questions", sqlite3_column_int(stmt, 4));
            const char *det_raw = (const char *)sqlite3_column_text(stmt, 5);
            cJSON *det_parsed = det_raw ? cJSON_Parse(det_raw) : cJSON_CreateObject();
            cJSON_AddItemToObject(res, "details", det_parsed ? det_parsed : cJSON_CreateObject());

            char *out = cJSON_PrintUnformatted(res);
            send_line(client->sock_fd, "HISTORY_DETAIL", out);
            free(out);
            cJSON_Delete(res);
        }
        sqlite3_finalize(stmt);
    }
    cJSON_Delete(root);
}

void handle_get_analytics(sqlite3 *db, ClientSession *client) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Chua dang nhap\"}");
        return;
    }

    const char *sql =
        "SELECT id, title, completed_at, score, correct_count, total_questions, details_json "
        "FROM exam_history WHERE user_name = ? ORDER BY completed_at ASC;";
    sqlite3_stmt *stmt = NULL;

    int total_exams = 0;
    double sum_score = 0.0, highest_score = 0.0;
    int total_correct = 0, total_q = 0;
    int easy_c = 0, easy_t = 0, med_c = 0, med_t = 0, hard_c = 0, hard_t = 0;

    cJSON *trend_arr = cJSON_CreateArray();

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, client->username, -1, SQLITE_STATIC);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            int id = sqlite3_column_int(stmt, 0);
            const char *title = (const char *)sqlite3_column_text(stmt, 1);
            const char *date = (const char *)sqlite3_column_text(stmt, 2);
            double sc = sqlite3_column_double(stmt, 3);
            int cc = sqlite3_column_int(stmt, 4);
            int tq = sqlite3_column_int(stmt, 5);
            const char *det_str = (const char *)sqlite3_column_text(stmt, 6);

            total_exams++;
            sum_score += sc;
            if (sc > highest_score) highest_score = sc;
            total_correct += cc;
            total_q += tq;

            cJSON *pt = cJSON_CreateObject();
            cJSON_AddNumberToObject(pt, "id", id);
            cJSON_AddStringToObject(pt, "title", title ? title : "");
            cJSON_AddStringToObject(pt, "date", date ? date : "");
            cJSON_AddNumberToObject(pt, "score", sc);
            cJSON_AddNumberToObject(pt, "correct_count", cc);
            cJSON_AddNumberToObject(pt, "total_questions", tq);
            cJSON_AddItemToArray(trend_arr, pt);

            if (det_str) {
                cJSON *det = cJSON_Parse(det_str);
                cJSON *qs = det ? cJSON_GetObjectItemCaseSensitive(det, "questions") : NULL;
                if (cJSON_IsArray(qs)) {
                    int q_len = cJSON_GetArraySize(qs);
                    for (int i = 0; i < q_len; i++) {
                        cJSON *q = cJSON_GetArrayItem(qs, i);
                        const char *diff = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(q, "difficulty"));
                        cJSON *ok = cJSON_GetObjectItemCaseSensitive(q, "is_correct");
                        int is_ok = cJSON_IsTrue(ok) ? 1 : 0;
                        if (diff && strcmp(diff, "easy") == 0) {
                            easy_t++; if (is_ok) easy_c++;
                        } else if (diff && strcmp(diff, "hard") == 0) {
                            hard_t++; if (is_ok) hard_c++;
                        } else {
                            med_t++; if (is_ok) med_c++;
                        }
                    }
                }
                if (det) cJSON_Delete(det);
            }
        }
        sqlite3_finalize(stmt);
    }

    double avg_score = (total_exams > 0) ? ((int)((sum_score / total_exams) * 100 + 0.5) / 100.0) : 0.0;
    double acc = (total_q > 0) ? ((int)(((double)total_correct / total_q) * 1000 + 0.5) / 10.0) : 0.0;

    cJSON *diff_stats = cJSON_CreateObject();
    cJSON *e_obj = cJSON_CreateObject(); cJSON_AddNumberToObject(e_obj, "correct", easy_c); cJSON_AddNumberToObject(e_obj, "total", easy_t);
    cJSON *m_obj = cJSON_CreateObject(); cJSON_AddNumberToObject(m_obj, "correct", med_c); cJSON_AddNumberToObject(m_obj, "total", med_t);
    cJSON *h_obj = cJSON_CreateObject(); cJSON_AddNumberToObject(h_obj, "correct", hard_c); cJSON_AddNumberToObject(h_obj, "total", hard_t);
    cJSON_AddItemToObject(diff_stats, "easy", e_obj);
    cJSON_AddItemToObject(diff_stats, "medium", m_obj);
    cJSON_AddItemToObject(diff_stats, "hard", h_obj);

    cJSON *dist = cJSON_CreateObject();
    cJSON_AddNumberToObject(dist, "correct", total_correct);
    cJSON_AddNumberToObject(dist, "wrong", total_q - total_correct);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "total_exams", total_exams);
    cJSON_AddNumberToObject(res, "avg_score", avg_score);
    cJSON_AddNumberToObject(res, "highest_score", highest_score);
    cJSON_AddNumberToObject(res, "overall_accuracy", acc);
    cJSON_AddItemToObject(res, "score_trend", trend_arr);
    cJSON_AddItemToObject(res, "difficulty_stats", diff_stats);
    cJSON_AddItemToObject(res, "results_distribution", dist);

    char *out = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "ANALYTICS_DATA", out);
    free(out);
    cJSON_Delete(res);
}
