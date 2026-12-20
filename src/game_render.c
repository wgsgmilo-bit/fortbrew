/*
 * Fortbrew - software 3D scene + all menu and HUD drawing.
 * Everything here works on the shared RGB565 framebuffer (src/fb.c) and the
 * portable software rasterizer (src/render.c), so every platform draws alike.
 */
#include "game_internal.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#define PI 3.14159265f

/* Shared palette (RGB565 compile-time constants). */
#define C_NAVY      FB_HEX_CONST(0x0E1A2B)
#define C_NAVY_SOFT FB_HEX_CONST(0x1B2E47)
#define C_GOLD      FB_HEX_CONST(0xFFD166)
#define C_AMBER     FB_HEX_CONST(0xFF9F43)
#define C_WHITE     FB_HEX_CONST(0xF4F7FB)
#define C_MUTED     FB_HEX_CONST(0xA9B7C9)
#define C_DIM       FB_HEX_CONST(0x6F8096)
#define C_RED       FB_HEX_CONST(0xFF6B5C)
#define C_GREEN     FB_HEX_CONST(0x5FD068)
#define C_CYAN      FB_HEX_CONST(0x6FE3FF)
#define C_PURPLE    FB_HEX_CONST(0xC59BFF)
#define C_GRASS     FB_HEX_CONST(0x4E9B55)
#define C_GRASS_D   FB_HEX_CONST(0x3C8048)
#define C_SAND      FB_HEX_CONST(0xE6D3A3)
#define C_WATER     FB_HEX_CONST(0x2F7398)
#define C_DIRT      FB_HEX_CONST(0xC7AE7E)
#define C_SKY_FOG   FB_HEX_CONST(0xC4E6F4)

/* ------------------------------------------------------------------------- */
/* Small layout helpers (virtual canvas is 480 x 270)                        */
/* ------------------------------------------------------------------------- */

static int VX(float x) { return (int)(x * (float)g_fb_w / 480.0f + 0.5f); }
static int VY(float y) { return (int)(y * (float)g_fb_h / 270.0f + 0.5f); }
static float VS(void) { return (float)g_fb_h / 270.0f; }

static int TS(void) {
    int v = (int)(VS() + 0.3f);
    if (v < 1) v = 1;
    if (v > 4) v = 4;
    return v;
}
static int TB(void) {
    int v = (int)(VS() * 1.8f + 0.35f);
    if (v < 2) v = 2;
    if (v > 5) v = 5;
    return v;
}
static int TT(void) {
    int v = (int)(VS() * 2.6f + 0.3f);
    if (v < 3) v = 3;
    if (v > 7) v = 7;
    return v;
}
static int LW(void) { return g_fb_h >= 400 ? 2 : 1; }
static int VR(float r) { return (int)(r * (float)g_fb_h / 270.0f + 0.5f); }

static void panel(int x, int y, int w, int h, uint16_t fill, int alpha, uint16_t border) {
    fb_rect_alpha(x, y, w, h, fill, alpha);
    fb_rect_outline(x, y, w, h, border, LW());
}

static void panel_v(int x, int y, int w, int h, uint16_t fill, int a_top, int a_bottom, uint16_t border) {
    fb_rect_alpha(x, y, w, h, fill, a_top);
    fb_rect_alpha(x, y + h / 2, w, h - h / 2, fill, a_bottom);
    fb_rect_outline(x, y, w, h, border, LW());
}

static void text_shadow_c(int cx, int y, int sc, uint16_t col, const char *s) {
    int w = fb_text_width(s, sc);
    fb_text_shadow(cx - w / 2, y, sc, col, s);
}
static void text_shadow_r(int rx, int y, int sc, uint16_t col, const char *s) {
    int w = fb_text_width(s, sc);
    fb_text_shadow(rx - w, y, sc, col, s);
}
static void text_shadow(int x, int y, int sc, uint16_t col, const char *s) {
    fb_text_shadow(x, y, sc, col, s);
}

static void draw_swatch(int x, int y, int size, uint16_t col) {
    fb_rect(x, y, size, size, col);
    fb_rect_outline(x, y, size, size, C_WHITE, 1);
}

/* ------------------------------------------------------------------------- */
/* 3D world                                                                  */
/* ------------------------------------------------------------------------- */

static void draw_ground_plane(const Camera *cam) {
    /* Open water fills the horizon. */
    render_quad(cam, v3(-160, -0.08f, -160), v3(160, -0.08f, -160), v3(160, -0.08f, 160), v3(-160, -0.08f, 160), C_WATER, 255);
    /* Sand rim and grassy island. */
    render_quad(cam, v3(-51, -0.02f, -51), v3(51, -0.02f, -51), v3(51, -0.02f, 51), v3(-51, -0.02f, 51), C_SAND, 255);
    render_quad(cam, v3(-47.5f, 0, -47.5f), v3(47.5f, 0, -47.5f), v3(47.5f, 0, 47.5f), v3(-47.5f, 0, 47.5f), C_GRASS, 255);

    /* Dirt plaza in the middle. */
    render_quad(cam, v3(-7.5f, 0.025f, -2.5f), v3(7.5f, 0.025f, -2.5f), v3(7.5f, 0.025f, 10.5f), v3(-7.5f, 0.025f, 10.5f), C_DIRT, 255);
    /* Paths from the plaza toward the houses. */
    for (int i = 0; i < g.house_count; i++) {
        float hx = g.houses[i].cx, hz = g.houses[i].cz;
        float x0 = hx < 0 ? hx : 0.0f, x1 = hx < 0 ? 0.0f : hx;
        float z0 = hz < 0 ? hz : 0.0f, z1 = hz < 0 ? 0.0f : hz;
        int vertical = fabsf(hx) < fabsf(hz);
        if (vertical) { x0 -= 1.15f; x1 += 1.15f; z0 -= 0.4f; z1 += 0.4f; }
        else { z0 -= 1.15f; z1 += 1.15f; x0 -= 0.4f; x1 += 0.4f; }
        if (x0 < -46.5f) x0 = -46.5f;
        if (x1 > 46.5f) x1 = 46.5f;
        if (z0 < -46.5f) z0 = -46.5f;
        if (z1 > 46.5f) z1 = 46.5f;
        render_quad(cam, v3(x0, 0.018f, z0), v3(x1, 0.018f, z0), v3(x1, 0.018f, z1), v3(x0, 0.018f, z1), fb_shade(C_DIRT, 0.94f), 255);
    }

    /* Little grass tufts near the plaza for texture. */
    for (int i = 0; i < 26; i++) {
        float ang = (float)i * 0.727f;
        float rad = 13.0f + (float)((i * 37) % 23);
        float x = __builtin_cosf(ang) * rad, z = __builtin_sinf(ang) * rad;
        float s = 0.22f + (float)((i * 13) % 7) * 0.03f;
        render_box(cam, x, 0.05f, z, s, 0.05f, s, ang, (i & 1) ? C_GRASS_D : fb_hex(0x62AD63));
    }
}

static void draw_house(const Camera *cam, const HouseDef *h) {
    float hw = h->w * 0.5f, hd = h->d * 0.5f;
    /* Floor. */
    render_quad(cam, v3(h->cx - hw, 0.035f, h->cz - hd), v3(h->cx + hw, 0.035f, h->cz - hd),
                v3(h->cx + hw, 0.035f, h->cz + hd), v3(h->cx - hw, 0.035f, h->cz + hd), h->floor, 255);

    /* Roof pyramid with an overhang and a small chimney. */
    float half = (hw > hd ? hw : hd) + 0.65f;
    render_pyramid(cam, h->cx, 3.0f, h->cz, half, 2.55f, h->roof);
    render_box(cam, h->cx + hw * 0.45f, 4.35f, h->cz - hd * 0.35f, 0.34f, 0.75f, 0.34f, 0, fb_shade(h->roof, 0.72f));
    render_box(cam, h->cx + hw * 0.45f, 5.12f, h->cz - hd * 0.35f, 0.43f, 0.08f, 0.43f, 0, fb_hex(0x4A3A36));

    /* Windows sit just proud of the outer wall face (no z-fighting). */
    uint16_t glass = fb_hex(0x9CD8F2);
    uint16_t frame = fb_shade(h->wall, 0.62f);
    for (int side = 0; side < 4; side++) {
        if (h->door == side) continue;
        if (side == 0) {          /* +Z wall */
            float wz = h->cz + hd + 0.19f;
            render_box(cam, h->cx, 1.78f, wz, 0.72f, 0.55f, 0.05f, 0, frame);
            render_box(cam, h->cx, 1.78f, wz + 0.055f, 0.62f, 0.44f, 0.03f, 0, glass);
        } else if (side == 1) {   /* -Z wall */
            float wz = h->cz - hd - 0.19f;
            render_box(cam, h->cx, 1.78f, wz, 0.72f, 0.55f, 0.05f, 0, frame);
            render_box(cam, h->cx, 1.78f, wz - 0.055f, 0.62f, 0.44f, 0.03f, 0, glass);
        } else if (side == 2) {   /* +X wall */
            float wx = h->cx + hw + 0.19f;
            render_box(cam, wx, 1.78f, h->cz, 0.05f, 0.55f, 0.72f, 0, frame);
            render_box(cam, wx + 0.055f, 1.78f, h->cz, 0.03f, 0.44f, 0.62f, 0, glass);
        } else {                  /* -X wall */
            float wx = h->cx - hw - 0.19f;
            render_box(cam, wx, 1.78f, h->cz, 0.05f, 0.55f, 0.72f, 0, frame);
            render_box(cam, wx - 0.055f, 1.78f, h->cz, 0.03f, 0.44f, 0.62f, 0, glass);
        }
    }
}

