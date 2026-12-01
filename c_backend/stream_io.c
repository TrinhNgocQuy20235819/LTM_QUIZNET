/* [TV1] stream_io.c - Xử lý truyền dòng TCP & giao thức HTTP/WebSocket */
#include "stream_io.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <errno.h>

// Đặt lại toàn bộ trạng thái mặc định cho slot kết nối
void init_client_session(ClientSession *client) {
    client->sock_fd = -1;
    client->type = CONN_RAW_OR_HTTP;
    memset(client->ip_addr, 0, sizeof(client->ip_addr));
    client->port = 0;
    client->recv_buf[0] = '\0';
    client->buf_len = 0;
    client->is_logged_in = 0;
    client->user_id = -1;
    memset(client->username, 0, sizeof(client->username));
    memset(client->role, 0, sizeof(client->role));
    memset(client->room_code, 0, sizeof(client->room_code));
}

// Gửi đủ toàn bộ len byte qua TCP, xử lý gửi thiếu phần
int send_all(int sock_fd, const void *data, size_t len) {
    if (sock_fd < 0) return -1;
    const char *ptr = (const char *)data;
    size_t total_sent = 0;
    while (total_sent < len) {
        ssize_t n = send(sock_fd, ptr + total_sent, len - total_sent, 0);
        if (n <= 0) return -1;
        total_sent += (size_t)n;
    }
    return 0;
}

// Đóng gói thông điệp dạng CMD|JSON_PAYLOAD\n và gửi qua socket
int send_line(int sock_fd, const char *cmd, const char *json_payload) {
    if (sock_fd < 0 || !cmd) return -1;
    const char *payload = json_payload ? json_payload : "{}";
    size_t msg_len = strlen(cmd) + 1 + strlen(payload) + 2;
    char stack_buf[4096];
    char *send_buf = stack_buf;

    // Cấp phát động nếu gói tin vượt quá 4KB
    if (msg_len > sizeof(stack_buf)) {
        send_buf = (char *)malloc(msg_len);
        if (!send_buf) return -1;
    }

    int written = snprintf(send_buf, msg_len, "%s|%s\n", cmd, payload);
    int res = send_all(sock_fd, send_buf, (size_t)written);
    if (send_buf != stack_buf) free(send_buf);
    return res;
}

// Đọc byte mới từ socket nối vào cuối recv_buf
int read_into_buffer(ClientSession *client) {
    int space_left = MAX_RECV_BUF - client->buf_len - 1;
    if (space_left <= 0) {
        // Tránh tràn bộ đệm nếu client gửi quá kích thước cho phép
        client->buf_len = 0;
        space_left = MAX_RECV_BUF - 1;
    }

    ssize_t n = recv(client->sock_fd, client->recv_buf + client->buf_len, (size_t)space_left, 0);
    if (n > 0) {
        client->buf_len += (int)n;
        client->recv_buf[client->buf_len] = '\0';
        return (int)n;
    } else if (n == 0) {
        return 0;
    }
    return (errno == EWOULDBLOCK || errno == EAGAIN) ? 1 : -1;
}

// Tách 1 dòng kết thúc bằng '\n', dịch phần dư về đầu buffer để chống dính/xé gói
int extract_line(ClientSession *client, char *out_line, size_t max_len) {
    char *newline_ptr = memchr(client->recv_buf, '\n', (size_t)client->buf_len);
    if (!newline_ptr) return 0;

    size_t line_len = (size_t)(newline_ptr - client->recv_buf);
    size_t copy_len = (line_len < max_len - 1) ? line_len : (max_len - 1);
    memcpy(out_line, client->recv_buf, copy_len);
    out_line[copy_len] = '\0';

    if (copy_len > 0 && out_line[copy_len - 1] == '\r') {
        out_line[copy_len - 1] = '\0';
    }

    size_t consumed = line_len + 1;
    int remaining = client->buf_len - (int)consumed;
    if (remaining > 0) {
        memmove(client->recv_buf, client->recv_buf + consumed, (size_t)remaining);
    }
    client->buf_len = remaining;
    client->recv_buf[client->buf_len] = '\0';
    return 1;
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 0;
}

// Giải mã chuỗi URL (%20, UTF-8 tiếng Việt)
void url_decode(char *dst, const char *src, size_t max_len) {
    size_t di = 0;
    for (size_t si = 0; src[si] != '\0' && di + 1 < max_len; si++) {
        if (src[si] == '%' && isxdigit((unsigned char)src[si + 1]) && isxdigit((unsigned char)src[si + 2])) {
            dst[di++] = (char)((hex_val(src[si + 1]) << 4) | hex_val(src[si + 2]));
            si += 2;
        } else if (src[si] == '+') {
            dst[di++] = ' ';
        } else {
            dst[di++] = src[si];
        }
    }
    dst[di] = '\0';
}

