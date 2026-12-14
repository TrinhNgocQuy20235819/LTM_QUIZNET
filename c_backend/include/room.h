#ifndef ROOM_H
#define ROOM_H

#include <sqlite3.h>
#include <pthread.h>
#include <time.h>
#include "stream_io.h"

#define MAX_ROOMS         64
#define MAX_PARTICIPANTS  64
#define MAX_ALLOWED_USERS 64
#define MAX_ROOM_Q        100

#define ROOM_WAITING      0
#define ROOM_IN_PROGRESS  1
#define ROOM_FINISHED     2
#define ROOM_CLOSED       3


typedef struct {
    int user_id;
    char username[MAX_USERNAME];
    int sock_fd;
    int is_host;

    // Đề thi & đáp án riêng của từng thí sinh (dùng ở Chặng 3 & TV3)
    int question_ids[MAX_ROOM_Q];
    int num_questions;
    char answers[MAX_ROOM_Q][4];

    int is_submitted;
    double score;
    int correct_count;
    int wrong_count;
    int unanswered_count;
    time_t joined_at;
    time_t started_at;
    int duration_seconds;
    time_t submitted_at;
    int tab_switches; // Phat hien gian lan roi tab
} Participant;

typedef struct {
    int room_id;
    char room_name[100];
    int host_id;
    char host_name[MAX_USERNAME];
    char room_type[16];          // "exam" hoặc "practice"
    char question_category[64];  // "all" hoặc tên chủ đề

    int duration_minutes;
    int easy_count;
    int medium_count;
    int hard_count;

    int status;                  // 0: waiting, 1: in_progress, 2: finished
    time_t started_at;           // Thời điểm bắt đầu làm bài (0 nếu bắt đầu ngay)
    char started_str[32];        // Chuỗi "YYYY-MM-DD HH:MM:SS"
    time_t ended_at;             // Thời điểm đóng phòng
    char ended_str[32];

    char allowed_users[MAX_ALLOWED_USERS][MAX_USERNAME];
    int allowed_count;
    int is_public;
    int scores_published;        // 0: chưa công bố điểm, 1: đã công bố điểm
    int details_published;       // 0: chưa công bố bài làm, 1: đã công bố chi tiết đáp án
    
    Participant participants[MAX_PARTICIPANTS];
    int participant_count;
    pthread_mutex_t room_lock;
} ExamRoom;

/**
 * Nạp danh sách các phòng chưa kết thúc từ SQLite vào RAM khi Server khởi động
 */
void init_rooms_from_db(sqlite3 *db);

/**
 * Tạo phòng thi chính thức (Giảng viên) hoặc phòng luyện tập riêng tư (Sinh viên).
 * CMD: CREATE_ROOM|{"room_name":"Thi LTM","question_category":"all","duration_minutes":15,"easy_count":2,"medium_count":1,"hard_count":1,"started_at":"2026-12-10 08:00:00","ended_at":"2026-12-10 09:00:00","allowed_users":["sinhvien1"]}
 */
void handle_create_room(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload);

/**
 * Lấy danh sách phòng mà người dùng hiện tại có quyền thấy (tách biệt exam / practice).
 * CMD: LIST_ROOMS|{"room_type":"exam"}
 */
void handle_list_rooms(ClientSession *client, const char *payload);

/**
 * Selective Broadcast: Đẩy danh sách phòng cập nhật tới các client đang online đủ quyền.
 */
void broadcast_lobby_for_room(const ExamRoom *target_room, ClientSession all_clients[], int max_clients);

/**
 * Tham gia vào phòng thi hoặc kết nối lại khi đang thi (không cần nhập mã phòng).
 * CMD: JOIN_ROOM|{"room_id":1}
 */
void handle_join_room(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Rời phòng chủ động (xóa khỏi sảnh chờ nếu chưa thi, hoặc đánh dấu Offline nếu đang thi).
 * CMD: LEAVE_ROOM|{"room_id":1}
 */
void handle_leave_room(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Dọn dẹp hoặc đánh dấu Offline ở các phòng khi Client bị rớt mạng / đóng socket / Logout.
 */
void handle_client_disconnect_from_rooms(sqlite3 *db, int sock_fd);

/**
 * Chủ phòng bấm mở phòng thi sớm trước giờ hẹn (trả về EXAM_OPENED, chưa phát đề).
 * CMD: START_EXAM|{"room_id":1}
 */
void handle_start_exam(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload);

/**
 * Hàm quét mỗi 1 giây: tự động mở phòng khi tới started_at và tự động đóng phòng khi tới ended_at.
 */
void check_room_timers(sqlite3 *db, ClientSession all_clients[], int max_clients);

/**
 * Thí sinh ấn "Bắt đầu làm bài" để ghi nhận thời gian bắt đầu và nhận đề thi (đã ẩn đáp án).
 * CMD: BEGIN_EXAM|{"room_id":1}
 */
void handle_begin_exam(sqlite3 *db, ClientSession *client, const char *payload);

extern ExamRoom g_rooms[MAX_ROOMS];
extern int g_room_count;
extern pthread_mutex_t g_rooms_mutex;
ExamRoom *find_room_by_id(int room_id);

/**
 * Lấy thông tin chung phòng thi và bảng chi tiết thí sinh cho Giảng viên.
 * CMD: GET_ROOM_MONITOR|{"room_id":1}
 */
void handle_get_room_monitor(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Giảng viên công bố điểm thi cho toàn bộ thí sinh trong phòng.
 * CMD: PUBLISH_SCORES|{"room_id":1}
 */
void handle_publish_scores(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Giảng viên công bố chi tiết bài làm & đáp án cho thí sinh trong phòng.
 * CMD: PUBLISH_DETAILS|{"room_id":1}
 */
void handle_publish_details(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Giảng viên công bố kết quả (điểm thi và tùy chọn kèm chi tiết bài làm).
 * CMD: PUBLISH_RESULTS|{"room_id":1,"publish_scores":true,"publish_details":false}
 */
void handle_publish_results(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload);

/**
 * Giảng viên kết thúc kỳ thi thủ công (chuyển sang `finished`, tự thu & chấm bài).
 * CMD: END_EXAM|{"room_id":1}
 */
void handle_end_exam(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload);

/**
 * Giảng viên đóng hẳn phòng thi (chuyển sang `closed`, thí sinh không thể vào nữa).
 * CMD: CLOSE_ROOM|{"room_id":1}
 */
void handle_close_room(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload);

/**
 * Giảng viên chỉnh sửa thông tin phòng thi khi phòng đang ở trạng thái `waiting`.
 * CMD: UPDATE_ROOM|{"room_id":1,"room_name":"Ten moi","duration_minutes":20,"started_at":"","ended_at":"","allowed_users":["sinhvien1"]}
 */
void handle_update_room(sqlite3 *db, ClientSession *client, ClientSession all_clients[], int max_clients, const char *payload);

#endif