static void draw_chest_at(const Camera *cam, float x, float z, int opened, float opening) {
    uint16_t wood = opened ? fb_hex(0x5E4630) : fb_hex(0x8B5A2B);
    uint16_t trim = opened ? fb_hex(0xA8863F) : fb_hex(0xF2C14E);
    render_box(cam, x, 0.28f, z, 0.43f, 0.25f, 0.31f, 0, wood);
    render_box(cam, x, 0.30f, z, 0.45f, 0.055f, 0.33f, 0, trim);
    if (opened) {
        render_box(cam, x, 0.62f, z - 0.20f, 0.44f, 0.09f, 0.20f, 0, wood);
    } else {
        render_box(cam, x, 0.60f, z - 0.02f, 0.44f, 0.09f, 0.33f, 0, wood);
        render_box(cam, x, 0.69f, z, 0.12f, 0.05f, 0.06f, 0, trim);
        if (opening > 0.0f) {
            render_billboard(cam, v3(x, 0.95f, z), 0.55f + opening * 0.4f, 0.55f + opening * 0.4f, C_GOLD, 110);
        }
    }
}

static void draw_prop(const Camera *cam, const Prop *p) {
    if (p->kind == 0) {
        /* Tree: trunk, two leafy tiers, a few bright fruit dots. */
        render_box(cam, p->x, 0.95f, p->z, 0.20f, 0.95f, 0.20f, p->seed, fb_hex(0x7A5534));
        render_pyramid(cam, p->x, 1.45f, p->z, 1.28f, 1.85f, fb_hex(0x37834B));
        render_pyramid(cam, p->x, 2.55f, p->z, 0.94f, 1.55f, fb_hex(0x49A05B));
        render_box(cam, p->x + 0.42f, 2.10f, p->z + 0.25f, 0.10f, 0.10f, 0.10f, 0.3f, fb_hex(0xFFB347));
        render_box(cam, p->x - 0.35f, 2.42f, p->z - 0.20f, 0.09f, 0.09f, 0.09f, 0.5f, fb_hex(0xFF7B5C));
    } else {
        render_box(cam, p->x, 0.42f, p->z, 0.72f, 0.42f, 0.60f, p->seed, fb_hex(0x8E98A0));
        render_box(cam, p->x - 0.12f, 0.78f, p->z + 0.08f, 0.40f, 0.22f, 0.36f, p->seed + 0.5f, fb_hex(0xA6B0B8));
    }
}

static void draw_build(const Camera *cam, const Build *b) {
    float cy = 1.36f;
    render_box(cam, b->cx, cy, b->cz, (b->x1 - b->x0) * 0.5f, 1.36f, (b->z1 - b->z0) * 0.5f, 0, b->color);
    /* Horizontal planks and corner posts make walls readable. */
    uint16_t trim = fb_shade(b->color, 0.72f);
    render_box(cam, b->cx, 2.72f, b->cz, (b->x1 - b->x0) * 0.5f + 0.05f, 0.09f, (b->z1 - b->z0) * 0.5f + 0.05f, 0, trim);
    render_box(cam, b->cx, 0.95f, b->cz, (b->x1 - b->x0) * 0.5f + 0.03f, 0.05f, (b->z1 - b->z0) * 0.5f + 0.03f, 0, trim);
}

static void draw_shadow(const Camera *cam, float x, float z, float r) {
    render_quad(cam, v3(x, 0.045f, z - r), v3(x + r, 0.045f, z), v3(x, 0.045f, z + r), v3(x - r, 0.045f, z), fb_hex(0x17351F), 105);
}

static void draw_storm_wall(const Camera *cam) {
    if (g.storm.r <= 0.5f) return;
    int segs = 40;
    float r = g.storm.r;
    float pulse = 0.5f + 0.5f * __builtin_sinf(g.clock * 3.0f);
    int alpha = 58 + (int)(pulse * 22.0f);
    for (int i = 0; i < segs; i++) {
        float a0 = (float)i / segs * 2.0f * PI, a1 = (float)(i + 1) / segs * 2.0f * PI;
        float x0 = g.storm.cx + __builtin_cosf(a0) * r, z0 = g.storm.cz + __builtin_sinf(a0) * r;
        float x1 = g.storm.cx + __builtin_cosf(a1) * r, z1 = g.storm.cz + __builtin_sinf(a1) * r;
        uint16_t col = (i & 1) ? fb_hex(0x9B6CFF) : fb_hex(0x7C8CFF);
        render_quad(cam, v3(x0, 0, z0), v3(x1, 0, z1), v3(x1, 15.0f, z1), v3(x0, 15.0f, z0), col, alpha);
    }
}

static void draw_world(const Camera *cam, int with_players) {
    draw_ground_plane(cam);

    /* Houses: floors and roofs here, walls come from colliders below. */
    for (int i = 0; i < g.house_count; i++) draw_house(cam, &g.houses[i]);

    /* Walls (colliders) and low cover boxes. */
    for (int i = 0; i < g.collider_count; i++) {
        Collider *c = &g.colliders[i];
        float cx = (c->x0 + c->x1) * 0.5f, cz = (c->z0 + c->z1) * 0.5f;
        float hx = (c->x1 - c->x0) * 0.5f, hz = (c->z1 - c->z0) * 0.5f;
        render_box(cam, cx, c->top * 0.5f, cz, hx, c->top * 0.5f, hz, 0, c->color);
        /* Pale stone base. */
        render_box(cam, cx, 0.18f, cz, hx + 0.04f, 0.18f, hz + 0.04f, 0, fb_hex(0xB9B0A0));
    }

    /* Chests. */
    for (int i = 0; i < g.chest_count; i++) {
        Chest *c = &g.chests[i];
        draw_chest_at(cam, c->x, c->z, c->opened, c->opening);
    }
    /* Props: trees and rocks. */
    for (int i = 0; i < g.prop_count; i++) {
        if (g.props[i].active) draw_prop(cam, &g.props[i]);
    }
    /* Player builds. */
    for (int i = 0; i < FB_MAX_BUILDS; i++) {
        if (g.builds[i].active) draw_build(cam, &g.builds[i]);
    }

    if (with_players) {
        /* Ground shadows first. */
        for (int i = 0; i < FB_MAX_PLAYERS; i++) {
            Player *p = &g.players[i];
            if (!p->active || !p->alive) continue;
            float px = p->is_remote ? p->rx : p->x, pz = p->is_remote ? p->rz : p->z;
            draw_shadow(cam, px, pz, 0.62f);
        }
        /* Heroes. */
        for (int i = 0; i < FB_MAX_PLAYERS; i++) {
            Player *p = &g.players[i];
            if (!p->active || !p->alive) continue;
            int firing = p->firing_anim > 0.0f || (p->is_remote && p->snap_firing);
            int item = (p->swing_anim > 0.0f) ? HERO_ITEM_PICKAXE : HERO_ITEM_GUN;
            if (p->is_remote) {
                hero_draw(cam, p->rx, p->rz, p->ryaw, p->style, p->anim_phase, p->anim_amt, 0.0f, firing, item, 1.0f);
            } else {
                hero_draw(cam, p->x, p->z, p->yaw, p->style, p->anim_phase, p->anim_amt, p->hop, firing, item, 1.0f);
            }
        }
        /* Tracers. */
        for (int i = 0; i < FB_MAX_TRACERS; i++) {
            Tracer *t = &g.tracers[i];
            if (!t->active) continue;
            float a = fb_clampf(t->life / (t->maxlife > 0.01f ? t->maxlife : 0.01f), 0.0f, 1.0f);
            render_line3d(cam, v3(t->ax, t->ay, t->az), v3(t->bx, t->by, t->bz), 0.055f + a * 0.03f, t->color, 110 + (int)(a * 145.0f));
        }
        /* Particles. */
        for (int i = 0; i < FB_MAX_PARTICLES; i++) {
            Particle *p = &g.particles[i];
            if (!p->active) continue;
            float a = fb_clampf(p->life / (p->maxlife > 0.01f ? p->maxlife : 0.01f), 0.0f, 1.0f);
            float s = p->size * (0.9f + a * 1.6f);
            render_billboard(cam, v3(p->x, p->y, p->z), s, s, p->color, 70 + (int)(a * 170.0f));
        }
    }

    draw_storm_wall(cam);
}