// Trích xuất giá trị tham số từ query string (ví dụ ?difficulty=easy)
int get_query_param(const char *query, const char *key, char *out_val, size_t max_len) {
    if (!query || !key || !out_val || max_len == 0) return 0;
    out_val[0] = '\0';
    size_t key_len = strlen(key);
    const char *p = query;

    while (*p) {
        if (strncmp(p, key, key_len) == 0 && p[key_len] == '=') {
            const char *val_start = p + key_len + 1;
            const char *val_end = strchr(val_start, '&');
            char raw_val[512];
            size_t vlen = val_end ? (size_t)(val_end - val_start) : strlen(val_start);
            if (vlen >= sizeof(raw_val)) vlen = sizeof(raw_val) - 1;
            memcpy(raw_val, val_start, vlen);
            raw_val[vlen] = '\0';
            url_decode(out_val, raw_val, max_len);
            return 1;
        }
        const char *next = strchr(p, '&');
        if (!next) break;
        p = next + 1;
    }
    return 0;
}

// Lấy giá trị một header HTTP theo tên (không phân biệt hoa thường)
int get_http_header(const char *headers, const char *key, char *out_val, size_t max_len) {
    if (!headers || !key || !out_val || max_len == 0) return 0;
    out_val[0] = '\0';
    size_t key_len = strlen(key);
    const char *line = headers;

    while (*line) {
        const char *line_end = strstr(line, "\r\n");
        if (!line_end) line_end = line + strlen(line);
        if ((size_t)(line_end - line) > key_len + 1 &&
            strncasecmp(line, key, key_len) == 0 &&
            line[key_len] == ':') {
            const char *v = line + key_len + 1;
            while (v < line_end && (*v == ' ' || *v == '\t')) v++;
            size_t len = (size_t)(line_end - v);
            if (len >= max_len) len = max_len - 1;
            memcpy(out_val, v, len);
            out_val[len] = '\0';
            return 1;
        }
        if (*line_end == '\0') break;
        line = line_end + 2;
    }
    return 0;
}

// Gửi HTTP/1.1 response kèm CORS header
void http_send_response(int fd, int status_code, const char *status_text, const char *content_type, const void *body, size_t body_len) {
    char header[1024];
    int hlen = snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type, X-User-Name, X-User-Role\r\n"
        "Cache-Control: no-cache\r\n"
        "Connection: close\r\n\r\n",
        status_code, status_text, content_type, body_len);
    send_all(fd, header, (size_t)hlen);
    if (body && body_len > 0) send_all(fd, body, body_len);
}

void http_send_json(int fd, int status_code, cJSON *json_obj) {
    const char *status_text = (status_code == 200) ? "OK" :
                              (status_code == 201) ? "Created" :
                              (status_code == 400) ? "Bad Request" :
                              (status_code == 401) ? "Unauthorized" :
                              (status_code == 403) ? "Forbidden" :
                              (status_code == 404) ? "Not Found" : "Internal Server Error";
    char *json_str = cJSON_PrintUnformatted(json_obj);
    if (!json_str) {
        http_send_response(fd, status_code, status_text, "application/json; charset=utf-8", "{}", 2);
        return;
    }
    http_send_response(fd, status_code, status_text, "application/json; charset=utf-8", json_str, strlen(json_str));
    free(json_str);
}

void http_send_error(int fd, int status_code, const char *detail) {
    cJSON *err = cJSON_CreateObject();
    cJSON_AddBoolToObject(err, "success", 0);
    cJSON_AddStringToObject(err, "detail", detail ? detail : "Lỗi xử lý yêu cầu");
    http_send_json(fd, status_code, err);
    cJSON_Delete(err);
}

// Đọc và trả về tệp giao diện tĩnh (HTML/CSS/JS)
void http_serve_static_file(int fd, const char *rel_path) {
    if (strstr(rel_path, "..") != NULL) {
        http_send_error(fd, 403, "Forbidden path");
        return;
    }
    FILE *fp = fopen(rel_path, "rb");
    if (!fp) {
        http_send_error(fd, 404, "Không tìm thấy tệp tĩnh");
        return;
    }
    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (fsize < 0) {
        fclose(fp);
        http_send_error(fd, 500, "Lỗi đọc tệp");
        return;
    }

    char *content = (char *)malloc((size_t)fsize + 1);
    if (!content) {
        fclose(fp);
        http_send_error(fd, 500, "Out of memory");
        return;
    }
    size_t read_bytes = fread(content, 1, (size_t)fsize, fp);
    fclose(fp);

    const char *ctype = "application/octet-stream";
    if (strstr(rel_path, ".html")) ctype = "text/html; charset=utf-8";
    else if (strstr(rel_path, ".css")) ctype = "text/css; charset=utf-8";
    else if (strstr(rel_path, ".js")) ctype = "application/javascript; charset=utf-8";
    else if (strstr(rel_path, ".json")) ctype = "application/json; charset=utf-8";
    else if (strstr(rel_path, ".svg")) ctype = "image/svg+xml";
    else if (strstr(rel_path, ".png")) ctype = "image/png";

    http_send_response(fd, 200, "OK", ctype, content, read_bytes);
    free(content);
}

