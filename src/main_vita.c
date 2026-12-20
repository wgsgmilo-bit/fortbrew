/*
 * Fortbrew - PS Vita front end (VitaSDK + SDL2).
 * Renders the shared 960x544 RGB565 framebuffer through an SDL streaming texture.
 * Network uses the Vita net module and newlib BSD sockets.
 */
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <psp2/sysmodule.h>
#include <psp2/net/net.h>
#include <psp2/kernel/processmgr.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "fortbrew.h"
#include "fb.h"

#define VITA_W 960
#define VITA_H 544

static unsigned char g_net_mem[512 * 1024] __attribute__((aligned(0x1000)));
static SDL_AudioDeviceID g_audio = 0;

static void sdl_audio_cb(void *userdata, Uint8 *stream, int len) {
    (void)userdata;
    int frames = len / 4;
    if (frames > 0) fb_audio_mix((int16_t *)stream, frames);
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void read_pad(SDL_GameController *pad, GameInput *in) {
    memset(in, 0, sizeof(*in));
    if (!pad) return;
    if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_A)) in->buttons |= FB_BTN_CONFIRM | FB_BTN_JUMP;
    if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_B)) in->buttons |= FB_BTN_BACK;
    if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_X)) in->buttons |= FB_BTN_RELOAD;
    if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_Y)) in->buttons |= FB_BTN_INTERACT;
    if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) in->buttons |= FB_BTN_BUILD;
    if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) in->buttons |= FB_BTN_FIRE;
    if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP)) in->buttons |= FB_BTN_UP;
    if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) in->buttons |= FB_BTN_DOWN;
    if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) in->buttons |= FB_BTN_LEFT;
    if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) in->buttons |= FB_BTN_RIGHT;
    if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_START)) in->buttons |= FB_BTN_PAUSE;
    if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_BACK)) in->buttons |= FB_BTN_BACK;

    float lx = (float)SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f;
    float ly = (float)SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f;
    float rx = (float)SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX) / 32767.0f;
    float ry = (float)SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTY) / 32767.0f;
    if (fabsf(lx) < 0.18f) lx = 0.0f;
    if (fabsf(ly) < 0.18f) ly = 0.0f;
    if (fabsf(rx) < 0.18f) rx = 0.0f;
    if (fabsf(ry) < 0.18f) ry = 0.0f;
    in->move_x = clampf(lx, -1.0f, 1.0f);
    in->move_y = clampf(-ly, -1.0f, 1.0f);
    in->look_x = clampf(rx * 1.15f, -1.0f, 1.0f);
    in->look_y = clampf(-ry * 1.15f, -1.0f, 1.0f);
}

int main(int argc, char *argv[]) {
    (void)argc; (void)argv;

    sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
    SceNetInitParam net_param;
    net_param.memory = g_net_mem;
    net_param.size = sizeof(g_net_mem);
    net_param.flags = 0;
    sceNetInit(&net_param);

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
        sceNetTerm();
        sceSysmoduleUnloadModule(SCE_SYSMODULE_NET);
        sceKernelExitProcess(0);
        return 0;
    }

    SDL_Window *win = SDL_CreateWindow("Fortbrew", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       VITA_W, VITA_H, SDL_WINDOW_FULLSCREEN);
    if (!win) win = SDL_CreateWindow("Fortbrew", 0, 0, VITA_W, VITA_H, 0);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (win && !ren) ren = SDL_CreateRenderer(win, -1, 0);
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, VITA_W, VITA_H) : NULL;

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

    SDL_GameController *pad = NULL;
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (SDL_IsGameController(i)) { pad = SDL_GameControllerOpen(i); if (pad) break; }
    }
    if (!pad && SDL_NumJoysticks() > 0) {
        /* Some builds expose the pad as a raw joystick; the game controller mapping is preferred. */
        pad = SDL_GameControllerOpen(0);
    }

    fb_init(VITA_W, VITA_H);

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
            else if (ev.type == SDL_CONTROLLERDEVICEADDED && !pad) pad = SDL_GameControllerOpen(ev.cdevice.which);
            else if (ev.type == SDL_CONTROLLERDEVICEREMOVED && pad) {
                SDL_GameControllerClose(pad); pad = NULL;
            }
        }
        read_pad(pad, &in);
        Uint64 now = SDL_GetPerformanceCounter();
        float dt = (float)((double)(now - last) / (double)freq);
        last = now;
        if (dt <= 0.0f || dt > 0.1f) dt = 1.0f / 60.0f;

        if (g_audio) SDL_LockAudioDevice(g_audio);
        fb_frame(&in, dt);
        if (g_audio) SDL_UnlockAudioDevice(g_audio);

        if (ren && tex) {
            SDL_UpdateTexture(tex, NULL, g_fb, VITA_W * (int)sizeof(uint16_t));
            SDL_SetRenderDrawColor(ren, 6, 14, 24, 255);
            SDL_RenderClear(ren);
            SDL_RenderCopy(ren, tex, NULL, NULL);
            SDL_RenderPresent(ren);
        } else {
            SDL_Delay(16);
        }
    }

    if (pad) SDL_GameControllerClose(pad);
    if (g_audio) SDL_CloseAudioDevice(g_audio);
    if (tex) SDL_DestroyTexture(tex);
    if (ren) SDL_DestroyRenderer(ren);
    if (win) SDL_DestroyWindow(win);
    SDL_Quit();
    sceNetTerm();
    sceSysmoduleUnloadModule(SCE_SYSMODULE_NET);
    sceKernelExitProcess(0);
    return 0;
}
