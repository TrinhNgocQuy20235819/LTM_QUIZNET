#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <signal.h>
#include <sqlite3.h>

#include "cJSON.h"
#include "stream_io.h"
#include "auth.h"
#include "question.h"
#include "db_init.h"
#include "logger.h"
#include "room.h"
#include "exam_engine.h"
#include "analytics.h"
#include "admin.h"

#define SERVER_PORT 9000
#define WEB_PORT 8000
#define MAX_CLIENTS 128

static sqlite3 *g_db = NULL;
char g_db_path[512] = "quiz_system.db";
static ClientSession g_clients[MAX_CLIENTS];
static int g_is_http[MAX_CLIENTS] = {0};

// Bộ phân giải lệnh giao thức truyền dòng: COMMAND|JSON_PAYLOAD
void dispatch_command(ClientSession *client, char *line) {
    if (strlen(line) == 0) return;

    char *sep = strchr(line, '|');
    char *cmd = line;
    char *payload = "{}";

    if (sep) {
        *sep = '\0';
        payload = sep + 1;
    }

    cJSON *pretty_check = cJSON_Parse(payload);
    if (pretty_check) {
        char *pretty_str = cJSON_Print(pretty_check); // Tự động xuống dòng & thụt lề từng trường
        printf("[RECV] FD=%d (%s:%d) | CMD=%s\n%s\n",
            client->sock_fd, client->ip_addr, client->port, cmd, pretty_str);
        free(pretty_str);
        cJSON_Delete(pretty_check);
    } else {
        printf("[RECV] FD=%d (%s:%d) | CMD=%s | Payload=%s\n",
            client->sock_fd, client->ip_addr, client->port, cmd, payload);
    }

    log_network_event(g_db, client, cmd, "RECV", payload);

    // ===== NHÓM LỆNH THÀNH VIÊN 1: AUTH & QUESTIONS =====
    if (strcmp(cmd, "PING") == 0) {
        send_line(client->sock_fd, "PONG", "{\"status\":\"alive\"}");
    } else if (strcmp(cmd, "REGISTER") == 0) {
        handle_register(g_db, client, payload);
    } else if (strcmp(cmd, "LOGIN") == 0) {
        handle_login(g_db, client, g_clients, MAX_CLIENTS, payload);
    } else if (strcmp(cmd, "LOGOUT") == 0) {
        handle_client_disconnect_from_rooms(g_db, client->sock_fd);
        handle_logout(client);
    } else if (strcmp(cmd, "GET_PROFILE") == 0) {
        handle_get_profile(g_db, client);
    } else if (strcmp(cmd, "UPDATE_PROFILE") == 0) {
        handle_update_profile(g_db, client, payload);
    } else if (strcmp(cmd, "GET_QUESTIONS") == 0) {
        handle_get_questions(g_db, client, payload);
    } else if (strcmp(cmd, "ADD_QUESTION") == 0) {
        handle_add_question(g_db, client, payload);
    } else if (strcmp(cmd, "IMPORT_QUESTIONS") == 0) {
        handle_import_questions(g_db, client, payload);
    } else if (strcmp(cmd, "UPDATE_QUESTION") == 0) {
        handle_update_question(g_db, client, payload);
    } else if (strcmp(cmd, "DELETE_QUESTION") == 0) {
        handle_delete_question(g_db, client, payload);
    } else if (strcmp(cmd, "GET_CATEGORIES") == 0) {
        handle_get_categories(g_db, client, payload);
    } else if (strcmp(cmd, "GET_STUDENTS_LIST") == 0) {
        handle_get_students_list(g_db, client, payload);
    } else if (strcmp(cmd, "GET_ALL_USERS") == 0) {
        handle_get_all_users(g_db, client);
    } else if (strcmp(cmd, "SET_USER_ROLE") == 0) {
        handle_set_user_role(g_db, client, g_clients, MAX_CLIENTS, payload);
    } else if (strcmp(cmd, "ADMIN_CREATE_USER") == 0) {
        handle_admin_create_user(g_db, client, payload);
    } else if (strcmp(cmd, "DELETE_USER") == 0) {
        handle_delete_user(g_db, client, g_clients, MAX_CLIENTS, payload);
    } else if (strcmp(cmd, "GET_DB_STATUS") == 0) {
        handle_get_db_status(g_db, client);
    } else if (strcmp(cmd, "DB_BACKUP") == 0) {
        handle_db_backup(g_db, client);
    } else if (strcmp(cmd, "DB_RESTORE") == 0) {
        handle_db_restore(g_db, client, payload);
    } else if (strcmp(cmd, "DB_RESET") == 0) {
        handle_db_reset(g_db, client);
    
    // ===== NHÓM LỆNH THÀNH VIÊN 2: ROOM MANAGER =====
    } else if (strcmp(cmd, "CREATE_ROOM") == 0) {
        handle_create_room(g_db, client, g_clients, MAX_CLIENTS, payload);
    } else if (strcmp(cmd, "LIST_ROOMS") == 0) {
        handle_list_rooms(client, payload);
    } else if (strcmp(cmd, "JOIN_ROOM") == 0) {
        handle_join_room(g_db, client, payload);
    } else if (strcmp(cmd, "LEAVE_ROOM") == 0) {
        handle_leave_room(g_db, client, payload);
    } else if (strcmp(cmd, "START_EXAM") == 0) {
        handle_start_exam(g_db, client, g_clients, MAX_CLIENTS, payload);
    } else if (strcmp(cmd, "BEGIN_EXAM") == 0) {
        handle_begin_exam(g_db, client, payload);
    } else if (strcmp(cmd, "GET_ROOM_MONITOR") == 0) {
        handle_get_room_monitor(g_db, client, payload);
    } else if (strcmp(cmd, "PUBLISH_SCORES") == 0) {
        handle_publish_scores(g_db, client, payload);
    } else if (strcmp(cmd, "PUBLISH_DETAILS") == 0) {
        handle_publish_details(g_db, client, payload);
    } else if (strcmp(cmd, "PUBLISH_RESULTS") == 0) {
        handle_publish_results(g_db, client, g_clients, MAX_CLIENTS, payload);
    } else if (strcmp(cmd, "END_EXAM") == 0) {
        handle_end_exam(g_db, client, g_clients, MAX_CLIENTS, payload);
    } else if (strcmp(cmd, "CLOSE_ROOM") == 0) {
        handle_close_room(g_db, client, g_clients, MAX_CLIENTS, payload);
    } else if (strcmp(cmd, "UPDATE_ROOM") == 0) {
        handle_update_room(g_db, client, g_clients, MAX_CLIENTS, payload);
    
    // ===== NHÓM LỆNH THÀNH VIÊN 3: EXAM ENGINE & ANALYTICS =====
    } else if (strcmp(cmd, "UPDATE_ANSWER") == 0) {
        handle_update_answer(g_db, client, payload);
    } else if (strcmp(cmd, "SUBMIT_EXAM") == 0) {
        handle_submit_exam(g_db, client, payload);
    } else if (strcmp(cmd, "GET_MY_ROOM_RESULT") == 0) {
        handle_get_my_room_result(g_db, client, payload);
    } else if (strcmp(cmd, "GET_ROOM_RESULTS") == 0) {
        handle_get_room_results(g_db, client, payload);
    } else if (strcmp(cmd, "TAB_SWITCH") == 0) {
        handle_tab_switch(g_db, client, payload);
    } else if (strcmp(cmd, "GET_HISTORY") == 0) {
        handle_get_history(g_db, client, payload);
    } else if (strcmp(cmd, "GET_HISTORY_DETAIL") == 0) {
        handle_get_history_detail(g_db, client, payload);
    } else if (strcmp(cmd, "GET_ANALYTICS") == 0) {
        handle_get_analytics(g_db, client);
    } else if (strcmp(cmd, "GET_TEACHER_ANALYTICS") == 0) {
        handle_get_teacher_analytics(g_db, client, payload);
    }
    else {
        send_line(client->sock_fd, "UNKNOWN_CMD", "{\"message\":\"Lenh khong duoc ho tro\"}");
    }
}

