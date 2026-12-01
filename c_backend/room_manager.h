/* [TV2] room_manager.h - Quản lý phòng thi, random đề riêng/SV & đồng bộ WebSocket */
#ifndef ROOM_MANAGER_H
#define ROOM_MANAGER_H

#include <time.h>
#include "cJSON.h"
#include "stream_io.h"

#define MAX_ROOMS        64
#define MAX_PARTICIPANTS 64

// Thông tin một thí sinh hoặc chủ phòng trong phòng thi
typedef struct {
    int used;
    char user_name[64];
    int is_host;
    int ws_fd;
    int is_submitted;
    time_t joined_at;
    time_t submitted_at;
    double score;
    int correct_count;
    int total_questions;
    cJSON *answers;            // Đáp án thí sinh chọn: {"1": "A", "2": "C"}
    cJSON *assigned_questions; // Bộ đề random riêng cho từng sinh viên
} RoomParticipant;

// Cấu trúc một phòng thi trên RAM
typedef struct {
    int used;
    char room_code[16];
    char room_name[128];
    char host_name[64];
    int duration_minutes;
    int duration_seconds;
    int easy_count;
    int medium_count;
    int hard_count;
    int num_questions;
    char status[24]; // "waiting", "in_progress", "finished"
    time_t created_at;
    time_t started_at;
    time_t ended_at;
    RoomParticipant participants[MAX_PARTICIPANTS];
    int participant_count;
} ExamRoom;

extern ExamRoom g_rooms[MAX_ROOMS];

// Quản lý vòng đời phòng thi
void rooms_init(ClientSession *all_clients, int max_clients);
void rooms_load_from_db(void);
void rooms_clear_all_ram(void);
void rooms_tick_timers(void);
ExamRoom *room_find(const char *room_code);
RoomParticipant *room_find_or_add_participant(ExamRoom *r, const char *user_name, int is_host);
ExamRoom *room_create(const char *room_name, const char *host_name, int duration_minutes, int easy_count, int medium_count, int hard_count);
int room_delete(const char *room_code);

// Random câu hỏi và ẩn đáp án đúng khi gửi cho sinh viên
cJSON *db_pick_random_questions(int easy_count, int medium_count, int hard_count, const char *category);
cJSON *db_strip_question_answers(cJSON *full_questions);
void assign_random_questions_to_participant(ExamRoom *r, RoomParticipant *p);

cJSON *room_to_summary_json(ExamRoom *r);
cJSON *rooms_get_all_summary_json(void);
void room_broadcast(ExamRoom *r, cJSON *msg);
void rooms_broadcast_lobby_update(void);
void room_start_exam(ExamRoom *r);
void room_end_exam(ExamRoom *r, const char *reason);

// Sự kiện WebSocket phòng thi
void room_ws_on_connect(ClientSession *c, const char *room_code, const char *user_name);
void room_ws_on_message(ClientSession *c, const char *json_text);
void room_ws_on_disconnect(ClientSession *c);

// Lệnh TCP dòng & API HTTP REST của Thành viên 2
void handle_create_room_cmd(ClientSession *client, const char *payload);
void handle_list_rooms_cmd(ClientSession *client);
void handle_join_room_cmd(ClientSession *client, const char *payload);
void handle_start_exam_cmd(ClientSession *client, const char *payload);
void handle_start_practice_cmd(ClientSession *client, const char *payload);
void api_list_rooms(int fd);
void api_create_room(int fd, const char *headers, const char *body);
void api_delete_room(int fd, const char *room_code, const char *headers);
void api_get_room_detail(int fd, const char *room_code);
void api_practice_start(int fd, const char *body);

#endif
