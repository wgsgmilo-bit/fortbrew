/*
 * Browser WebSocket transport for the Fortbrew web preview.
 * MQTT 3.1.1 packets travel as binary WebSocket messages, exactly like the
 * built-in POSIX transport used by the console builds.
 */
#include "transport.h"
#include <emscripten.h>
#include <stdint.h>

EM_JS(int, fbjs_ws_open, (const char *host, int port, const char *path), {
    try {
        if (window.fbSocket) {
            try { window.fbSocket.onclose = null; window.fbSocket.close(); } catch (e) {}
        }
        var h = UTF8ToString(host);
        var secure = !!(window.location && window.location.protocol === "https:");
        var scheme = secure ? "wss://" : "ws://";
        var usePort = port;
        /* test.mosquitto.org exposes TLS WebSockets on 8081 (plain is 8080). */
        if (secure && usePort === 8080) usePort = 8081;
        var url = scheme + h + ":" + usePort + UTF8ToString(path);
        window.fbRxQueue = [];
        window.fbWsState = 0;
        var ws = new WebSocket(url, ["mqtt"]);
        ws.binaryType = "arraybuffer";
        window.fbSocket = ws;
        ws.onopen = function () { window.fbWsState = 1; };
        ws.onmessage = function (ev) {
            if (typeof ev.data === "string") return;
            try {
                window.fbRxQueue.push(new Uint8Array(ev.data));
                if (window.fbRxQueue.length > 128) window.fbRxQueue.shift();
            } catch (e) {}
        };
        ws.onerror = function () { if (window.fbWsState !== 1) window.fbWsState = -1; };
        ws.onclose = function () { window.fbWsState = -1; };
        return 0;
    } catch (e) {
        window.fbWsState = -1;
        return -1;
    }
});

EM_JS(int, fbjs_ws_state, (), {
    return (window.fbWsState === undefined) ? -1 : window.fbWsState;
});

EM_JS(int, fbjs_ws_send, (const uint8_t *data, int len), {
    var ws = window.fbSocket;
    if (!ws || ws.readyState !== 1) return -1;
    try {
        var copy = new Uint8Array(len);
        copy.set(HEAPU8.subarray(data, data + len));
        ws.send(copy.buffer);
        return 0;
    } catch (e) {
        return -1;
    }
});

EM_JS(int, fbjs_ws_recv, (uint8_t *out, int max), {
    var q = window.fbRxQueue || [];
    if (q.length === 0) return (window.fbWsState === -1) ? -1 : 0;
    var head = q[0];
    if (head.length <= max) {
        q.shift();
        HEAPU8.set(head, out);
        return head.length;
    }
    var part = head.subarray(0, max);
    q[0] = head.subarray(max);
    HEAPU8.set(part, out);
    return max;
});

EM_JS(void, fbjs_ws_close, (), {
    var ws = window.fbSocket;
    window.fbSocket = null;
    window.fbRxQueue = [];
    window.fbWsState = -1;
    if (ws) {
        ws.onopen = ws.onmessage = ws.onerror = ws.onclose = null;
        try { ws.close(); } catch (e) {}
    }
});

int transport_open(const char *host, int port, const char *path) {
    if (fbjs_ws_open(host, port, path) != 0) return -1;
    return 0;
}

int transport_state(void) {
    return fbjs_ws_state();
}

int transport_send(const uint8_t *data, int len) {
    if (len <= 0 || fbjs_ws_state() != 1) return -1;
    return fbjs_ws_send(data, len);
}

int transport_recv(uint8_t *out, int max) {
    if (max <= 0) return 0;
    return fbjs_ws_recv(out, max);
}

void transport_close(void) {
    fbjs_ws_close();
}
