#include "stream_io.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/socket.h>
#include <errno.h>

// Bảng đánh dấu nhanh socket nào đang là WebSocket (để send_line tự động bọc WS Frame)
static int g_ws_fds[1024] = {0};

void set_fd_websocket(int fd, int is_ws) {
    if (fd >= 0 && fd < 1024) g_ws_fds[fd] = is_ws;
}

/**
 * Khởi tạo lại toàn bộ trạng thái mặc định cho một slot ClientSession.
 */
void init_client_session(ClientSession *client) {
    if (client->sock_fd >= 0 && client->sock_fd < 1024) {
        g_ws_fds[client->sock_fd] = 0;
    }
    client->sock_fd = -1;
    client->is_websocket = 0;
    memset(client->ip_addr, 0, sizeof(client->ip_addr));
    client->port = 0;
    memset(client->recv_buf, 0, sizeof(client->recv_buf));
    client->buf_len = 0;
    client->is_logged_in = 0;
    client->user_id = -1;
    memset(client->username, 0, sizeof(client->username));
    memset(client->role, 0, sizeof(client->role));
}

/**
 * Gửi đủ toàn bộ len byte qua TCP socket.
 */
int send_all(int sock_fd, const void *data, size_t len) {
    const char *ptr = (const char *)data;
    size_t total_sent = 0;
    while (total_sent < len) {
        ssize_t n = send(sock_fd, ptr + total_sent, len - total_sent, 0);
        if (n <= 0) return -1;
        total_sent += (size_t)n;
    }
    return 0;
}

/**
 * Đóng gói và gửi bản tin `CMD|JSON_PAYLOAD`.
 * Tự động bọc thành WebSocket Frame nếu là kết nối từ Trình duyệt, hoặc gửi `\n` nếu là Raw TCP.
 */
int send_line(int sock_fd, const char *cmd, const char *json_payload) {
    if (sock_fd < 0 || !cmd) return -1;
    const char *payload = json_payload ? json_payload : "{}";

    size_t msg_len = strlen(cmd) + 1 + strlen(payload) + 2;
    char stack_buf[4096];
    char *send_buf = stack_buf;

    if (msg_len > sizeof(stack_buf)) {
        send_buf = (char *)malloc(msg_len);
        if (!send_buf) return -1;
    }

    cJSON *pretty_check = cJSON_Parse(payload);
    if (pretty_check) {
        char *pretty_str = cJSON_Print(pretty_check);
        printf("[SEND] FD=%d | CMD=%s\n%s\n", sock_fd, cmd, pretty_str);
        free(pretty_str);
        cJSON_Delete(pretty_check);
    } else {
        printf("[SEND] FD=%d | CMD=%s | Payload=%s\n", sock_fd, cmd, payload);
    }

    int res = 0;
    if (sock_fd < 1024 && g_ws_fds[sock_fd] == 1) {
        snprintf(send_buf, msg_len, "%s|%s", cmd, payload);
        res = ws_send_text(sock_fd, send_buf);
    } else {
        int written = snprintf(send_buf, msg_len, "%s|%s\n", cmd, payload);
        res = send_all(sock_fd, send_buf, (size_t)written);
    }

    if (send_buf != stack_buf) free(send_buf);
    return res;
}

/**
 * Đọc dữ liệu mới từ socket vào cuối bộ đệm recv_buf.
 */
