/*
 * Fortbrew - online rooms over public MQTT-over-WebSocket relay.
 * Hosts publish retained room heartbeats; the server browser lists them.
 * Each client simulates its own fighter and publishes snapshots + hit events.
 */
#include "game_internal.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>

#define ROOM_CODE_CHARS "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"
#define ROOM_CODE_SET_LEN 32

static uint32_t now_ms(void) { return (uint32_t)g.clock_ms; }
static uint32_t wall_now(void) { return (uint32_t)time(NULL); }

static void copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    snprintf(dst, cap, "%s", src ? src : "");
}

static int split_pipe(char *s, char **out, int max) {
    int n = 0;
    if (!s || max <= 0) return 0;
    out[n++] = s;
    for (char *p = s; *p && n < max; p++) {
        if (*p == '|') { *p = 0; out[n++] = p + 1; }
    }
    return n;
}

static Player *find_remote(const char *id) {
    if (!id || !*id) return NULL;
    for (int i = 1; i < FB_MAX_PLAYERS; i++) {
        Player *p = &g.players[i];
        if (p->active && p->is_remote && strcmp(p->net_id, id) == 0) return p;
    }
    return NULL;
}

static Player *alloc_remote(const char *id) {
    Player *p = find_remote(id);
    if (p) return p;
    for (int i = 1; i < FB_MAX_PLAYERS; i++) {
        if (g.players[i].active) continue;
        p = &g.players[i];
        memset(p, 0, sizeof(*p));
        p->active = 1; p->is_remote = 1;
        copy_str(p->net_id, sizeof(p->net_id), id);
        p->hp = 100; p->alive = 1; p->ammo = 24;
        p->rx = p->rz = p->tx = p->tz = 0;
        p->style = (int)(fb_hash_str(id, 7) % HERO_STYLES);
        snprintf(p->name, sizeof(p->name), "BREWER");
        p->net_seen_ms = now_ms();
        return p;
    }
    return NULL;
}

static void refresh_host_flags(void) {
    for (int i = 1; i < FB_MAX_PLAYERS; i++) {
        Player *p = &g.players[i];
        if (p->active) p->net_host = (g.host_id[0] && strcmp(p->net_id, g.host_id) == 0);
    }
}

static int active_players_count(void) {
    int n = 1;
    for (int i = 1; i < FB_MAX_PLAYERS; i++) if (g.players[i].active) n++;
    return n;
}

static int online_alive_count(void) {
    int n = 0;
    for (int i = 0; i < FB_MAX_PLAYERS; i++) {
        if (g.players[i].active && g.players[i].alive) n++;
    }
    return n;
}

static void make_identity(void) {
    if (g.self_id[0]) return;
    uint32_t r = fb_random_u32();
    snprintf(g.self_id, sizeof(g.self_id), "fb%08x", r);
    snprintf(g.player_name, sizeof(g.player_name), "BREWER-%03X", (r >> 12) & 0xFFF);
}

static void make_room_code(void) {
    uint32_t r = fb_random_u32();
    for (int i = 0; i < FB_INVITE_CODE_LEN; i++) {
        g.room_code[i] = ROOM_CODE_CHARS[(r >> (i * 5)) % ROOM_CODE_SET_LEN];
    }
    g.room_code[FB_INVITE_CODE_LEN] = 0;
}

static void room_topic(char *buf, size_t cap, const char *suffix) {
    snprintf(buf, cap, FB_TOPIC_PREFIX "/room/%s/%s", g.room_code, suffix ? suffix : "");
}

static void server_topic(char *buf, size_t cap) {
    snprintf(buf, cap, FB_TOPIC_PREFIX "/servers/%s", g.room_code);
}

static void publish_presence(int alive) {
    if (!net_is_ready() || !g.room_code[0]) return;
    char topic[NET_MAX_TOPIC], payload[128];
    char suffix[40];
    snprintf(suffix, sizeof(suffix), "p/%s", g.self_id);
    room_topic(topic, sizeof(topic), suffix);
    snprintf(payload, sizeof(payload), "%s|%d|%u|%d", g.player_name, g.outfit, wall_now(), alive ? 1 : 0);
    net_publish(topic, payload, (int)strlen(payload), 1);
}

static void publish_server(int state) {
    if (!net_is_ready() || !g.room_code[0] || !g.is_host) return;
    char topic[NET_MAX_TOPIC], payload[160];
    server_topic(topic, sizeof(topic));
    snprintf(payload, sizeof(payload), "%s|%d|8|%d|%u|%s", g.room_name, active_players_count(), state, wall_now(), g.self_id);
    net_publish(topic, payload, (int)strlen(payload), 1);
}

static void publish_game(int phase) {
    if (!net_is_ready() || !g.room_code[0] || !g.is_host) return;
    char topic[NET_MAX_TOPIC], payload[256];
    room_topic(topic, sizeof(topic), "game");
    const char *winner = (phase == 2 && g.winner_id[0]) ? g.winner_id : "-";
    if (phase == 0) {
        snprintf(payload, sizeof(payload), "0|0|0|0|0|0|0|0|0|%s|%s", winner, g.self_id);
    } else {
        int cx = (int)(g.storm.cx * 100.0f), cz = (int)(g.storm.cz * 100.0f), cr = (int)(g.storm.r * 100.0f);
        int dps10 = (int)(g.storm.dps * 10.0f + 0.5f);
        int left_ms = (int)(g.storm.left * 1000.0f);
        snprintf(payload, sizeof(payload), "%d|%u|%u|%d|%d|%d|%d|%d|%d|%s|%s",
                 phase, g.online_elapsed_ms, g.online_seed, cx, cz, cr, dps10, left_ms, g.storm.phase,
                 winner, g.self_id);
    }
    net_publish(topic, payload, (int)strlen(payload), 1);
    g.last_game_ms = now_ms();
}