static void camera_playfield(Camera *cam) {
    Player *p = &g.players[0];
    float shake_x = 0.0f, shake_y = 0.0f;
    if (g.cam_shake > 0.0f) {
        shake_x = __builtin_sinf(g.clock * 61.0f) * g.cam_shake * 0.20f;
        shake_y = __builtin_cosf(g.clock * 53.0f) * g.cam_shake * 0.14f;
    }
    if (p->alive) {
        float yaw = g.cam_yaw;
        float pitch = fb_clampf(0.15f + g.cam_elev * 0.72f, 0.02f, 0.62f);
        float dist = 5.5f;
        float fx = __builtin_sinf(yaw), fz = __builtin_cosf(yaw);
        float cp = __builtin_cosf(pitch), sp = __builtin_sinf(pitch);
        Vec3 target = v3(p->x + fx * 2.8f, 1.45f + p->hop * 0.35f, p->z + fz * 2.8f);
        Vec3 eye = v3(p->x - fx * dist * cp + shake_x, 1.45f + 0.85f + sp * dist + shake_y, p->z - fz * dist * cp);
        camera_setup(cam, eye, target, 68.0f, 26.0f, 86.0f, C_SKY_FOG);
    } else {
        /* Spectator orbit over the storm centre. */
        float ang = g.cam_yaw * 0.6f + g.clock * 0.06f;
        Vec3 target = v3(g.storm.cx, 1.4f, g.storm.cz);
        Vec3 eye = v3(target.x - __builtin_sinf(ang) * 19.0f, 15.5f, target.z - __builtin_cosf(ang) * 19.0f);
        camera_setup(cam, eye, target, 60.0f, 30.0f, 92.0f, C_SKY_FOG);
    }
}

/* Draws the 3D match scene without the HUD. */
void game_render_playfield(void) {
    Camera cam;
    camera_playfield(&cam);
    render_begin(&cam, fb_hex(0x2C7BD2), fb_hex(0x77BFEC), fb_hex(0xD2EEF8));

    /* Soft sun. */
    fb_circle_alpha(VX(82), VY(44), VR(30), fb_hex(0xFFF4C2), 38);
    fb_circle_alpha(VX(82), VY(44), VR(18), fb_hex(0xFFF8DC), 150);
    fb_circle(VX(82), VY(44), VR(11), fb_hex(0xFFFBE8));

    draw_world(&cam, 1);

    /* Nameplates, health bars and damage floaters projected into 2D. */
    int sc = TS();
    for (int i = 1; i < FB_MAX_PLAYERS; i++) {
        Player *p = &g.players[i];
        if (!p->active) continue;
        float sx, sy, depth;
        if (!render_project(&cam, v3(p->rx, 2.42f, p->rz), &sx, &sy, &depth)) continue;
        if (depth > 70.0f) continue;
        int bar_w = VX(40) - VX(0);
        int bar_h = g_fb_h >= 400 ? 5 : 3;
        int bx = (int)sx - bar_w / 2, by = (int)sy - sc * 9;
        uint16_t name_col = p->alive ? (p->net_host ? C_CYAN : C_WHITE) : C_DIM;
        int tw = fb_text_width(p->name, sc);
        fb_text_shadow((int)sx - tw / 2, by, sc, name_col, p->name);
        if (p->alive) {
            float frac = fb_clampf(p->hp / 100.0f, 0.0f, 1.0f);
            fb_rect_alpha(bx - 1, by + sc * 9 + 1, bar_w + 2, bar_h + 2, C_NAVY, 190);
            fb_rect(bx, by + sc * 9 + 2, bar_w, bar_h, fb_hex(0x2A3A4E));
            fb_rect(bx, by + sc * 9 + 2, (int)(bar_w * frac), bar_h, frac > 0.5f ? C_GREEN : (frac > 0.25f ? C_GOLD : C_RED));
            if (p->shield > 0.0f) {
                float sf = fb_clampf(p->shield / 100.0f, 0.0f, 1.0f);
                fb_rect(bx, by + sc * 9 + 2 + bar_h + 1, (int)(bar_w * sf), bar_h > 2 ? 2 : 1, C_CYAN);
            }
        } else {
            fb_text_shadow((int)sx - fb_text_width("OUT", TS()) / 2, by + sc * 9 + 1, TS(), C_DIM, "OUT");
        }
    }
    for (int i = 0; i < FB_MAX_FLOATERS; i++) {
        Floater *f = &g.floaters[i];
        if (!f->active) continue;
        float sx, sy, depth;
        if (!render_project(&cam, v3(f->x, f->y, f->z), &sx, &sy, &depth)) continue;
        int tw = fb_text_width(f->text, TB());
        fb_text_shadow((int)sx - tw / 2, (int)sy, TB(), f->color, f->text);
    }
}

void game_render_attract(float t, int style) {
    Camera cam;
    /* Stay in the open south-west plaza area so the camera never enters a house. */
    float ang = -2.42f + __builtin_sinf(t * 0.22f) * 0.24f;
    float erx = __builtin_sinf(ang) * 7.2f, erz = __builtin_cosf(ang) * 7.2f;
    Vec3 target = v3(0.0f, 1.08f, 0.0f);
    Vec3 eye = v3(erx, 3.05f + __builtin_sinf(t * 0.23f) * 0.30f, erz);
    camera_setup(&cam, eye, target, 46.0f, 22.0f, 74.0f, C_SKY_FOG);
    cam.cx = g_fb_w * 0.66f;
    cam.cy = g_fb_h * 0.515f;
    cam.horizon_y = camera_horizon_y(&cam);

    render_begin(&cam, fb_hex(0x2B78CE), fb_hex(0x7CC4EF), fb_hex(0xDCF1F8));
    fb_circle_alpha(VX(418), VY(38), VR(32), fb_hex(0xFFF4C2), 42);
    fb_circle_alpha(VX(418), VY(38), VR(19), fb_hex(0xFFF8DC), 150);
    fb_circle(VX(418), VY(38), VR(12), fb_hex(0xFFFBE8));

    draw_world(&cam, 0);

    /* Hero spotlight pedestal in the plaza. */
    render_box(&cam, 0.0f, 0.085f, 0.0f, 1.15f, 0.085f, 1.15f, t * 0.15f, fb_hex(0x327F8A));
    render_box(&cam, 0.0f, 0.185f, 0.0f, 0.96f, 0.035f, 0.96f, -t * 0.25f, C_GOLD);
    draw_shadow(&cam, 0.0f, 0.0f, 0.72f);

    /* Hero mostly faces the camera with a slow turn: the shared model in the chosen palette. */
    float hero_yaw = atan2f(erx, erz) + __builtin_sinf(t * 0.45f) * 0.32f;
    hero_draw(&cam, 0.0f, 0.0f, hero_yaw, style, t * 2.2f, 0.22f, 0.12f, 0, HERO_ITEM_GUN, 1.0f);

    /* Loot chest as a prop near the pedestal. */
    draw_chest_at(&cam, 2.15f, 1.55f, 0, 0.0f);
    render_box(&cam, -2.15f, 0.30f, 1.25f, 0.36f, 0.30f, 0.36f, 0.25f, fb_hex(0xA67845));
    render_box(&cam, -2.05f, 0.65f, 1.35f, 0.24f, 0.22f, 0.24f, -0.2f, fb_hex(0x8B6A43));

    /* Confetti when the result screen is a win. */
    if (g.state == GS_RESULT && g.result_win) {
        static const uint16_t conf[5] = {FB_HEX_CONST(0xFFD166), FB_HEX_CONST(0xFF6B5C), FB_HEX_CONST(0x6FE3FF), FB_HEX_CONST(0x5FD068), FB_HEX_CONST(0xC59BFF)};
        for (int i = 0; i < 36; i++) {
            float fx = (float)((i * 53) % 480) / 480.0f;
            float speed = 34.0f + (float)((i * 29) % 40);
            float fy = fmodf(t * speed + (float)(i * 47), 300.0f) - 15.0f;
            int cw = VX(3) - VX(0) + 1, ch = VY(7) - VY(0);
            int px = (int)(fx * g_fb_w), py = VY(fy);
            fb_rect_alpha(px, py, cw, ch, conf[i % 5], 215);
        }
    }
}

float fb_camera_target_x_shift(void) { return 0.0f; }

/* ------------------------------------------------------------------------- */
/* Title, outfits, help                                                      */
/* ------------------------------------------------------------------------- */