int read_into_buffer(ClientSession *client) {
    int space_left = MAX_RECV_BUF - client->buf_len - 1;
    if (space_left <= 0) {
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

/**
 * Tách 1 dòng lệnh hoàn chỉnh kết thúc bằng '\n' từ bộ đệm recv_buf.
 */
int extract_line(ClientSession *client, char *out_line, size_t max_len) {
    char *newline_ptr = memchr(client->recv_buf, '\n', (size_t)client->buf_len);
    if (!newline_ptr) return 0;

    size_t line_len = (size_t)(newline_ptr - client->recv_buf);
    size_t copy_len = (line_len < max_len - 1) ? line_len : (max_len - 1);

    memcpy(out_line, client->recv_buf, copy_len);
    out_line[copy_len] = '\0';
    if (copy_len > 0 && out_line[copy_len - 1] == '\r') out_line[copy_len - 1] = '\0';

    size_t consumed = line_len + 1;
    int remaining = client->buf_len - (int)consumed;
    if (remaining > 0) memmove(client->recv_buf, client->recv_buf + consumed, (size_t)remaining);
    client->buf_len = remaining;
    client->recv_buf[client->buf_len] = '\0';
    return 1;
}

// =========================================================================
// PHẦN HTTP/1.1 & WEBSOCKET RFC 6455 (TÍCH HỢP TỪ CODE THÀNH VIÊN 1)
// =========================================================================

int get_http_header(const char *headers, const char *key, char *out_val, size_t max_len) {
    size_t key_len = strlen(key);
    const char *p = headers;
    while (p && *p) {
        const char *line_end = strstr(p, "\r\n");
        size_t line_len = line_end ? (size_t)(line_end - p) : strlen(p);
        if (line_len > key_len + 1 && strncasecmp(p, key, key_len) == 0 && p[key_len] == ':') {
            const char *val = p + key_len + 1;
            while (*val == ' ' || *val == '\t') val++;
            size_t vlen = (size_t)((p + line_len) - val);
            if (vlen >= max_len) vlen = max_len - 1;
            memcpy(out_val, val, vlen);
            out_val[vlen] = '\0';
            return 1;
        }
        if (!line_end) break;
        p = line_end + 2;
    }
    return 0;
}

void http_send_response(int fd, int status_code, const char *status_text, const char *content_type, const void *body, size_t body_len) {
    char header[512];
    int hlen = snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Connection: close\r\n\r\n",
        status_code, status_text, content_type, body_len);
    send_all(fd, header, (size_t)hlen);
    if (body && body_len > 0) send_all(fd, (const char *)body, body_len);
}

void http_send_error(int fd, int status_code, const char *detail) {
    char body[256];
    int blen = snprintf(body, sizeof(body), "{\"detail\":\"%s\"}", detail ? detail : "Error");
    http_send_response(fd, status_code, "Error", "application/json; charset=utf-8", body, (size_t)blen);
}

void http_serve_static_file(int fd, const char *rel_path) {
    if (!rel_path || strstr(rel_path, "..") != NULL) {
        http_send_error(fd, 403, "Forbidden path");
        return;
    }

    // Tự động tìm tệp ở thư mục hiện tại hoặc ../ (khi chạy ./quiznet_server từ c_backend/)
    FILE *fp = fopen(rel_path, "rb");
    if (!fp) {
        char parent_path[512];
        snprintf(parent_path, sizeof(parent_path), "../%s", rel_path);
        fp = fopen(parent_path, "rb");
    }
    if (!fp) {
        http_send_error(fd, 404, "Khong tim thay tep giao dien");
        return;
    }

    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (fsize < 0) { fclose(fp); http_send_error(fd, 500, "Read error"); return; }

    char *content = (char *)malloc((size_t)fsize + 1);
    if (!content) { fclose(fp); http_send_error(fd, 500, "OOM"); return; }
    size_t read_bytes = fread(content, 1, (size_t)fsize, fp);
    fclose(fp);

    const char *ctype = "application/octet-stream";
    if (strstr(rel_path, ".html")) ctype = "text/html; charset=utf-8";
    else if (strstr(rel_path, ".css")) ctype = "text/css; charset=utf-8";
    else if (strstr(rel_path, ".js")) ctype = "application/javascript; charset=utf-8";
    else if (strstr(rel_path, ".json")) ctype = "application/json; charset=utf-8";

    http_send_response(fd, 200, "OK", ctype, content, read_bytes);
    free(content);
}

typedef struct { uint32_t state[5], count[2]; uint8_t buffer[64]; } SHA1_CTX;
#define ROL32(v, b) (((v) << (b)) | ((v) >> (32 - (b))))

static void sha1_transform(uint32_t state[5], const uint8_t buffer[64]) {
    uint32_t a, b, c, d, e, w[80];
    for (int i = 0; i < 16; i++)
        w[i] = ((uint32_t)buffer[i*4] << 24) | ((uint32_t)buffer[i*4+1] << 16) | ((uint32_t)buffer[i*4+2] << 8) | buffer[i*4+3];
    for (int i = 16; i < 80; i++) w[i] = ROL32(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);
    a = state[0]; b = state[1]; c = state[2]; d = state[3]; e = state[4];
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20) { f = (b & c) | ((~b) & d); k = 0x5A827999; }
        else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
        else { f = b ^ c ^ d; k = 0xCA62C1D6; }
        uint32_t t = ROL32(a, 5) + f + e + k + w[i];
        e = d; d = c; c = ROL32(b, 30); b = a; a = t;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d; state[4] += e;
}