static void clear_retained_topic(const char *topic) {
    if (net_is_ready() && topic && *topic) net_publish(topic, "", 0, 1);
}

static void subscribe_room(void) {
    if (!net_is_ready()) return;
    static const char *SUFFIXES[6] = {"p/+", "s/+", "dead/+", "b", "hit", "game"};
    for (int i = 0; i < 6; i++) {
        char topic[NET_MAX_TOPIC];
        room_topic(topic, sizeof(topic), SUFFIXES[i]);
        net_subscribe(topic);
    }
}

static void browser_fail(const char *msg) {
    net_disconnect();
    g.online = 0; g.is_host = 0; g.online_phase = 0;
    g.room_code[0] = 0; g.host_id[0] = 0; g.spectating = 0;
    g.server_count = 0; g.browser_sel = 0;
    g.state = GS_BROWSER; g.state_time = 0; g.fade = 1.0f;
    copy_str(g.status_msg, sizeof(g.status_msg), msg ? msg : "RELAY UNAVAILABLE");
    g.status_t = 7.0f;
}

static void lobby_abort(const char *msg) {
    online_leave_room();
    browser_fail(msg);
}

void online_leave_room(void) {
    if (g.room_code[0] && net_is_ready()) {
        char topic[NET_MAX_TOPIC];
        char suffix[40];
        snprintf(suffix, sizeof(suffix), "dead/%s", g.self_id);
        room_topic(topic, sizeof(topic), suffix);
        clear_retained_topic(topic);
        snprintf(suffix, sizeof(suffix), "p/%s", g.self_id);
        room_topic(topic, sizeof(topic), suffix);
        clear_retained_topic(topic);
        if (g.is_host) {
            server_topic(topic, sizeof(topic));
            clear_retained_topic(topic);
            room_topic(topic, sizeof(topic), "game");
            clear_retained_topic(topic);
        }
    }
    net_disconnect();
    g.online = 0; g.is_host = 0; g.online_phase = 0;
    g.room_code[0] = 0; g.host_id[0] = 0; g.winner_id[0] = 0; g.join_code[0] = 0;
    g.spectating = 0;
    for (int i = 1; i < FB_MAX_PLAYERS; i++) {
        g.players[i].active = 0;
        g.players[i].is_remote = 0;
    }
}

/* Forward declarations for handlers. */
static void client_start_match(uint32_t seed, uint32_t elapsed_ms, int cx, int cz, int cr, int dps10, int left_ms, int sphase, const char *winner);
static void online_local_die(const char *killer_id);
static void online_client_finish(const char *winner_id);
static void online_host_finish(const char *winner_id);

/* ------------------------------------------------------------------------- */
/* Server browser                                                            */
/* ------------------------------------------------------------------------- */

static int find_server_index(const char *code) {
    for (int i = 0; i < g.server_count; i++) {
        if (g.servers[i].used && strcmp(g.servers[i].code, code) == 0) return i;
    }
    return -1;
}

static void remove_server_at(int idx) {
    if (idx < 0 || idx >= g.server_count) return;
    for (int i = idx; i + 1 < g.server_count; i++) g.servers[i] = g.servers[i + 1];
    g.server_count--;
    if (g.server_count > 0) {
        ServerEntry *last = &g.servers[g.server_count];
        memset(last, 0, sizeof(*last));
    }
    if (g.browser_sel > g.server_count + 2) g.browser_sel = g.server_count + 2;
}

static void handle_server_message(const char *topic, const char *payload) {
    const char *base = FB_TOPIC_PREFIX "/servers/";
    size_t blen = strlen(base);
    if (strncmp(topic, base, blen) != 0) return;
    const char *code = topic + blen;
    size_t clen = strlen(code);
    if (clen == 0 || clen > 6 || strchr(code, '/')) return;
    int idx = find_server_index(code);
    if (!payload || !payload[0]) {
        if (idx >= 0) remove_server_at(idx);
        return;
    }
    char buf[NET_MAX_PAYLOAD];
    copy_str(buf, sizeof(buf), payload);
    char *f[8];
    int nf = split_pipe(buf, f, 8);
    if (nf < 6) return;
    if (idx < 0) {
        if (g.server_count >= FB_MAX_SERVERS) {
            /* Replace the oldest entry, but do not flicker fresh rooms. */
            int oldest = 0;
            for (int i = 1; i < g.server_count; i++) {
                if (g.servers[i].seen_ms < g.servers[oldest].seen_ms) oldest = i;
            }
            if (now_ms() - g.servers[oldest].seen_ms < 4000) return;
            idx = oldest;
        } else {
            idx = g.server_count++;
        }
    }
    ServerEntry *e = &g.servers[idx];
    memset(e, 0, sizeof(*e));
    e->used = 1;
    copy_str(e->code, sizeof(e->code), code);
    copy_str(e->name, sizeof(e->name), f[0]);
    e->players = atoi(f[1]);
    e->maxp = atoi(f[2]);
    e->state = atoi(f[3]);
    e->ts = (uint32_t)strtoul(f[4], NULL, 10);
    copy_str(e->host_id, sizeof(e->host_id), f[5]);
    e->seen_ms = now_ms();
}

