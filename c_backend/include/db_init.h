#ifndef DB_INIT_H
#define DB_INIT_H

#include <sqlite3.h>

// Tạo 6 bảng chuẩn, nâng cấp cột còn thiếu và nạp tài khoản + 30 câu hỏi mẫu mặc định
void init_database_schema(sqlite3 *db);

#endif