void game_render_title(void) {
    game_render_attract(g.attract_t, g.outfit);

    int sc = TS();
    /* Left menu panel. */
    int px = VX(20), py = VY(84), pw = VX(240) - VX(20), ph = VY(238) - VY(84);
    panel_v(px, py, pw, ph, C_NAVY, 196, 165, FB_HEX_CONST(0x3E5B7C));
    fb_rect(px, py, VX(6) - VX(0) + 1, ph, C_GOLD);

    /* Logo block. */
    int tx = VX(22), ty = VY(18);
    int title_w = fb_text_width("FORTBREW", TT());
    fb_text_shadow(tx + 2, ty + 2, TT(), FB_HEX_CONST(0x07101C), "FORTBREW");
    fb_text_shadow(tx, ty, TT(), C_GOLD, "FORTBREW");
    fb_rect(tx, ty + TT() * 9 + VY(4), title_w, VY(3) + 1, C_AMBER);
    fb_text_shadow(tx + 1, ty + TT() * 9 + VY(11), sc, C_WHITE, "HOMEBREW BATTLE ROYALE");
    fb_text_shadow(tx + 1, ty + TT() * 9 + VY(11) + sc * 10, sc, C_MUTED, "3DS  /  VITA  /  WII U  /  WEB");

    static const char *ITEMS[5] = {"SOLO DROP", "FIND ROOMS", "HOST ROOM", "OUTFITS", "HOW TO PLAY"};
    static const char *SUBS[5] = {"8 players, 7 bots", "Join a room online", "Open a lobby for friends", "Six hero colourways", "Controls and tips"};
    int row_y = py + VY(12);
    int row_h = (ph - VY(20)) / 5;
    for (int i = 0; i < 5; i++) {
        int ry = row_y + i * row_h;
        int selected = (g.title_sel == i);
        if (selected) {
            fb_rect_alpha(px + VX(12), ry, pw - VX(24), row_h - VY(5), C_AMBER, 62);
            fb_rect(px + VX(12), ry, VX(4) - VX(0) + 1, row_h - VY(5), C_GOLD);
            fb_rect_outline(px + VX(12), ry, pw - VX(24), row_h - VY(5), C_GOLD, 1);
        }
        uint16_t col = selected ? C_WHITE : C_MUTED;
        int ix = px + VX(26), iy = ry + VY(5);
        fb_text_shadow(ix, iy, TB(), col, ITEMS[i]);
        if (selected) {
            int sw = fb_text_width(ITEMS[i], TB());
            fb_text_shadow(ix + sw + VX(10), iy + (TB() - sc) * 7 + VY(1), sc, C_GOLD, SUBS[i]);
        }
    }

    /* Footer hints. */
    fb_text_shadow(tx, VY(250), sc, C_MUTED, "UP/DOWN: SELECT    ENTER/A: CHOOSE");
    text_shadow_r(VX(466), VY(250), sc, C_MUTED, "v" FB_VERSION "  OPEN SOURCE");
}

void game_render_outfits(void) {
    game_render_attract(g.attract_t, g.outfit_sel);

    int sc = TS();
    int px = VX(20), py = VY(20), pw = VX(224) - VX(20), ph = VY(246) - VY(20);
    panel_v(px, py, pw, ph, C_NAVY, 200, 170, FB_HEX_CONST(0x3E5B7C));
    fb_rect(px, py, VX(6) - VX(0) + 1, ph, C_GOLD);

    fb_text_shadow(px + VX(16), py + VY(12), TB(), C_GOLD, "OUTFITS");
    fb_text_shadow(px + VX(16), py + VY(12) + TB() * 9 + VY(2), sc, C_MUTED, "ONE SHARED HERO MODEL");
    int div_y = py + VY(12) + TB() * 9 + VY(2) + sc * 9 + VY(8);
    fb_rect(px + VX(16), div_y, pw - VX(32), 1, FB_HEX_CONST(0x3E5B7C));

    int row_top = div_y + VY(8);
    int row_h = VY(18);
    for (int i = 0; i < HERO_STYLES; i++) {
        int ry = row_top + i * row_h;
        int selected = (i == g.outfit_sel);
        if (selected) {
            fb_rect_alpha(px + VX(12), ry, pw - VX(24), row_h - VY(4), C_AMBER, 62);
            fb_rect_outline(px + VX(12), ry, pw - VX(24), row_h - VY(4), C_GOLD, 1);
        }
        const HeroStyle *st = &HERO_STYLE_TABLE[i];
        int sw = VY(13);
        int sy = ry + (row_h - VY(4) - sw) / 2;
        draw_swatch(px + VX(20), sy, sw, st->shirt);
        draw_swatch(px + VX(20) + sw + VX(4), sy, sw, st->pants);
        draw_swatch(px + VX(20) + (sw + VX(4)) * 2, sy, sw, st->hair);
        fb_text_shadow(px + VX(20) + (sw + VX(4)) * 3 + VX(8), ry + VY(6), TB(), selected ? C_WHITE : C_MUTED, st->name);
        if (i == g.outfit) text_shadow_r(px + pw - VX(20), ry + VY(8), sc, C_GREEN, "WEARING");
    }

    int note_y = row_top + 6 * row_h + VY(5);
    fb_rect(px + VX(16), note_y - VY(4), pw - VX(32), 1, FB_HEX_CONST(0x3E5B7C));
    fb_text_shadow(px + VX(16), note_y, sc, C_MUTED, "Same low-poly hero for every outfit.");
    fb_text_shadow(px + VX(16), note_y + sc * 9 + VY(2), sc, C_MUTED, "Only colours change. JONESY is default.");

    fb_text_shadow(px, VY(250), sc, C_MUTED, "LEFT/RIGHT: SWITCH    ENTER/A: WEAR    ESC/B: BACK");
}

void game_render_help(void) {
    /* Bright gradient backdrop with a big paper panel. */
    fb_vertical_gradient(0, 0, g_fb_w, g_fb_h, fb_hex(0x15395F), fb_hex(0x2D7E9C));
    int sc = TS();
    /* Decorative diagonal bands. */
    for (int i = 0; i < 5; i++) {
        int bx = VX(330 + i * 34), bw = VX(12) - VX(0) + 1;
        fb_rect_alpha(bx, 0, bw, g_fb_h, fb_hex(0x8BE0F0), 22);
    }
    int px = VX(26), py = VY(20), pw = g_fb_w - VX(52), ph = VY(232) - VY(20);
    panel(px, py, pw, ph, C_NAVY, 205, FB_HEX_CONST(0x4A7597));
    fb_rect(px, py, pw, VY(4) + 1, C_GOLD);

    fb_text_shadow(px + VX(18), py + VY(14), TB(), C_GOLD, g.help_page == 0 ? "CONTROLS" : "HOW TO PLAY");
    text_shadow_r(px + pw - VX(18), py + VY(18), sc, C_MUTED, g.help_page == 0 ? "PAGE 1 / 2" : "PAGE 2 / 2");

    int x0 = px + VX(20), y = py + VY(36);
    int line_h = sc * 9 + VY(7);
    if (g.help_page == 0) {
        static const char *ROWS[8][2] = {
            {"MOVE", "WASD / LEFT STICK"},
            {"LOOK", "MOUSE / RIGHT STICK / TOUCH DRAG"},
            {"SHOOT", "LEFT CLICK / ZR / R"},
            {"BUILD WALL", "Q / L / L BUTTON   (costs 12 wood)"},
            {"INTERACT", "E / Y / X   (chests, trees, rocks)"},
            {"RELOAD", "R / X / B"},
            {"JUMP", "SPACE / B / A"},
            {"MENUS", "ARROWS: SELECT   ENTER/A: OK   ESC/B: BACK"}
        };
        for (int i = 0; i < 8; i++) {
            int ry = y + i * line_h;
            fb_rect_alpha(x0, ry, VX(94) - VX(0), line_h - VY(2), C_AMBER, 42);
            fb_text_shadow(x0 + VX(8), ry + VY(2), sc, C_GOLD, ROWS[i][0]);
            fb_text_shadow(x0 + VX(108), ry + VY(2), sc, C_WHITE, ROWS[i][1]);
        }
        int by = y + 8 * line_h + VY(8);
        fb_rect(x0, by - VY(4), pw - VX(40), 1, FB_HEX_CONST(0x3E5B7C));
        fb_text_shadow(x0, by + VY(4), sc, C_MUTED, "On 3DS: circle pad moves, face buttons act, R fires.");
        fb_text_shadow(x0, by + VY(4) + line_h, sc, C_MUTED, "On Vita / Wii U: use the sticks and shoulder buttons.");
    } else {
        static const char *TIPS[8] = {
            "1. LAND: you spawn in the plaza. Grab a chest for loot.",
            "2. LOOT: chests give better Brew Blasters, shields or wood.",
            "3. HARVEST: press INTERACT near trees and rocks for wood.",
            "4. BUILD: walls block shots and give you time to reload.",
            "5. STORM: stay inside the purple circle. It hurts outside!",
            "6. WIN: be the last brewer standing. Online rooms hold 8.",
            "7. ONLINE: FIND ROOMS lists live lobbies. HOST ROOM opens one.",
            "8. Share your 4-letter room code. Public relay: test.mosquitto.org."
        };
        for (int i = 0; i < 8; i++) {
            fb_text_shadow(x0, y + i * line_h, sc, i == 5 ? C_GOLD : C_WHITE, TIPS[i]);
        }
        int by = y + 8 * line_h + VY(8);
        fb_rect(x0, by - VY(4), pw - VX(40), 1, FB_HEX_CONST(0x3E5B7C));
        fb_text_shadow(x0, by + VY(4), sc, C_MUTED, "Fortbrew is an original fan-made homebrew game. Not affiliated");
        fb_text_shadow(x0, by + VY(4) + line_h, sc, C_MUTED, "with Epic Games. No Fortnite code, art, audio or models are used.");
    }

    fb_text_shadow(px + VX(18), VY(246), sc, C_MUTED, "LEFT/RIGHT: PAGE    ENTER/A or ESC/B: BACK");
}

