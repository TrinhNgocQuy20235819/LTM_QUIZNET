#include "db_init.h"
#include <stdio.h>
#include <string.h>

static int column_exists(sqlite3 *db, const char *table_name, const char *col_name) {
    char sql[256];
    snprintf(sql, sizeof(sql), "PRAGMA table_info(%s);", table_name);
    sqlite3_stmt *stmt = NULL;
    int found = 0;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const char *name = (const char *)sqlite3_column_text(stmt, 1);
            if (name && strcmp(name, col_name) == 0) {
                found = 1;
                break;
            }
        }
        sqlite3_finalize(stmt);
    }
    return found;
}

void init_database_schema(sqlite3 *db) {
    char *err_msg = NULL;

    // 1. Bật khóa ngoại và chế độ WAL (đọc/ghi song song)
    sqlite3_exec(db, "PRAGMA foreign_keys = ON;", NULL, NULL, NULL);
    sqlite3_exec(db, "PRAGMA journal_mode = WAL;", NULL, NULL, NULL);

    // 2. Dọn bỏ 3 bảng thiết kế cũ nếu còn sót lại (giữ nguyên users, students, questions)
    const char *cleanup_old_sql =
        "DROP TABLE IF EXISTS exam_history;"
        "DROP TABLE IF EXISTS room_participants;"
        "DROP TABLE IF EXISTS exam_rooms;";
    sqlite3_exec(db, cleanup_old_sql, NULL, NULL, NULL);

    // 3. Tạo đầy đủ 6 bảng chuẩn mới nếu chưa tồn tại
    const char *schema_sql =
        "CREATE TABLE IF NOT EXISTS users ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  username TEXT UNIQUE NOT NULL,"
        "  password_hash TEXT NOT NULL,"
        "  role TEXT NOT NULL DEFAULT 'student',"
        "  created_at TIMESTAMP DEFAULT (datetime('now', 'localtime'))"
        ");"
        "CREATE TABLE IF NOT EXISTS students ("
        "  user_id INTEGER PRIMARY KEY,"
        "  student_code TEXT UNIQUE,"
        "  full_name TEXT,"
        "  class_name TEXT,"
        "  course TEXT,"
        "  FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE"
        ");"
        "CREATE TABLE IF NOT EXISTS questions ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  content TEXT NOT NULL,"
        "  option_a TEXT NOT NULL, option_b TEXT NOT NULL,"
        "  option_c TEXT NOT NULL, option_d TEXT NOT NULL,"
        "  correct_answer TEXT NOT NULL,"
        "  difficulty TEXT NOT NULL,"
        "  category TEXT NOT NULL,"
        "  explanation TEXT,"
        "  created_by TEXT DEFAULT 'admin',"
        "  purpose TEXT NOT NULL DEFAULT 'practice',"
        "  is_active BOOLEAN NOT NULL DEFAULT 1,"
        "  created_at TIMESTAMP DEFAULT (datetime('now', 'localtime'))"
        ");"
        "CREATE TABLE IF NOT EXISTS rooms ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  room_name TEXT NOT NULL,"
        "  host_id INTEGER NOT NULL,"
        "  room_type TEXT NOT NULL DEFAULT 'exam',"
        "  question_category TEXT NOT NULL DEFAULT 'all',"
        "  duration_minutes INTEGER NOT NULL,"
        "  easy_count INTEGER DEFAULT 0,"
        "  medium_count INTEGER DEFAULT 0,"
        "  hard_count INTEGER DEFAULT 0,"
        "  status TEXT NOT NULL DEFAULT 'waiting',"
        "  allowed_users_json TEXT DEFAULT '[]',"
        "  is_public BOOLEAN DEFAULT 0,"
        "  scores_published BOOLEAN DEFAULT 0,"
        "  details_published BOOLEAN DEFAULT 0,"
        "  created_at TIMESTAMP DEFAULT (datetime('now', 'localtime')),"
        "  started_at TIMESTAMP,"
        "  ended_at TIMESTAMP,"
        "  FOREIGN KEY (host_id) REFERENCES users(id) ON DELETE CASCADE"
        ");"
        "CREATE TABLE IF NOT EXISTS participants ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  room_id INTEGER NOT NULL,"
        "  user_id INTEGER NOT NULL,"
        "  question_ids_json TEXT DEFAULT '[]',"
        "  answers_json TEXT DEFAULT '{}',"
        "  score REAL DEFAULT 0,"
        "  correct_count INTEGER DEFAULT 0,"
        "  wrong_count INTEGER DEFAULT 0,"
        "  unanswered_count INTEGER DEFAULT 0,"
        "  total_questions INTEGER DEFAULT 0,"
        "  is_submitted BOOLEAN DEFAULT 0,"
        "  joined_at TIMESTAMP DEFAULT (datetime('now', 'localtime')),"
        "  started_at TIMESTAMP,"
        "  duration_seconds INTEGER DEFAULT 0,"
        "  submitted_at TIMESTAMP,"
        "  FOREIGN KEY (room_id) REFERENCES rooms(id) ON DELETE CASCADE,"
        "  FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE,"
        "  UNIQUE(room_id, user_id)"
        ");"
        "CREATE TABLE IF NOT EXISTS activity_logs ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  timestamp TIMESTAMP DEFAULT (datetime('now', 'localtime')),"
        "  username TEXT,"
        "  ip_port TEXT,"
        "  socket_fd INTEGER,"
        "  event TEXT NOT NULL,"
        "  status TEXT,"
        "  details TEXT"
        ");";

    if (sqlite3_exec(db, schema_sql, NULL, NULL, &err_msg) != SQLITE_OK) {
        fprintf(stderr, "[DB INIT ERROR] %s\n", err_msg);
        sqlite3_free(err_msg);
    }

    // 4. Nâng cấp thêm cột còn thiếu cho bảng questions cũ
    if (!column_exists(db, "questions", "created_by"))
        sqlite3_exec(db, "ALTER TABLE questions ADD COLUMN created_by TEXT DEFAULT 'admin';", NULL, NULL, NULL);

    if (!column_exists(db, "questions", "purpose")) {
        sqlite3_exec(db, "ALTER TABLE questions ADD COLUMN purpose TEXT NOT NULL DEFAULT 'practice';", NULL, NULL, NULL);
        sqlite3_exec(db, "UPDATE questions SET purpose = 'exam' WHERE id % 2 = 0;", NULL, NULL, NULL);
    }

    if (!column_exists(db, "questions", "is_active"))
        sqlite3_exec(db, "ALTER TABLE questions ADD COLUMN is_active BOOLEAN NOT NULL DEFAULT 1;", NULL, NULL, NULL);

    if (!column_exists(db, "rooms", "scores_published"))
        sqlite3_exec(db, "ALTER TABLE rooms ADD COLUMN scores_published BOOLEAN DEFAULT 0;", NULL, NULL, NULL);

    if (!column_exists(db, "rooms", "details_published"))
        sqlite3_exec(db, "ALTER TABLE rooms ADD COLUMN details_published BOOLEAN DEFAULT 0;", NULL, NULL, NULL);

    // 5. Nạp sẵn các tài khoản mẫu & hồ sơ sinh viên mẫu
    const char *seed_users_sql =
        "INSERT OR IGNORE INTO users (username, password_hash, role) VALUES ('admin', 'admin123', 'admin');"
        "INSERT OR IGNORE INTO users (username, password_hash, role) VALUES ('giangvien1', '123', 'teacher');"
        "INSERT OR IGNORE INTO users (username, password_hash, role) VALUES ('sinhvien1', '123', 'student');"
        "INSERT OR IGNORE INTO users (username, password_hash, role) VALUES ('sinhvien2', '123', 'student');";
    sqlite3_exec(db, seed_users_sql, NULL, NULL, NULL);

    const char *seed_students_sql =
        "INSERT OR IGNORE INTO students (user_id, student_code, full_name, class_name, course) "
        "SELECT id, 'B21DCCN001', 'Nguyen Van A', 'D21CQCN01', 'K21' FROM users WHERE username = 'sinhvien1';"
        "INSERT OR IGNORE INTO students (user_id, student_code, full_name, class_name, course) "
        "SELECT id, 'B21DCCN002', 'Tran Thi B', 'D21CQCN02', 'K21' FROM users WHERE username = 'sinhvien2';";
    sqlite3_exec(db, seed_students_sql, NULL, NULL, NULL);

    printf("[DB] Da dong bo cau truc 6 bang moi (users, students, questions, rooms, participants, activity_logs)!\n");
}