#ifndef FB_NET_H
#define FB_NET_H

#include <stdint.h>

#define NET_MAX_TOPIC 112
#define NET_MAX_PAYLOAD 512

typedef enum NetState {
    NET_IDLE = 0,
    NET_CONNECTING,
    NET_READY,
    NET_FAILED,
    NET_CLOSED
} NetState;

/* Starts an MQTT-over-WebSocket connection. Non-blocking on the web, short
 * blocking DNS/TCP setup on consoles. Call net_poll() every frame. */
int net_connect(const char *host, int port, const char *path, const char *client_id);
void net_disconnect(void);
void net_poll(void);

NetState net_state(void);
int net_is_ready(void);
const char *net_error(void);

int net_publish(const char *topic, const char *payload, int len, int retain);
int net_subscribe(const char *topic_filter);
int net_next_message(char *topic_out, int topic_cap, char *payload_out, int payload_cap, int *retain_out);

#endif
