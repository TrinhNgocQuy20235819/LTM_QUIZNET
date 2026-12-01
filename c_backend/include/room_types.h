#ifndef ROOM_TYPES_H
#define ROOM_TYPES_H

#include <pthread.h>
#include <time.h>

#define MAX_ROOMS 32
#define MAX_ROOM_PARTICIPANTS 32
#define MAX_ROOM_QUESTIONS 100
#define ROOM_CODE_LEN 16

typedef struct {
    int id;
    char content[1024];
    char option_a[256];
    char option_b[256];
    char option_c[256];
    char option_d[256];
    char correct_answer[4]; // "A", "B", "C", "D"
    char difficulty[16];    // "easy", "medium", "hard"
    char category[64];
    char explanation[512];
} QuestionItem;

typedef struct {
    int sock_fd;
    char username[64];
    int is_host;
    int is_submitted;
    time_t joined_at;
    time_t submitted_at;
    char answers[MAX_ROOM_QUESTIONS]; // 'A','B','C','D' hoac '\0'
    double score;
    int correct_count;
    int total_questions;
    int tab_switches; // Phat hien gian lan roi tab
} RoomParticipant;

typedef struct {
    int active;
    char room_code[ROOM_CODE_LEN];
    char room_name[128];
    char host_name[64];
    char room_type[16]; // "exam" (phong thi chinh thuc) hoac "practice" (phong luyen tap)
    int duration_minutes;
    int num_questions;
    char status[24]; // "waiting", "in_progress", "finished"
    time_t started_at;
    time_t ended_at;

    QuestionItem questions[MAX_ROOM_QUESTIONS];
    RoomParticipant participants[MAX_ROOM_PARTICIPANTS];
    int participant_count;

    pthread_mutex_t lock;
} ExamRoom;

#endif