// SHA-1 và Base64 phục vụ bắt tay WebSocket RFC 6455
typedef struct {
    uint32_t state[5];
    uint32_t count[2];
    uint8_t buffer[64];
} SHA1_CTX;

#define ROL32(value, bits) (((value) << (bits)) | ((value) >> (32 - (bits))))

static void sha1_transform(uint32_t state[5], const uint8_t buffer[64]) {
    uint32_t a, b, c, d, e, w[80];
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)buffer[i * 4] << 24) | ((uint32_t)buffer[i * 4 + 1] << 16) |
               ((uint32_t)buffer[i * 4 + 2] << 8) | ((uint32_t)buffer[i * 4 + 3]);
    }
    for (int i = 16; i < 80; i++) {
        w[i] = ROL32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    }
    a = state[0]; b = state[1]; c = state[2]; d = state[3]; e = state[4];
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20) { f = (b & c) | ((~b) & d); k = 0x5A827999; }
        else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
        else { f = b ^ c ^ d; k = 0xCA62C1D6; }
        uint32_t temp = ROL32(a, 5) + f + e + k + w[i];
        e = d; d = c; c = ROL32(b, 30); b = a; a = temp;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d; state[4] += e;
}

static void sha1_compute(const uint8_t *data, size_t len, uint8_t digest[20]) {
    SHA1_CTX ctx;
    ctx.state[0] = 0x67452301; ctx.state[1] = 0xEFCDAB89; ctx.state[2] = 0x98BADCFE;
    ctx.state[3] = 0x10325476; ctx.state[4] = 0xC3D2E1F0;
    ctx.count[0] = (uint32_t)(len << 3);
    ctx.count[1] = (uint32_t)(len >> 29);

    size_t i = 0;
    while (i + 64 <= len) {
        sha1_transform(ctx.state, data + i);
        i += 64;
    }
    size_t rem = len - i;
    memset(ctx.buffer, 0, 64);
    memcpy(ctx.buffer, data + i, rem);
    ctx.buffer[rem] = 0x80;
    if (rem >= 56) {
        sha1_transform(ctx.state, ctx.buffer);
        memset(ctx.buffer, 0, 64);
    }
    ctx.buffer[56] = (uint8_t)(ctx.count[1] >> 24);
    ctx.buffer[57] = (uint8_t)(ctx.count[1] >> 16);
    ctx.buffer[58] = (uint8_t)(ctx.count[1] >> 8);
    ctx.buffer[59] = (uint8_t)(ctx.count[1]);
    ctx.buffer[60] = (uint8_t)(ctx.count[0] >> 24);
    ctx.buffer[61] = (uint8_t)(ctx.count[0] >> 16);
    ctx.buffer[62] = (uint8_t)(ctx.count[0] >> 8);
    ctx.buffer[63] = (uint8_t)(ctx.count[0]);
    sha1_transform(ctx.state, ctx.buffer);

    for (int j = 0; j < 5; j++) {
        digest[j * 4]     = (uint8_t)(ctx.state[j] >> 24);
        digest[j * 4 + 1] = (uint8_t)(ctx.state[j] >> 16);
        digest[j * 4 + 2] = (uint8_t)(ctx.state[j] >> 8);
        digest[j * 4 + 3] = (uint8_t)(ctx.state[j]);
    }
}

static void base64_encode(const uint8_t *in, size_t in_len, char *out) {
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t i = 0, j = 0;
    while (i < in_len) {
        uint32_t octet_a = i < in_len ? in[i++] : 0;
        uint32_t octet_b = i < in_len ? in[i++] : 0;
        uint32_t octet_c = i < in_len ? in[i++] : 0;
        uint32_t triple = (octet_a << 16) | (octet_b << 8) | octet_c;
        out[j++] = b64[(triple >> 18) & 0x3F];
        out[j++] = b64[(triple >> 12) & 0x3F];
        out[j++] = b64[(triple >> 6) & 0x3F];
        out[j++] = b64[triple & 0x3F];
    }
    size_t mod = in_len % 3;
    if (mod == 1) { out[j - 1] = '='; out[j - 2] = '='; }
    else if (mod == 2) { out[j - 1] = '='; }
    out[j] = '\0';
}

