#include "hero.h"
#include "fb.h"
#include <math.h>

/* All outfits use the same model. Only these palettes change. */
const HeroStyle HERO_STYLE_TABLE[HERO_STYLES] = {
    /* name      skin      hair      shirt     pants     accent    pack      shoe      gear */
    {"JONESY", FB_HEX_CONST(0xE9B88B), FB_HEX_CONST(0xF2CE5B), FB_HEX_CONST(0x2F7FB5), FB_HEX_CONST(0x8F7D58), FB_HEX_CONST(0xFF7B3C), FB_HEX_CONST(0x3D4B5E), FB_HEX_CONST(0x2C2E36), FB_HEX_CONST(0x536170)},
    {"MOSS",   FB_HEX_CONST(0xD9A77C), FB_HEX_CONST(0x5B3A24), FB_HEX_CONST(0x3F8A4B), FB_HEX_CONST(0x4A5242), FB_HEX_CONST(0xC8E05A), FB_HEX_CONST(0x57452E), FB_HEX_CONST(0x2D3327), FB_HEX_CONST(0x3D4A3A)},
    {"EMBER",  FB_HEX_CONST(0xC98D66), FB_HEX_CONST(0x2B1C18), FB_HEX_CONST(0xD9482F), FB_HEX_CONST(0x2E2C33), FB_HEX_CONST(0xFFB13B), FB_HEX_CONST(0x4A2A20), FB_HEX_CONST(0x1F1A1C), FB_HEX_CONST(0x69483A)},
    {"FROST",  FB_HEX_CONST(0xF0CDB7), FB_HEX_CONST(0xDDE7F2), FB_HEX_CONST(0x3E8FD6), FB_HEX_CONST(0xDDE3EA), FB_HEX_CONST(0x8BE9FF), FB_HEX_CONST(0x495B7A), FB_HEX_CONST(0x4A5568), FB_HEX_CONST(0x8AA4C2)},
    {"SHADOW", FB_HEX_CONST(0xB58C78), FB_HEX_CONST(0xEDEDF2), FB_HEX_CONST(0x4B3C78), FB_HEX_CONST(0x24222C), FB_HEX_CONST(0xB98CFF), FB_HEX_CONST(0x2D2838), FB_HEX_CONST(0x16151B), FB_HEX_CONST(0x726A8E)},
    {"SUNNY",  FB_HEX_CONST(0xF1C39C), FB_HEX_CONST(0x3A2A22), FB_HEX_CONST(0xF4C33D), FB_HEX_CONST(0x2F8E8E), FB_HEX_CONST(0xFF6F61), FB_HEX_CONST(0x6A4A2B), FB_HEX_CONST(0x3A2E2A), FB_HEX_CONST(0x7A6343)}
};

static void part(const Camera *cam, float cx, float cz, float yaw,
                 float lx, float ly, float lz, float hx, float hy, float hz,
                 float scale, uint16_t color) {
    float c = cosf(yaw), s = sinf(yaw);
    float wx = cx + (c * lx + s * lz) * scale;
    float wz = cz + (-s * lx + c * lz) * scale;
    render_box(cam, wx, ly * scale, wz, hx * scale, hy * scale, hz * scale, yaw, color);
}

