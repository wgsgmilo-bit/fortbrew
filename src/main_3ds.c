/*
 * Fortbrew - Nintendo 3DS front end (libctru).
 * Top screen: BGR8 software framebuffer. Bottom screen: control legend.
 * Audio: NDSP stereo streaming on channel 0. Network: SOC service + BSD sockets.
 */
#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <malloc.h>
#include <math.h>
#include "fortbrew.h"
#include "fb.h"

#define SCREEN_W 400
#define SCREEN_H 240
#define AUDIO_FRAMES 1024

static u32 *soc_buf = NULL;
static int audio_ok = 0;
static ndspWaveBuf wave[2];
static int16_t *audio_mem[2];

static void audio_start(void) {
    if (R_FAILED(ndspInit())) return;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
    ndspChnSetRate(0, 22050.0f);
    ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
    float mix[12];
    memset(mix, 0, sizeof(mix));
    mix[0] = 1.0f;
    mix[1] = 1.0f;
    ndspChnSetMix(0, mix);
    memset(wave, 0, sizeof(wave));
    for (int i = 0; i < 2; i++) {
        audio_mem[i] = (int16_t *)linearAlloc(AUDIO_FRAMES * 2 * sizeof(int16_t));
        if (!audio_mem[i]) { ndspExit(); return; }
        memset(audio_mem[i], 0, AUDIO_FRAMES * 2 * sizeof(int16_t));
        DSP_FlushDataCache(audio_mem[i], AUDIO_FRAMES * 2 * sizeof(int16_t));
        wave[i].data_vaddr = audio_mem[i];
        wave[i].nsamples = AUDIO_FRAMES;
    }
    ndspChnWaveBufAdd(0, &wave[0]);
    ndspChnWaveBufAdd(0, &wave[1]);
    audio_ok = 1;
}

static void audio_pump(void) {
    if (!audio_ok) return;
    for (int i = 0; i < 2; i++) {
        if (wave[i].status == NDSP_WBUF_DONE) {
            int16_t *buf = (int16_t *)wave[i].data_vaddr;
            fb_audio_mix(buf, AUDIO_FRAMES);
            DSP_FlushDataCache(buf, AUDIO_FRAMES * 2 * sizeof(int16_t));
            wave[i].nsamples = AUDIO_FRAMES;
            ndspChnWaveBufAdd(0, &wave[i]);
        }
    }
}

