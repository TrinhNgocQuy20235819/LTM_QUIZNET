#include "question.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>


/**
 * Truy vấn danh sách câu hỏi trong kho đề theo độ khó và chủ đề (CMD: GET_QUESTIONS).
 * Áp dụng phân quyền RBAC: chặn Sinh viên xem trộm kho đề (chỉ teacher/admin được phép).
 */
void handle_get_questions(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    int is_student = (strcmp(client->role, "student") == 0);
    if (!is_student && strcmp(client->role, "teacher") != 0 && strcmp(client->role, "admin") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Khong co quyen truy cap kho cau hoi!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    const char *difficulty = "all";
    const char *category = "all";
    const char *search = "";

    if (root) {
        cJSON *j_diff = cJSON_GetObjectItemCaseSensitive(root, "difficulty");
        cJSON *j_cat = cJSON_GetObjectItemCaseSensitive(root, "category");
        cJSON *j_search = cJSON_GetObjectItemCaseSensitive(root, "search");
        if (cJSON_IsString(j_diff) && strlen(j_diff->valuestring) > 0) difficulty = j_diff->valuestring;
        if (cJSON_IsString(j_cat) && strlen(j_cat->valuestring) > 0) category = j_cat->valuestring;
        if (cJSON_IsString(j_search) && strlen(j_search->valuestring) > 0) search = j_search->valuestring;
    }

    // Sinh viên chỉ xem được câu hỏi luyện tập do chính mình tạo (tuyệt đối không thấy kho 'exam')
    const char *sql = is_student
        ? "SELECT id, content, option_a, option_b, option_c, option_d, difficulty, category, correct_answer, IFNULL(explanation, ''), purpose, created_by "
          "FROM questions "
          "WHERE (? = 'all' OR difficulty = ?) AND (? = 'all' OR category = ?) "
          "  AND (? = '' OR content LIKE '%' || ? || '%') "
          "  AND is_active = 1 AND purpose = 'practice' AND created_by = ? "
          "ORDER BY id DESC LIMIT 100;"
        : "SELECT id, content, option_a, option_b, option_c, option_d, difficulty, category, correct_answer, IFNULL(explanation, ''), purpose, created_by "
          "FROM questions "
          "WHERE (? = 'all' OR difficulty = ?) AND (? = 'all' OR category = ?) "
          "  AND (? = '' OR content LIKE '%' || ? || '%') "
          "  AND is_active = 1 "
          "ORDER BY id DESC LIMIT 100;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Loi truy van cau hoi\"}");
        if (root) cJSON_Delete(root);
        return;
    }

    sqlite3_bind_text(stmt, 1, difficulty, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, difficulty, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, category, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 4, category, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 5, search, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 6, search, -1, SQLITE_STATIC);
    if (is_student) {
        sqlite3_bind_text(stmt, 7, client->username, -1, SQLITE_STATIC);
    }

    cJSON *arr = cJSON_CreateArray();
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        cJSON *q = cJSON_CreateObject();
        cJSON_AddNumberToObject(q, "id", sqlite3_column_int(stmt, 0));
        cJSON_AddStringToObject(q, "content", (const char *)sqlite3_column_text(stmt, 1));
        cJSON_AddStringToObject(q, "option_a", (const char *)sqlite3_column_text(stmt, 2));
        cJSON_AddStringToObject(q, "option_b", (const char *)sqlite3_column_text(stmt, 3));
        cJSON_AddStringToObject(q, "option_c", (const char *)sqlite3_column_text(stmt, 4));
        cJSON_AddStringToObject(q, "option_d", (const char *)sqlite3_column_text(stmt, 5));
        cJSON_AddStringToObject(q, "difficulty", (const char *)sqlite3_column_text(stmt, 6));
        cJSON_AddStringToObject(q, "category", (const char *)sqlite3_column_text(stmt, 7));
        cJSON_AddStringToObject(q, "correct_answer", (const char *)sqlite3_column_text(stmt, 8));
        cJSON_AddStringToObject(q, "explanation", (const char *)sqlite3_column_text(stmt, 9));
        cJSON_AddStringToObject(q, "purpose", (const char *)sqlite3_column_text(stmt, 10));
        cJSON_AddStringToObject(q, "created_by", (const char *)sqlite3_column_text(stmt, 11));
        cJSON_AddItemToArray(arr, q);
    }
    sqlite3_finalize(stmt);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "total", cJSON_GetArraySize(arr));
    cJSON_AddItemToObject(res, "questions", arr);

    char *res_str = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "QUESTIONS_LIST", res_str);

    free(res_str);
    cJSON_Delete(res);
    if (root) cJSON_Delete(root);
}

