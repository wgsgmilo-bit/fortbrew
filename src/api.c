/*
 * Fortbrew - shared API entry points used by every platform front end.
 */
#include "fortbrew.h"
#include "fb.h"
#include "game_internal.h"
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <ctype.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#define FB_EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define FB_EXPORT
#endif

static GameInput g_web_input;

void fb_init(int width, int height) {
    if (width < 160) width = 160;
    if (width > FB_MAX_W) width = FB_MAX_W;
    if (height < 90) height = 90;
    if (height > FB_MAX_H) height = FB_MAX_H;
    uint32_t salt = (uint32_t)time(NULL) ^ (uint32_t)clock() * 2654435761u ^ (uint32_t)(uintptr_t)&g_web_input;
    fb_set_net_salt(salt);
    fb_init_surface(width, height);
    game_init();
}

void fb_frame(const GameInput *input, float dt) {
    GameInput empty;
    if (!input) {
        memset(&empty, 0, sizeof(empty));
        input = &empty;
    }
    game_update(input, dt);
    game_render();
}

void fb_audio_mix(int16_t *stereo_out, int frames) {
    audio_mix(stereo_out, frames);
}

/* ------------------------------------------------------------------------- */
/* WebAssembly exports (ignored by native builds)                            */
/* ------------------------------------------------------------------------- */

FB_EXPORT void fb_web_init(int w, int h) {
    memset(&g_web_input, 0, sizeof(g_web_input));
    fb_init(w, h);
}

FB_EXPORT void fb_web_set_input(float move_x, float move_y, float look_x, float look_y,
                                unsigned int buttons, int pointer_x, int pointer_y,
                                int pointer_down, int pointer_pressed) {
    g_web_input.move_x = move_x;
    g_web_input.move_y = move_y;
    g_web_input.look_x = look_x;
    g_web_input.look_y = look_y;
    g_web_input.buttons = buttons;
    g_web_input.pointer_x = pointer_x;
    g_web_input.pointer_y = pointer_y;
    g_web_input.pointer_down = pointer_down;
    g_web_input.pointer_pressed = pointer_pressed;
}

FB_EXPORT void fb_web_tick(float dt) {
    fb_frame(&g_web_input, dt);
    /* Look deltas and the pointer edge are consumed once per frame. */
    g_web_input.look_x = 0.0f;
    g_web_input.look_y = 0.0f;
    g_web_input.pointer_pressed = 0;
}

FB_EXPORT unsigned short *fb_web_framebuffer(void) { return g_fb; }
FB_EXPORT int fb_web_width(void) { return g_fb_w; }
FB_EXPORT int fb_web_height(void) { return g_fb_h; }
FB_EXPORT void fb_web_audio(int16_t *stereo_out, int frames) { audio_mix(stereo_out, frames); }

#ifdef __EMSCRIPTEN__
static uint8_t g_web_rgba[FB_MAX_W * FB_MAX_H * 4];
static int16_t g_web_audio_scratch[2048 * 2];

FB_EXPORT void fb_web_render_rgba(void) { fb_convert_rgba(g_web_rgba); }
FB_EXPORT unsigned char *fb_web_rgba_buffer(void) { return g_web_rgba; }
FB_EXPORT short *fb_web_audio_buffer(void) { return g_web_audio_scratch; }
FB_EXPORT void fb_web_audio_mix(int frames) {
    if (frames < 0) frames = 0;
    if (frames > 2048) frames = 2048;
    audio_mix(g_web_audio_scratch, frames);
}

int main(void) { return 0; }
#endif
FB_EXPORT int fb_web_state(void) { return (int)g.state; }
FB_EXPORT int fb_web_room_code(char *out, int cap) {
    if (!out || cap <= 0) return 0;
    out[0] = 0;
    if (g.state == GS_LOBBY) snprintf(out, (size_t)cap, "%s", g.room_code);
    return g.state == GS_LOBBY ? 1 : 0;
}

FB_EXPORT const char *fb_web_room_code_str(void) {
    return (g.state == GS_LOBBY) ? g.room_code : "";
}
FB_EXPORT int fb_web_server_count(void) { return g.server_count; }
FB_EXPORT const char *fb_web_server_code(int idx) {
    return (idx >= 0 && idx < g.server_count) ? g.servers[idx].code : "";
}

#ifdef __EMSCRIPTEN__
static float g_web_debug_info[16];
FB_EXPORT float *fb_web_debug_info(void) {
    int alive = 0, remotes = 0;
    for (int i = 0; i < FB_MAX_PLAYERS; i++) {
        Player *p = &g.players[i];
        if (!p->active) continue;
        if (p->alive) alive++;
        if (i > 0) remotes++;
    }
    Player *r0 = NULL;
    for (int i = 1; i < FB_MAX_PLAYERS; i++) {
        if (g.players[i].active) { r0 = &g.players[i]; break; }
    }
    g_web_debug_info[0] = (float)g.state;
    g_web_debug_info[1] = (float)g.online_phase;
    g_web_debug_info[2] = g.players[0].x;
    g_web_debug_info[3] = g.players[0].z;
    g_web_debug_info[4] = g.players[0].hp;
    g_web_debug_info[5] = (float)alive;
    g_web_debug_info[6] = (float)remotes;
    g_web_debug_info[7] = r0 ? r0->rx : 0.0f;
    g_web_debug_info[8] = r0 ? r0->rz : 0.0f;
    g_web_debug_info[9] = r0 ? r0->hp : 0.0f;
    g_web_debug_info[10] = (float)g.players[0].score;
    g_web_debug_info[11] = (float)g.online_elapsed_ms;
    g_web_debug_info[12] = g.storm.r;
    g_web_debug_info[13] = (float)g.players[0].alive;
    g_web_debug_info[14] = (float)g.players[0].shield;
    g_web_debug_info[15] = (float)remotes;
    return g_web_debug_info;
}
#endif

FB_EXPORT int fb_web_join_code(const char *code) {
    if (!code) return -1;
    if (g.state != GS_TITLE && g.state != GS_BROWSER) return -1;
    char clean[8];
    int n = 0;
    while (*code && n < 4) {
        unsigned char c = (unsigned char)*code++;
        if (!isalnum(c)) continue;
        if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A');
        clean[n++] = (char)c;
    }
    if (n != 4) return -1;
    clean[4] = 0;
    online_start_connect(CP_JOIN, clean);
    return 0;
}
