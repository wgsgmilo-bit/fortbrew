#ifndef FB_TRANSPORT_H
#define FB_TRANSPORT_H

#include <stdint.h>

/* Raw WebSocket binary-message transport. Each message carries MQTT bytes. */
int transport_open(const char *host, int port, const char *path);
int transport_state(void);                 /* 1 open, 0 connecting, -1 failed/closed */
int transport_send(const uint8_t *data, int len);
int transport_recv(uint8_t *out, int max); /* >0 bytes, 0 none, -1 closed */
void transport_close(void);

#endif