/**
 * Thêm câu hỏi mới vào kho đề thi (CMD: ADD_QUESTION).
 * Chỉ tài khoản có quyền `teacher` hoặc `admin` mới được phép thêm.
 */
void handle_add_question(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Chua dang nhap!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    if (!root) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"JSON khong hop le\"}");
        return;
    }

    const char *content = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "content"));
    const char *opt_a = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "option_a"));
    const char *opt_b = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "option_b"));
    const char *opt_c = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "option_c"));
    const char *opt_d = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "option_d"));
    const char *correct = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "correct_answer"));
    const char *diff = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "difficulty"));
    const char *cat = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "category"));
    const char *expl = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "explanation"));

    if (!content || !opt_a || !opt_b || !opt_c || !opt_d || !correct || !diff || !cat) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Thieu thong tin cau hoi\"}");
        cJSON_Delete(root);
        return;
    }

    const char *req_purpose = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "purpose"));
    const char *purpose = "practice";
    if (strcmp(client->role, "teacher") == 0 || strcmp(client->role, "admin") == 0) {
        purpose = (req_purpose && strcmp(req_purpose, "practice") == 0) ? "practice" : "exam";
    }

    const char *sql =
        "INSERT INTO questions (content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, explanation, created_by, purpose) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, content, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, opt_a, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, opt_b, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 4, opt_c, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 5, opt_d, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 6, correct, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 7, diff, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 8, cat, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 9, expl ? expl : "", -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 10, client->username, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 11, purpose, -1, SQLITE_STATIC);

        if (sqlite3_step(stmt) == SQLITE_DONE) {
            send_line(client->sock_fd, "ADD_QUESTION_OK", "{\"message\":\"Da them cau hoi moi vao CSDL!\"}");
        } else {
            send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong the luu cau hoi\"}");
        }
        sqlite3_finalize(stmt);
    }

    cJSON_Delete(root);
}

/**
 * Cập nhật câu hỏi (CMD: UPDATE_QUESTION).
 * - teacher/admin: sửa được câu hỏi.
 * - student: chỉ sửa được câu hỏi có purpose = 'practice' và created_by = client->username.
 */
void handle_update_question(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    int is_staff = (strcmp(client->role, "teacher") == 0 || strcmp(client->role, "admin") == 0);
    int is_student = (strcmp(client->role, "student") == 0);
    if (!is_staff && !is_student) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Khong co quyen cap nhat cau hoi!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    if (!root) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Payload JSON khong hop le\"}");
        return;
    }

    cJSON *id_item = cJSON_GetObjectItemCaseSensitive(root, "id");
    int q_id = cJSON_IsNumber(id_item) ? id_item->valueint : 0;
    const char *content = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "content"));
    const char *opt_a = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "option_a"));
    const char *opt_b = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "option_b"));
    const char *opt_c = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "option_c"));
    const char *opt_d = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "option_d"));
    const char *correct = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "correct_answer"));
    const char *diff = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "difficulty"));
    const char *cat = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "category"));
    const char *expl = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "explanation"));

    if (q_id <= 0 || !content || !opt_a || !opt_b || !opt_c || !opt_d || !correct || !diff || !cat) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Thieu thong tin bat buoc khi cap nhat cau hoi\"}");
        cJSON_Delete(root);
        return;
    }

    // Kiểm tra tồn tại và quyền sở hữu
    sqlite3_stmt *chk = NULL;
    if (sqlite3_prepare_v2(db, "SELECT IFNULL(purpose, 'exam'), IFNULL(created_by, '') FROM questions WHERE id = ?;", -1, &chk, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Loi truy van cau hoi\"}");
        cJSON_Delete(root);
        return;
    }
    sqlite3_bind_int(chk, 1, q_id);
    if (sqlite3_step(chk) != SQLITE_ROW) {
        sqlite3_finalize(chk);
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay cau hoi\"}");
        cJSON_Delete(root);
        return;
    }
    const char *purpose = (const char *)sqlite3_column_text(chk, 0);
    const char *created_by = (const char *)sqlite3_column_text(chk, 1);
    int allowed = is_staff || (is_student && purpose && strcmp(purpose, "practice") == 0 && created_by && strcmp(created_by, client->username) == 0);
    sqlite3_finalize(chk);

    if (!allowed) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Ban chi co quyen sua cau hoi luyen tap do chinh minh tao!\"}");
        cJSON_Delete(root);
        return;
    }

    const char *sql =
        "UPDATE questions "
        "SET content = ?, option_a = ?, option_b = ?, option_c = ?, option_d = ?, "
        "    correct_answer = ?, difficulty = ?, category = ?, explanation = ? "
        "WHERE id = ?;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Loi cap nhat cau hoi\"}");
        cJSON_Delete(root);
        return;
    }

    sqlite3_bind_text(stmt, 1, content, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, opt_a, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, opt_b, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 4, opt_c, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 5, opt_d, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 6, correct, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 7, diff, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 8, cat, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 9, expl ? expl : "", -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 10, q_id);

    if (sqlite3_step(stmt) == SQLITE_DONE) {
        send_line(client->sock_fd, "UPDATE_QUESTION_OK", "{\"message\":\"Da cap nhat cau hoi!\"}");
    } else {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong the cap nhat cau hoi\"}");
    }
    sqlite3_finalize(stmt);
    cJSON_Delete(root);
}

