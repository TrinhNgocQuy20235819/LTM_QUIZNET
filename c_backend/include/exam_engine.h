#ifndef EXAM_ENGINE_H
#define EXAM_ENGINE_H

#include <sqlite3.h>
#include "stream_io.h"
#include "room_types.h"

// Cap nhat dap an realtime: UPDATE_ANSWER|{"room_code":"...","question_id":1,"option":"B"}
void handle_update_answer(ExamRoom rooms[], int max_rooms, ClientSession *client, const char *payload);

// Thi sinh nop bai som: SUBMIT_EXAM|{"room_code":"...","answers":{"1":"A","2":"C"}}
void handle_submit_exam(sqlite3 *db, ExamRoom rooms[], int max_rooms, ClientSession *client, const char *payload);

// Ket thuc phong thi (het gio hoac Host ket thuc som), cham toan bo & broadcast EXAM_FINISHED
void finish_and_broadcast_room(sqlite3 *db, ExamRoom *room);

// Cham diem bai luyen tap ca nhan: SUBMIT_PRACTICE|{"question_ids":[1,2],"answers":{"1":"A"},"duration_seconds":60}
void handle_submit_practice(sqlite3 *db, ClientSession *client, const char *payload);

// Xem ket qua & BXH phong da ket thuc: GET_ROOM_RESULTS|{"room_code":"..."}
void handle_get_room_results(sqlite3 *db, ClientSession *client, const char *payload);

// Chuc nang nang cao: Ghi nhan chuyen tab gian lan: TAB_SWITCH|{"room_code":"..."}
void handle_tab_switch(ExamRoom rooms[], int max_rooms, ClientSession *client, const char *payload);

#endif
