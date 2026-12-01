/* [TV2] logger.c - Ghi log sự kiện mạng ra network.log và bảng activity_logs */
#include "logger.h"
#include "auth_question.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

void log_network_event(const ClientSession *client, const char *cmd, const char *detail) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    char ts[64];
    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", t);

    const char *ip = (client && strlen(client->ip_addr) > 0) ? client->ip_addr : "127.0.0.1";
    int port = client ? client->port : 0;
    int fd = client ? client->sock_fd : -1;
    const char *uname = (client && strlen(client->username) > 0) ? client->username : "Guest";
    const char *c_str = cmd ? cmd : "EVENT";
    const char *d_str = detail ? detail : "";

    // Ghi log dạng dòng ra tệp network.log
    FILE *fp = fopen("network.log", "a");
    if (fp) {
        fprintf(fp, "[%s] FD=%d | %s:%d | User=%s | CMD=%s | Detail=%s\n",
                ts, fd, ip, port, uname, c_str, d_str);
        fclose(fp);
    }

    // Lưu song song vào bảng activity_logs trong SQLite
    if (g_db) {
        const char *sql =
            "INSERT INTO activity_logs (client_ip, client_port, sock_fd, username, command, detail) "
            "VALUES (?, ?, ?, ?, ?, ?);";
        sqlite3_stmt *stmt = NULL;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, ip, -1, SQLITE_STATIC);
            sqlite3_bind_int(stmt, 2, port);
            sqlite3_bind_int(stmt, 3, fd);
            sqlite3_bind_text(stmt, 4, uname, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 5, c_str, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 6, d_str, -1, SQLITE_STATIC);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }
}