/* ------------------------------------------------------------------------- */
/* Online screens                                                            */
/* ------------------------------------------------------------------------- */

void game_render_connecting(void) {
    fb_vertical_gradient(0, 0, g_fb_w, g_fb_h, fb_hex(0x0B1A2E), fb_hex(0x1E4A6A));
    for (int i = 0; i < 9; i++) {
        int r = VR(20 + i * 16);
        fb_ring_alpha(g_fb_w / 2, VY(122), r, 1, fb_hex(0x6FE3FF), 26 - i * 2);
    }
    int px = VX(90), py = VY(62), pw = VX(390) - VX(90), ph = VY(204) - VY(62);
    panel_v(px, py, pw, ph, C_NAVY, 215, 200, FB_HEX_CONST(0x3E5B7C));
    fb_rect(px, py, pw, VY(4) + 1, C_GOLD);

    text_shadow_c(g_fb_w / 2, py + VY(18), TB(), C_GOLD, "CONNECTING TO RELAY");
    int cx = g_fb_w / 2, cy = py + VY(74);
    int base_r = VR(15);
    for (int i = 0; i < 8; i++) {
        float a = g.clock * 3.2f + (float)i * PI / 4.0f;
        int px2 = cx + (int)(__builtin_cosf(a) * base_r * 1.4f);
        int py2 = cy + (int)(__builtin_sinf(a) * base_r);
        fb_circle(px2, py2, VR(3), i == 0 ? C_WHITE : (i < 4 ? C_GOLD : C_CYAN));
    }
    const char *msg = g.status_msg[0] ? g.status_msg : "CONTACTING RELAY...";
    text_shadow_c(g_fb_w / 2, cy + VY(30), TB(), C_WHITE, msg);
    char line[96];
    snprintf(line, sizeof(line), "RELAY: %s:%d%s", FB_BROKER_HOST, FB_BROKER_PORT, FB_BROKER_PATH);
    text_shadow_c(g_fb_w / 2, py + ph - VY(44), TS(), C_MUTED, line);
    text_shadow_c(g_fb_w / 2, py + ph - VY(24), TS(), C_MUTED, "First connection can take a few seconds.");
    fb_text_shadow(VX(24), VY(246), TS(), C_MUTED, "ESC/B: CANCEL");
}

static void browser_row(int x, int y, int w, int h, int selected) {
    if (selected) {
        fb_rect_alpha(x, y, w, h - VY(3), C_AMBER, 65);
        fb_rect_outline(x, y, w, h - VY(3), C_GOLD, 1);
        fb_rect(x, y, VX(4) - VX(0) + 1, h - VY(3), C_GOLD);
    }
}

void game_render_browser(void) {
    fb_vertical_gradient(0, 0, g_fb_w, g_fb_h, fb_hex(0x0C1D33), fb_hex(0x1D4E6A));
    for (int i = 0; i < 6; i++) {
        int bx = VX(18 + i * 84);
        fb_rect_alpha(bx, 0, VX(7) - VX(0) + 1, g_fb_h, fb_hex(0x6FE3FF), 16);
    }
    int sc = TS();

    fb_text_shadow(VX(22), VY(12), TB(), C_GOLD, "FIND ROOMS");
    int pw = g_fb_w - VX(40), px = VX(20), py = VY(40);
    const char *relay = (net_state() == NET_READY) ? "RELAY ONLINE" : ((net_state() == NET_CONNECTING) ? "CONNECTING..." : "OFFLINE");
    uint16_t relay_col = (net_state() == NET_READY) ? C_GREEN : ((net_state() == NET_CONNECTING) ? C_GOLD : C_RED);
    fb_circle(VX(466) - sc * 44, VY(22), VR(3), relay_col);
    text_shadow_r(VX(462), VY(15), sc, relay_col, relay);

    int view_top = py;
    panel(px, view_top, pw, VY(190), C_NAVY, 190, FB_HEX_CONST(0x3E5B7C));
    int rx = px + VX(10), rw = pw - VX(20);
    int row_h = VY(17);
    int ry = view_top + VY(8);
    if (g.server_count == 0) {
        fb_rect_alpha(rx, ry, rw, row_h - VY(3), C_NAVY_SOFT, 160);
        fb_text_shadow(rx + VX(8), ry + VY(4), sc, C_MUTED, "No rooms right now. Host one or refresh the list.");
        ry += row_h;
    } else {
        int start = 0;
        int visible = 7;
        if (g.browser_sel >= visible && g.browser_sel < g.server_count) start = g.browser_sel - visible + 1;
        if (start + visible > g.server_count) start = g.server_count - visible;
        if (start < 0) start = 0;
        int count = g.server_count - start;
        if (count > visible) count = visible;
        for (int k = 0; k < count; k++) {
            int i = start + k;
            ServerEntry *e = &g.servers[i];
            int selected = (g.browser_sel == i);
            browser_row(rx, ry, rw, row_h, selected);
            int code_w = VX(48) - VX(0);
            fb_rect(rx + VX(8), ry + VY(2), code_w, row_h - VY(7), selected ? C_GOLD : FB_HEX_CONST(0x2B4563));
            int cw = fb_text_width(e->code, TB());
            fb_text(rx + VX(8) + (code_w - cw) / 2, ry + VY(3), TB(), selected ? C_NAVY : C_GOLD, e->code);
            fb_text_shadow(rx + VX(8) + code_w + VX(10), ry + VY(4), sc, selected ? C_WHITE : C_MUTED, e->name);
            char info[48];
            snprintf(info, sizeof(info), "%d/%d  %s", e->players, e->maxp > 0 ? e->maxp : 8, e->state == 1 ? "PLAYING" : "LOBBY");
            text_shadow_r(rx + rw - VX(10), ry + VY(4), sc, e->state == 1 ? C_AMBER : C_GREEN, info);
            ry += row_h;
        }
    }

    /* Fixed action rows at the bottom of the panel. */
    int action_top = view_top + VY(190) - row_h * 3 - VY(6);
    static const char *ACTIONS[3] = {"HOST NEW ROOM", "REFRESH LIST", "BACK TO TITLE"};
    for (int a = 0; a < 3; a++) {
        int i = g.server_count + a;
        int y = action_top + a * row_h;
        int selected = (g.browser_sel == i);
        browser_row(rx, y, rw, row_h, selected);
        fb_text_shadow(rx + VX(16), y + VY(4), sc, selected ? C_WHITE : C_MUTED, ACTIONS[a]);
        if (a == 0) text_shadow_r(rx + rw - VX(10), y + VY(4), sc, C_GOLD, "OPEN A LOBBY");
        else if (a == 1) text_shadow_r(rx + rw - VX(10), y + VY(4), sc, C_MUTED, "ASK RELAY AGAIN");
        else text_shadow_r(rx + rw - VX(10), y + VY(4), sc, C_MUTED, "ESC/B");
    }

    if (g.status_t > 0.0f && g.status_msg[0]) {
        fb_text_shadow(px + VX(4), py + VY(196), sc, C_GOLD, g.status_msg);
    }
    fb_text_shadow(VX(22), VY(248), sc, C_MUTED, "UP/DOWN: SELECT    ENTER/A: OPEN    ESC/B: BACK");
    text_shadow_r(VX(460), VY(248), sc, C_DIM, "Public relay rooms expire after 14 s without a host.");
}

