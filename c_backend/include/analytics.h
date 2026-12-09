#ifndef ANALYTICS_H
#define ANALYTICS_H

#include <sqlite3.h>
#include "stream_io.h"

// Lấy lịch sử bài làm (lọc tùy chọn "room_type": "all" | "exam" | "practice")
void handle_get_history(sqlite3 *db, ClientSession *client, const char *payload);

// Xem chi tiết đáp án & giải thích bài đã nộp: GET_HISTORY_DETAIL|{"participant_id":1}
void handle_get_history_detail(sqlite3 *db, ClientSession *client, const char *payload);

// Tổng hợp KPI & dữ liệu 3 biểu đồ Chart.js: GET_ANALYTICS|{}
void handle_get_analytics(sqlite3 *db, ClientSession *client);

#endif