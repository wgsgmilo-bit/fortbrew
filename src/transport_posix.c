/*
 * POSIX/BSD-socket WebSocket transport for 3DS, PS Vita, Wii U and native tests.
 * Plain ws:// only (port 8080 on the default public relay). MQTT runs on top.
 */
#include "transport.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define FB_INVALID_SOCKET INVALID_SOCKET
#define fb_close_sock closesocket
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
typedef int sock_t;
#define FB_INVALID_SOCKET (-1)
#define fb_close_sock close
#endif

#if defined(FB_WIIU)
#include <nsysnet/_socket.h>
#endif

#ifdef FB_3DS
#include <3ds.h>
#endif

static sock_t g_sock = FB_INVALID_SOCKET;
static int g_tstate = -1;
static uint8_t g_raw[16384];
static int g_raw_len = 0;
static uint8_t g_rx[8192];
static int g_rx_len = 0;
static int g_rx_off = 0; /* read offset in g_rx for partly consumed messages */
static unsigned int g_ws_rng = 0xA341316Cu;

static void ws_close_sock(void) {
    if (g_sock != FB_INVALID_SOCKET) {
        fb_close_sock(g_sock);
        g_sock = FB_INVALID_SOCKET;
    }
}

void transport_close(void) {
    ws_close_sock();
    g_tstate = -1;
    g_raw_len = 0;
    g_rx_len = 0;
    g_rx_off = 0;
}

static int set_nonblock(sock_t s) {
#ifdef _WIN32
    u_long one = 1;
    return ioctlsocket(s, FIONBIO, &one);
#else
    int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0) return -1;
    return fcntl(s, F_SETFL, flags | O_NONBLOCK);
#endif
}

static int wait_fd(sock_t s, int write, int seconds) {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(s, &fds);
    struct timeval tv;
    tv.tv_sec = seconds;
    tv.tv_usec = 0;
    int r = select((int)s + 1, write ? NULL : &fds, write ? &fds : NULL, NULL, &tv);
    return r > 0;
}

static int send_all(const uint8_t *data, int len, int timeout_sec) {
    int sent = 0;
    while (sent < len) {
        int n = (int)send(g_sock, (const char *)data + sent, len - sent, 0);
        if (n > 0) { sent += n; continue; }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            if (!wait_fd(g_sock, 1, timeout_sec)) return -1;
            continue;
        }
        return -1;
    }
    return 0;
}

static int ws_send_frame(const uint8_t *data, int len, int opcode) {
    if (g_sock == FB_INVALID_SOCKET) return -1;
    uint8_t hdr[14];
    int h = 0;
    hdr[h++] = (uint8_t)(0x80 | (opcode & 0x0F));
    if (len < 126) {
        hdr[h++] = (uint8_t)(0x80 | len);
    } else if (len < 65536) {
        hdr[h++] = 0x80 | 126;
        hdr[h++] = (uint8_t)(len >> 8);
        hdr[h++] = (uint8_t)(len & 0xFF);
    } else {
        hdr[h++] = 0x80 | 127;
        for (int i = 7; i >= 0; i--) hdr[h++] = (uint8_t)(((uint64_t)len) >> (8 * i));
    }
    uint8_t mask[4];
    g_ws_rng = g_ws_rng * 1664525u + 1013904223u;
    unsigned int r = g_ws_rng;
    mask[0] = (uint8_t)(r); mask[1] = (uint8_t)(r >> 8); mask[2] = (uint8_t)(r >> 16); mask[3] = (uint8_t)(r >> 24);
    memcpy(hdr + h, mask, 4);
    h += 4;
    uint8_t frame[2560];
    if (len + h > (int)sizeof(frame)) return -1;
    memcpy(frame, hdr, h);
    for (int i = 0; i < len; i++) frame[h + i] = data[i] ^ mask[i & 3];
    return send_all(frame, h + len, 4);
}

static int resolve_host(const char *host, struct in_addr *out) {
    /* Numeric IPv4 first: no DNS needed for local servers. */
    if (inet_pton(AF_INET, host, out) == 1) return 0;
#ifdef FB_3DS
    /* libctru's SOC resolver requires a short timeout and can fail without Wi-Fi. */
#endif
    struct hostent *he = gethostbyname(host);
    if (!he || he->h_addrtype != AF_INET || !he->h_addr_list || !he->h_addr_list[0]) return -1;
    memcpy(out, he->h_addr_list[0], sizeof(struct in_addr));
    return 0;
}

int transport_open(const char *host, int port, const char *path) {
    transport_close();
#if defined(_WIN32)
    static int wsa_done = 0;
    if (!wsa_done) { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); wsa_done = 1; }