/**
 * Xóa câu hỏi khỏi CSDL (CMD: DELETE_QUESTION).
 * - teacher/admin: xóa được câu hỏi nếu chưa được dùng trong phòng thi/bài làm.
 * - student: chỉ xóa được câu hỏi có purpose = 'practice' và created_by = client->username.
 */
void handle_delete_question(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    int is_staff = (strcmp(client->role, "teacher") == 0 || strcmp(client->role, "admin") == 0);
    int is_student = (strcmp(client->role, "student") == 0);
    if (!is_staff && !is_student) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Khong co quyen xoa cau hoi!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    if (!root) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Payload JSON khong hop le\"}");
        return;
    }

    cJSON *id_item = cJSON_GetObjectItemCaseSensitive(root, "id");
    int q_id = cJSON_IsNumber(id_item) ? id_item->valueint : 0;
    cJSON_Delete(root);

    if (q_id <= 0) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"ID cau hoi khong hop le\"}");
        return;
    }

    sqlite3_stmt *chk = NULL;
    if (sqlite3_prepare_v2(db, "SELECT IFNULL(purpose, 'exam'), IFNULL(created_by, '') FROM questions WHERE id = ?;", -1, &chk, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Loi truy van cau hoi\"}");
        return;
    }
    sqlite3_bind_int(chk, 1, q_id);
    if (sqlite3_step(chk) != SQLITE_ROW) {
        sqlite3_finalize(chk);
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong tim thay cau hoi\"}");
        return;
    }
    const char *purpose = (const char *)sqlite3_column_text(chk, 0);
    const char *created_by = (const char *)sqlite3_column_text(chk, 1);
    int allowed = is_staff || (is_student && purpose && strcmp(purpose, "practice") == 0 && created_by && strcmp(created_by, client->username) == 0);
    sqlite3_finalize(chk);

    if (!allowed) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Ban chi co quyen xoa cau hoi luyen tap do chinh minh tao!\"}");
        return;
    }

    // Kiểm tra câu hỏi đã được sử dụng trong phòng thi/luyện tập hay bài làm chưa
    sqlite3_stmt *ref_stmt = NULL;
    if (sqlite3_prepare_v2(db, "SELECT (SELECT COUNT(*) FROM room_questions WHERE question_id = ?) + (SELECT COUNT(*) FROM exam_answers WHERE question_id = ?);", -1, &ref_stmt, NULL) == SQLITE_OK) {
        sqlite3_bind_int(ref_stmt, 1, q_id);
        sqlite3_bind_int(ref_stmt, 2, q_id);
        int ref_count = 0;
        if (sqlite3_step(ref_stmt) == SQLITE_ROW) {
            ref_count = sqlite3_column_int(ref_stmt, 0);
        }
        sqlite3_finalize(ref_stmt);
        if (ref_count > 0) {
            send_line(client->sock_fd, "ERROR", "{\"message\":\"Cau hoi da duoc su dung trong phong thi/luyen tap, khong the xoa!\"}");
            return;
        }
    }

    sqlite3_stmt *del_stmt = NULL;
    if (sqlite3_prepare_v2(db, "DELETE FROM questions WHERE id = ?;", -1, &del_stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Loi chuan bi lenh xoa cau hoi\"}");
        return;
    }
    sqlite3_bind_int(del_stmt, 1, q_id);
    if (sqlite3_step(del_stmt) == SQLITE_DONE) {
        send_line(client->sock_fd, "DELETE_QUESTION_OK", "{\"message\":\"Da xoa cau hoi!\"}");
    } else {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Khong the xoa cau hoi\"}");
    }
    sqlite3_finalize(del_stmt);
}

