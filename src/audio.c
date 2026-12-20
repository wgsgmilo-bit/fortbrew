#include "fortbrew.h"
#include "generated_audio.h"
#include <string.h>

#define VOICES 12

typedef struct Voice {
    const int16_t *samples;
    int length;
    int pos_q16;
    float volume;
    int active;
} Voice;

static Voice g_voices[VOICES];
static unsigned int g_rng = 0x13579BDFu;

static unsigned int rng_next(void) {
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return g_rng;
}

void audio_init(void) {
    memset(g_voices, 0, sizeof(g_voices));
}

void audio_play(int id, float volume) {
    if (id < 0 || id >= SFX_COUNT || volume <= 0.001f) return;
    const AudioAsset *a = &AUDIO_ASSETS[id];
    if (!a->samples || a->length <= 0) return;
    /* Pick a free voice, or steal the one nearest its end. */
    int chosen = -1;
    int best_left = 0x7FFFFFFF;
    for (int i = 0; i < VOICES; i++) {
        if (!g_voices[i].active) { chosen = i; break; }
        int left = g_voices[i].length - (g_voices[i].pos_q16 >> 16);
        if (left < best_left) { best_left = left; chosen = i; }
    }
    if (chosen < 0) chosen = 0;
    Voice *v = &g_voices[chosen];
    v->samples = a->samples;
    v->length = a->length;
    v->pos_q16 = 0;
    if (volume > 1.0f) volume = 1.0f;
    v->volume = volume;
    v->active = 1;
}

void audio_mix(int16_t *stereo_out, int frames) {
    memset(stereo_out, 0, (size_t)frames * 2 * sizeof(int16_t));
    for (int v = 0; v < VOICES; v++) {
        Voice *vc = &g_voices[v];
        if (!vc->active) continue;
        int pos = vc->pos_q16;
        for (int i = 0; i < frames; i++) {
            int idx = pos >> 16;
            if (idx >= vc->length) { vc->active = 0; break; }
            int sample = (int)(vc->samples[idx] * vc->volume);
            int l = stereo_out[i * 2] + sample;
            int r = stereo_out[i * 2 + 1] + sample;
            if (l > 32767) l = 32767; else if (l < -32768) l = -32768;
            if (r > 32767) r = 32767; else if (r < -32768) r = -32768;
            stereo_out[i * 2] = (int16_t)l;
            stereo_out[i * 2 + 1] = (int16_t)r;
            pos += 65536;
        }
        vc->pos_q16 = pos;
    }
    (void)rng_next;
}