static void sha1_compute(const uint8_t *data, size_t len, uint8_t digest[20]) {
    SHA1_CTX ctx;
    ctx.state[0] = 0x67452301; ctx.state[1] = 0xEFCDAB89; ctx.state[2] = 0x98BADCFE;
    ctx.state[3] = 0x10325476; ctx.state[4] = 0xC3D2E1F0;
    ctx.count[0] = (uint32_t)(len << 3); ctx.count[1] = (uint32_t)(len >> 29);
    size_t i = 0;
    while (i + 64 <= len) { sha1_transform(ctx.state, data + i); i += 64; }
    size_t rem = len - i;
    memset(ctx.buffer, 0, 64);
    memcpy(ctx.buffer, data + i, rem);
    ctx.buffer[rem] = 0x80;
    if (rem >= 56) { sha1_transform(ctx.state, ctx.buffer); memset(ctx.buffer, 0, 64); }
    for (int k = 0; k < 4; k++) {
        ctx.buffer[56 + k] = (uint8_t)(ctx.count[1] >> (24 - k * 8));
        ctx.buffer[60 + k] = (uint8_t)(ctx.count[0] >> (24 - k * 8));
    }
    sha1_transform(ctx.state, ctx.buffer);
    for (int j = 0; j < 5; j++) {
        digest[j*4] = (uint8_t)(ctx.state[j] >> 24); digest[j*4+1] = (uint8_t)(ctx.state[j] >> 16);
        digest[j*4+2] = (uint8_t)(ctx.state[j] >> 8); digest[j*4+3] = (uint8_t)(ctx.state[j]);
    }
}

static void base64_encode(const uint8_t *in, size_t in_len, char *out) {
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t i = 0, j = 0;
    while (i < in_len) {
        uint32_t a = i < in_len ? in[i++] : 0, b = i < in_len ? in[i++] : 0, c = i < in_len ? in[i++] : 0;
        uint32_t t = (a << 16) | (b << 8) | c;
        out[j++] = b64[(t >> 18) & 0x3F]; out[j++] = b64[(t >> 12) & 0x3F];
        out[j++] = b64[(t >> 6) & 0x3F]; out[j++] = b64[t & 0x3F];
    }
    size_t mod = in_len % 3;
    if (mod == 1) { out[j - 1] = '='; out[j - 2] = '='; }
    else if (mod == 2) { out[j - 1] = '='; }
    out[j] = '\0';
}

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
        "Sec-WebSocket-Accept: %s\r\n\r\n", accept_key);
    return send_all(fd, resp, (size_t)rlen);
}

int ws_send_text(int fd, const char *text) {
    if (fd < 0 || !text) return -1;
    size_t len = strlen(text);
    uint8_t header[10];
    size_t hlen = 0;
    header[0] = 0x81;
    if (len <= 125) { header[1] = (uint8_t)len; hlen = 2; }
    else if (len <= 65535) { header[1] = 126; header[2] = (uint8_t)(len >> 8); header[3] = (uint8_t)(len & 0xFF); hlen = 4; }
    else {
        header[1] = 127; header[2] = header[3] = header[4] = header[5] = 0;
        header[6] = (uint8_t)(len >> 24); header[7] = (uint8_t)(len >> 16);
        header[8] = (uint8_t)(len >> 8); header[9] = (uint8_t)(len & 0xFF); hlen = 10;
    }
    if (send_all(fd, (const char *)header, hlen) < 0) return -1;
    return send_all(fd, text, len);
}

int ws_extract_frame(ClientSession *c, char *out_msg, size_t max_len, int *out_opcode) {
    if (c->buf_len < 2) return 0;
    const uint8_t *b = (const uint8_t *)c->recv_buf;
    int opcode = b[0] & 0x0F;
    int masked = (b[1] & 0x80) != 0;
    size_t payload_len = b[1] & 0x7F;
    size_t pos = 2;

    if (payload_len == 126) {
        if ((size_t)c->buf_len < 4) return 0;
        payload_len = ((size_t)b[2] << 8) | (size_t)b[3]; pos = 4;
    } else if (payload_len == 127) {
        if ((size_t)c->buf_len < 10) return 0;
        payload_len = ((size_t)b[6] << 24) | ((size_t)b[7] << 16) | ((size_t)b[8] << 8) | (size_t)b[9]; pos = 10;
    }

    uint8_t mask[4] = {0};
    if (masked) {
        if ((size_t)c->buf_len < pos + 4) return 0;
        memcpy(mask, b + pos, 4); pos += 4;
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

    if (opcode == 0x9) { uint8_t pong[2] = {0x8A, 0x00}; send_all(c->sock_fd, (const char *)pong, 2); }

    size_t consumed = pos + payload_len;
    int rem = c->buf_len - (int)consumed;
    if (rem > 0) memmove(c->recv_buf, c->recv_buf + consumed, (size_t)rem);
    c->buf_len = rem;
    c->recv_buf[c->buf_len] = '\0';
    return 1;
}