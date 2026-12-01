/* [TV1] server_core.c - Master TCP Socket, select() Event Loop & điều phối 3 thành viên */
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
#include "logger.h"
#include "room_manager.h"
#include "exam_engine.h"
#include "analytics.h"

#define SERVER_PORT 8000
#define MAX_CLIENTS 128

static ClientSession g_clients[MAX_CLIENTS];

static void close_client_session(ClientSession *c) {
    if (c->sock_fd >= 0) {
        if (c->type == CONN_WS_ROOM) room_ws_on_disconnect(c);
        close(c->sock_fd);
    }
    init_client_session(c);
}

// Điều phối lệnh giao thức truyền dòng TCP (CMD|JSON_PAYLOAD\n) cho cả 3 thành viên
void dispatch_command(ClientSession *client, char *line) {
    if (!*line) return;
    char *sep = strchr(line, '|'), *cmd = line, *payload = "{}";
    if (sep) { *sep = '\0'; payload = sep + 1; }

    log_network_event(client, cmd, payload);

    // Thành viên 1: Auth & Ngân hàng câu hỏi
    if (!strcmp(cmd, "PING")) send_line(client->sock_fd, "PONG", "{\"status\":\"alive\"}");
    else if (!strcmp(cmd, "REGISTER")) handle_register(g_db, client, payload);
    else if (!strcmp(cmd, "LOGIN")) handle_login(g_db, client, g_clients, MAX_CLIENTS, payload);
    else if (!strcmp(cmd, "GET_QUESTIONS")) handle_get_questions(g_db, client, payload);
    else if (!strcmp(cmd, "ADD_QUESTION")) handle_add_question(g_db, client, payload);
    else if (!strcmp(cmd, "GET_CATEGORIES")) handle_get_categories(g_db, client);
    else if (!strcmp(cmd, "GET_STUDENTS_LIST")) handle_get_students_list(g_db, client);
    // Thành viên 2: Quản lý phòng thi & Luyện tập
    else if (!strcmp(cmd, "CREATE_ROOM")) handle_create_room_cmd(client, payload);
    else if (!strcmp(cmd, "LIST_ROOMS")) handle_list_rooms_cmd(client);
    else if (!strcmp(cmd, "JOIN_ROOM")) handle_join_room_cmd(client, payload);
    else if (!strcmp(cmd, "START_EXAM")) handle_start_exam_cmd(client, payload);
    else if (!strcmp(cmd, "START_PRACTICE")) handle_start_practice_cmd(client, payload);
    // Thành viên 3: Làm bài, Chấm điểm & Thống kê
    else if (!strcmp(cmd, "UPDATE_ANSWER")) handle_update_answer_cmd(client, payload);
    else if (!strcmp(cmd, "SUBMIT_EXAM")) handle_submit_exam_cmd(client, payload);
    else if (!strcmp(cmd, "SUBMIT_PRACTICE")) handle_submit_practice_cmd(client, payload);
    else if (!strcmp(cmd, "GET_ROOM_RESULTS")) handle_get_room_results_cmd(client, payload);
    else if (!strcmp(cmd, "GET_HISTORY")) handle_get_history_cmd(client);
    else if (!strcmp(cmd, "GET_ANALYTICS")) handle_get_analytics_cmd(client);
    else send_line(client->sock_fd, "UNKNOWN_CMD", "{\"message\":\"Lenh khong duoc ho tro\"}");
}