/**
 * Lấy danh sách các chủ đề kiến thức hiện có trong ngân hàng đề (CMD: GET_CATEGORIES).
 * Hỗ trợ lọc theo purpose ("exam", "practice", hoặc "all") và chỉ lấy câu hỏi còn hiệu lực (is_active = 1).
 */
void handle_get_categories(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    cJSON *root = (payload && *payload) ? cJSON_Parse(payload) : NULL;
    const char *req_purpose = root ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "purpose")) : NULL;
    const char *purpose = (req_purpose && *req_purpose) ? req_purpose : "all";
    if (strcmp(client->role, "student") == 0 && strcmp(purpose, "exam") == 0) {
        purpose = "practice";
    }

    const char *sql =
        "SELECT DISTINCT category FROM questions "
        "WHERE is_active = 1 AND (? = 'all' OR purpose = ?) "
        "  AND (? != 'student' OR created_by = 'admin' OR created_by = ?) "
        "ORDER BY category ASC;";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Loi truy van danh muc\"}");
        if (root) cJSON_Delete(root);
        return;
    }
    sqlite3_bind_text(stmt, 1, purpose, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, purpose, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, client->role, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 4, client->username, -1, SQLITE_STATIC);

    cJSON *arr = cJSON_CreateArray();
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const char *cat = (const char *)sqlite3_column_text(stmt, 0);
        if (cat && *cat) {
            cJSON_AddItemToArray(arr, cJSON_CreateString(cat));
        }
    }
    sqlite3_finalize(stmt);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddItemToObject(res, "categories", arr);

    char *res_str = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "CATEGORIES_LIST", res_str);

    free(res_str);
    cJSON_Delete(res);
    if (root) cJSON_Delete(root);
}

/**
 * Lấy danh sách tài khoản sinh viên kèm hồ sơ lớp/khóa học (CMD: GET_STUDENTS_LIST).
 * Chỉ `teacher` hoặc `admin` mới được phép gọi (hỗ trợ lọc theo class_name và course).
 */
void handle_get_students_list(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }

    // Chỉ Giảng viên và Admin mới được phép lấy danh sách sinh viên
    if (strcmp(client->role, "teacher") != 0 && strcmp(client->role, "admin") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Sinh vien khong co quyen xem danh sach sinh vien!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    const char *class_filter = "all";
    const char *course_filter = "all";

    if (root) {
        const char *c_val = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "class_name"));
        const char *k_val = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "course"));
        if (c_val && strlen(c_val) > 0) class_filter = c_val;
        if (k_val && strlen(k_val) > 0) course_filter = k_val;
    }

    const char *sql =
        "SELECT u.id, u.username, IFNULL(s.student_code, ''), IFNULL(s.full_name, u.username), "
        "       IFNULL(s.class_name, ''), IFNULL(s.course, '') "
        "FROM users u "
        "LEFT JOIN students s ON u.id = s.user_id "
        "WHERE u.role = 'student' "
        "  AND (? = 'all' OR s.class_name = ?) "
        "  AND (? = 'all' OR s.course = ?) "
        "ORDER BY u.username ASC;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Loi truy van danh sach sinh vien\"}");
        if (root) cJSON_Delete(root);
        return;
    }

    sqlite3_bind_text(stmt, 1, class_filter, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, class_filter, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, course_filter, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 4, course_filter, -1, SQLITE_STATIC);

    cJSON *arr = cJSON_CreateArray();
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        cJSON *u = cJSON_CreateObject();
        cJSON_AddNumberToObject(u, "id", sqlite3_column_int(stmt, 0));
        cJSON_AddStringToObject(u, "username", (const char *)sqlite3_column_text(stmt, 1));
        cJSON_AddStringToObject(u, "student_code", (const char *)sqlite3_column_text(stmt, 2));
        cJSON_AddStringToObject(u, "full_name", (const char *)sqlite3_column_text(stmt, 3));
        cJSON_AddStringToObject(u, "class_name", (const char *)sqlite3_column_text(stmt, 4));
        cJSON_AddStringToObject(u, "course", (const char *)sqlite3_column_text(stmt, 5));
        cJSON_AddItemToArray(arr, u);
    }
    sqlite3_finalize(stmt);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "total", cJSON_GetArraySize(arr));
    cJSON_AddItemToObject(res, "students", arr);

    char *res_str = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "STUDENTS_LIST", res_str);

    free(res_str);
    cJSON_Delete(res);
    if (root) cJSON_Delete(root);
}

