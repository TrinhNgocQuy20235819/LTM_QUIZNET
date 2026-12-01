/* [TV1] stream_io.h - Phiên kết nối, xử lý truyền dòng TCP & HTTP/WebSocket */
#ifndef STREAM_IO_H
#define STREAM_IO_H

#include <stddef.h>
#include "cJSON.h"

#define MAX_RECV_BUF 65536
#define MAX_USERNAME 64
#define MAX_ROLE     32

typedef enum {
    CONN_RAW_OR_HTTP = 0, // Kết nối TCP dòng hoặc HTTP thường
    CONN_WS_LOBBY    = 1, // WebSocket màn hình sảnh
    CONN_WS_ROOM     = 2  // WebSocket trong phòng thi
} ConnType;

// Thông tin kết nối và phiên làm việc của một client
typedef struct {
    int sock_fd;
    ConnType type;
    char ip_addr[32];
    int port;
    char recv_buf[MAX_RECV_BUF]; // Bộ đệm nhận chống phân mảnh/dính gói
    int buf_len;
    int is_logged_in;
    int user_id;
    char username[MAX_USERNAME];
    char role[MAX_ROLE]; // "student", "teacher" hoặc "admin"
    char room_code[32];
} ClientSession;

// Xử lý truyền dòng TCP (CMD|JSON\n)
void init_client_session(ClientSession *client);
int send_all(int sock_fd, const void *data, size_t len);
int send_line(int sock_fd, const char *cmd, const char *json_payload);
int read_into_buffer(ClientSession *client);
int extract_line(ClientSession *client, char *out_line, size_t max_len);

// Tiện ích HTTP/1.1 & WebSocket RFC 6455
void url_decode(char *dst, const char *src, size_t max_len);
int get_query_param(const char *query, const char *key, char *out_val, size_t max_len);
int get_http_header(const char *headers, const char *key, char *out_val, size_t max_len);
void http_send_response(int fd, int status_code, const char *status_text, const char *content_type, const void *body, size_t body_len);
void http_send_json(int fd, int status_code, cJSON *json_obj);
void http_send_error(int fd, int status_code, const char *detail);
void http_serve_static_file(int fd, const char *rel_path);
int ws_perform_handshake(int fd, const char *sec_ws_key);
int ws_send_text(int fd, const char *text);
int ws_send_json(int fd, cJSON *json_obj);
int ws_extract_frame(ClientSession *c, char *out_msg, size_t max_len, int *out_opcode);

#endif