void hero_draw(const Camera *cam, float x, float z, float yaw, int style,
               float anim_phase, float anim_amount, float hop,
               int firing, int item, float scale) {
    if (style < 0 || style >= HERO_STYLES) style = 0;
    const HeroStyle *st = &HERO_STYLE_TABLE[style];
    if (scale <= 0.01f) scale = 1.0f;
    if (anim_amount < 0.0f) anim_amount = 0.0f;
    if (anim_amount > 1.2f) anim_amount = 1.2f;

    float swing = __builtin_sinf(anim_phase) * 0.24f * anim_amount;
    float bob = __builtin_sinf(anim_phase * 2.0f) * 0.025f * anim_amount + hop;
    float yawc = yaw;
    float y0 = bob;
    uint16_t dark = fb_shade(st->gear, 0.42f);
    uint16_t belt = fb_shade(st->pants, 0.62f);

    /* Legs and shoes. */
    part(cam, x, z, yawc, -0.18f, 0.47f + y0,  swing, 0.145f, 0.39f, 0.165f, scale, st->pants);
    part(cam, x, z, yawc,  0.18f, 0.47f + y0, -swing, 0.145f, 0.39f, 0.165f, scale, st->pants);
    part(cam, x, z, yawc, -0.18f, 0.085f + y0,  swing + 0.055f, 0.16f, 0.085f, 0.23f, scale, st->shoe);
    part(cam, x, z, yawc,  0.18f, 0.085f + y0, -swing + 0.055f, 0.16f, 0.085f, 0.23f, scale, st->shoe);
    /* Knees / pockets add a little shape. */
    part(cam, x, z, yawc, -0.18f, 0.42f + y0,  swing + 0.02f, 0.155f, 0.055f, 0.175f, scale, belt);
    part(cam, x, z, yawc,  0.18f, 0.42f + y0, -swing + 0.02f, 0.155f, 0.055f, 0.175f, scale, belt);

    /* Hips and belt. */
    part(cam, x, z, yawc, 0, 0.86f + y0, 0, 0.34f, 0.10f, 0.22f, scale, belt);
    part(cam, x, z, yawc, 0, 0.86f + y0, 0.215f, 0.075f, 0.065f, 0.035f, scale, st->accent);

    /* Torso, collar and shirt detail. */
    part(cam, x, z, yawc, 0, 1.19f + y0, 0, 0.345f, 0.37f, 0.215f, scale, st->shirt);
    part(cam, x, z, yawc, 0, 1.42f + y0, 0.19f, 0.29f, 0.075f, 0.045f, scale, st->accent);
    part(cam, x, z, yawc, 0, 1.04f + y0, 0.22f, 0.24f, 0.065f, 0.03f, scale, fb_shade(st->shirt, 0.72f));
    /* Neck. */
    part(cam, x, z, yawc, 0, 1.56f + y0, 0, 0.11f, 0.07f, 0.11f, scale, st->skin);

    /* Backpack. */
    part(cam, x, z, yawc, 0, 1.17f + y0, -0.355f, 0.26f, 0.31f, 0.15f, scale, st->pack);
    part(cam, x, z, yawc, 0, 1.38f + y0, -0.36f, 0.22f, 0.06f, 0.11f, scale, st->accent);
    part(cam, x, z, yawc, 0, 1.08f + y0, -0.50f, 0.16f, 0.12f, 0.045f, scale, fb_shade(st->pack, 0.72f));
    /* Pickaxe strapped vertically to the pack. */
    part(cam, x, z, yawc, -0.30f, 1.13f + y0, -0.50f, 0.035f, 0.44f, 0.035f, scale, FB_HEX_CONST(0x8B6A43));
    part(cam, x, z, yawc, -0.30f, 1.58f + y0, -0.50f, 0.20f, 0.055f, 0.045f, scale, FB_HEX_CONST(0xB8C2CC));

    /* Arms: swing while running, point forward when firing. */
    float arm_swing = -swing;
    if (firing) {
        part(cam, x, z, yawc, -0.23f, 1.16f + y0, 0.24f, 0.10f, 0.115f, 0.25f, scale, st->shirt);
        part(cam, x, z, yawc,  0.23f, 1.16f + y0, 0.24f, 0.10f, 0.115f, 0.25f, scale, st->shirt);
        part(cam, x, z, yawc, -0.16f, 1.13f + y0, 0.45f, 0.085f, 0.09f, 0.09f, scale, st->skin);
        part(cam, x, z, yawc,  0.30f, 1.13f + y0, 0.45f, 0.085f, 0.09f, 0.09f, scale, st->skin);
    } else {
        part(cam, x, z, yawc, -0.445f, 1.19f + y0, arm_swing, 0.11f, 0.31f, 0.135f, scale, st->shirt);
        part(cam, x, z, yawc,  0.445f, 1.19f + y0, -arm_swing, 0.11f, 0.31f, 0.135f, scale, st->shirt);
        part(cam, x, z, yawc, -0.445f, 0.89f + y0, arm_swing + 0.02f, 0.095f, 0.10f, 0.105f, scale, st->skin);
        part(cam, x, z, yawc,  0.445f, 0.89f + y0, -arm_swing + 0.02f, 0.095f, 0.10f, 0.105f, scale, st->skin);
    }

    /* Held weapon or pickaxe swing. */
    if (item == HERO_ITEM_PICKAXE) {
        /* A bright swing arc in front of the hero. */
        part(cam, x, z, yawc, 0.20f, 1.20f + y0, 0.45f, 0.045f, 0.045f, 0.34f, scale, FB_HEX_CONST(0x8B6A43));
        part(cam, x, z, yawc, 0.28f, 1.20f + y0, 0.74f, 0.24f, 0.065f, 0.055f, scale, FB_HEX_CONST(0xB8C2CC));
    } else {
        /* Brew Blaster: body, barrel and magazine. */
        part(cam, x, z, yawc, 0.12f, 1.15f + y0, 0.54f, 0.075f, 0.095f, 0.34f, scale, st->gear);
        part(cam, x, z, yawc, 0.12f, 1.16f + y0, 0.86f, 0.045f, 0.05f, 0.20f, scale, dark);
        part(cam, x, z, yawc, 0.12f, 1.00f + y0, 0.55f, 0.055f, 0.12f, 0.085f, scale, dark);
        part(cam, x, z, yawc, 0.12f, 1.255f + y0, 0.67f, 0.035f, 0.03f, 0.11f, scale, st->accent);
    }

    /* Head, hair, eyes and goatee. */
    part(cam, x, z, yawc, 0, 1.76f + y0, 0.02f, 0.215f, 0.225f, 0.215f, scale, st->skin);
    part(cam, x, z, yawc, 0, 1.985f + y0, -0.015f, 0.235f, 0.085f, 0.24f, scale, st->hair);
    part(cam, x, z, yawc, 0, 1.80f + y0, -0.205f, 0.235f, 0.19f, 0.065f, scale, st->hair);
    part(cam, x, z, yawc, -0.07f, 2.025f + y0, 0.135f, 0.16f, 0.075f, 0.105f, scale, st->hair);
    part(cam, x, z, yawc, 0.15f, 1.94f + y0, 0.155f, 0.075f, 0.09f, 0.085f, scale, st->hair);
    part(cam, x, z, yawc, -0.085f, 1.785f + y0, 0.235f, 0.032f, 0.042f, 0.018f, scale, FB_HEX_CONST(0x1B1D28));
    part(cam, x, z, yawc,  0.085f, 1.785f + y0, 0.235f, 0.032f, 0.042f, 0.018f, scale, FB_HEX_CONST(0x1B1D28));
    part(cam, x, z, yawc, 0, 1.61f + y0, 0.225f, 0.075f, 0.038f, 0.02f, scale, fb_shade(st->hair, 0.72f));
}