void game_render_lobby(void) {
    fb_vertical_gradient(0, 0, g_fb_w, g_fb_h, fb_hex(0x0D2137), fb_hex(0x215676));
    int sc = TS();

    fb_text_shadow(VX(22), VY(12), TB(), C_GOLD, "ROOM LOBBY");
    text_shadow_r(VX(458), VY(16), sc, g.is_host ? C_CYAN : C_MUTED, g.is_host ? "YOU ARE THE HOST" : "WAITING FOR HOST");

    /* Left card: room code and name. */
    int lx = VX(20), ly = VY(42), lw = VX(218) - VX(20), lh = VY(226) - VY(42);
    panel_v(lx, ly, lw, lh, C_NAVY, 205, 175, FB_HEX_CONST(0x3E5B7C));
    fb_rect(lx, ly, lw, VY(4) + 1, C_GOLD);
    fb_text_shadow(lx + VX(14), ly + VY(14), sc, C_MUTED, "ROOM CODE");
    int box = VY(44);
    int gap = VX(8);
    int code_w = box;
    int total_w = code_w * 4 + gap * 3;
    int bx = lx + (lw - total_w) / 2;
    int by = ly + VY(30);
    for (int i = 0; i < 4; i++) {
        int x = bx + i * (code_w + gap);
        fb_rect_alpha(x, by, code_w, box, FB_HEX_CONST(0x2B4563), 235);
        fb_rect_outline(x, by, code_w, box, C_GOLD, LW());
        char ch[2] = {g.room_code[i] ? g.room_code[i] : '-', 0};
        int cw = fb_text_width(ch, TB());
        fb_text(x + (code_w - cw) / 2, by + (box - TB() * 7) / 2, TB(), C_WHITE, ch);
    }
    int ty = by + box + VY(14);
    text_shadow_c(lx + lw / 2, ty, TB(), C_WHITE, g.room_name[0] ? g.room_name : "BREW ISLE");
    ty += TB() * 9 + VY(8);
    text_shadow_c(lx + lw / 2, ty, sc, C_MUTED, g.is_host ? "Share this code with friends." : "Tell the host you are ready!");
    ty += sc * 9 + VY(6);
    if (g.status_t > 0.0f && g.status_msg[0]) text_shadow_c(lx + lw / 2, ty, sc, C_GOLD, g.status_msg);
    else text_shadow_c(lx + lw / 2, ty, sc, C_PURPLE, g.is_host ? "Press ENTER/A to start the match." : "Match starts when the host is ready.");

    /* Host legend / controls near the bottom of the left card. */
    int hy = ly + lh - VY(34);
    fb_rect(lx + VX(14), hy - VY(8), lw - VX(28), 1, FB_HEX_CONST(0x3E5B7C));
    if (g.is_host) {
        fb_text_shadow(lx + VX(14), hy, sc, C_GOLD, "LEFT/RIGHT: ROOM NAME");
        fb_text_shadow(lx + VX(14), hy + sc * 9 + VY(3), sc, C_GOLD, "ENTER/A: START    ESC/B: LEAVE");
    } else {
        fb_text_shadow(lx + VX(14), hy, sc, C_MUTED, "ENTER/A: READY CHECK");
        fb_text_shadow(lx + VX(14), hy + sc * 9 + VY(3), sc, C_GOLD, "ESC/B: LEAVE ROOM");
    }

    /* Right card: brewer list. */
    int rx = VX(230), ry0 = VY(42), rw = VX(460) - VX(230), rh = VY(226) - VY(42);
    panel_v(rx, ry0, rw, rh, C_NAVY, 205, 175, FB_HEX_CONST(0x3E5B7C));
    fb_rect(rx, ry0, rw, VY(4) + 1, C_CYAN);
    int total = 1;
    for (int i = 1; i < FB_MAX_PLAYERS; i++) if (g.players[i].active) total++;
    char head[40];
    snprintf(head, sizeof(head), "BREWERS  %d / 8", total);
    fb_text_shadow(rx + VX(14), ry0 + VY(12), sc, C_GOLD, head);
    int row_h = VY(21);
    int row_top = ry0 + VY(28);
    int shown = 0;
    /* Local player first, then remotes in slot order. */
    for (int i = 0; i < FB_MAX_PLAYERS; i++) {
        Player *p = &g.players[i];
        if (!p->active) continue;
        if (shown >= 8) break;
        int y = row_top + shown * row_h;
        int selected = (i == 0);
        fb_rect_alpha(rx + VX(10), y, rw - VX(20), row_h - VY(3), selected ? FB_HEX_CONST(0x2F5378) : FB_HEX_CONST(0x182B42), 215);
        if (selected) fb_rect_outline(rx + VX(10), y, rw - VX(20), row_h - VY(3), C_CYAN, 1);
        const HeroStyle *st = &HERO_STYLE_TABLE[p->style % HERO_STYLES];
        int sw = row_h - VY(7);
        draw_swatch(rx + VX(16), y + VY(2), sw, st->shirt);
        const char *nm = (i == 0) ? g.player_name : p->name;
        fb_text_shadow(rx + VX(16) + sw + VX(8), y + VY(5), sc, C_WHITE, nm);
        if (i == 0) text_shadow_r(rx + rw - VX(16), y + VY(5), sc, C_GOLD, p->net_host ? "YOU - HOST" : "YOU");
        else if (p->net_host) text_shadow_r(rx + rw - VX(16), y + VY(5), sc, C_CYAN, "HOST");
        shown++;
    }
    if (total == 1) {
        fb_text_shadow(rx + VX(16), row_top + row_h + VY(4), sc, C_MUTED, "Waiting for other brewers to join...");
    }

    fb_text_shadow(VX(22), VY(248), sc, C_MUTED, "Online rooms use public test.mosquitto.org:8080  -  play fair and have fun.");
}

/* ------------------------------------------------------------------------- */
/* HUD                                                                       */
/* ------------------------------------------------------------------------- */

static int hud_alive_total(void) {
    int n = 0;
    for (int i = 0; i < FB_MAX_PLAYERS; i++) if (g.players[i].active && g.players[i].alive) n++;
    return n;
}
static int hud_active_total(void) {
    int n = 0;
    for (int i = 0; i < FB_MAX_PLAYERS; i++) if (g.players[i].active) n++;
    return n;
}

static void draw_minimap(void) {
    int mx = VX(398), my = VY(10), mw = VX(470) - VX(398), mh = VY(80) - VY(10);
    panel(mx, my, mw, mh, C_NAVY, 185, FB_HEX_CONST(0x3E5B7C));
    int cx = mx + mw / 2, cy = my + mh / 2;
    int half = mw < mh ? mw : mh;
    half = half / 2 - VR(4);
    fb_rect_alpha(cx - half, cy - half, half * 2, half * 2, C_GRASS_D, 115);
    fb_rect_outline(cx - half, cy - half, half * 2, half * 2, FB_HEX_CONST(0x4A7597), 1);
    float scale = (float)half / 48.0f;
    int scx = cx + (int)(g.storm.cx * scale), scy = cy + (int)(g.storm.cz * scale);
    int sr = (int)(g.storm.r * scale);
    if (sr > half) sr = half;
    if (sr > 1) {
        fb_circle_alpha(scx, scy, sr, C_PURPLE, 34);
        fb_ring_alpha(scx, scy, sr, g_fb_h >= 400 ? 2 : 1, C_PURPLE, 225);
    }
    int dot = g_fb_h >= 400 ? 3 : 2;
    for (int i = 0; i < FB_MAX_PLAYERS; i++) {
        Player *p = &g.players[i];
        if (!p->active || !p->alive) continue;
        float px = p->is_remote ? p->rx : p->x, pz = p->is_remote ? p->rz : p->z;
        int dx = cx + (int)(fb_clampf(px, -48, 48) * scale);
        int dy = cy + (int)(fb_clampf(pz, -48, 48) * scale);
        uint16_t col = (i == 0) ? C_GOLD : (p->net_host ? C_CYAN : C_RED);
        if (i == 0) {
            fb_circle_alpha(dx, dy, dot + 2, C_GOLD, 80);
            fb_circle(dx, dy, dot, col);
        } else {
            fb_circle_alpha(dx, dy, dot, FB_HEX_CONST(0x0B1626), 170);
            fb_circle(dx, dy, dot - 1 < 1 ? 1 : dot - 1, col);
        }
    }
}

