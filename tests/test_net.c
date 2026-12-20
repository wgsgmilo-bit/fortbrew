/* Native network smoke test: MQTT-over-WebSocket publish, subscribe, retained messages. */
#include "../src/net.h"
#include "../src/fortbrew.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int wait_ready(int ms) {
    for (int i = 0; i < ms / 20; i++) {
        net_poll();
        if (net_is_ready()) return 1;
        if (net_state() == NET_FAILED || net_state() == NET_CLOSED) return -1;
        usleep(20000);
    }
    return 0;
}

static int pump_for(char *topic, char *payload, int secs) {
    time_t end = time(NULL) + secs;
    while (time(NULL) <= end) {
        net_poll();
        if (net_next_message(topic, NET_MAX_TOPIC, payload, NET_MAX_PAYLOAD, NULL)) return 1;
        usleep(20000);
    }
    return 0;
}

int main(void) {
    char topic[NET_MAX_TOPIC], payload[NET_MAX_PAYLOAD];
    char pub_topic[NET_MAX_TOPIC], filter[NET_MAX_TOPIC];
    unsigned int r = (unsigned int)time(NULL) ^ (unsigned int)getpid();
    snprintf(pub_topic, sizeof(pub_topic), FB_TOPIC_PREFIX "/selftest/%06x", r & 0xFFFFFF);
    snprintf(filter, sizeof(filter), FB_TOPIC_PREFIX "/selftest/+");

    if (net_connect(FB_BROKER_HOST, FB_BROKER_PORT, FB_BROKER_PATH, "fbtest-a") != 0) {
        printf("FAIL connect: %s\n", net_error());
        return 1;
    }
    int ready = wait_ready(8000);
    if (ready != 1) { printf("FAIL not ready (%d): %s\n", ready, net_error()); return 1; }
    printf("connected\n");
    if (net_subscribe(filter) != 0) { printf("FAIL subscribe\n"); return 1; }
    usleep(300000);
    const char *msg = "hello|123|1";
    if (net_publish(pub_topic, msg, (int)strlen(msg), 1) != 0) { printf("FAIL publish\n"); return 1; }
    int got = 0;
    for (int tries = 0; tries < 50 && !got; tries++) {
        if (pump_for(topic, payload, 0)) {
            printf("live message: %s = %s\n", topic, payload);
            if (strcmp(topic, pub_topic) == 0 && strcmp(payload, msg) == 0) got = 1;
        }
    }
    net_disconnect();
    if (!got) { printf("FAIL live message not received\n"); return 1; }

    /* Second client should receive the retained message on subscribe. */
    if (net_connect(FB_BROKER_HOST, FB_BROKER_PORT, FB_BROKER_PATH, "fbtest-b") != 0) {
        printf("FAIL connect 2: %s\n", net_error()); return 1;
    }
    if (wait_ready(8000) != 1) { printf("FAIL ready 2: %s\n", net_error()); return 1; }
    net_subscribe(filter);
    got = 0;
    for (int tries = 0; tries < 50 && !got; tries++) {
        if (pump_for(topic, payload, 0)) {
            printf("second client: %s = %s\n", topic, payload);
            if (strcmp(topic, pub_topic) == 0 && strcmp(payload, msg) == 0) got = 1;
        }
    }
    /* Clear our retained test message. */
    net_publish(pub_topic, "", 0, 1);
    usleep(200000);
    net_disconnect();
    if (!got) { printf("FAIL retained message not received\n"); return 1; }
    printf("NET TEST OK\n");
    return 0;
}
