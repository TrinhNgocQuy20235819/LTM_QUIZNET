#ifndef ANALYTICS_H
#define ANALYTICS_H

#include <sqlite3.h>
#include "stream_io.h"

/**
 * Lấy danh sách lịch sử bài thi / luyện tập đã nộp (hỗ trợ lọc room_type: all/exam/practice).
 * CMD: GET_HISTORY|{"room_type":"all"}
 */
void handle_get_history(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Xem chi tiết từng câu hỏi, đáp án đã chọn, đáp án đúng & giải thích của 1 bài đã nộp.
 * CMD: GET_HISTORY_DETAIL|{"participant_id":1}
 */
void handle_get_history_detail(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Tổng hợp chỉ số KPI và dữ liệu cho 3 biểu đồ Chart.js (Line, Bar, Doughnut).
 * CMD: GET_ANALYTICS|{}
 */
void handle_get_analytics(sqlite3 *db, ClientSession *client);

/**
 * Thống kê tổng hợp kết quả sinh viên cho Giảng viên / Admin (CMD: GET_TEACHER_ANALYTICS).
 * CMD: GET_TEACHER_ANALYTICS|{"student":"all","room_type":"all"}
 */
void handle_get_teacher_analytics(sqlite3 *db, ClientSession *client, const char *payload);

#endif