void online_update_browser(void) {
    net_poll();
    char topic[NET_MAX_TOPIC], payload[NET_MAX_PAYLOAD];
    int retain = 0;
    while (net_next_message(topic, sizeof(topic), payload, sizeof(payload), &retain)) {
        handle_server_message(topic, payload);
    }
    uint32_t now = now_ms();
    for (int i = g.server_count - 1; i >= 0; i--) {
        if (g.servers[i].used && now - g.servers[i].seen_ms > 14000u) remove_server_at(i);
    }
    if (net_state() == NET_CLOSED || net_state() == NET_FAILED) {
        copy_str(g.status_msg, sizeof(g.status_msg), net_error());
        g.status_t = 5.0f;
        net_disconnect();
    }
    int total = g.server_count + 3;
    if (g.browser_sel < 0) g.browser_sel = 0;
    if (g.browser_sel >= total) g.browser_sel = total - 1;
    if (g.pressed & FB_BTN_UP) {
        g.browser_sel = (g.browser_sel + total - 1) % total;
        audio_play(SFX_HIT, 0.25f);
    }
    if (g.pressed & FB_BTN_DOWN) {
        g.browser_sel = (g.browser_sel + 1) % total;
        audio_play(SFX_HIT, 0.25f);
    }
    if (g.pressed & FB_BTN_BACK) {
        net_disconnect();
        g.state = GS_TITLE; g.state_time = 0; g.fade = 1.0f;
        audio_play(SFX_HIT, 0.3f);
        return;
    }
    if (!(g.pressed & FB_BTN_CONFIRM)) return;
    audio_play(SFX_PICKUP, 0.55f);
    if (g.browser_sel < g.server_count) {
        char code[8];
        copy_str(code, sizeof(code), g.servers[g.browser_sel].code);
        online_start_connect(CP_JOIN, code);
    } else if (g.browser_sel == g.server_count) {
        online_start_connect(CP_HOST, NULL);
    } else if (g.browser_sel == g.server_count + 1) {
        if (net_is_ready()) {
            g.server_count = 0; g.browser_sel = 0;
            net_subscribe(FB_TOPIC_PREFIX "/servers/+");
            copy_str(g.status_msg, sizeof(g.status_msg), "REFRESHING ROOM LIST...");
            g.status_t = 2.5f;
        } else {
            online_start_connect(CP_BROWSE, NULL);
        }
    } else {
        net_disconnect();
        g.state = GS_TITLE; g.state_time = 0; g.fade = 1.0f;
    }
}

/* ------------------------------------------------------------------------- */
/* Connection start and lobby                                                */
/* ------------------------------------------------------------------------- */

void online_start_connect(int purpose, const char *code) {
    if (g.room_code[0] || g.online) online_leave_room();
    else net_disconnect();
    make_identity();
    g.connect_purpose = purpose;
    g.join_code[0] = 0;
    if (code) copy_str(g.join_code, sizeof(g.join_code), code);
    g.online = 0; g.is_host = 0; g.online_phase = 0; g.spectating = 0;
    g.result_cleanup_done = 0;
    g.server_count = 0; g.browser_sel = 0;
    g.state = GS_CONNECTING; g.state_time = 0; g.fade = 1.0f;
    copy_str(g.status_msg, sizeof(g.status_msg), "CONTACTING RELAY...");
    g.status_t = 0.0f;
    if (net_connect(FB_BROKER_HOST, FB_BROKER_PORT, FB_BROKER_PATH, g.self_id) != 0) {
        if (net_state() == NET_FAILED) browser_fail(net_error());
    }
}

static void handle_ready(void) {
    make_identity();
    if (g.connect_purpose == CP_BROWSE) {
        net_subscribe(FB_TOPIC_PREFIX "/servers/+");
        g.server_count = 0; g.browser_sel = 0;
        g.online = 0; g.is_host = 0; g.online_phase = 0;
        g.state = GS_BROWSER; g.state_time = 0; g.fade = 1.0f;
        copy_str(g.status_msg, sizeof(g.status_msg), "LOOKING FOR OPEN ROOMS...");
        g.status_t = 2.5f;
        g.game_rx_count = 1;
        return;
    }
    if (g.connect_purpose == CP_HOST) {
        make_room_code();
        g.is_host = 1; g.online = 1; g.online_phase = 0; g.spectating = 0;
        copy_str(g.host_id, sizeof(g.host_id), g.self_id);
        g.room_name_idx = (int)(fb_random_u32() % 5);
        copy_str(g.room_name, sizeof(g.room_name), "BREW ISLE");
        if (g.room_name_idx == 1) copy_str(g.room_name, sizeof(g.room_name), "DOUBLE SHOT");
        else if (g.room_name_idx == 2) copy_str(g.room_name, sizeof(g.room_name), "STORMY CAFE");
        else if (g.room_name_idx == 3) copy_str(g.room_name, sizeof(g.room_name), "LAST CUP");
        else if (g.room_name_idx == 4) copy_str(g.room_name, sizeof(g.room_name), "ROAST ROYALE");
        g.winner_id[0] = 0; g.online_seed = 0; g.online_elapsed_ms = 0;
        memset(&g.storm, 0, sizeof(g.storm));
        online_reset_room_players();
        subscribe_room();
        g.state = GS_LOBBY; g.state_time = 0; g.fade = 1.0f;
        g.last_presence_ms = g.last_server_ms = g.last_game_ms = 0;
        g.game_rx_count = 1;
        publish_presence(1);
        publish_game(0);
        publish_server(0);
        g.last_presence_ms = g.last_game_ms = g.last_server_ms = now_ms();
        return;
    }
    /* CP_JOIN */
    if (!g.join_code[0]) { browser_fail("MISSING ROOM CODE"); return; }
    copy_str(g.room_code, sizeof(g.room_code), g.join_code);
    g.is_host = 0; g.online = 1; g.online_phase = 0; g.spectating = 0;
    g.host_id[0] = 0; g.winner_id[0] = 0; g.online_seed = 0; g.online_elapsed_ms = 0;
    memset(&g.storm, 0, sizeof(g.storm));
    online_reset_room_players();
    subscribe_room();
    g.state = GS_LOBBY; g.state_time = 0; g.fade = 1.0f;
    g.game_rx_count = 0; g.game_last_rx_ms = now_ms();
    g.last_presence_ms = g.last_server_ms = g.last_game_ms = 0;
    publish_presence(1);
    g.last_presence_ms = now_ms();
    copy_str(g.status_msg, sizeof(g.status_msg), "JOINING ROOM...");
    g.status_t = 0.0f;
}

