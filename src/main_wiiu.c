/*
 * Fortbrew - Wii U front end (wut + SDL2).
 * Uses the static Wii U SDL2 port: GX2-backed renderer, SDL audio callback,
 * Wii U GamePad as joystick 0 (A=0, B=1, X=2, Y=3, L=6, R=7, ZL=8, ZR=9,
 * PLUS=10, MINUS=11, D-pad=12..15, left axes 0/1, right axes 2/3).
 * Network: nn::ac connect + nsysnet socket library + BSD sockets.
 */
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <nn/ac.h>
#include <nsysnet/_socket.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "fortbrew.h"
#include "fb.h"

#define WIIU_W 854
#define WIIU_H 480

static SDL_AudioDeviceID g_audio = 0;

static void sdl_audio_cb(void *userdata, Uint8 *stream, int len) {
    (void)userdata;
    int frames = len / 4;
    if (frames > 0) fb_audio_mix((int16_t *)stream, frames);
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void read_gamepad(SDL_Joystick *pad, GameInput *in) {
    memset(in, 0, sizeof(*in));
    if (!pad) return;
    if (SDL_JoystickGetButton(pad, 0)) in->buttons |= FB_BTN_CONFIRM | FB_BTN_JUMP; /* A */
    if (SDL_JoystickGetButton(pad, 1)) in->buttons |= FB_BTN_BACK;                 /* B */
    if (SDL_JoystickGetButton(pad, 2)) in->buttons |= FB_BTN_RELOAD;               /* X */
    if (SDL_JoystickGetButton(pad, 3)) in->buttons |= FB_BTN_INTERACT;             /* Y */
    if (SDL_JoystickGetButton(pad, 6) || SDL_JoystickGetButton(pad, 8)) in->buttons |= FB_BTN_BUILD;  /* L / ZL */
    if (SDL_JoystickGetButton(pad, 7) || SDL_JoystickGetButton(pad, 9)) in->buttons |= FB_BTN_FIRE;   /* R / ZR */
    if (SDL_JoystickGetButton(pad, 10)) in->buttons |= FB_BTN_PAUSE;               /* PLUS */
    if (SDL_JoystickGetButton(pad, 11)) in->buttons |= FB_BTN_BACK;                /* MINUS */
    if (SDL_JoystickGetButton(pad, 12)) in->buttons |= FB_BTN_UP;
    if (SDL_JoystickGetButton(pad, 13)) in->buttons |= FB_BTN_DOWN;
    if (SDL_JoystickGetButton(pad, 14)) in->buttons |= FB_BTN_LEFT;
    if (SDL_JoystickGetButton(pad, 15)) in->buttons |= FB_BTN_RIGHT;

    float lx = (float)SDL_JoystickGetAxis(pad, 0) / 32767.0f;
    float ly = (float)SDL_JoystickGetAxis(pad, 1) / 32767.0f;
    float rx = (float)SDL_JoystickGetAxis(pad, 2) / 32767.0f;
    float ry = (float)SDL_JoystickGetAxis(pad, 3) / 32767.0f;
    if (fabsf(lx) < 0.18f) lx = 0.0f;
    if (fabsf(ly) < 0.18f) ly = 0.0f;
    if (fabsf(rx) < 0.18f) rx = 0.0f;
    if (fabsf(ry) < 0.18f) ry = 0.0f;
    in->move_x = clampf(lx, -1.0f, 1.0f);
    in->move_y = clampf(-ly, -1.0f, 1.0f);
    in->look_x = clampf(rx * 1.15f, -1.0f, 1.0f);
    in->look_y = clampf(-ry * 1.15f, -1.0f, 1.0f);
}

static void keyboard_extra(SDL_Joystick *pad, GameInput *in) {
    /* USB keyboard convenience on top of the GamePad. */
    int nkeys = 0;
    const Uint8 *keys = SDL_GetKeyboardState(&nkeys);
    (void)nkeys;
    if (!keys) return;
    float kx = (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT] ? 1.0f : 0.0f);
    float ky = (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN] ? 1.0f : 0.0f);
    if (kx != 0.0f) in->move_x = kx;
    if (ky != 0.0f) in->move_y = ky;
    if (keys[SDL_SCANCODE_UP]) in->buttons |= FB_BTN_UP;
    if (keys[SDL_SCANCODE_DOWN]) in->buttons |= FB_BTN_DOWN;
    if (keys[SDL_SCANCODE_LEFT]) in->buttons |= FB_BTN_LEFT;
    if (keys[SDL_SCANCODE_RIGHT]) in->buttons |= FB_BTN_RIGHT;
    if (keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_KP_ENTER]) in->buttons |= FB_BTN_CONFIRM;
    if (keys[SDL_SCANCODE_ESCAPE] || keys[SDL_SCANCODE_BACKSPACE]) in->buttons |= FB_BTN_BACK;
    if (keys[SDL_SCANCODE_SPACE]) in->buttons |= FB_BTN_JUMP;
    if (keys[SDL_SCANCODE_Q]) in->buttons |= FB_BTN_BUILD;
    if (keys[SDL_SCANCODE_E]) in->buttons |= FB_BTN_INTERACT;
    if (keys[SDL_SCANCODE_R]) in->buttons |= FB_BTN_RELOAD;
    if (keys[SDL_SCANCODE_F]) in->buttons |= FB_BTN_FIRE;
    (void)pad;
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;

    ACInitialize();
    ACConnect();
    socket_lib_init();

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK) != 0) {
        socket_lib_finish();
        ACFinalize();
        return 0;
    }

    SDL_Window *win = SDL_CreateWindow("Fortbrew", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       WIIU_W, WIIU_H, SDL_WINDOW_FULLSCREEN);
    if (!win) win = SDL_CreateWindow("Fortbrew", 0, 0, WIIU_W, WIIU_H, 0);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (win && !ren) ren = SDL_CreateRenderer(win, -1, 0);
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, WIIU_W, WIIU_H) : NULL;

    SDL_AudioSpec want, have;
    memset(&want, 0, sizeof(want));
    memset(&have, 0, sizeof(have));
    want.freq = 22050;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = sdl_audio_cb;
    g_audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (g_audio) SDL_PauseAudioDevice(g_audio, 0);

    SDL_Joystick *pad = NULL;
    if (SDL_NumJoysticks() > 0) pad = SDL_JoystickOpen(0);
    SDL_EventState(SDL_SYSWMEVENT, SDL_IGNORE);

    fb_init(WIIU_W, WIIU_H);

    GameInput in;
    memset(&in, 0, sizeof(in));
    Uint64 last = SDL_GetPerformanceCounter();
    Uint64 freq = SDL_GetPerformanceFrequency();
    if (freq == 0) freq = 1000000;
    int running = 1;

    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = 0;
            else if (ev.type == SDL_JOYDEVICEADDED && !pad) pad = SDL_JoystickOpen(ev.jdevice.which);
            else if (ev.type == SDL_JOYDEVICEREMOVED && pad) {
                SDL_JoystickClose(pad); pad = NULL;
            }
        }
        read_gamepad(pad, &in);
        keyboard_extra(pad, &in);
        Uint64 now = SDL_GetPerformanceCounter();
        float dt = (float)((double)(now - last) / (double)freq);
        last = now;
        if (dt <= 0.0f || dt > 0.1f) dt = 1.0f / 60.0f;

        if (g_audio) SDL_LockAudioDevice(g_audio);
        fb_frame(&in, dt);
        if (g_audio) SDL_UnlockAudioDevice(g_audio);

        if (ren && tex) {
            SDL_UpdateTexture(tex, NULL, g_fb, WIIU_W * (int)sizeof(uint16_t));
            SDL_SetRenderDrawColor(ren, 6, 14, 24, 255);
            SDL_RenderClear(ren);
            SDL_RenderCopy(ren, tex, NULL, NULL);
            SDL_RenderPresent(ren);
        } else {
            SDL_Delay(16);
        }
    }

    if (pad) SDL_JoystickClose(pad);
    if (g_audio) SDL_CloseAudioDevice(g_audio);
    if (tex) SDL_DestroyTexture(tex);
    if (ren) SDL_DestroyRenderer(ren);
    if (win) SDL_DestroyWindow(win);
    SDL_Quit();
    socket_lib_finish();
    ACFinalize();
    return 0;
}
