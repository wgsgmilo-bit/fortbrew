/*
 * Native headless harness: drives the real game loop, saves screenshots as PPM
 * and exercises offline + online screens without a window.
 *   gcc ... tests/headless.c src/api.c src/fb.c ... -lm -o /tmp/headless
 *   /tmp/headless shots /tmp/shots
 */
#include "game_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

static GameInput g_in;

static void run_frames(int n, float dt) {
    for (int i = 0; i < n; i++) fb_frame(&g_in, dt);
}

static void run_seconds(float sec) {
    int n = (int)(sec * 60.0f);
    run_frames(n, 1.0f / 60.0f);
}

static void tap(uint32_t btn) {
    g_in.buttons |= btn;
    run_frames(2, 1.0f / 60.0f);
    g_in.buttons &= ~btn;
    run_frames(3, 1.0f / 60.0f);
}

static void save_ppm(const char *dir, const char *name) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) { printf("cannot write %s\n", path); return; }
    fprintf(f, "P6\n%d %d\n255\n", g_fb_w, g_fb_h);
    for (int i = 0; i < g_fb_w * g_fb_h; i++) {
        uint16_t c = g_fb[i];
        int r = ((c >> 11) & 0x1F) * 255 / 31;
        int g = ((c >> 5) & 0x3F) * 255 / 63;
        int b = (c & 0x1F) * 255 / 31;
        unsigned char rgb[3] = {(unsigned char)r, (unsigned char)g, (unsigned char)b};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    printf("wrote %s (state %d)\n", path, (int)g.state);
}

static int wait_for_state(int want, int max_frames) {
    for (int i = 0; i < max_frames; i++) {
        run_frames(1, 1.0f / 60.0f);
        if ((int)g.state == want) return 1;
    }
    return 0;
}

static void back_to_title(void) {
    if (g.state == GS_TITLE) return;
    if (g.state == GS_PLAYING || g.state == GS_RESULT) {
        /* Leave any session cleanly, then render one frame. */
        online_leave_room();
        g.state = GS_TITLE; g.state_time = 0; g.fade = 0; g.online = 0; g.spectating = 0;
        run_frames(2, 1.0f / 60.0f);
        return;
    }
    if (g.online) online_leave_room();
    g.state = GS_TITLE; g.state_time = 0; g.fade = 0;
    run_frames(2, 1.0f / 60.0f);
}