void online_update_connecting(void) {
    net_poll();
    if (g.pressed & (FB_BTN_BACK | FB_BTN_PAUSE)) {
        net_disconnect();
        g.online = 0; g.is_host = 0; g.online_phase = 0;
        g.state = GS_TITLE; g.state_time = 0; g.fade = 1.0f;
        audio_play(SFX_HIT, 0.3f);
        return;
    }
    if (net_state() == NET_READY) { handle_ready(); return; }
    if (net_state() == NET_FAILED || net_state() == NET_CLOSED) {
        browser_fail(net_error());
        return;
    }
    if (g.state_time > 12.0f) browser_fail("RELAY TIMED OUT");
}

void online_start_host_match(void) {
    if (!g.online || !g.is_host || g.state != GS_LOBBY) return;
    uint32_t seed = fb_random_u32() ^ (wall_now() * 2654435761u);
    if (seed == 0) seed = 1;
    g.online_seed = seed; g.match_seed = seed;
    g.online_elapsed_ms = 0; g.online_phase = 1; g.online = 1; g.winner_id[0] = 0;
    fb_world_prepare_match();
    online_reset_room_players();
    for (int i = 0; i < FB_MAX_PLAYERS; i++) {
        Player *p = &g.players[i];
        if (!p->active) continue;
        const char *id = (i == 0) ? g.self_id : p->net_id;
        fb_spawn_from_seed(seed, id, &p->x, &p->z);
        p->yaw = atan2f(-p->x, -p->z);
        p->rx = p->tx = p->x; p->rz = p->tz = p->z; p->ryaw = p->tyaw = p->yaw;
        p->snap_count = 0; p->hp = 100; p->shield = 0; p->alive = 1; p->score = 0;
        p->ammo = 24; p->reload_t = 0; p->fire_cd = 0; p->wood = 0; p->rarity = 0;
        p->net_seen_ms = now_ms();
    }
    fb_storm_eval(seed, 0.0f, &g.storm);
    g.cam_yaw = g.players[0].yaw; g.cam_elev = 0.24f;
    g.match_time = 0.0f; g.spectating = 0; g.result_placement = 0;
    g.state = GS_PLAYING; g.state_time = 0; g.fade = 1.0f;
    g.last_presence_ms = g.last_server_ms = g.last_game_ms = g.last_snap_ms = 0;
    g.game_rx_count = 0;
    publish_presence(1);
    publish_game(1);
    publish_server(1);
    uint32_t now = now_ms();
    g.last_presence_ms = g.last_game_ms = g.last_server_ms = now;
    fb_set_banner("ONLINE MATCH - LAST BREWER STANDING WINS", fb_hex(0xFFE08A), 3.2f);
    fb_add_feed("ONLINE MATCH - ROOM STARTED", fb_hex(0xFFE08A));
    audio_play(SFX_PICKUP, 0.65f);
}

/* ------------------------------------------------------------------------- */
/* Lobby message handlers                                                    */
/* ------------------------------------------------------------------------- */

static void handle_presence(const char *pid, const char *payload) {
    if (!pid || !*pid || strcmp(pid, g.self_id) == 0) return;
    Player *slot = find_remote(pid);
    if (!payload || !payload[0]) {
        if (slot) {
            if (g.online_phase == 1 && slot->alive) {
                char line[52];
                snprintf(line, sizeof(line), "%s LEFT THE MATCH", slot->name);
                fb_add_feed(line, fb_hex(0xAEB6C2));
            }
            slot->alive = 0; slot->active = 0;
        }
        return;
    }
    char buf[NET_MAX_PAYLOAD];
    copy_str(buf, sizeof(buf), payload);
    char *f[6];
    int nf = split_pipe(buf, f, 6);
    if (nf < 4) return;
    int is_new = 0;
    if (!slot) {
        slot = alloc_remote(pid);
        if (!slot) return;
        is_new = 1;
    }
    copy_str(slot->name, sizeof(slot->name), f[0][0] ? f[0] : "BREWER");
    int style = atoi(f[1]) % HERO_STYLES;
    if (style < 0) style += HERO_STYLES;
    slot->style = style;
    slot->net_ts = (uint32_t)strtoul(f[2], NULL, 10);
    slot->net_seen_ms = now_ms();
    slot->net_host = (g.host_id[0] && strcmp(pid, g.host_id) == 0);
    int flag_alive = atoi(f[3]) != 0;
    if (g.online_phase == 0) {
        slot->alive = 1;
    } else if (g.online_phase == 1) {
        if (is_new) {
            slot->alive = flag_alive;
            fb_spawn_from_seed(g.online_seed, pid, &slot->x, &slot->z);
            slot->rx = slot->tx = slot->x; slot->rz = slot->tz = slot->z;
            slot->ryaw = slot->tyaw = atan2f(-slot->x, -slot->z);
            slot->snap_count = 0;
            char line[52]; snprintf(line, sizeof(line), "%s JOINED THE MATCH", slot->name);
            fb_add_feed(line, fb_hex(0xA8E6A0));
        } else if (!flag_alive && slot->alive) {
            slot->alive = 0;
            char line[52]; snprintf(line, sizeof(line), "%s IS OUT", slot->name);
            fb_add_feed(line, fb_hex(0xAEB6C2));
        } else if (flag_alive && slot->net_ts > 0) {
            /* A player cannot come back after being marked dead by a retained message. */
        }
    }
}