// Import hàng loạt câu hỏi từ danh sách JSON/CSV (chỉ Giảng viên hoặc Admin)
void handle_import_questions(sqlite3 *db, ClientSession *client, const char *payload) {
    if (!client->is_logged_in) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Vui long dang nhap truoc!\"}");
        return;
    }
    if (strcmp(client->role, "teacher") != 0 && strcmp(client->role, "admin") != 0) {
        send_line(client->sock_fd, "FORBIDDEN", "{\"message\":\"Chi Giang vien hoac Admin moi duoc import ngan hang cau hoi!\"}");
        return;
    }

    cJSON *root = cJSON_Parse(payload);
    if (!root) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Du lieu JSON khong hop le!\"}");
        return;
    }

    cJSON *arr = cJSON_IsArray(root) ? root : cJSON_GetObjectItemCaseSensitive(root, "questions");
    if (!cJSON_IsArray(arr) || cJSON_GetArraySize(arr) == 0) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Danh sach cau hoi import dang rong!\"}");
        cJSON_Delete(root);
        return;
    }

    const char *sql =
        "INSERT INTO questions (content, option_a, option_b, option_c, option_d, correct_answer, difficulty, category, explanation, created_by, purpose, is_active) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 1);";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        send_line(client->sock_fd, "ERROR", "{\"message\":\"Loi CSDL khi import cau hoi!\"}");
        cJSON_Delete(root);
        return;
    }

    int imported = 0, skipped = 0;
    sqlite3_exec(db, "BEGIN;", NULL, NULL, NULL);

    int total = cJSON_GetArraySize(arr);
    for (int i = 0; i < total; i++) {
        cJSON *item = cJSON_GetArrayItem(arr, i);
        if (!cJSON_IsObject(item)) { skipped++; continue; }

        const char *content = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item, "content"));
        const char *oa = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item, "option_a"));
        const char *ob = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item, "option_b"));
        const char *oc = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item, "option_c"));
        const char *od = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item, "option_d"));
        const char *ans = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item, "correct_answer"));
        const char *diff = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item, "difficulty"));
        const char *cat = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item, "category"));
        const char *expl = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item, "explanation"));
        const char *purp = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item, "purpose"));

        if (!content || !*content || !oa || !*oa || !ob || !*ob || !oc || !*oc || !od || !*od || !ans || !*ans) {
            skipped++;
            continue;
        }

        char ans_norm[2] = { 'A', '\0' };
        char c0 = ans[0];
        if (c0 == 'a' || c0 == 'A') ans_norm[0] = 'A';
        else if (c0 == 'b' || c0 == 'B') ans_norm[0] = 'B';
        else if (c0 == 'c' || c0 == 'C') ans_norm[0] = 'C';
        else if (c0 == 'd' || c0 == 'D') ans_norm[0] = 'D';
        else { skipped++; continue; }

        const char *diff_norm = "medium";
        if (diff && (strcasecmp(diff, "easy") == 0 || strcasecmp(diff, "de") == 0)) diff_norm = "easy";
        else if (diff && (strcasecmp(diff, "hard") == 0 || strcasecmp(diff, "kho") == 0)) diff_norm = "hard";

        const char *cat_norm = (cat && *cat) ? cat : "Mang May Tinh";
        const char *purp_norm = (purp && strcmp(purp, "practice") == 0) ? "practice" : "exam";

        sqlite3_reset(stmt);
        sqlite3_bind_text(stmt, 1, content, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, oa, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, ob, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 4, oc, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 5, od, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 6, ans_norm, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 7, diff_norm, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 8, cat_norm, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 9, expl ? expl : "", -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 10, client->username, -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 11, purp_norm, -1, SQLITE_STATIC);

        if (sqlite3_step(stmt) == SQLITE_DONE) imported++;
        else skipped++;
    }

    sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL);
    sqlite3_finalize(stmt);

    cJSON *res = cJSON_CreateObject();
    cJSON_AddNumberToObject(res, "imported", imported);
    cJSON_AddNumberToObject(res, "skipped", skipped);
    char msg[160];
    snprintf(msg, sizeof(msg), "Da import thanh cong %d cau hoi (bo qua %d dong loi).", imported, skipped);
    cJSON_AddStringToObject(res, "message", msg);
    char *out = cJSON_PrintUnformatted(res);
    send_line(client->sock_fd, "IMPORT_QUESTIONS_OK", out);
    free(out);
    cJSON_Delete(res);
    cJSON_Delete(root);
}
