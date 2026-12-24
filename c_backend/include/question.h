#ifndef QUESTION_H
#define QUESTION_H

#include <sqlite3.h>
#include "stream_io.h"


/**
 * Lấy danh sách câu hỏi theo bộ lọc (chỉ Giảng viên hoặc Admin, chặn Sinh viên).
 * CMD: GET_QUESTIONS|{"difficulty":"easy","category":"all"}
 */
void handle_get_questions(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Thêm câu hỏi mới vào kho đề (chỉ Giảng viên hoặc Admin).
 * CMD: ADD_QUESTION|{"content":"Giao thuc nao huong ket noi?","option_a":"UDP","option_b":"TCP","option_c":"IP","option_d":"ICMP","correct_answer":"B","difficulty":"easy","category":"Giao thuc Mang","explanation":"TCP la giao thuc huong ket noi","purpose":"exam"}
 */
void handle_add_question(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Cập nhật nội dung câu hỏi (CMD: UPDATE_QUESTION).
 * Giảng viên/Admin sửa được câu hỏi; Sinh viên chỉ sửa được câu hỏi luyện tập do chính mình tạo.
 */
void handle_update_question(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Xóa câu hỏi khỏi CSDL (CMD: DELETE_QUESTION).
 * Giảng viên/Admin xóa được câu hỏi; Sinh viên chỉ xóa được câu hỏi luyện tập do chính mình tạo.
 */
void handle_delete_question(sqlite3 *db, ClientSession *client, const char *payload);

/**
 * Lấy danh sách chủ đề kiến thức hiện có trong ngân hàng câu hỏi (lọc theo purpose nếu có).
 * CMD: GET_CATEGORIES|{"purpose":"exam"}
 */
void handle_get_categories(sqlite3 *db, ClientSession *client, const char *payload);

// Lấy danh sách sinh viên kèm bộ lọc lớp/khóa học (chỉ Giảng viên hoặc Admin).
void handle_get_students_list(sqlite3 *db, ClientSession *client, const char *payload);

// Import hàng loạt câu hỏi từ dữ liệu JSON/CSV đã phân tích (chỉ Giảng viên hoặc Admin).
void handle_import_questions(sqlite3 *db, ClientSession *client, const char *payload);


#endif