static void handle_snapshot(const char *pid, const char *payload) {
    Player *slot = find_remote(pid);
    if (!slot || g.online_phase != 1) return;
    slot->net_seen_ms = now_ms();
    char buf[NET_MAX_PAYLOAD];
    copy_str(buf, sizeof(buf), payload);
    char *f[12];
    int nf = split_pipe(buf, f, 12);
    if (nf < 10) return;
    float x = (float)atoi(f[0]) / 100.0f, z = (float)atoi(f[1]) / 100.0f;
    float yaw = (float)atoi(f[2]) / 1000.0f;
    int hp = atoi(f[3]), shield = atoi(f[4]), alive = atoi(f[5]), score = atoi(f[6]);
    int anim = atoi(f[7]), firing = atoi(f[8]);
    int style = atoi(f[9]) % HERO_STYLES;
    if (style < 0) style += HERO_STYLES;
    if (slot->snap_count == 0) { slot->rx = x; slot->rz = z; slot->ryaw = yaw; }
    slot->tx = x; slot->tz = z; slot->tyaw = yaw;
    slot->x = x; slot->z = z; slot->yaw = yaw;
    slot->hp = (float)hp; slot->shield = (float)shield;
    slot->alive = (alive && !slot->dead_seen) ? 1 : 0;
    slot->score = score; slot->snap_anim_x100 = anim; slot->snap_firing = firing; slot->style = style;
    slot->snap_count++;
}

static void handle_dead(const char *pid, const char *payload) {
    Player *slot = find_remote(pid);
    if (!slot) return;
    slot->net_seen_ms = now_ms();
    char buf[128];
    copy_str(buf, sizeof(buf), payload ? payload : "");
    char *f[4];
    int nf = split_pipe(buf, f, 4);
    const char *killer = nf >= 1 ? f[0] : "-";
    if (slot->dead_seen) return;
    slot->dead_seen = 1;
    slot->alive = 0; slot->hp = 0; slot->reload_t = 0;
    char line[52];
    if (killer[0] && strcmp(killer, "-") != 0) {
        snprintf(line, sizeof(line), "%s ELIMINATED %s", (strcmp(killer, g.self_id) == 0) ? "YOU" : "AN ENEMY", slot->name);
    } else {
        snprintf(line, sizeof(line), "%s WAS LOST TO THE STORM", slot->name);
    }
    fb_add_feed(line, strcmp(killer, g.self_id) == 0 ? fb_hex(0xFFE08A) : fb_hex(0xE6ECF5));
    fb_spawn_particles(slot->rx, 1.0f, slot->rz, fb_hex(0xFFD166), 18, 3.0f);
    if (strcmp(killer, g.self_id) == 0) {
        g.players[0].score++;
        g.hit_marker_t = 0.35f; g.hit_marker_kill = 1;
        fb_set_banner("ELIMINATED!", fb_hex(0xFFE08A), 1.8f);
        audio_play(SFX_HIT, 0.8f);
    }
}

static void handle_hit(const char *payload) {
    if (g.online_phase != 1) return;
    char buf[NET_MAX_PAYLOAD];
    copy_str(buf, sizeof(buf), payload);
    char *f[6];
    int nf = split_pipe(buf, f, 6);
    if (nf < 4) return;
    if (strcmp(f[0], g.self_id) != 0) return;
    Player *me = &g.players[0];
    if (!me->alive) return;
    float dmg = (float)atoi(f[1]);
    if (dmg < 1.0f) dmg = 1.0f;
    if (dmg > 80.0f) dmg = 80.0f;
    float rem = dmg;
    if (me->shield > 0.0f) {
        float s = me->shield < rem ? me->shield : rem;
        me->shield -= s; rem -= s;
    }
    me->hp -= rem;
    me->hit_flash = 0.22f;
    g.cam_shake = 0.35f;
    audio_play(SFX_HIT, 0.5f);
    char num[12];
    snprintf(num, sizeof(num), "-%d", (int)(dmg + 0.5f));
    fb_spawn_floater(me->x, 2.05f, me->z, num, fb_hex(0xFF6B5C));
    if (me->hp <= 0.0f) {
        me->hp = 0.0f;
        online_local_die(f[2]);
    }
}

static void handle_build(const char *payload) {
    char buf[NET_MAX_PAYLOAD];
    copy_str(buf, sizeof(buf), payload);
    char *f[6];
    int nf = split_pipe(buf, f, 6);
    if (nf < 4) return;
    const char *owner = f[0];
    if (strcmp(owner, g.self_id) == 0) return;
    float cx = (float)atoi(f[1]) / 100.0f, cz = (float)atoi(f[2]) / 100.0f;
    int axis = atoi(f[3]) & 1;
    if (fabsf(cx) > 47.0f || fabsf(cz) > 47.0f) return;
    for (int i = 0; i < FB_MAX_BUILDS; i++) {
        Build *b = &g.builds[i];
        if (b->active && strcmp(b->owner_id, owner) == 0 && fabsf(b->cx - cx) < 0.05f && fabsf(b->cz - cz) < 0.05f) return;
    }
    int slot = -1;
    for (int i = 0; i < FB_MAX_BUILDS; i++) if (!g.builds[i].active) { slot = i; break; }
    if (slot < 0) return;
    Build *b = &g.builds[slot];
    memset(b, 0, sizeof(*b));
    b->active = 1; b->axis = axis; b->cx = cx; b->cz = cz;
    if (axis == 0) { b->x0 = cx - 1.7f; b->x1 = cx + 1.7f; b->z0 = cz - 0.22f; b->z1 = cz + 0.22f; }
    else { b->x0 = cx - 0.22f; b->x1 = cx + 0.22f; b->z0 = cz - 1.7f; b->z1 = cz + 1.7f; }
    b->maxhp = b->hp = 9999.0f; b->indestructible = 1; b->owner = -1;
    b->color = fb_hex(0xB98555);
    copy_str(b->owner_id, sizeof(b->owner_id), owner);
    fb_spawn_particles(cx, 1.2f, cz, fb_hex(0xD9A76A), 6, 1.6f);
}