#endif
    struct in_addr addr;
    if (resolve_host(host, &addr) != 0) return -1;

    g_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (g_sock == FB_INVALID_SOCKET) return -1;
    set_nonblock(g_sock);

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    sa.sin_addr = addr;
    int rc = connect(g_sock, (struct sockaddr *)&sa, sizeof(sa));
    if (rc < 0 && errno != EINPROGRESS && errno != EWOULDBLOCK) {
        ws_close_sock();
        return -1;
    }
    if (rc < 0) {
        if (!wait_fd(g_sock, 1, 6)) { ws_close_sock(); return -1; }
        int soerr = 0;
        socklen_t sl = sizeof(soerr);
        if (getsockopt(g_sock, SOL_SOCKET, SO_ERROR, (char *)&soerr, &sl) != 0 || soerr != 0) {
            ws_close_sock();
            return -1;
        }
    }

    char req[420];
    int n = snprintf(req, sizeof(req),
        "GET %s HTTP/1.1\r\n"
        "Host: %s:%d\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Sec-WebSocket-Protocol: mqtt\r\n\r\n",
        path, host, port);
    if (n <= 0 || n >= (int)sizeof(req) || send_all((const uint8_t *)req, n, 5) != 0) {
        ws_close_sock();
        return -1;
    }

    /* Read the HTTP upgrade response. Extra bytes are the first WebSocket frame. */
    uint8_t resp[2048];
    int used = 0, header_end = -1;
    for (int tries = 0; tries < 80 && header_end < 0; tries++) {
        if (used >= (int)sizeof(resp)) break;
        int r = (int)recv(g_sock, (char *)resp + used, (int)sizeof(resp) - used, 0);
        if (r > 0) {
            used += r;
            for (int i = 0; i + 3 < used; i++) {
                if (resp[i] == '\r' && resp[i+1] == '\n' && resp[i+2] == '\r' && resp[i+3] == '\n') {
                    header_end = i + 4;
                    break;
                }
            }
        } else if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            if (!wait_fd(g_sock, 0, 1) && tries > 15) break;
        } else {
            break;
        }
    }
    if (header_end < 4) { ws_close_sock(); return -1; }
    resp[header_end < (int)sizeof(resp) ? header_end : (int)sizeof(resp) - 1] = 0;
    if (!strstr((char *)resp, " 101 ")) { ws_close_sock(); return -1; }
    int extra = used - header_end;
    if (extra > 0 && extra <= (int)sizeof(g_raw)) {
        memcpy(g_raw, resp + header_end, (size_t)extra);
        g_raw_len = extra;
    }
    g_rx_len = 0;
    g_rx_off = 0;
    g_tstate = 1;
    return 0;
}

int transport_state(void) {
    return g_tstate;
}

int transport_send(const uint8_t *data, int len) {
    if (g_sock == FB_INVALID_SOCKET || g_tstate != 1) return -1;
    return ws_send_frame(data, len, 2);
}

static void raw_append(const uint8_t *data, int n) {
    if (n <= 0) return;
    if (g_raw_len + n > (int)sizeof(g_raw)) {
        /* Drop the oldest half; WebSocket frames here are small. */
        int drop = g_raw_len / 2;
        memmove(g_raw, g_raw + drop, (size_t)(g_raw_len - drop));
        g_raw_len -= drop;
        if (g_raw_len + n > (int)sizeof(g_raw)) n = (int)sizeof(g_raw) - g_raw_len;
    }
    memcpy(g_raw + g_raw_len, data, (size_t)n);
    g_raw_len += n;
}

/* Parse complete server frames from g_raw into g_rx. */
static void ws_parse(void) {
    for (;;) {
        if (g_raw_len < 2) return;
        uint8_t b0 = g_raw[0], b1 = g_raw[1];
        int opcode = b0 & 0x0F;
        int masked = (b1 & 0x80) != 0;
        uint64_t len = b1 & 0x7F;
        int pos = 2;
        if (len == 126) {
            if (g_raw_len < 4) return;
            len = ((uint64_t)g_raw[2] << 8) | g_raw[3];
            pos = 4;
        } else if (len == 127) {
            if (g_raw_len < 10) return;
            len = 0;
            for (int i = 0; i < 8; i++) len = (len << 8) | g_raw[2 + i];
            pos = 10;
        }
        int mask_off = pos;
        if (masked) pos += 4;
        if (len > sizeof(g_raw) || pos + (int)len > g_raw_len) return;
        uint8_t *payload = g_raw + pos;
        if (masked) {
            for (uint64_t i = 0; i < len; i++) payload[i] ^= g_raw[mask_off + (i & 3)];
        }
        if (opcode == 8) { /* close */
            g_tstate = -1;
            g_raw_len = 0;
            return;
        } else if (opcode == 9) { /* ping -> pong */
            ws_send_frame(payload, (int)len, 10);
        } else if (opcode == 2 || opcode == 1 || opcode == 0) {
            int space = (int)sizeof(g_rx) - g_rx_len;
            int copy = (int)len < space ? (int)len : space;
            if (copy > 0) {
                memcpy(g_rx + g_rx_len, payload, (size_t)copy);
                g_rx_len += copy;
            }
        }
        int consumed = pos + (int)len;
        memmove(g_raw, g_raw + consumed, (size_t)(g_raw_len - consumed));
        g_raw_len -= consumed;
    }
}

int transport_recv(uint8_t *out, int max) {
    if (g_tstate != 1) {
        if (g_tstate < 0 && g_sock == FB_INVALID_SOCKET) return -1;
        return 0;
    }
    /* Pull fresh TCP bytes without blocking. */
    for (int i = 0; i < 4; i++) {
        if (g_raw_len >= (int)sizeof(g_raw) - 16) break;
        int r = (int)recv(g_sock, (char *)g_raw + g_raw_len, (int)sizeof(g_raw) - g_raw_len, 0);
        if (r > 0) { g_raw_len += r; continue; }
        if (r == 0) { g_tstate = -1; break; }
        if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) { g_tstate = -1; break; }
        break;
    }
    ws_parse();
    if (g_rx_off >= g_rx_len) {
        g_rx_off = 0;
        g_rx_len = 0;
        return g_tstate == 1 ? 0 : -1;
    }
    int avail = g_rx_len - g_rx_off;
    int n = avail < max ? avail : max;
    memcpy(out, g_rx + g_rx_off, (size_t)n);
    g_rx_off += n;
    if (g_rx_off == g_rx_len) { g_rx_off = 0; g_rx_len = 0; }
    return n;
}