// Định tuyến HTTP REST API cho cả 3 thành viên
static void handle_http_api_request(ClientSession *c, const char *method, const char *path, const char *query, const char *headers, const char *body) {
    int fd = c->sock_fd;
    if (!strcmp(method, "OPTIONS")) { http_send_response(fd, 200, "OK", "text/plain", "", 0); return; }

    log_network_event(c, method, path);
    int is_get = !strcmp(method, "GET"), is_post = !strcmp(method, "POST"), is_del = !strcmp(method, "DELETE");

    // [TV1] Auth, Ngân hàng câu hỏi (Giảng viên) & Quản trị Admin/CSDL
    if (!strcmp(path, "/api/auth/login") && is_post) { api_auth_login(fd, body); return; }
    if (!strcmp(path, "/api/auth/register") && is_post) { api_auth_register(fd, body); return; }
    if (!strcmp(path, "/api/categories") && is_get) { api_get_categories(fd); return; }
    if (!strcmp(path, "/api/questions") && is_get) { api_get_questions(fd, query, headers); return; }
    if (!strcmp(path, "/api/questions") && is_post) { api_add_question(fd, headers, body); return; }
    if (!strncmp(path, "/api/questions/", 15) && is_del) { api_delete_question(fd, atoi(path + 15), headers); return; }
    if (!strcmp(path, "/api/admin/users") && is_get) { api_admin_list_users(fd, headers); return; }
    if (!strcmp(path, "/api/admin/users/role") && is_post) { api_admin_update_role(fd, headers, body); return; }
    if (!strcmp(path, "/api/admin/users/create") && is_post) { api_admin_create_user(fd, headers, body); return; }
    if (!strncmp(path, "/api/admin/users/", 17) && is_del) { api_admin_delete_user(fd, atoi(path + 17), headers); return; }
    if (!strcmp(path, "/api/admin/db/status") && is_get) { api_admin_db_status(fd, headers); return; }
    if (!strcmp(path, "/api/admin/db/backup") && is_post) { api_admin_db_backup(fd, headers); return; }
    if (!strcmp(path, "/api/admin/db/restore") && is_post) { api_admin_db_restore(fd, headers, body); return; }
    if (!strcmp(path, "/api/admin/db/reset") && is_post) { api_admin_db_reset(fd, headers); return; }

    // [TV2 & TV3] Phòng thi, Luyện tập, Lịch sử & Thống kê
    if (!strcmp(path, "/api/rooms") && is_get) { api_list_rooms(fd); return; }
    if (!strcmp(path, "/api/rooms") && is_post) { api_create_room(fd, headers, body); return; }
    if (!strncmp(path, "/api/rooms/", 11)) {
        const char *rest = path + 11, *slash = strchr(rest, '/');
        if (slash && !strcmp(slash, "/results") && is_get) {
            char code[32];
            size_t clen = (size_t)(slash - rest);
            if (clen >= sizeof(code)) clen = sizeof(code) - 1;
            memcpy(code, rest, clen); code[clen] = '\0';
            api_get_room_results(fd, code);
            return;
        }
        if (!slash && is_get) { api_get_room_detail(fd, rest); return; }
        if (!slash && is_del) { api_delete_room(fd, rest, headers); return; }
    }
    if (!strcmp(path, "/api/practice/start") && is_post) { api_practice_start(fd, body); return; }
    if (!strcmp(path, "/api/practice/submit") && is_post) { api_practice_submit(fd, body); return; }
    if (!strncmp(path, "/api/history/detail/", 20) && is_get) { api_get_history_detail(fd, atoi(path + 20)); return; }
    if (!strncmp(path, "/api/history/", 13) && is_get) {
        char u[64]; url_decode(u, path + 13, sizeof(u)); api_get_user_history(fd, u); return;
    }
    if (!strncmp(path, "/api/analytics/", 15) && is_get) {
        char u[64]; url_decode(u, path + 15, sizeof(u)); api_get_user_analytics(fd, u); return;
    }
    if (!strcmp(path, "/api/teacher/analytics") && is_get) { api_get_teacher_analytics(fd, query, headers); return; }

    http_send_error(fd, 404, "Endpoint API không tồn tại!");
}

static int is_http_request_prefix(const char *buf) {
    return !strncmp(buf, "GET ", 4) || !strncmp(buf, "POST ", 5) || !strncmp(buf, "PUT ", 4) ||
           !strncmp(buf, "DELETE ", 7) || !strncmp(buf, "OPTIONS ", 8) || !strncmp(buf, "HEAD ", 5);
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
    int content_length = get_http_header(headers_copy, "Content-Length", clen_str, sizeof(clen_str)) ? atoi(clen_str) : 0;
    if (content_length < 0) content_length = 0;
    if ((size_t)c->buf_len < header_len + (size_t)content_length) return;

    char method[16] = "", uri[1024] = "", path[512] = "", query[512] = "", upgrade_hdr[64] = "";
    sscanf(headers_copy, "%15s %1023s", method, uri);
    char *qmark = strchr(uri, '?');
    if (qmark) {
        size_t plen = (size_t)(qmark - uri);
        if (plen >= sizeof(path)) plen = sizeof(path) - 1;
        memcpy(path, uri, plen); path[plen] = '\0';
        snprintf(query, sizeof(query), "%s", qmark + 1);
    } else {
        snprintf(path, sizeof(path), "%s", uri);
    }

    // Nâng cấp kết nối sang WebSocket nếu có header Upgrade: websocket
    if (get_http_header(headers_copy, "Upgrade", upgrade_hdr, sizeof(upgrade_hdr)) && !strcasecmp(upgrade_hdr, "websocket")) {
        char sec_key[128] = "";
        get_http_header(headers_copy, "Sec-WebSocket-Key", sec_key, sizeof(sec_key));
        if (ws_perform_handshake(c->sock_fd, sec_key) < 0) { close_client_session(c); return; }
        c->buf_len = 0; c->recv_buf[0] = '\0';

        if (!strcmp(path, "/ws/lobby")) {
            c->type = CONN_WS_LOBBY;
            cJSON *msg = cJSON_CreateObject();
            cJSON_AddStringToObject(msg, "type", "LOBBY_ROOMS_UPDATE");
            cJSON_AddItemToObject(msg, "rooms", rooms_get_all_summary_json());
            ws_send_json(c->sock_fd, msg);
            cJSON_Delete(msg);
            return;
        }
        if (!strncmp(path, "/ws/room/", 9)) {
            const char *rest = path + 9, *slash = strchr(rest, '/');
            if (slash) {
                char raw_code[32] = "", raw_user[128] = "";
                size_t clen = (size_t)(slash - rest);
                if (clen >= sizeof(raw_code)) clen = sizeof(raw_code) - 1;
                memcpy(raw_code, rest, clen); raw_code[clen] = '\0';
                snprintf(raw_user, sizeof(raw_user), "%s", slash + 1);
                url_decode(c->room_code, raw_code, sizeof(c->room_code));
                url_decode(c->username, raw_user, sizeof(c->username));
                c->type = CONN_WS_ROOM;
                room_ws_on_connect(c, c->room_code, c->username);
                return;
            }
        }
        close_client_session(c);
        return;
    }

    const char *body_ptr = c->recv_buf + header_len;
    if (!strncmp(path, "/api/", 5)) handle_http_api_request(c, method, path, query, headers_copy, body_ptr);
    else if (!strcmp(path, "/") || !strcmp(path, "/index.html")) http_serve_static_file(c->sock_fd, "static/index.html");
    else if (!strncmp(path, "/static/", 8)) http_serve_static_file(c->sock_fd, path + 1);
    else http_send_error(c->sock_fd, 404, "Không tìm thấy tài nguyên yêu cầu!");

    close_client_session(c);
}