static void handle_game(const char *payload) {
    char buf[NET_MAX_PAYLOAD];
    copy_str(buf, sizeof(buf), payload);
    char *f[14];
    int nf = split_pipe(buf, f, 14);
    if (nf < 11) return;
    int phase = atoi(f[0]);
    uint32_t elapsed = (uint32_t)strtoul(f[1], NULL, 10);
    uint32_t seed = (uint32_t)strtoul(f[2], NULL, 10);
    int icx = atoi(f[3]), icz = atoi(f[4]), icr = atoi(f[5]);
    int idps10 = atoi(f[6]), ileft_ms = atoi(f[7]), isphase = atoi(f[8]);
    Storm st;
    st.cx = (float)icx / 100.0f;
    st.cz = (float)icz / 100.0f;
    st.r = (float)icr / 100.0f;
    st.dps = (float)idps10 / 10.0f;
    st.left = (float)ileft_ms / 1000.0f;
    st.phase = isphase;
    st.shrinking = 0;
    const char *winner = f[9];
    const char *host_id = f[10];
    if (host_id[0] && strcmp(g.host_id, host_id) != 0) {
        copy_str(g.host_id, sizeof(g.host_id), host_id);
        refresh_host_flags();
    }
    if (g.is_host) return; /* Host already knows its own state. */
    g.game_last_rx_ms = now_ms();
    g.game_rx_count++;
    if (phase == 0) {
        if (g.online_phase == 0 && g.state == GS_LOBBY && g.status_t <= 0.0f) {
            copy_str(g.status_msg, sizeof(g.status_msg), "ROOM FOUND - WAITING FOR HOST");
            g.status_t = 1.0f;
        }
        return;
    }
    if (phase == 1) {
        if (g.state == GS_LOBBY) {
            client_start_match(seed, elapsed, icx, icz, icr, idps10, ileft_ms, isphase, winner);
        } else if (g.state == GS_PLAYING && g.online_phase == 1) {
            g.storm = st;
            g.online_elapsed_ms = elapsed;
            if (g.online_seed == 0) g.online_seed = seed;
            if (g.match_seed == 0) g.match_seed = seed;
        }
        return;
    }
    if (phase == 2) {
        if (g.state == GS_LOBBY) {
            g.result_placement = 2;
            fb_finish_match(0, "MATCH ENDED", "This room already finished a match.");
        } else if (g.state == GS_PLAYING && g.online_phase == 1) {
            copy_str(g.winner_id, sizeof(g.winner_id), winner);
            online_client_finish(winner);
        }
    }
}

static void handle_room_message(const char *topic, const char *payload) {
    char base[80];
    snprintf(base, sizeof(base), FB_TOPIC_PREFIX "/room/%s/", g.room_code);
    size_t blen = strlen(base);
    if (strncmp(topic, base, blen) != 0) return;
    const char *rest = topic + blen;
    if (strncmp(rest, "p/", 2) == 0) handle_presence(rest + 2, payload);
    else if (strncmp(rest, "s/", 2) == 0) handle_snapshot(rest + 2, payload);
    else if (strncmp(rest, "dead/", 5) == 0) handle_dead(rest + 5, payload);
    else if (strcmp(rest, "b") == 0) handle_build(payload);
    else if (strcmp(rest, "hit") == 0) handle_hit(payload);
    else if (strcmp(rest, "game") == 0) handle_game(payload);
}

static void drain_room_messages(void) {
    if (!g.room_code[0]) return;
    char topic[NET_MAX_TOPIC], payload[NET_MAX_PAYLOAD];
    int retain = 0;
    for (int i = 0; i < 96; i++) {
        if (!net_next_message(topic, sizeof(topic), payload, sizeof(payload), &retain)) break;
        handle_room_message(topic, payload);
    }
}

void online_update_lobby(void) {
    net_poll();
    drain_room_messages();
    if (g.state != GS_LOBBY || !g.online) return;
    if (net_state() == NET_CLOSED || net_state() == NET_FAILED) {
        lobby_abort("CONNECTION TO RELAY LOST");
        return;
    }
    uint32_t now = now_ms();
    for (int i = 1; i < FB_MAX_PLAYERS; i++) {
        Player *p = &g.players[i];
        if (!p->active) continue;
        if (now - p->net_seen_ms > 13000u) {
            char line[52]; snprintf(line, sizeof(line), "%s LEFT THE ROOM", p->name);
            fb_add_feed(line, fb_hex(0xAEB6C2));
            p->active = 0;
        }
    }
    if (!g.is_host && g.game_rx_count == 0 && g.state_time > 9.0f) {
        lobby_abort("ROOM NOT FOUND OR HOST OFFLINE");
        return;
    }
    if (now - g.last_presence_ms >= 1400u) {
        publish_presence(1);
        g.last_presence_ms = now;
    }
    if (g.is_host) {
        if (now - g.last_game_ms >= 1400u) publish_game(0);
        if (now - g.last_server_ms >= 1800u) { publish_server(0); g.last_server_ms = now; }
        if (g.pressed & (FB_BTN_LEFT | FB_BTN_RIGHT)) {
            static const char *NAMES[5] = {"BREW ISLE", "DOUBLE SHOT", "STORMY CAFE", "LAST CUP", "ROAST ROYALE"};
            int dir = (g.pressed & FB_BTN_RIGHT) ? 1 : -1;
            g.room_name_idx = (g.room_name_idx + dir + 5) % 5;
            copy_str(g.room_name, sizeof(g.room_name), NAMES[g.room_name_idx]);
            publish_server(0);
            g.last_server_ms = now;
            audio_play(SFX_HIT, 0.35f);
        }
        if (g.pressed & FB_BTN_CONFIRM) {
            audio_play(SFX_PICKUP, 0.6f);
            online_start_host_match();
            return;
        }
    } else if (g.pressed & FB_BTN_CONFIRM) {
        copy_str(g.status_msg, sizeof(g.status_msg), "WAITING FOR HOST TO START...");
        g.status_t = 2.0f;
        audio_play(SFX_HIT, 0.3f);
    }
    if (g.pressed & (FB_BTN_BACK | FB_BTN_PAUSE)) {
        audio_play(SFX_HIT, 0.3f);
        online_leave_room();
        g.state = GS_TITLE; g.state_time = 0; g.fade = 1.0f;
    }
}

