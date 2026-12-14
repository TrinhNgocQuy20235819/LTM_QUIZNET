#ifndef EXAM_ENGINE_H
#define EXAM_ENGINE_H

#include <sqlite3.h>
#include "stream_io.h"
#include "room.h"

/**
 * Cập nhật đáp án thời gian thực trên RAM trong lúc làm bài.
 * CMD: UPDATE_ANSWER|{"room_id":1,"question_id":5,"answer":"B"}
 */
void handle_update_answer(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Thí sinh nộp bài sớm hoặc nộp bài luyện tập (dùng chung cho cả phòng exam & practice).
 * CMD: SUBMIT_EXAM|{"room_id":1,"answers":{"5":"B","8":"C"}}
 */
void handle_submit_exam(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Tự động chấm điểm cho tất cả thí sinh chưa nộp khi hết giờ (ended_at) & broadcast EXAM_FINISHED.
 */
void finish_and_broadcast_room(sqlite3 *db, ExamRoom *room);

/**
 * Xem bảng xếp hạng & kết quả phòng thi đã kết thúc.
 * CMD: GET_ROOM_RESULTS|{"room_id":1}
 */
void handle_get_room_results(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Ghi nhận hành vi chuyển tab gian lận & gửi cảnh báo tới Giảng viên (Host).
 * CMD: TAB_SWITCH|{"room_id":1}
 */
void handle_tab_switch(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Lấy kết quả bài thi cá nhân trong phòng (ẩn điểm/chi tiết nếu Giảng viên chưa công bố).
 * Giảng viên chủ phòng có thể truyền thêm "user_id" để xem chi tiết bài làm của từng thí sinh.
 * CMD: GET_MY_ROOM_RESULT|{"room_id":1}
 */
void handle_get_my_room_result(sqlite3 *db, ClientSession *client, const char *payload);

#endif