int main(int argc, char *argv[]) {
    signal(SIGPIPE, SIG_IGN);
    srand((unsigned int)time(NULL));

    const char *db_path = (argc > 1) ? argv[1] : "quiz_system.db";
    if (db_init(db_path) != 0) return 1;

    for (int i = 0; i < MAX_CLIENTS; i++) init_client_session(&g_clients[i]);
    rooms_init(g_clients, MAX_CLIENTS);

    // Khởi tạo Master TCP Socket và bật SO_REUSEADDR
    int master_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (master_fd < 0) { perror("socket() failed"); return 1; }
    int opt = 1;
    setsockopt(master_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in server_addr = {0};
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(SERVER_PORT);

    if (bind(master_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0 || listen(master_fd, 64) < 0) {
        perror("bind/listen failed");
        close(master_fd);
        return 1;
    }

    printf("QUIZNET PRO - C SERVER DANG CHAY TAI http://127.0.0.1:%d\n", SERVER_PORT);
    fflush(stdout);

    fd_set read_fds;
    char line_buf[MAX_RECV_BUF];

    // Vòng lặp I/O Multiplexing select() kết hợp timer phòng thi
    while (1) {
        FD_ZERO(&read_fds);
        FD_SET(master_fd, &read_fds);
        int max_fd = master_fd;
        for (int i = 0; i < MAX_CLIENTS; i++) {
            int sd = g_clients[i].sock_fd;
            if (sd >= 0) { FD_SET(sd, &read_fds); if (sd > max_fd) max_fd = sd; }
        }

        struct timeval tv = {1, 0};
        int activity = select(max_fd + 1, &read_fds, NULL, NULL, &tv);
        if (activity < 0) { if (errno == EINTR) continue; perror("select() error"); continue; }

        rooms_tick_timers();
        if (activity == 0) continue;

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

        for (int i = 0; i < MAX_CLIENTS; i++) {
            ClientSession *c = &g_clients[i];
            if (c->sock_fd >= 0 && FD_ISSET(c->sock_fd, &read_fds)) {
                if (read_into_buffer(c) <= 0) {
                    close_client_session(c);
                } else if (c->type == CONN_RAW_OR_HTTP) {
                    if (is_http_request_prefix(c->recv_buf)) process_http_or_ws_upgrade(c);
                    else while (c->sock_fd >= 0 && extract_line(c, line_buf, sizeof(line_buf))) dispatch_command(c, line_buf);
                } else {
                    int opcode = 0;
                    while (c->sock_fd >= 0 && ws_extract_frame(c, line_buf, sizeof(line_buf), &opcode)) {
                        if (opcode == 0x8) { close_client_session(c); break; }
                        else if (opcode == 0x1 && c->type == CONN_WS_ROOM) room_ws_on_message(c, line_buf);
                    }
                }
            }
        }
    }

    db_close();
    close(master_fd);
    return 0;
}