static void select_title(int item) {
    g.title_sel = item;
    run_frames(1, 1.0f / 60.0f);
    tap(FB_BTN_CONFIRM);
}

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "shots";
    const char *dir = argc > 2 ? argv[2] : "/tmp/shots";
    memset(&g_in, 0, sizeof(g_in));

    if (strcmp(mode, "shots") == 0) {
        fb_init(800, 450);
        run_seconds(1.2f);
        save_ppm(dir, "01_title");
        (void)0;

        /* Outfits screen. */
        g.title_sel = 3;
        run_frames(1, 1.0f / 60.0f);
        tap(FB_BTN_CONFIRM);
        run_frames(20, 1.0f / 60.0f);
        save_ppm(dir, "02_outfits_jonesy");
        tap(FB_BTN_RIGHT);
        tap(FB_BTN_RIGHT);
        run_frames(10, 1.0f / 60.0f);
        save_ppm(dir, "03_outfits_ember");
        tap(FB_BTN_LEFT);
        tap(FB_BTN_LEFT);
        tap(FB_BTN_BACK);

        /* Help pages. */
        g.title_sel = 4;
        run_frames(1, 1.0f / 60.0f);
        tap(FB_BTN_CONFIRM);
        run_frames(10, 1.0f / 60.0f);
        save_ppm(dir, "04_help_controls");
        tap(FB_BTN_RIGHT);
        run_frames(6, 1.0f / 60.0f);
        save_ppm(dir, "05_help_tips");
        tap(FB_BTN_BACK);

        /* Offline match. */
        g.title_sel = 0;
        run_frames(1, 1.0f / 60.0f);
        tap(FB_BTN_CONFIRM);
        run_seconds(0.8f);
        save_ppm(dir, "06_match_start");
        g_in.move_y = 1.0f;
        g_in.look_x = 0.22f;
        run_seconds(1.6f);
        g_in.look_x = 0.0f;
        g_in.buttons |= FB_BTN_FIRE;
        run_frames(30, 1.0f / 60.0f);
        g_in.buttons &= ~FB_BTN_FIRE;
        g_in.move_y = 0.0f;
        g.players[0].wood = 36;
        g.players[0].shield = 50;
        tap(FB_BTN_BUILD);
        tap(FB_BTN_INTERACT);
        run_frames(20, 1.0f / 60.0f);
        save_ppm(dir, "07_match_play");

        /* Result screen. */
        g.result_placement = 1;
        fb_finish_match(1, "VICTORY ROYALE", "LAST BREWER STANDING - GG!");
        run_seconds(1.1f);
        save_ppm(dir, "08_result_win");
        back_to_title();

        /* Live server browser through the real relay. */
        g.title_sel = 1;
        run_frames(1, 1.0f / 60.0f);
        tap(FB_BTN_CONFIRM);
        int ok = wait_for_state(GS_BROWSER, 60 * 10);
        printf("browser reached: %d (servers %d, net state %d %s)\n", ok, g.server_count, (int)net_state(), net_error());
        run_seconds(1.0f);
        save_ppm(dir, "09_browser");
        online_leave_room();
        back_to_title();

        /* Host lobby with a couple of injected guests for layout checks. */
        g.title_sel = 2;
        run_frames(1, 1.0f / 60.0f);
        tap(FB_BTN_CONFIRM);
        ok = wait_for_state(GS_LOBBY, 60 * 10);
        printf("lobby reached: %d code %s net %s\n", ok, g.room_code, net_error());
        if (ok) {
            Player *p = &g.players[1];
            memset(p, 0, sizeof(*p)); p->active = 1; p->is_remote = 1; p->alive = 1;
            snprintf(p->name, sizeof(p->name), "MOSSY-MIKE"); p->style = 1;
            p = &g.players[2];
            memset(p, 0, sizeof(*p)); p->active = 1; p->is_remote = 1; p->alive = 1;
            snprintf(p->name, sizeof(p->name), "FROSTY-FINN"); p->style = 3;
            run_seconds(0.6f);
            save_ppm(dir, "10_lobby");
            online_leave_room();
        }
        return 0;
    }

    if (strcmp(mode, "offline_sim") == 0) {
        /* Long autopilot run to check the offline loop never crashes. */
        fb_init(400, 240);
        g.title_sel = 0;
        run_frames(2, 1.0f / 60.0f);
        tap(FB_BTN_CONFIRM);
        uint32_t rng = 12345;
        for (int i = 0; i < 60 * 75 && (g.state == GS_PLAYING); i++) {
            rng = rng * 1664525u + 1013904223u;
            g_in.move_y = 1.0f;
            g_in.move_x = ((rng >> 16) & 1) ? 0.4f : -0.4f;
            g_in.look_x = ((rng >> 20) & 0xFF) / 255.0f - 0.5f;
            g_in.buttons = FB_BTN_FIRE;
            if ((i % 45) == 0) g_in.buttons |= FB_BTN_INTERACT;
            if ((i % 180) == 0) g_in.buttons |= FB_BTN_BUILD;
            if ((i % 90) == 0) g_in.buttons |= FB_BTN_JUMP;
            fb_frame(&g_in, 1.0f / 60.0f);
        }
        printf("offline_sim end: state=%d hp=%.1f kills=%d time=%.1f alive_bots=%d title=%s\n",
               (int)g.state, g.players[0].hp, g.players[0].score, g.match_time,
               (int)(0), g.result_title);
        int alive = 0;
        for (int i = 0; i < g.player_count && i < FB_MAX_PLAYERS; i++) if (g.players[i].active && g.players[i].alive) alive++;
        printf("alive=%d result_sub=%s\n", alive, g.result_sub);
        return 0;
    }

    if (strcmp(mode, "join") == 0 || strcmp(mode, "host") == 0) {
        /* Real-time relay session for cross-platform online checks.
         * join <CODE> [seconds]  or  host [seconds] (starts the match after 4 s). */
        int is_host_mode = strcmp(mode, "host") == 0;
        const char *code = is_host_mode ? NULL : (argc > 2 ? argv[2] : "");
        float dur = argc > (is_host_mode ? 2 : 3) ? (float)atof(argv[is_host_mode ? 2 : 3]) : 22.0f;
        fb_init(400, 240);
        online_start_connect(is_host_mode ? CP_HOST : CP_JOIN, code);
        int last_print = -2;
        int started = 0;
        int confirm_frames = 0;
        float start_t = 0.0f;
        for (int frame = 0; frame < (int)(dur * 60.0f); frame++) {
            float sim_t = (float)frame / 60.0f;
            if (g.state == GS_PLAYING) {
                if (!started) { started = 1; start_t = sim_t; }
                g_in.move_y = 1.0f;
                g_in.look_x = 0.6f;
                g_in.look_y = 0.0f;
                g_in.buttons = FB_BTN_FIRE;
                if (((int)((sim_t - start_t) * 60.0f) % 50) == 0) g_in.buttons |= FB_BTN_JUMP;
            }
            if (g.state != GS_PLAYING) { g_in.move_y = 0.0f; g_in.look_x = 0.0f; g_in.buttons = 0; }
            if (is_host_mode && g.state == GS_LOBBY && sim_t > 4.0f && confirm_frames == 0) confirm_frames = 4;
            if (is_host_mode && confirm_frames > 0) { g_in.buttons |= FB_BTN_CONFIRM; confirm_frames--; }
            fb_frame(&g_in, 1.0f / 60.0f);
            int sec = (int)sim_t;
            if (sec != last_print && (sec >= 2)) {
                last_print = sec;
                int alive = 0, rem = 0; float rx = 0, rz = 0;
                for (int i = 0; i < FB_MAX_PLAYERS; i++) if (g.players[i].active && g.players[i].alive) alive++;
                Player *r0 = NULL;
                for (int i = 1; i < FB_MAX_PLAYERS; i++) if (g.players[i].active) { rem++; if (!r0) r0 = &g.players[i]; }
                if (r0) { rx = r0->is_remote ? r0->rx : r0->x; rz = r0->is_remote ? r0->rz : r0->z; }
                printf("t=%d state=%d phase=%d code=%s x=%.2f z=%.2f hp=%.0f alive=%d remotes=%d r0=(%.2f,%.2f) score=%d\n",
                       sec, (int)g.state, g.online_phase, g.room_code, g.players[0].x, g.players[0].z, g.players[0].hp,
                       alive, rem, rx, rz, g.players[0].score);
                fflush(stdout);
            }
            struct timespec ts = {0, 16666667L};
            nanosleep(&ts, NULL);
        }
        printf("done state=%d title=%s sub=%s\n", (int)g.state, g.result_title, g.result_sub);
        return 0;
    }

    if (strcmp(mode, "audio") == 0) {
        fb_init(400, 240);
        int16_t buf[2 * 512];
        audio_play(SFX_SHOOT, 1.0f); audio_play(SFX_HIT, 0.8f); audio_play(SFX_PICKUP, 0.8f);
        int peak = 0;
        for (int k = 0; k < 20; k++) {
            memset(buf, 0, sizeof(buf));
            fb_audio_mix(buf, 512);
            for (int i = 0; i < 1024; i++) { int v = buf[i] < 0 ? -buf[i] : buf[i]; if (v > peak) peak = v; }
        }
        printf("audio peak=%d\n", peak);
        return 0;
    }

    printf("usage: headless shots <dir> | offline_sim | audio\n");
    return 1;
}