static void audio_stop(void) {
    if (!audio_ok) return;
    ndspChnReset(0);
    ndspExit();
    for (int i = 0; i < 2; i++) linearFree(audio_mem[i]);
    audio_ok = 0;
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void blit_top_screen(void) {
    /* The 3DS top framebuffer is transposed: offset = ((239 - y) + x * 240) * 3, bytes B,G,R. */
    u8 *fb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
    for (int x = 0; x < SCREEN_W; x++) {
        u8 *col = fb + (size_t)x * SCREEN_H * 3;
        for (int y = 0; y < SCREEN_H; y++) {
            u16 c = g_fb[y * SCREEN_W + x];
            int r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
            u8 *px = col + (size_t)(SCREEN_H - 1 - y) * 3;
            px[0] = (u8)((b << 3) | (b >> 2));
            px[1] = (u8)((g << 2) | (g >> 4));
            px[2] = (u8)((r << 3) | (r >> 2));
        }
    }
}

static void print_bottom_legend(void) {
    printf("\x1b[2J");
    printf("  FORTBREW v" FB_VERSION "  -  3DS\n\n");
    printf("  CIRCLE PAD .... MOVE\n");
    printf("  C-STICK / TOUCH DRAG ... LOOK\n");
    printf("  R or ZR ........ SHOOT\n");
    printf("  L or ZL ........ BUILD WALL\n");
    printf("  Y .............. INTERACT\n");
    printf("  X or B ......... RELOAD\n");
    printf("  A .............. JUMP / CONFIRM\n");
    printf("  B .............. BACK\n");
    printf("  START .......... PAUSE / LEAVE\n\n");
    printf("  ONLINE RELAY\n  test.mosquitto.org:8080\n");
    printf("  Find Rooms lists live lobbies.\n");
    printf("  Host Room shows a 4-letter code.\n");
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;

    gfxInitDefault();
    gfxSetDoubleBuffering(GFX_TOP, true);
    gfxSetDoubleBuffering(GFX_BOTTOM, false);
    consoleInit(GFX_BOTTOM, NULL);
    print_bottom_legend();

    /* SOC service needs a page-aligned work buffer before any socket call. */
    soc_buf = (u32 *)memalign(0x1000, 1024 * 1024);
    if (soc_buf) {
        if (R_FAILED(socInit(soc_buf, 1024 * 1024))) {
            free(soc_buf);
            soc_buf = NULL;
        }
    }

    audio_start();
    fb_init(SCREEN_W, SCREEN_H);

    u64 last = osGetTime();
    s64 hz = osGetTimeRef().sysclock_hz;
    if (hz < 1000000) hz = SYSCLOCK_ARM11;

    GameInput in;
    memset(&in, 0, sizeof(in));
    int have_touch = 0;
    touchPosition last_touch = {0, 0};

    while (aptMainLoop()) {
        hidScanInput();
        u32 k = hidKeysHeld();

        memset(&in, 0, sizeof(in));
        if (k & KEY_A) in.buttons |= FB_BTN_CONFIRM | FB_BTN_JUMP;
        if (k & KEY_B) in.buttons |= FB_BTN_BACK;
        if (k & KEY_X) in.buttons |= FB_BTN_RELOAD;
        if (k & KEY_Y) in.buttons |= FB_BTN_INTERACT;
        if (k & (KEY_L | KEY_ZL)) in.buttons |= FB_BTN_BUILD;
        if (k & (KEY_R | KEY_ZR)) in.buttons |= FB_BTN_FIRE;
        if (k & KEY_DUP) in.buttons |= FB_BTN_UP;
        if (k & KEY_DDOWN) in.buttons |= FB_BTN_DOWN;
        if (k & KEY_DLEFT) in.buttons |= FB_BTN_LEFT;
        if (k & KEY_DRIGHT) in.buttons |= FB_BTN_RIGHT;
        if (k & KEY_START) in.buttons |= FB_BTN_PAUSE;

        circlePosition pad;
        hidCircleRead(&pad);
        float mx = clampf((float)pad.dx / 156.0f, -1.0f, 1.0f);
        float my = clampf((float)pad.dy / 156.0f, -1.0f, 1.0f);
        if (fabsf(mx) < 0.16f) mx = 0.0f;
        if (fabsf(my) < 0.16f) my = 0.0f;
        in.move_x = mx;
        in.move_y = my;

        /* New 3DS C-stick buttons act as a digital look stick. */
        float lx = 0.0f, ly = 0.0f;
        if (k & KEY_CSTICK_RIGHT) lx += 0.85f;
        if (k & KEY_CSTICK_LEFT) lx -= 0.85f;
        if (k & KEY_CSTICK_UP) ly += 0.85f;
        if (k & KEY_CSTICK_DOWN) ly -= 0.85f;

        /* Touch drag anywhere on the bottom screen also turns the camera. */
        touchPosition touch;
        hidTouchRead(&touch);
        int touching = (touch.px != 0 || touch.py != 0);
        if (touching) {
            if (have_touch) {
                lx += (float)((int)touch.px - (int)last_touch.px) * 0.022f;
                ly -= (float)((int)touch.py - (int)last_touch.py) * 0.022f;
            }
            last_touch = touch;
            have_touch = 1;
        } else {
            have_touch = 0;
        }
        in.look_x = clampf(lx, -1.5f, 1.5f);
        in.look_y = clampf(ly, -1.5f, 1.5f);

        u64 now = osGetTime();
        float dt = (float)((double)(now - last) / (double)hz);
        last = now;
        if (dt <= 0.0f || dt > 0.1f) dt = 1.0f / 60.0f;

        fb_frame(&in, dt);
        blit_top_screen();
        audio_pump();

        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
    }

    audio_stop();
    if (soc_buf) {
        socExit();
        free(soc_buf);
    }
    gfxExit();
    return 0;
}
