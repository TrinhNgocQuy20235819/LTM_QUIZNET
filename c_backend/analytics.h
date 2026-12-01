/* [TV3] analytics.h - Lịch sử làm bài, 3 đồ thị cá nhân & thống kê sinh viên cho Giảng viên */
#ifndef ANALYTICS_H
#define ANALYTICS_H

#include "cJSON.h"
#include "stream_io.h"

cJSON *build_analytics_json(const char *filter_user);

// Lệnh TCP dòng & API HTTP REST của Thành viên 3
void handle_get_history_cmd(ClientSession *client);
void handle_get_analytics_cmd(ClientSession *client);
void api_get_user_history(int fd, const char *user_name);
void api_get_history_detail(int fd, int hist_id);
void api_get_user_analytics(int fd, const char *user_name);
void api_get_teacher_analytics(int fd, const char *query, const char *headers);

#endif
