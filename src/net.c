#include "net.h"
#include "transport.h"
#include "fortbrew.h"
#include <string.h>
#include <stdio.h>
#include <time.h>

typedef struct NetMsg {
    char topic[NET_MAX_TOPIC];
    char payload[NET_MAX_PAYLOAD];
    int retain;
} NetMsg;

#define NET_QUEUE 64
static NetMsg g_queue[NET_QUEUE];
static int g_q_head = 0, g_q_tail = 0, g_q_count = 0;

static NetState g_state = NET_IDLE;
static char g_error[80] = "";
static int g_ws_sent_connect = 0;
static time_t g_last_ping = 0;
static uint8_t g_mq[8192];
static int g_mq_len = 0;
static char g_client_id[40] = "fortbrew";

static void set_error(const char *msg) {
    snprintf(g_error, sizeof(g_error), "%s", msg ? msg : "");
}

static int queue_push(const char *topic, const uint8_t *payload, int plen, int retain) {
    if (g_q_count >= NET_QUEUE) return 0;
    NetMsg *m = &g_queue[g_q_tail];
    snprintf(m->topic, sizeof(m->topic), "%s", topic);
    if (plen < 0) plen = 0;
    if (plen > NET_MAX_PAYLOAD - 1) plen = NET_MAX_PAYLOAD - 1;
    memcpy(m->payload, payload, (size_t)plen);
    m->payload[plen] = 0;
    m->retain = retain;
    g_q_tail = (g_q_tail + 1) % NET_QUEUE;
    g_q_count++;
    return 1;
}

static int mq_send_packet(uint8_t header, const uint8_t *body, int body_len) {
    uint8_t buf[2048];
    if (body_len + 5 > (int)sizeof(buf)) return -1;
    int p = 0;
    buf[p++] = header;
    int rem = body_len;
    do {
        uint8_t b = (uint8_t)(rem % 128);
        rem /= 128;
        if (rem > 0) b |= 0x80;
        buf[p++] = b;
    } while (rem > 0);
    if (body_len > 0) memcpy(buf + p, body, (size_t)body_len);
    p += body_len;
    return transport_send(buf, p);
}

static int mq_send_connect(void) {
    uint8_t body[96];
    int p = 0;
    int clen = (int)strlen(g_client_id);
    if (clen > 23) clen = 23;
    /* Variable header: protocol name, level 4, clean session, keepalive 60s. */
    body[p++] = 0; body[p++] = 4;
    memcpy(body + p, "MQTT", 4); p += 4;
    body[p++] = 4;
    body[p++] = 0x02;
    body[p++] = 0; body[p++] = 60;
    body[p++] = (uint8_t)(clen >> 8);
    body[p++] = (uint8_t)(clen & 0xFF);
    memcpy(body + p, g_client_id, (size_t)clen); p += clen;
    return mq_send_packet(0x10, body, p);
}

int net_connect(const char *host, int port, const char *path, const char *client_id) {
    net_disconnect();
    snprintf(g_client_id, sizeof(g_client_id), "%s", client_id && *client_id ? client_id : "fortbrew");
    if (strlen(g_client_id) > 23) g_client_id[23] = 0;
    g_q_head = g_q_tail = g_q_count = 0;
    g_mq_len = 0;
    g_ws_sent_connect = 0;
    g_last_ping = 0;
    set_error("");
    g_state = NET_CONNECTING;
    if (transport_open(host, port, path) != 0) {
        /* The web transport connects asynchronously, so only fail when it reports -1. */
        if (transport_state() < 0) {
            g_state = NET_FAILED;
            set_error("Cannot reach relay");
            return -1;
        }
    }
    return 0;
}

void net_disconnect(void) {
    if (g_state != NET_IDLE) transport_close();
    g_state = NET_IDLE;
    g_q_head = g_q_tail = g_q_count = 0;
    g_mq_len = 0;
    g_ws_sent_connect = 0;
}

static void process_packet(uint8_t header, const uint8_t *body, int blen) {
    int type = header >> 4;
    if (type == 2) { /* CONNACK */
        if (g_state == NET_CONNECTING) {
            if (blen >= 2 && body[1] == 0) {
                g_state = NET_READY;
                g_last_ping = time(NULL);
                set_error("");
            } else {
                g_state = NET_FAILED;
                set_error(blen >= 2 && body[1] == 5 ? "Relay refused connection" : "Relay login failed");
            }
        }
    } else if (type == 3) { /* PUBLISH */
        if (blen < 2) return;
        int qos = (header >> 1) & 3;
        int retain = header & 1;
        int tlen = (body[0] << 8) | body[1];
        int pos = 2;
        if (pos + tlen > blen) return;
        char topic[NET_MAX_TOPIC];
        int cp = tlen < NET_MAX_TOPIC - 1 ? tlen : NET_MAX_TOPIC - 1;
        memcpy(topic, body + pos, (size_t)cp);
        topic[cp] = 0;
        pos += tlen;
        if (qos > 0) pos += 2; /* packet id */
        if (pos > blen) return;
        queue_push(topic, body + pos, blen - pos, retain);
    }
    /* SUBACK, PINGRESP and others need no action. */
}