void game_render_hud(void) {
    Player *me = &g.players[0];
    int sc = TS();
    int top = VY(10), pill_h = VY(24);

    /* Top-left status pills. */
    int x = VX(12);
    char buf[64];
    int alive = hud_alive_total(), active_total = hud_active_total();
    snprintf(buf, sizeof(buf), "ALIVE %d/%d", alive, active_total > 0 ? active_total : 8);
    int w1 = fb_text_width(buf, sc) + VX(18);
    panel(x, top, w1, pill_h, C_NAVY, 190, FB_HEX_CONST(0x3E5B7C));
    fb_rect(x, top, VX(4) - VX(0) + 1, pill_h, C_GREEN);
    fb_text(x + VX(10), top + (pill_h - sc * 7) / 2, sc, C_WHITE, buf);
    x += w1 + VX(6);
    snprintf(buf, sizeof(buf), "KILLS %d", me->score);
    int w2 = fb_text_width(buf, sc) + VX(18);
    panel(x, top, w2, pill_h, C_NAVY, 190, FB_HEX_CONST(0x3E5B7C));
    fb_rect(x, top, VX(4) - VX(0) + 1, pill_h, C_GOLD);
    fb_text(x + VX(10), top + (pill_h - sc * 7) / 2, sc, C_WHITE, buf);

    /* Storm timer, top centre. */
    int secs = (int)(g.storm.left + 0.99f);
    if (secs < 0) secs = 0;
    snprintf(buf, sizeof(buf), "STORM %d:%02d", secs / 60, secs % 60);
    int sw = fb_text_width(buf, sc) + VX(22);
    int sx = (g_fb_w - sw) / 2;
    panel(sx, top, sw, pill_h, C_NAVY, 190, C_PURPLE);
    fb_rect(sx, top, sw, VY(3) + 1, g.storm.shrinking ? FB_HEX_CONST(0xFF7BD5) : C_PURPLE);
    fb_text(sx + VX(11), top + (pill_h - sc * 7) / 2, sc, g.storm.shrinking ? FB_HEX_CONST(0xFFC7EE) : C_WHITE, buf);

    draw_minimap();

    /* Wood pill under the status pills. */
    if (me->wood > 0 || 1) {
        snprintf(buf, sizeof(buf), "WOOD %d", me->wood);
        int ww = fb_text_width(buf, sc) + VX(18);
        int wy = top + pill_h + VY(5);
        panel(VX(12), wy, ww, pill_h - VY(4), C_NAVY, 170, FB_HEX_CONST(0x3E5B7C));
        fb_rect(VX(12), wy, VX(4) - VX(0) + 1, pill_h - VY(4), FB_HEX_CONST(0xD9A76A));
        fb_text(VX(22), wy + ((pill_h - VY(4)) - sc * 7) / 2, sc, C_WHITE, buf);
    }

    /* Feed lines under the wood pill. */
    int fy = top + pill_h + VY(5) + pill_h + VY(6);
    for (int k = 0; k < FB_MAX_FEED; k++) {
        int idx = (g.feed_head - 1 - k + FB_MAX_FEED * 4) % FB_MAX_FEED;
        FeedItem *f = &g.feed[idx];
        if (f->life <= 0.0f || !f->text[0]) continue;
        uint16_t col = f->life < 1.2f ? C_DIM : f->color;
        fb_text_shadow(VX(14), fy, sc, col, f->text);
        fy += sc * 9 + VY(3);
    }

    /* Banner below the timer. */
    if (g.banner_t > 0.0f && g.banner[0]) {
        int bsc = TB() - 1;
        if (bsc < 1) bsc = 1;
        int bw = fb_text_width(g.banner, bsc) + VX(34);
        int bx = (g_fb_w - bw) / 2;
        int by = top + pill_h + VY(12);
        int bh = VY(28);
        panel(bx, by, bw, bh, C_NAVY, 200, g.banner_color);
        fb_rect(bx, by, bw, VY(3) + 1, g.banner_color);
        text_shadow_c(g_fb_w / 2, by + (bh - bsc * 7) / 2, bsc, g.banner_color, g.banner);
    }

    /* Crosshair (only while alive). */
    int cx = g_fb_w / 2, cy = g_fb_h / 2;
    if (me->alive) {
        int gap = VR(4), len = VR(7), th = g_fb_h >= 400 ? 2 : 1;
        uint16_t ch = FB_HEX_CONST(0xF8FBFF);
        fb_rect_alpha(cx - gap - len, cy - th / 2 - 1, len, th + 2, C_NAVY, 120);
        fb_rect_alpha(cx + gap, cy - th / 2 - 1, len, th + 2, C_NAVY, 120);
        fb_rect_alpha(cx - th / 2 - 1, cy - gap - len, th + 2, len, C_NAVY, 120);
        fb_rect_alpha(cx - th / 2 - 1, cy + gap, th + 2, len, C_NAVY, 120);
        fb_rect(cx - gap - len, cy - th / 2, len, th, ch);
        fb_rect(cx + gap, cy - th / 2, len, th, ch);
        fb_rect(cx - th / 2, cy - gap - len, th, len, ch);
        fb_rect(cx - th / 2, cy + gap, th, len, ch);
        fb_circle(cx, cy, g_fb_h >= 400 ? 2 : 1, g.hit_marker_t > 0.0f ? C_RED : ch);
    }
    if (g.hit_marker_t > 0.0f) {
        uint16_t hc = g.hit_marker_kill ? C_RED : C_WHITE;
        int r0 = VR(7), r1 = VR(15), th = g_fb_h >= 400 ? 2 : 1;
        fb_line(cx - r1, cy - r1, cx - r0, cy - r0, hc, th);
        fb_line(cx + r1, cy - r1, cx + r0, cy - r0, hc, th);
        fb_line(cx - r1, cy + r1, cx - r0, cy + r0, hc, th);
        fb_line(cx + r1, cy + r1, cx + r0, cy + r0, hc, th);
    }

    /* Health and shield panel, bottom-left. */
    int hx = VX(12), hy = VY(222), hw = VX(210) - VX(12), hh = VY(260) - VY(222);
    panel(hx, hy, hw, hh, C_NAVY, 190, FB_HEX_CONST(0x3E5B7C));
    int bar_x = hx + VX(12), bar_w = hw - VX(24), bar_h = VY(9);
    int hp_val = (int)(fb_clampf(me->hp, 0.0f, 100.0f) + 0.5f);
    snprintf(buf, sizeof(buf), "HP %d", hp_val);
    fb_text_shadow(bar_x, hy + VY(5), sc, C_WHITE, buf);
    text_shadow_r(hx + hw - VX(12), hy + VY(5), sc, C_MUTED, me->alive ? "BREWMASTER" : "KNOCKED OUT");
    int by = hy + VY(5) + sc * 7 + VY(4);
    fb_rect(bar_x, by, bar_w, bar_h, FB_HEX_CONST(0x24344A));
    uint16_t hp_col = hp_val > 50 ? C_GREEN : (hp_val > 25 ? C_GOLD : C_RED);
    fb_rect(bar_x, by, (int)(bar_w * fb_clampf(me->hp / 100.0f, 0.0f, 1.0f)), bar_h, hp_col);
    if (me->shield > 0.0f) {
        int sh_h = VY(4) + 1;
        int sy = by + bar_h + VY(3);
        fb_rect(bar_x, sy, bar_w, sh_h, FB_HEX_CONST(0x24344A));
        fb_rect(bar_x, sy, (int)(bar_w * fb_clampf(me->shield / 100.0f, 0.0f, 1.0f)), sh_h, C_CYAN);
    }

    /* Weapon panel, bottom-right. */
    int wx = VX(296), wy = VY(220), ww = VX(468) - VX(296), wh = VY(260) - VY(220);
    panel(wx, wy, ww, wh, C_NAVY, 190, FB_HEX_CONST(0x3E5B7C));
    fb_rect(wx, wy, ww, VY(3) + 1, fb_rarity_color(me->rarity));
    const char *wname = fb_rarity_name(me->rarity);
    snprintf(buf, sizeof(buf), "%s BLASTER", wname);
    fb_text_shadow(wx + VX(10), wy + VY(7), sc, fb_rarity_color(me->rarity), buf);
    if (me->reload_t > 0.0f) {
        snprintf(buf, sizeof(buf), "RELOADING");
        text_shadow_r(wx + ww - VX(10), wy + VY(7), sc, C_GOLD, buf);
    } else {
        snprintf(buf, sizeof(buf), "%d / 24", me->ammo);
        text_shadow_r(wx + ww - VX(10), wy + VY(7), TB(), C_WHITE, buf);
    }
    /* Ammo pips. */
    int pip_w = VX(5) - VX(0) + 1, pip_gap = VX(2);
    int pips = 24, max_w = ww - VX(20);
    int step = (max_w + pip_gap) / pips;
    if (step < 1) step = 1;
    int px0 = wx + VX(10), py0 = wy + VY(24);
    for (int i = 0; i < pips; i++) {
        int px = px0 + i * step;
        if (px + pip_w > wx + ww - VX(8)) break;
        uint16_t pc = (i < me->ammo) ? fb_rarity_color(me->rarity) : FB_HEX_CONST(0x2B3E56);
        fb_rect(px, py0, pip_w, VY(4) + 1, pc);
    }

    /* Reload progress bar. */
    if (me->reload_t > 0.0f) {
        int rw = VX(150) - VX(0), rx = (g_fb_w - rw) / 2, ry = VY(196);
        float frac = 1.0f - fb_clampf(me->reload_t / 1.35f, 0.0f, 1.0f);
        fb_rect_alpha(rx - VX(4), ry - VY(4), rw + VX(8), VY(12) + VY(2), C_NAVY, 185);
        fb_rect(rx, ry, rw, VY(7), FB_HEX_CONST(0x24344A));
        fb_rect(rx, ry, (int)(rw * frac), VY(7), C_GOLD);
        text_shadow_c(g_fb_w / 2, ry - VY(18), sc, C_WHITE, "RELOADING");
    }

    /* Contextual interact prompt. */
    if (me->alive) {
        const char *prompt = NULL;
        float best = 2.45f * 2.45f;
        for (int i = 0; i < g.chest_count; i++) {
            Chest *c = &g.chests[i];
            if (c->opened || c->opening > 0.0f) continue;
            float dx = c->x - me->x, dz = c->z - me->z;
            if (dx * dx + dz * dz < best) { best = dx * dx + dz * dz; prompt = "INTERACT: OPEN CHEST"; }
        }
        if (!prompt) {
            best = 2.95f * 2.95f;
            for (int i = 0; i < g.prop_count; i++) {
                Prop *pr = &g.props[i];
                if (!pr->active) continue;
                float dx = pr->x - me->x, dz = pr->z - me->z;
                if (dx * dx + dz * dz < best) { best = dx * dx + dz * dz; prompt = pr->kind == 0 ? "INTERACT: HARVEST TREE" : "INTERACT: MINE ROCK"; }
            }
        }
        if (prompt && g.banner_t <= 0.0f) {
            int pw = fb_text_width(prompt, sc) + VX(20);
            panel((g_fb_w - pw) / 2, VY(176), pw, VY(20), C_NAVY, 180, C_GOLD);
            text_shadow_c(g_fb_w / 2, VY(182), sc, C_GOLD, prompt);
        }
    }

    /* Spectator notice. */
    if (g.spectating && !me->alive) {
        int bw = VX(260) - VX(0), bx = (g_fb_w - bw) / 2, by = VY(70);
        panel(bx, by, bw, VY(52), C_NAVY, 205, C_PURPLE);
        fb_rect(bx, by, bw, VY(3) + 1, C_PURPLE);
        text_shadow_c(g_fb_w / 2, by + VY(9), TB(), C_PURPLE, "SPECTATING");
        if (g.is_host) text_shadow_c(g_fb_w / 2, by + VY(32), sc, C_WHITE, "Hosting continues - waiting for the final brewer.");
        else text_shadow_c(g_fb_w / 2, by + VY(32), sc, C_WHITE, "ENTER/A: LEAVE MATCH   -   HOST ENDS THE MATCH");
    }

    /* Damage and low-health vignette. */
    int alpha = 0;
    if (me->hit_flash > 0.0f) alpha = (int)(fb_clampf(me->hit_flash / 0.22f, 0.0f, 1.0f) * 95.0f);
    if (me->alive && me->hp < 30.0f) {
        int pulse = 28 + (int)((__builtin_sinf(g.clock * 6.0f) * 0.5f + 0.5f) * 34.0f);
        if (pulse > alpha) alpha = pulse;
    }
    if (alpha > 0) {
        int t = VX(12) - VX(0) + 1, h = VY(10) + 1;
        fb_rect_alpha(0, 0, g_fb_w, h, C_RED, alpha);
        fb_rect_alpha(0, g_fb_h - h, g_fb_w, h, C_RED, alpha);
        fb_rect_alpha(0, 0, t, g_fb_h, C_RED, alpha);
        fb_rect_alpha(g_fb_w - t, 0, t, g_fb_h, C_RED, alpha);
    }

    /* Room badge for online play. */
    if (g.online && g.room_code[0]) {
        char rb[32];
        snprintf(rb, sizeof(rb), "ROOM %s", g.room_code);
        text_shadow_r(VX(468), VY(88), sc, C_MUTED, rb);
    }
}