/* ------------------------------------------------------------------------- */
/* Playing online                                                            */
/* ------------------------------------------------------------------------- */

static void client_start_match(uint32_t seed, uint32_t elapsed_ms, int cx, int cz, int cr, int dps10, int left_ms, int sphase, const char *winner) {
    (void)winner;
    g.online_seed = seed; g.match_seed = seed;
    g.online_elapsed_ms = elapsed_ms;
    g.online_phase = 1; g.online = 1; g.spectating = 0;
    fb_world_prepare_match();
    online_reset_room_players();
    for (int i = 0; i < FB_MAX_PLAYERS; i++) {
        Player *p = &g.players[i];
        if (!p->active) continue;
        const char *id = (i == 0) ? g.self_id : p->net_id;
        fb_spawn_from_seed(seed, id, &p->x, &p->z);
        p->yaw = atan2f(-p->x, -p->z);
        p->rx = p->tx = p->x; p->rz = p->tz = p->z; p->ryaw = p->tyaw = p->yaw;
        p->snap_count = 0; p->hp = 100; p->shield = 0; p->alive = 1; p->score = 0;
        p->ammo = 24; p->reload_t = 0; p->fire_cd = 0; p->wood = 0; p->rarity = 0;
        p->net_seen_ms = now_ms();
    }
    g.storm.cx = (float)cx / 100.0f;
    g.storm.cz = (float)cz / 100.0f;
    g.storm.r = (float)cr / 100.0f;
    if (g.storm.r <= 0.01f) g.storm.r = 55.0f;
    g.storm.dps = (float)dps10 / 10.0f;
    g.storm.left = (float)left_ms / 1000.0f;
    g.storm.phase = sphase;
    g.storm.shrinking = 0;
    g.cam_yaw = g.players[0].yaw; g.cam_elev = 0.24f;
    g.match_time = (float)elapsed_ms / 1000.0f;
    g.result_placement = 0; g.online_phase = 1;
    g.state = GS_PLAYING; g.state_time = 0; g.fade = 1.0f;
    g.last_presence_ms = g.last_server_ms = g.last_game_ms = g.last_snap_ms = 0;
    g.game_last_rx_ms = now_ms();
    publish_presence(1);
    g.last_presence_ms = now_ms();
    fb_set_banner("ONLINE MATCH - LAST BREWER STANDING WINS", fb_hex(0xFFE08A), 3.2f);
    fb_add_feed("ONLINE MATCH - YOU ARE IN", fb_hex(0xFFE08A));
    audio_play(SFX_PICKUP, 0.65f);
}

static void online_local_die(const char *killer_id) {
    Player *me = &g.players[0];
    if (!me->alive) return;
    me->alive = 0; me->hp = 0; me->reload_t = 0; g.spectating = 1;
    if (net_is_ready()) {
        char topic[NET_MAX_TOPIC], suffix[40], payload[96];
        snprintf(suffix, sizeof(suffix), "dead/%s", g.self_id);
        room_topic(topic, sizeof(topic), suffix);
        snprintf(payload, sizeof(payload), "%s|%u", (killer_id && killer_id[0]) ? killer_id : "-", wall_now());
        net_publish(topic, payload, (int)strlen(payload), 1);
        publish_presence(0);
        g.last_presence_ms = now_ms();
    }
    fb_spawn_particles(me->x, 1.0f, me->z, fb_hex(0xFFD166), 22, 3.2f);
    fb_spawn_particles(me->x, 1.2f, me->z, fb_rarity_color(me->rarity), 8, 2.2f);
    if (killer_id && killer_id[0] && strcmp(killer_id, "-") != 0) {
        fb_add_feed("YOU WERE ELIMINATED", fb_hex(0xFF8A76));
        fb_set_banner("ELIMINATED - SPECTATING", fb_hex(0xFF8A76), 2.8f);
    } else {
        fb_add_feed("YOU WERE LOST TO THE STORM", fb_hex(0xC58CFF));
        fb_set_banner("LOST TO THE STORM - SPECTATING", fb_hex(0xC58CFF), 2.8f);
    }
    audio_play(SFX_LOSE, 0.85f);
}

static const char *winner_display_name(const char *winner_id) {
    if (winner_id && strcmp(winner_id, g.self_id) == 0) return g.player_name;
    Player *p = find_remote(winner_id);
    if (p) return p->name;
    return "NO SURVIVORS";
}

static void online_host_finish(const char *winner_id) {
    copy_str(g.winner_id, sizeof(g.winner_id), winner_id ? winner_id : "-");
    g.online_phase = 2;
    if (net_is_ready()) {
        publish_game(2);
        char topic[NET_MAX_TOPIC];
        server_topic(topic, sizeof(topic));
        clear_retained_topic(topic);
    }
    int win = winner_id && winner_id[0] && strcmp(winner_id, g.self_id) == 0;
    g.result_placement = win ? 1 : 2;
    if (win) {
        fb_finish_match(1, "VICTORY ROYALE", "ONLINE WINNER - LAST BREWER STANDING");
    } else {
        char sub[72];
        snprintf(sub, sizeof(sub), "WINNER: %s", winner_display_name(winner_id));
        fb_finish_match(0, "DEFEATED", sub);
    }
}