static void parse_mqtt_stream(void) {
    for (;;) {
        if (g_mq_len < 2) return;
        int pos = 1;
        int mult = 1, rem = 0, complete = 0;
        while (pos < g_mq_len && pos <= 4) {
            uint8_t b = g_mq[pos++];
            rem += (b & 0x7F) * mult;
            if (!(b & 0x80)) { complete = 1; break; }
            mult *= 128;
        }
        if (!complete) {
            if (pos >= 5) { g_mq_len = 0; } /* invalid varint */
            return;
        }
        if (rem > (int)sizeof(g_mq) - 16) { g_mq_len = 0; return; }
        if (g_mq_len < pos + rem) return;
        process_packet(g_mq[0], g_mq + pos, rem);
        int consumed = pos + rem;
        memmove(g_mq, g_mq + consumed, (size_t)(g_mq_len - consumed));
        g_mq_len -= consumed;
    }
}

void net_poll(void) {
    if (g_state == NET_IDLE || g_state == NET_FAILED || g_state == NET_CLOSED) return;
    int ts = transport_state();
    if (g_state == NET_CONNECTING) {
        if (ts < 0) {
            g_state = NET_FAILED;
            set_error(g_ws_sent_connect ? "Relay closed the connection" : "Cannot reach relay");
            return;
        }
        if (ts > 0 && !g_ws_sent_connect) {
            if (mq_send_connect() != 0) {
                g_state = NET_FAILED;
                set_error("Relay send failed");
                return;
            }
            g_ws_sent_connect = 1;
        }
    }
    uint8_t tmp[512];
    for (int i = 0; i < 12; i++) {
        int n = transport_recv(tmp, sizeof(tmp));
        if (n < 0) {
            if (g_state == NET_CONNECTING) {
                g_state = NET_FAILED;
                set_error("Relay closed the connection");
            } else {
                g_state = NET_CLOSED;
                set_error("Connection to relay lost");
            }
            return;
        }
        if (n == 0) break;
        if (g_mq_len + n > (int)sizeof(g_mq)) {
            g_mq_len = 0; /* stream overflow: drop and resync */
            g_state = NET_CLOSED;
            set_error("Relay stream overflow");
            return;
        }
        memcpy(g_mq + g_mq_len, tmp, (size_t)n);
        g_mq_len += n;
        parse_mqtt_stream();
        if (g_state != NET_CONNECTING && g_state != NET_READY) return;
    }
    if (g_state == NET_READY) {
        time_t now = time(NULL);
        if (now - g_last_ping >= 20) {
            g_last_ping = now;
            static const uint8_t ping[2] = {0xC0, 0x00};
            if (transport_send(ping, 2) != 0) {
                g_state = NET_CLOSED;
                set_error("Connection to relay lost");
            }
        }
    }
}

NetState net_state(void) { return g_state; }
int net_is_ready(void) { return g_state == NET_READY; }
const char *net_error(void) { return g_error[0] ? g_error : "Offline"; }

int net_publish(const char *topic, const char *payload, int len, int retain) {
    if (g_state != NET_READY) return -1;
    if (len < 0) len = (int)strlen(payload);
    uint8_t body[900];
    int tlen = (int)strlen(topic);
    if (tlen + len + 2 > (int)sizeof(body) || len > NET_MAX_PAYLOAD) return -1;
    body[0] = (uint8_t)(tlen >> 8);
    body[1] = (uint8_t)(tlen & 0xFF);
    memcpy(body + 2, topic, (size_t)tlen);
    if (len > 0) memcpy(body + 2 + tlen, payload, (size_t)len);
    int rc = mq_send_packet((uint8_t)(0x30 | (retain ? 1 : 0)), body, 2 + tlen + len);
    if (rc != 0) { g_state = NET_CLOSED; set_error("Connection to relay lost"); }
    return rc;
}

int net_subscribe(const char *topic_filter) {
    if (g_state != NET_READY) return -1;
    uint8_t body[256];
    int tlen = (int)strlen(topic_filter);
    if (tlen + 5 > (int)sizeof(body)) return -1;
    static uint16_t pid = 1;
    body[0] = (uint8_t)(pid >> 8);
    body[1] = (uint8_t)(pid & 0xFF);
    pid++;
    body[2] = (uint8_t)(tlen >> 8);
    body[3] = (uint8_t)(tlen & 0xFF);
    memcpy(body + 4, topic_filter, (size_t)tlen);
    body[4 + tlen] = 0; /* requested QoS 0 */
    int rc = mq_send_packet(0x82, body, 5 + tlen);
    if (rc != 0) { g_state = NET_CLOSED; set_error("Connection to relay lost"); }
    return rc;
}

int net_next_message(char *topic_out, int topic_cap, char *payload_out, int payload_cap, int *retain_out) {
    if (g_q_count <= 0) return 0;
    NetMsg *m = &g_queue[g_q_head];
    if (topic_out && topic_cap > 0) snprintf(topic_out, (size_t)topic_cap, "%s", m->topic);
    if (payload_out && payload_cap > 0) snprintf(payload_out, (size_t)payload_cap, "%s", m->payload);
    if (retain_out) *retain_out = m->retain;
    g_q_head = (g_q_head + 1) % NET_QUEUE;
    g_q_count--;
    return 1;
}
