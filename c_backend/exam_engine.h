/* [TV3] exam_engine.h - Làm bài thời gian thực (Mutex), chấm điểm & bảng xếp hạng */
#ifndef EXAM_ENGINE_H
#define EXAM_ENGINE_H

#include "cJSON.h"
#include "stream_io.h"
#include "room_manager.h"

cJSON *exam_grade_participant(ExamRoom *r, RoomParticipant *p, int save_to_db);
cJSON *room_calculate_leaderboard_json(ExamRoom *r);

void exam_ws_update_answer(ClientSession *c, ExamRoom *r, RoomParticipant *p, cJSON *root);
void exam_ws_submit_exam(ClientSession *c, ExamRoom *r, RoomParticipant *p, cJSON *root);

// Lệnh TCP dòng & API HTTP REST của Thành viên 3
void handle_update_answer_cmd(ClientSession *client, const char *payload);
void handle_submit_exam_cmd(ClientSession *client, const char *payload);
void handle_submit_practice_cmd(ClientSession *client, const char *payload);
void handle_get_room_results_cmd(ClientSession *client, const char *payload);
void api_get_room_results(int fd, const char *room_code);
void api_practice_submit(int fd, const char *body);

#endif