static void process_http_or_ws(ClientSession *c) {
    char *header_end = strstr(c->recv_buf, "\r\n\r\n");
    if (!header_end) return;

    size_t header_len = (size_t)(header_end - c->recv_buf) + 4;
    char headers_copy[8192];
    size_t hcopy_len = (header_len < sizeof(headers_copy) - 1) ? header_len : (sizeof(headers_copy) - 1);
    memcpy(headers_copy, c->recv_buf, hcopy_len);
    headers_copy[hcopy_len] = '\0';

    char method[16] = "", uri[1024] = "", path[512] = "", upgrade_hdr[64] = "";
    sscanf(headers_copy, "%15s %1023s", method, uri);

    // Tách bỏ phần ?query= nếu trình duyệt có gửi kèm
    char *qmark = strchr(uri, '?');
    if (qmark) {
        size_t plen = (size_t)(qmark - uri);
        if (plen >= sizeof(path)) plen = sizeof(path) - 1;
        memcpy(path, uri, plen);
        path[plen] = '\0';
    } else {
        snprintf(path, sizeof(path), "%s", uri);
    }

    // Nâng cấp sang WebSocket nếu trình duyệt gửi Upgrade: websocket
    if (get_http_header(headers_copy, "Upgrade", upgrade_hdr, sizeof(upgrade_hdr)) && strcasecmp(upgrade_hdr, "websocket") == 0) {
        char sec_key[128] = "";
        get_http_header(headers_copy, "Sec-WebSocket-Key", sec_key, sizeof(sec_key));
        if (ws_perform_handshake(c->sock_fd, sec_key) == 0) {
            c->buf_len = 0; c->recv_buf[0] = '\0';
            c->is_websocket = 1;
            set_fd_websocket(c->sock_fd, 1);
            send_line(c->sock_fd, "WELCOME", "{\"message\":\"WebSocket C ket noi thanh cong!\"}");
            return;
        }
    } else if (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0) {
        http_serve_static_file(c->sock_fd, "static/index.html");
    } else if (strncmp(path, "/static/", 8) == 0) {
        http_serve_static_file(c->sock_fd, path + 1);
    } else {
        http_send_error(c->sock_fd, 404, "Not found");
    }

    close(c->sock_fd);
    init_client_session(c);
}

