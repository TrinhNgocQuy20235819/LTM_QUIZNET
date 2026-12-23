#include "logger.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <pthread.h>

// Mutex bảo vệ thao tác ghi file log khi nhiều luồng truy cập đồng thời
static pthread_mutex_t g_log_mutex = PTHREAD_MUTEX_INITIALIZER;

/**
 * Ghi nhật ký sự kiện mạng song song ra file `network.log` và bảng SQLite `activity_logs`.
 * Lưu trữ đầy đủ: Thời gian thực, Socket FD, Địa chỉ IP:Port, Username, Role, Sự kiện và Trạng thái.
 */
void log_network_event(sqlite3 *db, const ClientSession *client, 
                        const char *event, const char *status, const char *details) {
    // 1. Lấy thời gian thực hiện tại dạng YYYY-MM-DD HH:MM:SS
    time_t now = time(NULL);
    struct tm tm_info;
    localtime_r(&now, &tm_info);
    char time_buf[32];
    strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", &tm_info);

    // 2. Trích xuất thông tin kết nối mạng từ ClientSession
    const char *uname = (client && client->is_logged_in && strlen(client->username) > 0)
                        ? client->username : "Guest";
    const char *urole = (client && client->is_logged_in && strlen(client->role) > 0)
                        ? client->role : "guest";
    int fd = client ? client->sock_fd : -1;

    char ip_port[64];
    if (client && strlen(client->ip_addr) > 0) {
        snprintf(ip_port, sizeof(ip_port), "%s:%d", client->ip_addr, client->port);
    } else {
        snprintf(ip_port, sizeof(ip_port), "SERVER");
    }

    const char *ev = event ? event : "UNKNOWN";
    const char *st = status ? status : "INFO";
    const char *dt = details ? details : "";

    pthread_mutex_lock(&g_log_mutex);

    // 3. Ghi ra file văn bản network.log
    FILE *fp = fopen("network.log", "a");
    if (fp) {
        fprintf(fp, "[%s] [FD:%d | %s] [User:%s (%s)] [Event:%s] [%s] %s\n",
                time_buf, fd, ip_port, uname, urole, ev, st, dt);
        fclose(fp);
    }

    // 4. Ghi vào bảng activity_logs trong SQLite
    if (db) {
        const char *sql =
            "INSERT INTO activity_logs (timestamp, username, ip_port, socket_fd, event, status, details) "
            "VALUES (?, ?, ?, ?, ?, ?, ?);";
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, time_buf, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 2, uname, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 3, ip_port, -1, SQLITE_STATIC);
            sqlite3_bind_int(stmt, 4, fd);
            sqlite3_bind_text(stmt, 5, ev, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 6, st, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 7, dt, -1, SQLITE_STATIC);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }

    pthread_mutex_unlock(&g_log_mutex);
}