// Tính Sec-WebSocket-Accept và trả về mã 101 Switching Protocols
int ws_perform_handshake(int fd, const char *sec_ws_key) {
    if (!sec_ws_key || strlen(sec_ws_key) == 0) return -1;
    char combined[256];
    snprintf(combined, sizeof(combined), "%s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", sec_ws_key);
    uint8_t sha1_out[20];
    sha1_compute((const uint8_t *)combined, strlen(combined), sha1_out);
    char accept_key[64];
    base64_encode(sha1_out, 20, accept_key);

    char resp[512];
    int rlen = snprintf(resp, sizeof(resp),
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: %s\r\n\r\n",
        accept_key);
    return send_all(fd, resp, (size_t)rlen);
}

// Đóng gói và gửi Text Frame (opcode 0x1) qua WebSocket
int ws_send_text(int fd, const char *text) {
    if (fd < 0 || !text) return -1;
    size_t len = strlen(text);
    uint8_t header[10];
    size_t hlen = 0;
    header[0] = 0x81;

    if (len <= 125) {
        header[1] = (uint8_t)len;
        hlen = 2;
    } else if (len <= 65535) {
        header[1] = 126;
        header[2] = (uint8_t)((len >> 8) & 0xFF);
        header[3] = (uint8_t)(len & 0xFF);
        hlen = 4;
    } else {
        header[1] = 127;
        header[2] = 0; header[3] = 0; header[4] = 0; header[5] = 0;
        header[6] = (uint8_t)((len >> 24) & 0xFF);
        header[7] = (uint8_t)((len >> 16) & 0xFF);
        header[8] = (uint8_t)((len >> 8) & 0xFF);
        header[9] = (uint8_t)(len & 0xFF);
        hlen = 10;
    }

    if (send_all(fd, header, hlen) < 0) return -1;
    return send_all(fd, text, len);
}

int ws_send_json(int fd, cJSON *json_obj) {
    if (fd < 0 || !json_obj) return -1;
    char *s = cJSON_PrintUnformatted(json_obj);
    if (!s) return -1;
    int rc = ws_send_text(fd, s);
    free(s);
    return rc;
}

// Giải mã 1 WebSocket frame từ recv_buf (bóc mask từ browser), trả về 0 nếu chưa đủ byte
int ws_extract_frame(ClientSession *c, char *out_msg, size_t max_len, int *out_opcode) {
    if (c->buf_len < 2) return 0;
    const uint8_t *b = (const uint8_t *)c->recv_buf;
    int opcode = b[0] & 0x0F;
    int masked = (b[1] & 0x80) != 0;
    size_t payload_len = b[1] & 0x7F;
    size_t pos = 2;

    if (payload_len == 126) {
        if ((size_t)c->buf_len < 4) return 0;
        payload_len = ((size_t)b[2] << 8) | (size_t)b[3];
        pos = 4;
    } else if (payload_len == 127) {
        if ((size_t)c->buf_len < 10) return 0;
        payload_len = ((size_t)b[6] << 24) | ((size_t)b[7] << 16) | ((size_t)b[8] << 8) | (size_t)b[9];
        pos = 10;
    }

    uint8_t mask[4] = {0, 0, 0, 0};
    if (masked) {
        if ((size_t)c->buf_len < pos + 4) return 0;
        memcpy(mask, b + pos, 4);
        pos += 4;
    }

    if ((size_t)c->buf_len < pos + payload_len) return 0;

    size_t copy_len = (payload_len < max_len - 1) ? payload_len : (max_len - 1);
    for (size_t i = 0; i < copy_len; i++) {
        uint8_t byte = b[pos + i];
        if (masked) byte ^= mask[i % 4];
        out_msg[i] = (char)byte;
    }
    out_msg[copy_len] = '\0';
    if (out_opcode) *out_opcode = opcode;

    // Tự động trả Pong nếu nhận Ping frame (0x9)
    if (opcode == 0x9) {
        uint8_t pong[2] = {0x8A, 0x00};
        send_all(c->sock_fd, pong, 2);
    }

    size_t consumed = pos + payload_len;
    int rem = c->buf_len - (int)consumed;
    if (rem > 0) memmove(c->recv_buf, c->recv_buf + consumed, (size_t)rem);
    c->buf_len = rem;
    c->recv_buf[c->buf_len] = '\0';
    return 1;
}