/**
 * Điểm khởi chạy chính của C TCP Socket Server:
 * Khởi tạo SQLite, nạp phòng thi, mở Master Socket (Port 9000) và chạy vòng lặp I/O Multiplexing select().
 */
int main(int argc, char *argv[]) {
    signal(SIGPIPE, SIG_IGN); // Tránh crash server khi client đột ngột ngắt kết nối lúc đang send()

    const char *db_path = (argc > 1) ? argv[1] : "quiz_system.db";
    snprintf(g_db_path, sizeof(g_db_path), "%s", db_path);
    if (sqlite3_open(g_db_path, &g_db) != SQLITE_OK) {
        fprintf(stderr, "[DB ERROR] Khong the mo CSDL tai '%s': %s\n", db_path, sqlite3_errmsg(g_db));
        return 1;
    }
    init_database_schema(g_db);
    init_rooms_from_db(g_db);
    printf("[DB] Da ket noi thanh cong SQLite: %s\n", db_path);

    for (int i = 0; i < MAX_CLIENTS; i++) {
        init_client_session(&g_clients[i]);
    }

    // 1. Tạo TCP Socket
    int master_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (master_fd < 0) {
        perror("socket() failed");
        return 1;
    }

    // 2. Bật SO_REUSEADDR để restart server không bị kẹt cổng TIME_WAIT
    int opt = 1;
    setsockopt(master_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // 3. Bind IP & Port 9000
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

    // 4. Lắng nghe kết nối (Backlog = 32)
    if (listen(master_fd, 32) < 0) {
        perror("listen() failed");
        close(master_fd);
        return 1;
    }

    // Mở thêm Socket cổng 8000 phục vụ HTTP Static & WebSocket cho Trình duyệt Web
    int http_fd = socket(AF_INET, SOCK_STREAM, 0);
    setsockopt(http_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in web_addr;
    memset(&web_addr, 0, sizeof(web_addr));
    web_addr.sin_family = AF_INET;
    web_addr.sin_addr.s_addr = INADDR_ANY;
    web_addr.sin_port = htons(WEB_PORT);

    if (bind(http_fd, (struct sockaddr *)&web_addr, sizeof(web_addr)) < 0 || listen(http_fd, 32) < 0) {
        perror("web port 8000 bind/listen failed");
        close(master_fd);
        return 1;
    }
    printf("  WEB & WEBSOCKET SERVER DANG CHAY TAI http://127.0.0.1:%d\n", WEB_PORT);

    printf("============================================================\n");
    printf("  QUIZNET PRO - C TCP SOCKET SERVER DANG CHAY TAI PORT %d\n", SERVER_PORT);
    printf("  Giao thuc: Line-delimited Byte Stream (CMD|JSON_PAYLOAD\\n)\n");
    printf("============================================================\n");

    fd_set read_fds;
    char line_buf[MAX_RECV_BUF];

    // 5. Vòng lặp I/O Multiplexing bằng select()
    while (1) {
        FD_ZERO(&read_fds);
        FD_SET(master_fd, &read_fds);
        FD_SET(http_fd, &read_fds);
        int max_fd = master_fd;
        if (http_fd > max_fd) max_fd = http_fd;

        for (int i = 0; i < MAX_CLIENTS; i++) {
            int sd = g_clients[i].sock_fd;
            if (sd > 0) FD_SET(sd, &read_fds);
            if (sd > max_fd) max_fd = sd;
        }

        struct timeval tv;
        tv.tv_sec = 1;
        tv.tv_usec = 0;

        int activity = select(max_fd + 1, &read_fds, NULL, NULL, &tv);
        if (activity < 0) {
            perror("select() error");
            continue;
        }

        // Quét đồng hồ hẹn giờ bắt đầu & đóng phòng đúng 1 lần mỗi giây
        static time_t last_timer_check = 0;
        time_t now_tick = time(NULL);
        if (now_tick != last_timer_check) {
            last_timer_check = now_tick;
            check_room_timers(g_db, g_clients, MAX_CLIENTS);
        }

        // Có kết nối mới tới Master Socket (Raw TCP - Port 9000)
        if (FD_ISSET(master_fd, &read_fds)) {
            struct sockaddr_in cli_addr;
            socklen_t addrlen = sizeof(cli_addr);
            int new_fd = accept(master_fd, (struct sockaddr *)&cli_addr, &addrlen);

            if (new_fd >= 0) {
                int added = 0;
                for (int i = 0; i < MAX_CLIENTS; i++) {
                    if (g_clients[i].sock_fd == -1) {
                        init_client_session(&g_clients[i]);
                        g_is_http[i] = 0;
                        g_clients[i].sock_fd = new_fd;
                        inet_ntop(AF_INET, &cli_addr.sin_addr, g_clients[i].ip_addr, sizeof(g_clients[i].ip_addr));
                        g_clients[i].port = ntohs(cli_addr.sin_port);

                        printf("[CONNECT] Client moi ket noi: %s:%d (FD=%d)\n",
                               g_clients[i].ip_addr, g_clients[i].port, new_fd);
                        log_network_event(g_db, &g_clients[i], "SOCKET_CONNECT", "OPEN", "Client TCP ket noi");
                        send_line(new_fd, "WELCOME", "{\"message\":\"Ket noi thanh cong toi QuizNet C Server!\"}");
                        added = 1;
                        break;
                    }
                }
                if (!added) {
                    close(new_fd);
                }
            }
        }

        // Có kết nối mới tới Web/WS Socket (HTTP & WebSocket - Port 8000)
        if (FD_ISSET(http_fd, &read_fds)) {
            struct sockaddr_in cli_addr;
            socklen_t addrlen = sizeof(cli_addr);
            int new_fd = accept(http_fd, (struct sockaddr *)&cli_addr, &addrlen);

            if (new_fd >= 0) {
                int added = 0;
                for (int i = 0; i < MAX_CLIENTS; i++) {
                    if (g_clients[i].sock_fd == -1) {
                        init_client_session(&g_clients[i]);
                        g_is_http[i] = 1;
                        g_clients[i].sock_fd = new_fd;
                        inet_ntop(AF_INET, &cli_addr.sin_addr, g_clients[i].ip_addr, sizeof(g_clients[i].ip_addr));
                        g_clients[i].port = ntohs(cli_addr.sin_port);
                        added = 1;
                        break;
                    }
                }
                if (!added) {
                    close(new_fd);
                }
            }
        }

        // Kiểm tra dữ liệu đến từ các Client đang kết nối
        for (int i = 0; i < MAX_CLIENTS; i++) {
            int sd = g_clients[i].sock_fd;
            if (sd > 0 && FD_ISSET(sd, &read_fds)) {
                int bytes = read_into_buffer(&g_clients[i]);
                if (bytes <= 0) {
                    printf("[DISCONNECT] Client %s:%d (FD=%d, User=%s) da ngat ket noi.\n",
                           g_clients[i].ip_addr, g_clients[i].port, sd,
                           g_clients[i].is_logged_in ? g_clients[i].username : "Guest");
                    log_network_event(g_db, &g_clients[i], "SOCKET_DISCONNECT", "CLOSED", "Client ngat ket noi");
                    handle_client_disconnect_from_rooms(g_db, sd);
                    close(sd);
                    init_client_session(&g_clients[i]);
                    g_is_http[i] = 0;
                } else if (g_is_http[i] && !g_clients[i].is_websocket) {
                    process_http_or_ws(&g_clients[i]);
                    if (g_clients[i].sock_fd == -1) {
                        g_is_http[i] = 0;
                    }
                } else if (g_clients[i].is_websocket) {
                    int opcode = 0;
                    while (ws_extract_frame(&g_clients[i], line_buf, sizeof(line_buf), &opcode)) {
                        if (opcode == 0x8) { // WebSocket Close Frame
                            handle_client_disconnect_from_rooms(g_db, sd);
                            close(sd);
                            init_client_session(&g_clients[i]);
                            g_is_http[i] = 0;
                            break;
                        } else if (opcode == 0x1 || opcode == 0x2) {
                            dispatch_command(&g_clients[i], line_buf);
                        }
                    }
                } else {
                    // Tách từng dòng hoàn chỉnh (Raw TCP: xử lý dính gói / phân mảnh)
                    while (extract_line(&g_clients[i], line_buf, sizeof(line_buf))) {
                        dispatch_command(&g_clients[i], line_buf);
                    }
                }
            }
        }
    }

    sqlite3_close(g_db);
    close(master_fd);
    close(http_fd);
    return 0;
}
