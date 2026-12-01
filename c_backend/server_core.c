/* [TV1] server_core.c - Master TCP Socket, select() Event Loop & điều phối lệnh TV1 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <signal.h>
#include <errno.h>

#include "stream_io.h"
#include "auth_question.h"

#define SERVER_PORT 8000
#define MAX_CLIENTS 128

static ClientSession g_clients[MAX_CLIENTS];

// Đóng kết nối socket và đặt lại trạng thái slot session
static void close_client_session(ClientSession *c) {
    if (c->sock_fd >= 0) close(c->sock_fd);
    init_client_session(c);
}

// Điều phối lệnh giao thức truyền dòng TCP (CMD|JSON_PAYLOAD\n)
void dispatch_command(ClientSession *client, char *line) {
    if (strlen(line) == 0) return;

    char *sep = strchr(line, '|');
    char *cmd = line;
    char *payload = "{}";
    if (sep) {
        *sep = '\0';
        payload = sep + 1;
    }

    printf("[TCP CMD] FD=%d (%s:%d) | CMD=%s | Payload=%s\n",
           client->sock_fd, client->ip_addr, client->port, cmd, payload);

    // Nhóm lệnh Thành viên 1: Auth, Ngân hàng câu hỏi (Giảng viên)
    if (strcmp(cmd, "PING") == 0) {
        send_line(client->sock_fd, "PONG", "{\"status\":\"alive\"}");
    } else if (strcmp(cmd, "REGISTER") == 0) {
        handle_register(g_db, client, payload);
    } else if (strcmp(cmd, "LOGIN") == 0) {
        handle_login(g_db, client, g_clients, MAX_CLIENTS, payload);
    } else if (strcmp(cmd, "GET_QUESTIONS") == 0) {
        handle_get_questions(g_db, client, payload);
    } else if (strcmp(cmd, "ADD_QUESTION") == 0) {
        handle_add_question(g_db, client, payload);
    } else if (strcmp(cmd, "GET_CATEGORIES") == 0) {
        handle_get_categories(g_db, client);
    } else if (strcmp(cmd, "GET_STUDENTS_LIST") == 0) {
        handle_get_students_list(g_db, client);
    }
    // Hook chờ tích hợp Thành viên 2 (room_manager.c, logger.c): CREATE_ROOM, LIST_ROOMS, JOIN_ROOM, START_EXAM, START_PRACTICE
    // Hook chờ tích hợp Thành viên 3 (exam_engine.c, analytics.c): UPDATE_ANSWER, SUBMIT_EXAM, SUBMIT_PRACTICE, GET_ROOM_RESULTS, GET_HISTORY, GET_ANALYTICS
    else {
        send_line(client->sock_fd, "UNKNOWN_CMD", "{\"message\":\"Lenh thuoc module TV2/TV3 hoac khong ho tro\"}");
    }
}

// Định tuyến HTTP REST API của Thành viên 1 (Auth, Ngân hàng câu hỏi, Quản trị Admin & CSDL)
static void handle_http_api_request(ClientSession *c, const char *method, const char *path, const char *query, const char *headers, const char *body) {
    int fd = c->sock_fd;
    if (strcmp(method, "OPTIONS") == 0) {
        http_send_response(fd, 200, "OK", "text/plain", "", 0);
        return;
    }

    if (strcmp(path, "/api/auth/login") == 0 && strcmp(method, "POST") == 0) { api_auth_login(fd, body); return; }
    if (strcmp(path, "/api/auth/register") == 0 && strcmp(method, "POST") == 0) { api_auth_register(fd, body); return; }
    if (strcmp(path, "/api/categories") == 0 && strcmp(method, "GET") == 0) { api_get_categories(fd); return; }
    if (strcmp(path, "/api/questions") == 0 && strcmp(method, "GET") == 0) { api_get_questions(fd, query, headers); return; }
    if (strcmp(path, "/api/questions") == 0 && strcmp(method, "POST") == 0) { api_add_question(fd, headers, body); return; }
    if (strncmp(path, "/api/questions/", 15) == 0 && strcmp(method, "DELETE") == 0) { api_delete_question(fd, atoi(path + 15), headers); return; }

    if (strcmp(path, "/api/admin/users") == 0 && strcmp(method, "GET") == 0) { api_admin_list_users(fd, headers); return; }
    if (strcmp(path, "/api/admin/users/role") == 0 && strcmp(method, "POST") == 0) { api_admin_update_role(fd, headers, body); return; }
    if (strcmp(path, "/api/admin/users/create") == 0 && strcmp(method, "POST") == 0) { api_admin_create_user(fd, headers, body); return; }
    if (strncmp(path, "/api/admin/users/", 17) == 0 && strcmp(method, "DELETE") == 0) { api_admin_delete_user(fd, atoi(path + 17), headers); return; }
    if (strcmp(path, "/api/admin/db/status") == 0 && strcmp(method, "GET") == 0) { api_admin_db_status(fd, headers); return; }
    if (strcmp(path, "/api/admin/db/backup") == 0 && strcmp(method, "POST") == 0) { api_admin_db_backup(fd, headers); return; }
    if (strcmp(path, "/api/admin/db/restore") == 0 && strcmp(method, "POST") == 0) { api_admin_db_restore(fd, headers, body); return; }
    if (strcmp(path, "/api/admin/db/reset") == 0 && strcmp(method, "POST") == 0) { api_admin_db_reset(fd, headers); return; }

    http_send_error(fd, 501, "Endpoint thuộc module Thành viên 2/3 (chưa merge trong nhánh riêng TV1)");
}

// Kiểm tra tiền tố HTTP Request để phân biệt với luồng lệnh TCP thuần
static int is_http_request_prefix(const char *buf) {
    return (strncmp(buf, "GET ", 4) == 0 || strncmp(buf, "POST ", 5) == 0 ||
            strncmp(buf, "PUT ", 4) == 0 || strncmp(buf, "DELETE ", 7) == 0 ||
            strncmp(buf, "OPTIONS ", 8) == 0 || strncmp(buf, "HEAD ", 5) == 0);
}

// Xử lý HTTP Request hoàn chỉnh hoặc nâng cấp kết nối lên WebSocket
static void process_http_or_ws_upgrade(ClientSession *c) {
    char *header_end = strstr(c->recv_buf, "\r\n\r\n");
    if (!header_end) return;

    size_t header_len = (size_t)(header_end - c->recv_buf) + 4;
    char headers_copy[8192];
    size_t hcopy_len = (header_len < sizeof(headers_copy) - 1) ? header_len : (sizeof(headers_copy) - 1);
    memcpy(headers_copy, c->recv_buf, hcopy_len);
    headers_copy[hcopy_len] = '\0';

    char clen_str[32] = "";
    int content_length = 0;
    if (get_http_header(headers_copy, "Content-Length", clen_str, sizeof(clen_str))) {
        content_length = atoi(clen_str);
        if (content_length < 0) content_length = 0;
    }
    if ((size_t)c->buf_len < header_len + (size_t)content_length) return;

    char method[16] = "", uri[1024] = "";
    sscanf(headers_copy, "%15s %1023s", method, uri);

    char path[512] = "", query[512] = "";
    char *qmark = strchr(uri, '?');
    if (qmark) {
        size_t plen = (size_t)(qmark - uri);
        if (plen >= sizeof(path)) plen = sizeof(path) - 1;
        memcpy(path, uri, plen);
        path[plen] = '\0';
        snprintf(query, sizeof(query), "%s", qmark + 1);
    } else {
        snprintf(path, sizeof(path), "%s", uri);
    }

    // Hỗ trợ nâng cấp WebSocket cơ bản cho sảnh
    char upgrade_hdr[64] = "";
    if (get_http_header(headers_copy, "Upgrade", upgrade_hdr, sizeof(upgrade_hdr)) &&
        strcasecmp(upgrade_hdr, "websocket") == 0) {
        char sec_key[128] = "";
        get_http_header(headers_copy, "Sec-WebSocket-Key", sec_key, sizeof(sec_key));
        if (ws_perform_handshake(c->sock_fd, sec_key) < 0) {
            close_client_session(c);
            return;
        }
        c->buf_len = 0;
        c->recv_buf[0] = '\0';
        c->type = CONN_WS_LOBBY;
        return;
    }

    const char *body_ptr = c->recv_buf + header_len;
    if (strncmp(path, "/api/", 5) == 0) {
        handle_http_api_request(c, method, path, query, headers_copy, body_ptr);
    } else if (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0) {
        http_serve_static_file(c->sock_fd, "static/index.html");
    } else if (strncmp(path, "/static/", 8) == 0) {
        http_serve_static_file(c->sock_fd, path + 1);
    } else {
        http_send_error(c->sock_fd, 404, "Không tìm thấy tài nguyên yêu cầu!");
    }

    close_client_session(c);
}

int main(int argc, char *argv[]) {
    signal(SIGPIPE, SIG_IGN); // Tránh sập server khi client ngắt kết nối đột ngột
    srand((unsigned int)time(NULL));

    const char *db_path = (argc > 1) ? argv[1] : "quiz_system.db";
    if (db_init(db_path) != 0) return 1;

    for (int i = 0; i < MAX_CLIENTS; i++) init_client_session(&g_clients[i]);

    // Khởi tạo Master TCP Socket và bật SO_REUSEADDR
    int master_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (master_fd < 0) { perror("socket() failed"); return 1; }

    int opt = 1;
    setsockopt(master_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(SERVER_PORT);

    if (bind(master_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind() failed");
        close(master_fd);
        return 1;
    }
    if (listen(master_fd, 64) < 0) {
        perror("listen() failed");
        close(master_fd);
        return 1;
    }

    printf("QUIZNET PRO - C CORE SERVER (THANH VIEN 1) DANG CHAY TAI PORT %d\n", SERVER_PORT);
    fflush(stdout);

    fd_set read_fds;
    char line_buf[MAX_RECV_BUF];

    // Vòng lặp I/O Multiplexing bằng select()
    while (1) {
        FD_ZERO(&read_fds);
        FD_SET(master_fd, &read_fds);
        int max_fd = master_fd;

        for (int i = 0; i < MAX_CLIENTS; i++) {
            int sd = g_clients[i].sock_fd;
            if (sd >= 0) {
                FD_SET(sd, &read_fds);
                if (sd > max_fd) max_fd = sd;
            }
        }

        int activity = select(max_fd + 1, &read_fds, NULL, NULL, NULL);
        if (activity < 0) {
            if (errno == EINTR) continue;
            perror("select() error");
            continue;
        }

        // Chấp nhận kết nối mới và lưu vào slot trống
        if (FD_ISSET(master_fd, &read_fds)) {
            struct sockaddr_in cli_addr;
            socklen_t addrlen = sizeof(cli_addr);
            int new_fd = accept(master_fd, (struct sockaddr *)&cli_addr, &addrlen);
            if (new_fd >= 0) {
                int added = 0;
                for (int i = 0; i < MAX_CLIENTS; i++) {
                    if (g_clients[i].sock_fd == -1) {
                        init_client_session(&g_clients[i]);
                        g_clients[i].sock_fd = new_fd;
                        inet_ntop(AF_INET, &cli_addr.sin_addr, g_clients[i].ip_addr, sizeof(g_clients[i].ip_addr));
                        g_clients[i].port = ntohs(cli_addr.sin_port);
                        added = 1;
                        break;
                    }
                }
                if (!added) close(new_fd);
            }
        }

        // Đọc và phân giải dữ liệu từ các client đang kết nối
        for (int i = 0; i < MAX_CLIENTS; i++) {
            ClientSession *c = &g_clients[i];
            if (c->sock_fd >= 0 && FD_ISSET(c->sock_fd, &read_fds)) {
                int bytes = read_into_buffer(c);
                if (bytes <= 0) {
                    close_client_session(c);
                } else if (c->type == CONN_RAW_OR_HTTP) {
                    if (is_http_request_prefix(c->recv_buf)) {
                        process_http_or_ws_upgrade(c);
                    } else {
                        while (c->sock_fd >= 0 && extract_line(c, line_buf, sizeof(line_buf))) {
                            dispatch_command(c, line_buf);
                        }
                    }
                } else {
                    int opcode = 0;
                    while (c->sock_fd >= 0 && ws_extract_frame(c, line_buf, sizeof(line_buf), &opcode)) {
                        if (opcode == 0x8) {
                            close_client_session(c);
                            break;
                        }
                    }
                }
            }
        }
    }

    db_close();
    close(master_fd);
    return 0;
}