static void online_client_finish(const char *winner_id) {
    copy_str(g.winner_id, sizeof(g.winner_id), winner_id ? winner_id : "-");
    g.online_phase = 2;
    int win = winner_id && winner_id[0] && strcmp(winner_id, g.self_id) == 0;
    g.result_placement = win ? 1 : (online_alive_count() > 1 ? 3 : 2);
    if (win) {
        fb_finish_match(1, "VICTORY ROYALE", "ONLINE WINNER - LAST BREWER STANDING");
    } else {
        char sub[72];
        snprintf(sub, sizeof(sub), "WINNER: %s", winner_display_name(winner_id));
        fb_finish_match(0, g.players[0].alive ? "DEFEATED" : "ELIMINATED", sub);
    }
}

void online_update_playing(void) {
    net_poll();
    drain_room_messages();
    if (g.state != GS_PLAYING || !g.online) return;
    if (net_state() == NET_CLOSED || net_state() == NET_FAILED) {
        fb_finish_match(0, "CONNECTION LOST", "The relay connection dropped.");
        return;
    }
    uint32_t now = now_ms();
    float dt = g.dt;

    /* Storm damage that took the last hit point is reported here. */
    if (g.players[0].alive && g.players[0].hp <= 0.0f) {
        g.players[0].hp = 0.0f;
        online_local_die("-");
    }

    if (g.is_host && g.online_phase == 1) {
        g.online_elapsed_ms += (uint32_t)(dt * 1000.0f + 0.5f);
        fb_storm_eval(g.online_seed, (float)g.online_elapsed_ms / 1000.0f, &g.storm);
        if (now - g.last_game_ms >= 450u) publish_game(1);
        int alive = online_alive_count();
        if (g.online_elapsed_ms > 2500u && alive <= 1) {
            char wid[24] = "-";
            if (g.players[0].active && g.players[0].alive) {
                copy_str(wid, sizeof(wid), g.self_id);
            } else {
                for (int i = 1; i < FB_MAX_PLAYERS; i++) {
                    if (g.players[i].active && g.players[i].alive) {
                        copy_str(wid, sizeof(wid), g.players[i].net_id);
                        break;
                    }
                }
            }
            online_host_finish(wid);
            return;
        }
    }

    if (!g.is_host && g.online_phase == 1 && g.game_rx_count > 0 && now - g.game_last_rx_ms > 8000u) {
        fb_finish_match(0, "CONNECTION LOST", "The host stopped responding.");
        return;
    }

    /* Smooth remote positions between snapshots. */
    float k = 1.0f - expf(-11.0f * dt);
    for (int i = 1; i < FB_MAX_PLAYERS; i++) {
        Player *p = &g.players[i];
        if (!p->active) continue;
        if (p->snap_count > 0 || g.online_phase == 1) {
            p->rx += (p->tx - p->rx) * k;
            p->rz += (p->tz - p->rz) * k;
            p->ryaw = fb_lerp_angle(p->ryaw, p->tyaw, k);
            p->anim_amt = fb_clampf((float)p->snap_anim_x100 / 100.0f, 0.0f, 1.2f);
            if (p->snap_firing) p->firing_anim = 0.12f;
            else if (p->firing_anim > 0.0f) p->firing_anim -= dt;
            p->anim_phase += dt * 10.0f * fb_clampf(p->anim_amt, 0.0f, 1.0f);
            if (p->hit_flash > 0) p->hit_flash -= dt;
        }
        if (p->net_seen_ms && now - p->net_seen_ms > 13000u) {
            if (p->alive) {
                char line[52]; snprintf(line, sizeof(line), "%s LEFT THE MATCH", p->name);
                fb_add_feed(line, fb_hex(0xAEB6C2));
            }
            p->alive = 0; p->active = 0;
        }
    }

    if (now - g.last_presence_ms >= 1500u) {
        publish_presence(g.players[0].alive ? 1 : 0);
        g.last_presence_ms = now;
    }
    if (g.is_host && now - g.last_server_ms >= 2500u) {
        publish_server(1);
        g.last_server_ms = now;
    }
    if (g.players[0].alive && (g.last_snap_ms == 0 || now - g.last_snap_ms >= 85u)) {
        if (net_is_ready()) {
            char topic[NET_MAX_TOPIC], suffix[40], payload[192];
            Player *me = &g.players[0];
            snprintf(suffix, sizeof(suffix), "s/%s", g.self_id);
            room_topic(topic, sizeof(topic), suffix);
            snprintf(payload, sizeof(payload), "%d|%d|%d|%d|%d|%d|%d|%d|%d|%d",
                     (int)(me->x * 100.0f), (int)(me->z * 100.0f), (int)(me->yaw * 1000.0f),
                     (int)(me->hp + 0.5f), (int)(me->shield + 0.5f), me->alive ? 1 : 0, me->score,
                     (int)(fb_clampf(me->anim_amt, 0.0f, 1.2f) * 100.0f), me->firing_anim > 0.0f ? 1 : 0, g.outfit);
            net_publish(topic, payload, (int)strlen(payload), 0);
        }
        g.last_snap_ms = now;
    }
}

void online_handle_result(void) {
    if (!g.online || g.result_cleanup_done) return;
    net_poll();
    if (g.state_time >= 1.8f) {
        online_leave_room();
        g.result_cleanup_done = 1;
    }
}
