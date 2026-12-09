#ifndef EXAM_ENGINE_H
#define EXAM_ENGINE_H

#include <sqlite3.h>
#include "stream_io.h"
#include "room_types.h"

// Cập nhật đáp án thời gian thực: UPDATE_ANSWER|{"room_id":1,"question_id":5,"answer":"B"}
void handle_update_answer(sqlite3 *db, ClientSession *client, const char *payload);

// Thí sinh nộp bài sớm (dùng chung cho cả phòng exam & practice): SUBMIT_EXAM|{"room_id":1}
void handle_submit_exam(sqlite3 *db, ClientSession *client, const char *payload);

// Tự động chấm điểm cho tất cả thí sinh chưa nộp khi hết giờ (ended_at) & broadcast EXAM_FINISHED
void finish_and_broadcast_room(sqlite3 *db, ExamRoom *room);

// Xem bảng xếp hạng & kết quả phòng đã kết thúc: GET_ROOM_RESULTS|{"room_id":1}
void handle_get_room_results(sqlite3 *db, ClientSession *client, const char *payload);

// Ghi nhận chuyển tab gian lận & cảnh báo Giảng viên: TAB_SWITCH|{"room_id":1}
void handle_tab_switch(sqlite3 *db, ClientSession *client, const char *payload);

#endif