/* ------------------------------------------------------------------------- */
/* Result                                                                    */
/* ------------------------------------------------------------------------- */

void game_render_result(void) {
    game_render_attract(g.attract_t, g.outfit);

    int sc = TS();
    int px = VX(20), py = VY(28), pw = VX(300) - VX(20), ph = VY(238) - VY(28);
    uint16_t accent = g.result_win ? C_GOLD : C_RED;
    panel_v(px, py, pw, ph, C_NAVY, 214, 185, g.result_win ? C_GOLD : FB_HEX_CONST(0x7A4A5A));
    fb_rect(px, py, pw, VY(5) + 1, accent);

    fb_text_shadow(px + VX(18), py + VY(10), sc, C_MUTED, g.result_online ? "ONLINE MATCH RESULT" : "SOLO DROP RESULT");
    int title_scale = 3;
    if (VS() >= 1.4f) title_scale = 4;
    if (VS() >= 2.2f) title_scale = 5;
    if (fb_text_width(g.result_title, title_scale) > pw - VX(36)) title_scale = 3;
    fb_text_shadow(px + VX(18), py + VY(22), title_scale, accent, g.result_title);
    fb_text_shadow(px + VX(18), py + VY(22) + title_scale * 7 + VY(5), sc, C_WHITE, g.result_sub);
    fb_rect(px + VX(18), py + VY(72), pw - VX(36), 1, FB_HEX_CONST(0x3E5B7C));

    /* Stat cards. */
    int card_w = (pw - VX(36) - VX(16)) / 3;
    int cy = py + VY(80), ch = VY(52);
    static const char *LABELS[3] = {"PLACEMENT", "ELIMINATIONS", "MODE"};
    char vals[3][24];
    if (g.result_placement > 0) snprintf(vals[0], sizeof(vals[0]), "#%d", g.result_placement);
    else snprintf(vals[0], sizeof(vals[0]), "-");
    snprintf(vals[1], sizeof(vals[1]), "%d", g.result_kills);
    snprintf(vals[2], sizeof(vals[2]), "%s", g.result_online ? "ONLINE" : "SOLO");
    for (int i = 0; i < 3; i++) {
        int x = px + VX(18) + i * (card_w + VX(8));
        fb_rect_alpha(x, cy, card_w, ch, FB_HEX_CONST(0x182B42), 220);
        fb_rect_outline(x, cy, card_w, ch, FB_HEX_CONST(0x3E5B7C), 1);
        fb_rect(x, cy, card_w, VY(3) + 1, accent);
        text_shadow_c(x + card_w / 2, cy + VY(6), sc, C_MUTED, LABELS[i]);
        int vs = TB();
        if (fb_text_width(vals[i], vs) > card_w - VX(10)) vs = sc;
        text_shadow_c(x + card_w / 2, cy + VY(20), vs, C_WHITE, vals[i]);
    }

    /* Message and continue prompt. */
    int my = cy + ch + VY(8);
    fb_text_shadow(px + VX(18), my, sc, C_MUTED, g.result_win ? "The cafe is yours. Last brewer standing!" : "Loot up, build cover and drop back in.");
    if (g.result_online) {
        fb_text_shadow(px + VX(18), my + sc * 9 + VY(3), sc, C_MUTED, g.is_host ? "Room closes when you continue." : "Room stays live for a moment.");
    }
    int prompt_y = py + ph - VY(26);
    if (g.state_time > 0.5f) {
        int pulse = (int)((__builtin_sinf(g.clock * 5.0f) * 0.5f + 0.5f) * 35.0f);
        uint16_t pc = fb_blend565(accent, C_WHITE, 60 + pulse);
        fb_text_shadow(px + VX(18), prompt_y, TB(), pc, "ENTER/A: CONTINUE");
    } else {
        fb_text_shadow(px + VX(18), prompt_y, TB(), C_DIM, "ENTER/A: CONTINUE");
    }

    /* Hint on the right side over the scene. */
    text_shadow_r(VX(466), VY(250), sc, C_MUTED, "FORTBREW v" FB_VERSION "  -  THANKS FOR PLAYING");
}

/* ------------------------------------------------------------------------- */
/* Top-level dispatch                                                        */
/* ------------------------------------------------------------------------- */

void game_render(void) {
    switch (g.state) {
        case GS_TITLE: game_render_title(); break;
        case GS_OUTFITS: game_render_outfits(); break;
        case GS_HELP: game_render_help(); break;
        case GS_CONNECTING: game_render_connecting(); break;
        case GS_BROWSER: game_render_browser(); break;
        case GS_LOBBY: game_render_lobby(); break;
        case GS_PLAYING:
            game_render_playfield();
            game_render_hud();
            break;
        case GS_RESULT: game_render_result(); break;
        default: break;
    }
    if (g.fade > 0.01f) {
        int a = (int)(fb_clampf(g.fade, 0.0f, 1.0f) * 255.0f);
        fb_rect_alpha(0, 0, g_fb_w, g_fb_h, fb_hex(0x06101C), a);
    }
}
