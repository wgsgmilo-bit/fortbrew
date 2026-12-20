/*
 * Fortbrew - portable battle royale homebrew
 * Shared public types. MIT licensed; see LICENSE.
 */
#ifndef FORTBREW_H
#define FORTBREW_H

#include <stdint.h>
#include <stddef.h>

#define FB_VERSION "1.0.0"
#define FB_TITLE "FORTBREW"

/* Default public relay. It speaks MQTT 3.1.1 inside a plain WebSocket. */
#define FB_BROKER_HOST "test.mosquitto.org"
#define FB_BROKER_PORT 8080
#define FB_BROKER_PATH "/mqtt"
#define FB_TOPIC_PREFIX "fortbrew/v1"

/* Button bits shared by every platform. Edge detection happens in the game. */
enum {
    FB_BTN_FIRE     = 1u << 0,
    FB_BTN_BUILD    = 1u << 1,
    FB_BTN_INTERACT = 1u << 2,
    FB_BTN_RELOAD   = 1u << 3,
    FB_BTN_JUMP     = 1u << 4,
    FB_BTN_PAUSE    = 1u << 5,
    FB_BTN_CONFIRM  = 1u << 6,
    FB_BTN_BACK     = 1u << 7,
    FB_BTN_UP       = 1u << 8,
    FB_BTN_DOWN     = 1u << 9,
    FB_BTN_LEFT     = 1u << 10,
    FB_BTN_RIGHT    = 1u << 11
};

typedef enum GameState {
    GS_TITLE = 0, GS_OUTFITS, GS_HELP, GS_CONNECTING, GS_BROWSER, GS_LOBBY, GS_PLAYING, GS_RESULT
} GameState;

typedef struct GameInput {
    float move_x;      /* -1 (left) .. 1 (right) */
    float move_y;      /* -1 (back) .. 1 (forward) */
    float look_x;      /* -1 .. 1; stick or accumulated mouse delta */
    float look_y;      /* -1 .. 1; positive looks up */
    uint32_t buttons;  /* FB_BTN_* bits */
    int pointer_x;     /* optional pointer/touch in framebuffer pixels */
    int pointer_y;
    int pointer_down;
    int pointer_pressed; /* one-frame edge */
} GameInput;

/* Implemented by the shared API layer (src/api.c). */
void fb_init(int width, int height);
void fb_frame(const GameInput *input, float dt);
void fb_audio_mix(int16_t *stereo_out, int frames);

/* Implemented by the game (src/game.c). */
void game_init(void);
void game_update(const GameInput *input, float dt);
void game_render(void);

/* Audio mixer (src/audio.c). */
enum {
    SFX_SHOOT = 0,
    SFX_HIT,
    SFX_PICKUP,
    SFX_FOOTSTEP,
    SFX_WIN,
    SFX_LOSE,
    SFX_ERROR,
    SFX_STORM,
    SFX_COUNT
};

void audio_init(void);
void audio_play(int id, float volume);
void audio_mix(int16_t *stereo_out, int frames);

#endif
