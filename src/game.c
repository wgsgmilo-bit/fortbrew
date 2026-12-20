/*
 * Fortbrew - core match simulation, offline bots, world and menu input.
 * Online room logic lives in game_online.c; drawing lives in game_render.c.
 */
#include "game_internal.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include <stdint.h>

#define PI 3.14159265f
#define WEAPON_MAG 24

Game g;
uint32_t g_net_salt = 0;

static const float STORM_WAIT[5]   = {10.0f, 8.0f, 6.0f, 5.0f, 4.0f};
static const float STORM_SHRINK[5] = {18.0f, 14.0f, 10.0f, 8.0f, 8.0f};
static const float STORM_RADIUS[6] = {55.0f, 32.0f, 19.0f, 10.0f, 4.5f, 1.2f};
static const float STORM_DPS[5]    = {2.0f, 3.0f, 5.0f, 8.0f, 12.0f};
static const int WEAPON_DMG[5]     = {12, 15, 18, 22, 26};
static const char *RARITY_NAMES[5] = {"COMMON", "UNCOMMON", "RARE", "EPIC", "LEGENDARY"};
static const uint32_t RARITY_HEX[5] = {0xAEB6C2, 0x5FD068, 0x3FA7FF, 0xB36CFF, 0xFFB52E};
static const char *BOT_NAMES[7] = {"BOT ALEX", "BOT MAYA", "BOT FINN", "BOT NOVA", "BOT REX", "BOT ZOE", "BOT KAI"};
static const char *ROOM_NAMES[5] = {"BREW ISLE", "DOUBLE SHOT", "STORMY CAFE", "LAST CUP", "ROAST ROYALE"};
static const uint32_t HOUSE_PALETTES[9][3] = {
    {0xE9D8B4, 0xB9553C, 0xC7B79C}, {0x8FB6CF, 0x44566E, 0xB7AA98}, {0xA7C48F, 0x6B4A32, 0xC4B69C},
    {0xF0D98A, 0xA5483D, 0xCBB895}, {0xE8E3D8, 0x2F7C82, 0xBFB8A8}, {0xCFD3D8, 0x4A6382, 0xBEB8AD},
    {0xD2906A, 0x3A3A44, 0xC4A78D}, {0xF2E6C8, 0x4E7A48, 0xC9BBA1}, {0x9CC6DD, 0xA6423A, 0xB9AF9F}
};
static const float HOUSE_LAYOUT[9][5] = {
    {-18, -14, 10, 8, 0}, {16, -18, 11, 9, 1}, {24, 12, 9, 11, 3},
    {-24, 18, 12, 9, 2}, {0, 22, 8, 8, 0}, {-8, -28, 10, 7, 0},
    {34, -34, 9, 9, 1}, {-35, -2, 8, 12, 2}, {8, 0, 9, 8, 0}
};

void fb_set_net_salt(uint32_t s) { g_net_salt = s; }

float fb_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

float fb_lerp_angle(float a, float b, float t) {
    float d = b - a;
    while (d > PI) d -= 2.0f * PI;
    while (d < -PI) d += 2.0f * PI;
    return a + d * t;
}

const char *fb_rarity_name(int rarity) {
    if (rarity < 0) rarity = 0;
    if (rarity > 4) rarity = 4;
    return RARITY_NAMES[rarity];
}
uint16_t fb_rarity_color(int rarity) {
    if (rarity < 0) rarity = 0;
    if (rarity > 4) rarity = 4;
    return fb_hex(RARITY_HEX[rarity]);
}

static uint32_t rng_next(uint32_t *s) {
    *s = *s * 1664525u + 1013904223u;
    return *s;
}
static float rng_f(uint32_t *s) {
    return (float)((rng_next(s) >> 8) & 0xFFFFFF) / 16777216.0f;
}

uint32_t fb_random_u32(void) {
    static uint32_t s = 0;
    if (s == 0) {
        s = (uint32_t)time(NULL) * 2654435761u ^ g_net_salt ^ (uint32_t)clock() * 40503u ^ (uint32_t)(uintptr_t)&g;
        if (s == 0) s = 0x9E3779B9u;
    }
    return rng_next(&s);
}

uint32_t fb_hash_str(const char *s, uint32_t seed) {
    uint32_t h = 2166136261u ^ (seed * 16777619u);
    while (s && *s) { h ^= (uint8_t)*s++; h *= 16777619u; }
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    return h;
}

/* ------------------------------------------------------------------------- */
/* Effects                                                                   */
/* ------------------------------------------------------------------------- */

void fb_set_banner(const char *text, uint16_t color, float time) {
    snprintf(g.banner, sizeof(g.banner), "%s", text ? text : "");
    g.banner_color = color;
    g.banner_t = time;
}

void fb_add_feed(const char *text, uint16_t color) {
    FeedItem *f = &g.feed[g.feed_head];
    snprintf(f->text, sizeof(f->text), "%s", text ? text : "");
    f->color = color;
    f->life = 5.5f;
    g.feed_head = (g.feed_head + 1) % FB_MAX_FEED;
}

void fb_spawn_particles(float x, float y, float z, uint16_t color, int count, float speed) {
    for (int c = 0; c < count; c++) {
        for (int i = 0; i < FB_MAX_PARTICLES; i++) {
            if (g.particles[i].active) continue;
            Particle *p = &g.particles[i];
            float a = (float)(fb_random_u32() & 0xFFFF) / 65536.0f * 2.0f * PI;
            float up = 0.25f + (float)(fb_random_u32() & 0xFF) / 255.0f * 0.9f;
            p->active = 1;
            p->x = x; p->y = y; p->z = z;
            p->vx = __builtin_cosf(a) * speed * (0.35f + (fb_random_u32() & 255) / 400.0f);
            p->vz = __builtin_sinf(a) * speed * (0.35f + (fb_random_u32() & 255) / 400.0f);
            p->vy = up * speed;
            p->maxlife = p->life = 0.35f + ((fb_random_u32() & 255) / 255.0f) * 0.5f;
            p->size = 0.06f + ((fb_random_u32() & 255) / 255.0f) * 0.08f;
            p->color = color;
            break;
        }
    }
}

void fb_spawn_tracer(float ax, float ay, float az, float bx, float by, float bz, uint16_t color, float life) {
    for (int i = 0; i < FB_MAX_TRACERS; i++) {
        Tracer *t = &g.tracers[i];
        if (t->active) continue;
        t->active = 1; t->ax = ax; t->ay = ay; t->az = az; t->bx = bx; t->by = by; t->bz = bz;
        t->life = t->maxlife = life; t->color = color;
        return;
    }
}

void fb_spawn_floater(float x, float y, float z, const char *text, uint16_t color) {
    for (int i = 0; i < FB_MAX_FLOATERS; i++) {
        Floater *f = &g.floaters[i];
        if (f->active) continue;
        f->active = 1; f->x = x; f->y = y; f->z = z; f->life = 0.8f;
        snprintf(f->text, sizeof(f->text), "%s", text ? text : "");
        f->color = color;
        return;
    }
}

static void update_fx(float dt) {
    for (int i = 0; i < FB_MAX_TRACERS; i++) {
        Tracer *t = &g.tracers[i];
        if (!t->active) continue;
        t->life -= dt;
        if (t->life <= 0) t->active = 0;
    }
    for (int i = 0; i < FB_MAX_PARTICLES; i++) {
        Particle *p = &g.particles[i];
        if (!p->active) continue;
        p->life -= dt;
        if (p->life <= 0) { p->active = 0; continue; }
        p->x += p->vx * dt; p->z += p->vz * dt; p->y += p->vy * dt;
        p->vy -= 7.5f * dt;
        if (p->y < 0.03f) { p->y = 0.03f; p->vy = -p->vy * 0.3f; p->vx *= 0.7f; p->vz *= 0.7f; }
    }
    for (int i = 0; i < FB_MAX_FLOATERS; i++) {
        Floater *f = &g.floaters[i];
        if (!f->active) continue;
        f->life -= dt; f->y += dt * 1.1f;
        if (f->life <= 0) f->active = 0;
    }
    for (int i = 0; i < FB_MAX_FEED; i++) {
        if (g.feed[i].life > 0) g.feed[i].life -= dt;
    }
    if (g.banner_t > 0) g.banner_t -= dt;
    if (g.hit_marker_t > 0) g.hit_marker_t -= dt;
    if (g.cam_shake > 0) g.cam_shake -= dt * 2.2f;
    if (g.storm_flash_t > 0) g.storm_flash_t -= dt;
}

/* ------------------------------------------------------------------------- */
/* World setup                                                               */
/* ------------------------------------------------------------------------- */

static void add_collider(float x0, float x1, float z0, float z1, float top, uint16_t color) {
    if (g.collider_count >= FB_MAX_COLLIDERS) return;
    Collider *c = &g.colliders[g.collider_count++];
    c->x0 = x0; c->x1 = x1; c->z0 = z0; c->z1 = z1; c->top = top; c->color = color;
}

static void setup_world(void) {
    g.house_count = FB_MAX_HOUSES;
    g.collider_count = 0;
    for (int i = 0; i < FB_MAX_HOUSES; i++) {
        HouseDef *h = &g.houses[i];
        h->cx = HOUSE_LAYOUT[i][0]; h->cz = HOUSE_LAYOUT[i][1];
        h->w = HOUSE_LAYOUT[i][2]; h->d = HOUSE_LAYOUT[i][3]; h->door = (int)HOUSE_LAYOUT[i][4];
        h->wall = fb_hex(HOUSE_PALETTES[i][0]);
        h->roof = fb_hex(HOUSE_PALETTES[i][1]);
        h->floor = fb_hex(HOUSE_PALETTES[i][2]);

        float hw = h->w * 0.5f, hd = h->d * 0.5f, T = 0.34f, G = 1.28f;
        uint16_t col = h->wall;
        float xa = h->cx - hw, xb = h->cx + hw, za = h->cz - hd, zb = h->cz + hd;
        /* +Z and -Z walls */
        for (int side = 0; side < 2; side++) {
            float z = side == 0 ? zb : za;
            if ((side == 0 && h->door == 0) || (side == 1 && h->door == 1)) {
                add_collider(xa - T * 0.5f, h->cx - G, z - T * 0.5f, z + T * 0.5f, 3.0f, col);
                add_collider(h->cx + G, xb + T * 0.5f, z - T * 0.5f, z + T * 0.5f, 3.0f, col);
            } else {
                add_collider(xa - T * 0.5f, xb + T * 0.5f, z - T * 0.5f, z + T * 0.5f, 3.0f, col);
            }
        }
        /* -X and +X walls */
        for (int side = 0; side < 2; side++) {
            float x = side == 0 ? xa : xb;
            if ((side == 0 && h->door == 3) || (side == 1 && h->door == 2)) {
                add_collider(x - T * 0.5f, x + T * 0.5f, za - T * 0.5f, h->cz - G, 3.0f, col);
                add_collider(x - T * 0.5f, x + T * 0.5f, h->cz + G, zb + T * 0.5f, 3.0f, col);
            } else {
                add_collider(x - T * 0.5f, x + T * 0.5f, za - T * 0.5f, zb + T * 0.5f, 3.0f, col);
            }
        }
    }

    /* One chest per house, plus three in the open. */
    g.chest_count = 0;
    for (int i = 0; i < g.house_count; i++) {
        HouseDef *h = &g.houses[i];
        float hw = h->w * 0.5f, hd = h->d * 0.5f;
        Chest *c = &g.chests[g.chest_count];
        c->x = h->cx; c->z = h->cz;
        if (h->door == 0) c->z = h->cz - hd * 0.38f;
        else if (h->door == 1) c->z = h->cz + hd * 0.38f;
        else if (h->door == 2) c->x = h->cx - hw * 0.38f;
        else c->x = h->cx + hw * 0.38f;
        c->idx = g.chest_count; c->opened = 0; c->opening = 0;
        g.chest_count++;
    }
    static const float OPEN_CHESTS[3][2] = {{-10.0f, 8.0f}, {26.5f, -1.0f}, {30.0f, 28.0f}};
    for (int i = 0; i < 3; i++) {
        Chest *c = &g.chests[g.chest_count];
        c->x = OPEN_CHESTS[i][0]; c->z = OPEN_CHESTS[i][1];
        c->idx = g.chest_count; c->opened = 0; c->opening = 0;
        g.chest_count++;
    }

    /* Trees and rocks, deterministic across every client. */
    uint32_t rs = 0xC0FFEE11u;
    g.prop_count = 0;
    int trees = 0, rocks = 0;
    for (int attempt = 0; attempt < 7000 && g.prop_count < 46; attempt++) {
        float x = (rng_f(&rs) * 2.0f - 1.0f) * 41.0f;
        float z = (rng_f(&rs) * 2.0f - 1.0f) * 41.0f;
        int pick = (int)(rng_next(&rs) % 10);
        int kind;
        if (trees >= 32) kind = 1;
        else if (rocks >= 14) kind = 0;
        else kind = (pick < 7) ? 0 : 1;
        if (fabsf(x) < 5.0f && fabsf(z) < 5.0f) continue;
        int bad = 0;
        for (int h = 0; h < g.house_count && !bad; h++) {
            HouseDef *hd = &g.houses[h];
            if (x > hd->cx - hd->w * 0.5f - 2.4f && x < hd->cx + hd->w * 0.5f + 2.4f &&
                z > hd->cz - hd->d * 0.5f - 2.4f && z < hd->cz + hd->d * 0.5f + 2.4f) bad = 1;
        }
        for (int c = 0; c < g.chest_count && !bad; c++) {
            float dx = x - g.chests[c].x, dz = z - g.chests[c].z;
            if (dx * dx + dz * dz < 3.0f * 3.0f) bad = 1;
        }
        for (int p = 0; p < g.prop_count && !bad; p++) {
            float dx = x - g.props[p].x, dz = z - g.props[p].z;
            if (dx * dx + dz * dz < 2.6f * 2.6f) bad = 1;
        }
        if (bad) continue;
        Prop *p = &g.props[g.prop_count++];
        p->active = 1; p->kind = kind; p->x = x; p->z = z;
        p->r = kind == 0 ? 0.30f : 0.95f;
        p->maxhp = p->hp = kind == 0 ? 3.0f : 4.0f;
        p->seed = rng_f(&rs) * 6.283f;
        if (kind == 0) trees++; else rocks++;
    }
}

static int point_in_house(float x, float z, float margin) {
    for (int h = 0; h < g.house_count; h++) {
        HouseDef *hd = &g.houses[h];
        if (x > hd->cx - hd->w * 0.5f - margin && x < hd->cx + hd->w * 0.5f + margin &&
            z > hd->cz - hd->d * 0.5f - margin && z < hd->cz + hd->d * 0.5f + margin) return 1;
    }
    return 0;
}

static int circle_hits_aabb(float x, float z, float r, float x0, float x1, float z0, float z1) {
    float qx = x < x0 ? x0 : (x > x1 ? x1 : x);
    float qz = z < z0 ? z0 : (z > z1 ? z1 : z);
    float dx = x - qx, dz = z - qz;
    return dx * dx + dz * dz < r * r;
}

static int build_spot_free(float x0, float x1, float z0, float z1) {
    if (x0 < -FB_PLAY_HALF || x1 > FB_PLAY_HALF || z0 < -FB_PLAY_HALF || z1 > FB_PLAY_HALF) return 0;
    for (int i = 0; i < g.collider_count; i++) {
        Collider *c = &g.colliders[i];
        if (x0 < c->x1 && x1 > c->x0 && z0 < c->z1 && z1 > c->z0) return 0;
    }
    for (int i = 0; i < FB_MAX_BUILDS; i++) {
        Build *b = &g.builds[i];
        if (!b->active) continue;
        if (x0 < b->x1 && x1 > b->x0 && z0 < b->z1 && z1 > b->z0) return 0;
    }
    return 1;
}

int fb_point_blocked(float x, float z, float radius, int for_shot) {
    (void)for_shot;
    if (x < -FB_PLAY_HALF + radius || x > FB_PLAY_HALF - radius || z < -FB_PLAY_HALF + radius || z > FB_PLAY_HALF - radius) return 1;
    for (int i = 0; i < g.collider_count; i++) {
        Collider *c = &g.colliders[i];
        if (circle_hits_aabb(x, z, radius, c->x0, c->x1, c->z0, c->z1)) return 1;
    }
    for (int i = 0; i < FB_MAX_BUILDS; i++) {
        Build *b = &g.builds[i];
        if (!b->active) continue;
        if (circle_hits_aabb(x, z, radius, b->x0, b->x1, b->z0, b->z1)) return 1;
    }
    for (int i = 0; i < g.prop_count; i++) {
        Prop *p = &g.props[i];
        if (!p->active) continue;
        float dx = x - p->x, dz = z - p->z, rr = radius + p->r;
        if (dx * dx + dz * dz < rr * rr) return 1;
    }
    return 0;
}

void fb_world_prepare_match(void) {
    if (g.house_count == 0) setup_world();
    for (int i = 0; i < g.chest_count; i++) { g.chests[i].opened = 0; g.chests[i].opening = 0; }
    memset(g.builds, 0, sizeof(g.builds));
    memset(g.tracers, 0, sizeof(g.tracers));
    memset(g.particles, 0, sizeof(g.particles));
    memset(g.floaters, 0, sizeof(g.floaters));
    for (int i = 0; i < FB_MAX_FEED; i++) g.feed[i].life = 0;
    g.feed_head = 0;
    g.banner_t = 0;
    g.hit_marker_t = 0;
    g.cam_shake = 0;
    g.storm_audio_cd = 0;
    g.storm_warning_cd = 0;
}

/* ------------------------------------------------------------------------- */
/* Storm                                                                     */
/* ------------------------------------------------------------------------- */

void fb_storm_eval(uint32_t seed, float t, Storm *out) {
    if (t < 0) t = 0;
    uint32_t s = seed ? seed : 1u;
    float cx[6], cz[6];
    cx[0] = 0; cz[0] = 0;
    for (int i = 1; i < 6; i++) {
        float ang = rng_f(&s) * 2.0f * PI;
        float travel = 0.38f * (STORM_RADIUS[i - 1] - STORM_RADIUS[i]);
        cx[i] = cx[i - 1] + __builtin_cosf(ang) * travel;
        cz[i] = cz[i - 1] + __builtin_sinf(ang) * travel;
    }
    float acc = 0.0f;
    for (int i = 0; i < 5; i++) {
        float total = STORM_WAIT[i] + STORM_SHRINK[i];
        if (t < acc + total || i == 4) {
            float local = t - acc;
            float left = total - local;
            if (left < 0) left = 0;
            float k = 0.0f;
            if (local > STORM_WAIT[i]) k = (local - STORM_WAIT[i]) / STORM_SHRINK[i];
            if (k > 1.0f) k = 1.0f;
            out->cx = cx[i] + (cx[i + 1] - cx[i]) * k;
            out->cz = cz[i] + (cz[i + 1] - cz[i]) * k;
            out->r = STORM_RADIUS[i] + (STORM_RADIUS[i + 1] - STORM_RADIUS[i]) * k;
            out->dps = STORM_DPS[i];
            out->phase = i;
            out->left = left;
            out->shrinking = (local > STORM_WAIT[i] && local < total) ? 1 : 0;
            return;
        }
        acc += total;
    }
}

/* ------------------------------------------------------------------------- */
/* Collision, ray casts and builds                                           */
/* ------------------------------------------------------------------------- */

static int try_move(Player *p, float dx, float dz) {
    int moved = 0;
    float nx = p->x + dx;
    if (!fb_point_blocked(nx, p->z, 0.42f, 0)) { p->x = nx; moved = 1; }
    float nz = p->z + dz;
    if (!fb_point_blocked(p->x, nz, 0.42f, 0)) { p->z = nz; moved = 1; }
    return moved;
}

static float ray_aabb2d(float ox, float oz, float dx, float dz, float minx, float maxx, float minz, float maxz, float maxd) {
    float tmin = 0.0f, tmax = maxd;
    if (fabsf(dx) < 1e-6f) {
        if (ox < minx || ox > maxx) return -1.0f;
    } else {
        float t1 = (minx - ox) / dx, t2 = (maxx - ox) / dx;
        if (t1 > t2) { float tmp = t1; t1 = t2; t2 = tmp; }
        if (t1 > tmin) tmin = t1;
        if (t2 < tmax) tmax = t2;
        if (tmin > tmax) return -1.0f;
    }
    if (fabsf(dz) < 1e-6f) {
        if (oz < minz || oz > maxz) return -1.0f;
    } else {
        float t1 = (minz - oz) / dz, t2 = (maxz - oz) / dz;
        if (t1 > t2) { float tmp = t1; t1 = t2; t2 = tmp; }
        if (t1 > tmin) tmin = t1;
        if (t2 < tmax) tmax = t2;
        if (tmin > tmax) return -1.0f;
    }
    return tmin >= 0.0f ? tmin : -1.0f;
}

static float ray_circle(float ox, float oz, float dx, float dz, float cx, float cz, float r, float maxd) {
    float fx = ox - cx, fz = oz - cz;
    float b = fx * dx + fz * dz;
    float c = fx * fx + fz * fz - r * r;
    if (c <= 0.0f) return 0.0f;
    float disc = b * b - c;
    if (disc < 0.0f) return -1.0f;
    float t = -b - __builtin_sqrtf(disc);
    return (t >= 0.0f && t <= maxd) ? t : -1.0f;
}

int fb_ray_block(float ox, float oz, float dx, float dz, float maxd, int ignore_index, int *hit_build) {
    float best = maxd;
    int hb = -1;
    for (int i = 0; i < g.collider_count; i++) {
        Collider *c = &g.colliders[i];
        float t = ray_aabb2d(ox, oz, dx, dz, c->x0, c->x1, c->z0, c->z1, best);
        if (t >= 0.0f && t < best) { best = t; hb = -1; }
    }
    for (int i = 0; i < g.prop_count; i++) {
        Prop *p = &g.props[i];
        if (!p->active) continue;
        if (dx * (p->x - ox) + dz * (p->z - oz) < -1.0f) continue;
        float t = ray_circle(ox, oz, dx, dz, p->x, p->z, p->r * 0.92f, best);
        if (t >= 0.0f && t < best) { best = t; hb = -1; }
    }
    for (int i = 0; i < FB_MAX_BUILDS; i++) {
        if (i == ignore_index) continue;
        Build *b = &g.builds[i];
        if (!b->active) continue;
        float t = ray_aabb2d(ox, oz, dx, dz, b->x0, b->x1, b->z0, b->z1, best);
        if (t >= 0.0f && t < best) { best = t; hb = i; }
    }
    if (hit_build) *hit_build = hb;
    return (int)(best * 100.0f);
}

static void compute_build_placement(float px, float pz, float yaw, float *cx, float *cz, int *axis) {
    float ang = fmodf(yaw, PI);
    if (ang < 0) ang += PI;
    if (ang < PI * 0.25f || ang >= PI * 0.75f) {
        *axis = 0;
        *cx = px;
        *cz = pz + (__builtin_cosf(yaw) >= 0 ? 2.45f : -2.45f);
    } else {
        *axis = 1;
        *cx = px + (__builtin_sinf(yaw) >= 0 ? 2.45f : -2.45f);
        *cz = pz;
    }
}

static int build_bounds(float cx, float cz, int axis, float *x0, float *x1, float *z0, float *z1) {
    if (axis == 0) { *x0 = cx - 1.7f; *x1 = cx + 1.7f; *z0 = cz - 0.22f; *z1 = cz + 0.22f; }
    else { *x0 = cx - 0.22f; *x1 = cx + 0.22f; *z0 = cz - 1.7f; *z1 = cz + 1.7f; }
    return build_spot_free(*x0, *x1, *z0, *z1);
}

static int place_build(Player *p, float yaw) {
    if (p->wood < 12) return 0;
    float cx, cz; int axis;
    compute_build_placement(p->x, p->z, yaw, &cx, &cz, &axis);
    float x0, x1, z0, z1;
    if (!build_bounds(cx, cz, axis, &x0, &x1, &z0, &z1)) return 0;
    int slot = -1;
    for (int i = 0; i < FB_MAX_BUILDS; i++) if (!g.builds[i].active) { slot = i; break; }
    if (slot < 0) { /* recycle the oldest-style slot: lowest HP offline, else last */ slot = FB_MAX_BUILDS - 1; }
    Build *b = &g.builds[slot];
    memset(b, 0, sizeof(*b));
    b->active = 1; b->axis = axis; b->cx = cx; b->cz = cz;
    b->x0 = x0; b->x1 = x1; b->z0 = z0; b->z1 = z1;
    b->maxhp = b->hp = g.online ? 9999.0f : 125.0f;
    b->indestructible = g.online;
    b->color = (p == &g.players[0]) ? fb_hex(0xC99157) : fb_hex(0xB98555);
    b->owner = (int)(p - g.players);
    if (g.online) snprintf(b->owner_id, sizeof(b->owner_id), "%s", p->net_id);
    p->wood -= 12;
    fb_spawn_particles(cx, 1.2f, cz, fb_hex(0xD9A76A), 8, 1.8f);
    audio_play(SFX_HIT, p == &g.players[0] ? 0.55f : 0.25f);
    return 1;
}

static void damage_build(int slot, float dmg, int attacker_idx) {
    if (slot < 0 || slot >= FB_MAX_BUILDS) return;
    Build *b = &g.builds[slot];
    if (!b->active || b->indestructible) {
        if (b->active) fb_spawn_particles(b->cx, 1.4f, b->cz, fb_hex(0xE8D8B8), 3, 1.2f);
        return;
    }
    b->hp -= dmg;
    fb_spawn_particles(b->cx, 1.4f, b->cz, fb_hex(0xD9A76A), 4, 1.6f);
    if (b->hp <= 0.0f) {
        b->active = 0;
        fb_spawn_particles(b->cx, 1.2f, b->cz, fb_hex(0xC99157), 16, 2.6f);
        if (attacker_idx == 0) fb_add_feed("YOU DESTROYED A WALL", fb_hex(0xFFE08A));
    }
}

/* ------------------------------------------------------------------------- */
/* Spawning and reset                                                        */
/* ------------------------------------------------------------------------- */

void fb_spawn_from_seed(uint32_t seed, const char *id, float *out_x, float *out_z) {
    uint32_t h = fb_hash_str(id, seed ^ 0xA53C9E17u);
    for (int tries = 0; tries < 120; tries++) {
        uint32_t s = h + (uint32_t)tries * 2654435761u;
        float ang = rng_f(&s) * 2.0f * PI;
        float rad = 7.0f + rng_f(&s) * 27.0f;
        float x = __builtin_cosf(ang) * rad, z = __builtin_sinf(ang) * rad;
        if (!fb_point_blocked(x, z, 0.85f, 0)) { *out_x = x; *out_z = z; return; }
    }
    *out_x = 0.0f; *out_z = 0.0f;
}

static void reset_player(Player *p, uint32_t seed) {
    int active = p->active, is_bot = p->is_bot, is_remote = p->is_remote, style = p->style;
    char name[20], net_id[24];
    snprintf(name, sizeof(name), "%s", p->name);
    snprintf(net_id, sizeof(net_id), "%s", p->net_id);
    float x = p->x, z = p->z;
    int have_pos = 0;
    if (p->is_remote) {
        fb_spawn_from_seed(seed, p->net_id, &x, &z);
        have_pos = 1;
    } else if (is_bot) {
        for (int tries = 0; tries < 80 && !have_pos; tries++) {
            x = ((float)(fb_random_u32() & 0xFFFF) / 65536.0f * 2.0f - 1.0f) * 35.0f;
            z = ((float)(fb_random_u32() & 0xFFFF) / 65536.0f * 2.0f - 1.0f) * 35.0f;
            if (fb_point_blocked(x, z, 0.8f, 0)) continue;
            float dx = x - g.players[0].x, dz = z - g.players[0].z;
            if (dx * dx + dz * dz < 13.0f * 13.0f) continue;
            have_pos = 1;
        }
        if (!have_pos) { x = 10.0f; z = 10.0f; }
    }
    memset(p, 0, sizeof(*p));
    p->active = active; p->is_bot = is_bot; p->is_remote = is_remote; p->style = style;
    snprintf(p->name, sizeof(p->name), "%s", name);
    snprintf(p->net_id, sizeof(p->net_id), "%s", net_id);
    p->x = x; p->z = z; p->rx = x; p->rz = z; p->tx = x; p->tz = z;
    p->yaw = 0.35f + (fb_random_u32() & 255) / 255.0f * 5.2f;
    p->ryaw = p->tyaw = p->yaw;
    p->hp = 100.0f; p->shield = 0.0f; p->alive = 1; p->rarity = 0; p->ammo = WEAPON_MAG; p->wood = 0;
    p->fire_cd = 0; p->reload_t = 0; p->bot_chest = -1; p->bot_last_attacker = -1;
    p->bot_fire_cd = 0.8f + (fb_random_u32() & 255) / 500.0f;
    p->net_seen_ms = (uint32_t)g.clock_ms;
    (void)seed;
}

void online_reset_room_players(void) {
    /* Keep remote lobby identities; reset match stats. */
    g.player_count = FB_MAX_PLAYERS;
    for (int i = 0; i < FB_MAX_PLAYERS; i++) {
        Player *p = &g.players[i];
        if (i == 0) {
            char sid[24], nm[20]; int style = g.outfit;
            snprintf(sid, sizeof(sid), "%s", g.self_id);
            snprintf(nm, sizeof(nm), "%s", g.player_name);
            memset(p, 0, sizeof(*p));
            p->active = 1; p->style = style;
            snprintf(p->net_id, sizeof(p->net_id), "%s", sid);
            snprintf(p->name, sizeof(p->name), "%s", nm);
            p->hp = 100; p->shield = 0; p->alive = 1; p->ammo = WEAPON_MAG;
            p->net_seen_ms = (uint32_t)g.clock_ms;
        } else if (p->active) {
            if (!p->is_remote || !p->net_id[0]) {
                /* Drop stale offline bots or leftover slots before a room match. */
                memset(p, 0, sizeof(*p));
                continue;
            }
            int style = p->style;
            char name[20], id[24];
            int host = p->net_host;
            snprintf(name, sizeof(name), "%s", p->name);
            snprintf(id, sizeof(id), "%s", p->net_id);
            memset(p, 0, sizeof(*p));
            p->active = 1; p->is_remote = 1; p->style = style; p->net_host = host;
            snprintf(p->name, sizeof(p->name), "%s", name);
            snprintf(p->net_id, sizeof(p->net_id), "%s", id);
            p->hp = 100; p->shield = 0; p->alive = 1; p->ammo = WEAPON_MAG;
            p->net_seen_ms = (uint32_t)g.clock_ms;
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Combat                                                                    */
/* ------------------------------------------------------------------------- */

static void start_reload(Player *p) {
    if (p->reload_t > 0.0f) return;
    p->reload_t = p->is_bot ? 1.6f : 1.35f;
}

static int alive_count_now(void) {
    int n = 0;
    for (int i = 0; i < g.player_count && i < FB_MAX_PLAYERS; i++) {
        if (g.players[i].active && g.players[i].alive) n++;
    }
    return n;
}

void fb_finish_match(int win, const char *title, const char *sub) {
    int kills = g.players[0].score;
    int placement = g.result_placement;
    g.state = GS_RESULT;
    g.state_time = 0;
    g.result_win = win;
    g.result_kills = kills;
    if (placement <= 0) placement = win ? 1 : alive_count_now() + 1;
    g.result_placement = placement;
    g.result_online = g.online;
    snprintf(g.result_title, sizeof(g.result_title), "%s", title ? title : (win ? "VICTORY ROYALE" : "ELIMINATED"));
    snprintf(g.result_sub, sizeof(g.result_sub), "%s", sub ? sub : "");
    g.result_disconnect_timer = 0.9f;
    g.result_cleanup_done = 0;
    g.spectating = 0;
    audio_play(win ? SFX_WIN : SFX_LOSE, 0.95f);
}

static void offline_eliminate(int victim, int attacker) {
    Player *v = &g.players[victim];
    if (!v->active || !v->alive) return;
    v->alive = 0; v->hp = 0; v->reload_t = 0;
    fb_spawn_particles(v->x, 1.0f, v->z, fb_hex(0xFFD166), 22, 3.2f);
    fb_spawn_particles(v->x, 1.2f, v->z, fb_rarity_color(v->rarity), 8, 2.2f);
    char line[52];
    if (attacker >= 0 && attacker != victim && g.players[attacker].active) {
        if (attacker != 0) g.players[attacker].score++;
        snprintf(line, sizeof(line), "%s ELIMINATED %s", g.players[attacker].name, v->name);
        fb_add_feed(line, attacker == 0 ? fb_hex(0xFFE08A) : fb_hex(0xE6ECF5));
        if (attacker == 0) {
            fb_set_banner("ELIMINATED!", fb_hex(0xFFE08A), 1.6f);
            g.hit_marker_t = 0.35f; g.hit_marker_kill = 1;
            audio_play(SFX_HIT, 0.8f);
        }
    } else {
        snprintf(line, sizeof(line), "%s WAS LOST TO THE STORM", v->name);
        fb_add_feed(line, fb_hex(0xC58CFF));
    }
    if (victim == 0) {
        int alive = alive_count_now();
        const char *winner = (attacker >= 0 && attacker != 0) ? g.players[attacker].name : "THE STORM";
        char sub[72];
        if (attacker == 0) winner = g.players[0].name;
        snprintf(sub, sizeof(sub), "WINNER: %s   -   PLACEMENT #%d", winner, alive + 1);
        g.result_placement = alive + 1;
        fb_finish_match(0, "ELIMINATED", sub);
        return;
    }
    if (g.players[0].alive) {
        int alive = alive_count_now();
        if (alive == 1) {
            g.result_placement = 1;
            fb_finish_match(1, "VICTORY ROYALE", "LAST BREWER STANDING - GG!");
        }
    }
}

static void damage_offline(int target, float dmg, int attacker) {
    Player *t = &g.players[target];
    if (!t->active || !t->alive) return;
    if (dmg < 1.0f) dmg = 1.0f;
    float rem = dmg;
    if (t->shield > 0.0f) {
        float s = t->shield < rem ? t->shield : rem;
        t->shield -= s; rem -= s;
    }
    if (rem > 0.0f) t->hp -= rem;
    t->hit_flash = 0.22f;
    if (target == 0) {
        g.cam_shake = 0.35f;
        audio_play(SFX_HIT, 0.45f);
    }
    if (target != 0) {
        t->damage_taken = 3.5f;
        t->bot_last_attacker = attacker;
        if (attacker == 0) {
            g.hit_marker_t = 0.22f; g.hit_marker_kill = 0;
            char buf[12]; snprintf(buf, sizeof(buf), "%d", (int)(dmg + 0.5f));
            fb_spawn_floater(t->x, 2.05f, t->z, buf, fb_hex(0xFFFFFF));
            audio_play(SFX_HIT, 0.55f);
        }
    }
    if (t->hp <= 0.0f) {
        t->hp = 0.0f;
        offline_eliminate(target, attacker);
    }
}

static float aim_assist_yaw(float ox, float oz, float yaw, float max_angle, float max_dist) {
    float best = yaw, best_ang = max_angle;
    int have = 0;
    for (int i = 0; i < g.player_count && i < FB_MAX_PLAYERS; i++) {
        Player *t = &g.players[i];
        if (i == 0 || !t->active || !t->alive) continue;
        float tx = t->is_remote ? t->rx : t->x;
        float tz = t->is_remote ? t->rz : t->z;
        float dx = tx - ox, dz = tz - oz;
        float d2 = dx * dx + dz * dz;
        if (d2 > max_dist * max_dist || d2 < 0.25f) continue;
        float ang = atan2f(dx, dz);
        float diff = ang - yaw;
        while (diff > PI) diff -= 2.0f * PI;
        while (diff < -PI) diff += 2.0f * PI;
        if (fabsf(diff) > best_ang) continue;
        float dist = __builtin_sqrtf(d2);
        float dxn = dx / dist, dzn = dz / dist;
        int hb = -1;
        float blocked = (float)fb_ray_block(ox, oz, dxn, dzn, dist, -1, &hb) / 100.0f;
        if (blocked < dist - 0.7f) continue;
        best_ang = fabsf(diff); best = ang; have = 1;
    }
    return have ? best : yaw;
}

static void fire_shot(Player *p, int pidx, float yaw, int is_bot) {
    float ox = p->x, oz = p->z;
    float dx = __builtin_sinf(yaw), dz = __builtin_cosf(yaw);
    float muzzle_x = ox + dx * 0.95f, muzzle_z = oz + dz * 0.95f;
    p->firing_anim = 0.2f;
    fb_spawn_particles(muzzle_x, 1.18f, muzzle_z, fb_hex(0xFFE08A), 3, 1.4f);

    int hit_build = -1;
    float wall_t = (float)fb_ray_block(ox, oz, dx, dz, 42.0f, -1, &hit_build) / 100.0f;
    int target = -1;
    float target_t = wall_t;
    for (int i = 0; i < g.player_count && i < FB_MAX_PLAYERS; i++) {
        if (i == pidx) continue;
        Player *t = &g.players[i];
        if (!t->active || !t->alive) continue;
        float tx = t->is_remote ? t->rx : t->x;
        float tz = t->is_remote ? t->rz : t->z;
        float rx = tx - ox, rz = tz - oz;
        float along = rx * dx + rz * dz;
        if (along <= 0.3f || along >= target_t) continue;
        float perp2 = rx * rx + rz * rz - along * along;
        if (perp2 > 0.70f * 0.70f) continue;
        target = i; target_t = along;
    }

    float dmg_base = (float)WEAPON_DMG[p->rarity < 0 ? 0 : (p->rarity > 4 ? 4 : p->rarity)];
    if (is_bot) dmg_base *= 0.62f;
    float ex = ox + dx * target_t, ez = oz + dz * target_t;
    uint16_t tracer_col = is_bot ? fb_hex(0xFF8A5C) : fb_hex(0xFFE27A);
    fb_spawn_tracer(muzzle_x, 1.18f, muzzle_z, ex, 1.18f, ez, tracer_col, 0.13f);

    if (target >= 0) {
        Player *t = &g.players[target];
        float dmg = dmg_base + (((fb_random_u32() & 255) / 255.0f) - 0.5f) * 2.0f;
        if (dmg < 2.0f) dmg = 2.0f;
        fb_spawn_particles(t->is_remote ? t->rx : t->x, 1.25f, t->is_remote ? t->rz : t->z, fb_hex(0xFFD166), 6, 2.0f);
        if (g.online) {
            if (!is_bot && t->is_remote) {
                /* Publish a hit to the victim. The victim applies damage and reports death. */
                char topic[NET_MAX_TOPIC], payload[160];
                snprintf(topic, sizeof(topic), FB_TOPIC_PREFIX "/room/%s/hit", g.room_code);
                g.hit_seq++;
                snprintf(payload, sizeof(payload), "%s|%d|%s|%u", t->net_id, (int)(dmg + 0.5f), g.self_id, g.hit_seq);
                net_publish(topic, payload, (int)strlen(payload), 0);
                g.hit_marker_t = 0.2f; g.hit_marker_kill = 0;
                char buf[12]; snprintf(buf, sizeof(buf), "%d", (int)(dmg + 0.5f));
                fb_spawn_floater(t->rx, 2.05f, t->rz, buf, fb_hex(0xFFFFFF));
                audio_play(SFX_HIT, 0.5f);
            }
        } else {
            damage_offline(target, dmg, pidx);
        }
    } else if (wall_t < 41.99f) {
        if (hit_build >= 0) damage_build(hit_build, dmg_base, pidx);
        else fb_spawn_particles(ex, 1.15f, ez, fb_hex(0xD8D2C4), 3, 1.2f);
    }
}

static void open_chest_reward(int chest_idx, Player *p) {
    int local = (p == &g.players[0]);
    char msg[72];
    int mode = chest_idx % 3;
    if (mode == 0) {
        if (p->rarity < 4) {
            p->rarity++;
            p->ammo = WEAPON_MAG; p->reload_t = 0;
            snprintf(msg, sizeof(msg), "CHEST: %s BREW BLASTER", fb_rarity_name(p->rarity));
        } else {
            p->shield = fb_clampf(p->shield + 50.0f, 0.0f, 100.0f);
            snprintf(msg, sizeof(msg), "CHEST: SHIELD +50");
        }
    } else if (mode == 1) {
        p->shield = fb_clampf(p->shield + 50.0f, 0.0f, 100.0f);
        snprintf(msg, sizeof(msg), "CHEST: SHIELD +50");
    } else {
        p->wood += 30;
        if (p->rarity < 4 && (fb_random_u32() & 1)) p->ammo = WEAPON_MAG;
        snprintf(msg, sizeof(msg), "CHEST: WOOD +30");
    }
    if (local) {
        fb_set_banner(msg, fb_hex(0xFFD166), 2.0f);
        audio_play(SFX_PICKUP, 0.9f);
        fb_spawn_particles(p->x, 1.3f, p->z, fb_hex(0xFFD166), 12, 2.4f);
    }
}

static void interact_local(void) {
    Player *p = &g.players[0];
    if (!p->alive) return;
    /* 1) Open the nearest closed chest. */
    int best_chest = -1; float best_d = 2.45f * 2.45f;
    for (int i = 0; i < g.chest_count; i++) {
        Chest *c = &g.chests[i];
        if (c->opened || c->opening > 0.0f) continue;
        float dx = c->x - p->x, dz = c->z - p->z, d = dx * dx + dz * dz;
        if (d < best_d) { best_d = d; best_chest = i; }
    }
    if (best_chest >= 0) {
        g.chests[best_chest].opening = 0.55f;
        p->swing_anim = 0.3f;
        audio_play(SFX_HIT, 0.45f);
        return;
    }
    /* 2) Harvest the nearest tree or rock. */
    int best_prop = -1; float best_pd = 2.95f * 2.95f;
    for (int i = 0; i < g.prop_count; i++) {
        Prop *pr = &g.props[i];
        if (!pr->active) continue;
        float dx = pr->x - p->x, dz = pr->z - p->z, d = dx * dx + dz * dz;
        if (d < best_pd) { best_pd = d; best_prop = i; }
    }
    if (best_prop >= 0) {
        Prop *pr = &g.props[best_prop];
        pr->hp -= 1.0f;
        p->wood += pr->kind == 0 ? 8 : 6;
        p->swing_anim = 0.35f;
        fb_spawn_particles(pr->x, pr->kind == 0 ? 1.1f : 0.8f, pr->z,
                           pr->kind == 0 ? fb_hex(0x8B6A43) : fb_hex(0x9AA0A8), 7, 2.2f);
        audio_play(SFX_HIT, 0.5f);
        if (pr->hp <= 0.0f) {
            pr->active = 0;
            p->wood += 8;
            fb_spawn_particles(pr->x, 1.0f, pr->z, pr->kind == 0 ? fb_hex(0x4E9B55) : fb_hex(0xA6ADB5), 16, 2.8f);
            if (p == &g.players[0]) fb_set_banner(pr->kind == 0 ? "TREE HARVESTED" : "ROCK MINED", fb_hex(0xBFE6B0), 1.4f);
        }
        return;
    }
    /* 3) Pickaxe swing at a close enemy. */
    float dx = __builtin_sinf(p->yaw), dz = __builtin_cosf(p->yaw);
    for (int i = 1; i < g.player_count && i < FB_MAX_PLAYERS; i++) {
        Player *t = &g.players[i];
        if (!t->active || !t->alive) continue;
        float tx = t->is_remote ? t->rx : t->x, tz = t->is_remote ? t->rz : t->z;
        float rx = tx - p->x, rz = tz - p->z;
        float d = __builtin_sqrtf(rx * rx + rz * rz);
        if (d < 3.1f && (rx * dx + rz * dz) / (d > 0.01f ? d : 0.01f) > 0.55f) {
            p->swing_anim = 0.35f;
            if (g.online) {
                char topic[NET_MAX_TOPIC], payload[160];
                snprintf(topic, sizeof(topic), FB_TOPIC_PREFIX "/room/%s/hit", g.room_code);
                g.hit_seq++;
                snprintf(payload, sizeof(payload), "%s|20|%s|%u", t->net_id, g.self_id, g.hit_seq);
                net_publish(topic, payload, (int)strlen(payload), 0);
            } else {
                damage_offline(i, 20.0f, 0);
            }
            audio_play(SFX_HIT, 0.65f);
            fb_spawn_particles(tx, 1.2f, tz, fb_hex(0xFFE08A), 6, 2.0f);
            return;
        }
    }
    p->swing_anim = 0.3f;
    audio_play(SFX_HIT, 0.25f);
}

/* ------------------------------------------------------------------------- */
/* Bot AI (offline)                                                          */
/* ------------------------------------------------------------------------- */

static int clear_los(float ax, float az, float bx, float bz) {
    float dx = bx - ax, dz = bz - az;
    float d = __builtin_sqrtf(dx * dx + dz * dz);
    if (d < 0.2f) return 1;
    dx /= d; dz /= d;
    int hb = -1;
    float blocked = (float)fb_ray_block(ax, az, dx, dz, d, -1, &hb) / 100.0f;
    return blocked >= d - 0.55f;
}

static int nearest_closed_chest(float x, float z, float maxd2) {
    int best = -1; float bd = maxd2;
    for (int i = 0; i < g.chest_count; i++) {
        Chest *c = &g.chests[i];
        if (c->opened || c->opening > 0.0f) continue;
        float dx = c->x - x, dz = c->z - z, d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static void update_bot(int idx, float dt) {
    Player *p = &g.players[idx];
    if (!p->active || !p->alive) return;
    if (p->fire_cd > 0) p->fire_cd -= dt;
    if (p->firing_anim > 0) p->firing_anim -= dt;
    if (p->hit_flash > 0) p->hit_flash -= dt;
    if (p->damage_taken > 0) p->damage_taken -= dt;
    if (p->bot_build_cd > 0) p->bot_build_cd -= dt;
    if (p->bot_strafe_t > 0) p->bot_strafe_t -= dt;
    if (p->reload_t > 0) {
        p->reload_t -= dt;
        if (p->reload_t <= 0) { p->reload_t = 0; p->ammo = WEAPON_MAG; }
    }
    if (p->bot_think > 0) p->bot_think -= dt;

    float scx = g.storm.cx, scz = g.storm.cz, sr = g.storm.r;
    float sdx = scx - p->x, sdz = scz - p->z;
    float sdist = __builtin_sqrtf(sdx * sdx + sdz * sdz);
    int need_zone = sdist > sr - 2.2f;

    /* Choose a target. */
    float best_d = 30.0f * 30.0f; int target = -1;
    if (p->damage_taken > 0 && p->bot_last_attacker >= 0 && p->bot_last_attacker != idx) {
        Player *a = &g.players[p->bot_last_attacker];
        if (a->active && a->alive) {
            float dx = a->x - p->x, dz = a->z - p->z;
            float d = dx * dx + dz * dz;
            if (d < 34.0f * 34.0f && clear_los(p->x, p->z, a->x, a->z)) { target = p->bot_last_attacker; best_d = d; }
        }
    }
    if (target < 0) {
        for (int j = 0; j < g.player_count && j < FB_MAX_PLAYERS; j++) {
            if (j == idx) continue;
            Player *t = &g.players[j];
            if (!t->active || !t->alive) continue;
            if (t->is_remote) continue;
            float dx = t->x - p->x, dz = t->z - p->z, d = dx * dx + dz * dz;
            if (d >= best_d) continue;
            if (!clear_los(p->x, p->z, t->x, t->z)) continue;
            best_d = d; target = j;
        }
    }
    p->bot_target = target;
    p->bot_mode = target >= 0 ? BOT_FIGHT : BOT_ROAM;

    /* Optional defensive wall. */
    if (target >= 0 && p->damage_taken > 1.4f && p->wood >= 12 && p->bot_build_cd <= 0.0f) {
        Player *t = &g.players[target];
        float tyaw = atan2f(t->x - p->x, t->z - p->z);
        if (place_build(p, tyaw)) {
            p->bot_build_cd = 5.0f;
            p->damage_taken = 0.2f;
        } else {
            p->bot_build_cd = 1.5f;
        }
    }

    float gx = p->x, gz = p->z;
    int want_move = 1;
    float speed = 4.7f;

    if (target >= 0) {
        Player *t = &g.players[target];
        float dx = t->x - p->x, dz = t->z - p->z;
        float d = __builtin_sqrtf(dx * dx + dz * dz);
        float nx = d > 0.01f ? dx / d : 0.0f, nz = d > 0.01f ? dz / d : 1.0f;
        if (p->bot_strafe_t <= 0) {
            p->bot_strafe = (fb_random_u32() & 1) ? 1.0f : -1.0f;
            p->bot_strafe_t = 1.0f + (fb_random_u32() & 255) / 128.0f;
        }
        if (need_zone) {
            float l = sdist > 0.01f ? 1.0f / sdist : 0.0f;
            gx = p->x + sdx * l * 4.0f + (-nz) * p->bot_strafe * 1.0f;
            gz = p->z + sdz * l * 4.0f + (nx) * p->bot_strafe * 1.0f;
        } else if (d > 15.0f) {
            gx = p->x + nx * 3.0f - nz * p->bot_strafe * 1.0f;
            gz = p->z + nz * 3.0f + nx * p->bot_strafe * 1.0f;
            speed = 4.9f;
        } else if (d < 6.5f) {
            gx = p->x - nx * 3.0f - nz * p->bot_strafe * 1.5f;
            gz = p->z - nz * 3.0f + nx * p->bot_strafe * 1.5f;
        } else {
            gx = p->x - nz * p->bot_strafe * 3.0f;
            gz = p->z + nx * p->bot_strafe * 3.0f;
            speed = 3.6f;
        }
        /* Face and shoot. */
        p->yaw = atan2f(dx, dz);
        p->anim_phase += dt * 7.0f;
        p->anim_amt = 0.7f;
    } else {
        int chest = -1;
        if (!need_zone && p->bot_think <= 0.0f) {
            chest = nearest_closed_chest(p->x, p->z, 34.0f * 34.0f);
            p->bot_chest = chest;
            p->bot_think = 1.2f;
        } else if (!need_zone) {
            chest = p->bot_chest;
            if (chest >= 0 && (g.chests[chest].opened || g.chests[chest].opening > 0)) { chest = -1; p->bot_chest = -1; }
        }
        if (chest >= 0 && (p->rarity < 3 || p->shield < 40.0f) && !need_zone) {
            p->bot_mode = BOT_LOOT;
            float dx = g.chests[chest].x - p->x, dz = g.chests[chest].z - p->z;
            float d = __builtin_sqrtf(dx * dx + dz * dz);
            if (d < 2.1f) {
                g.chests[chest].opened = 1;
                open_chest_reward(g.chests[chest].idx, p);
                p->bot_chest = -1;
                p->bot_think = 0.0f;
                want_move = 0;
            } else {
                gx = g.chests[chest].x; gz = g.chests[chest].z;
                speed = 4.4f;
            }
        } else {
            /* Roam inside the safe circle with a per-bot orbit offset. */
            float orbit = 0.45f + idx * 0.8f + g.match_time * 0.11f * (idx & 1 ? 1.0f : -1.0f);
            float rr = (sr > 3.0f ? sr - 3.0f : 0.4f) * 0.42f;
            gx = scx + __builtin_cosf(orbit) * rr;
            gz = scz + __builtin_sinf(orbit) * rr;
            if (need_zone) { gx = scx; gz = scz; }
        }
    }

    if (want_move) {
        float dx = gx - p->x, dz = gz - p->z;
        float d = __builtin_sqrtf(dx * dx + dz * dz);
        if (d > 0.2f) {
            float stepx = dx / d * speed * dt, stepz = dz / d * speed * dt;
            int moved = try_move(p, stepx, stepz);
            if (!moved) {
                /* Slide sideways around an obstacle. */
                int m2 = try_move(p, -stepz * 0.85f, stepx * 0.85f);
                if (!m2) try_move(p, stepz * 0.85f, -stepx * 0.85f);
                p->bot_think = 0.0f;
            }
            if (target < 0) {
                p->yaw = fb_lerp_angle(p->yaw, atan2f(dx, dz), fb_clampf(dt * 6.0f, 0.0f, 1.0f));
            }
            p->anim_phase += dt * 7.5f;
            p->anim_amt = fb_clampf(p->anim_amt + dt * 4.0f, 0.0f, 1.0f);
        } else {
            p->anim_amt = fb_clampf(p->anim_amt - dt * 5.0f, 0.0f, 1.0f);
        }
    } else {
        p->anim_amt = fb_clampf(p->anim_amt - dt * 5.0f, 0.0f, 1.0f);
    }

    /* Shoot the chosen target. */
    if (target >= 0 && p->reload_t <= 0.0f && p->fire_cd <= 0.0f) {
        Player *t = &g.players[target];
        float dx = t->x - p->x, dz = t->z - p->z;
        float d = __builtin_sqrtf(dx * dx + dz * dz);
        if (d < 25.5f && clear_los(p->x, p->z, t->x, t->z)) {
            if (p->ammo <= 0) {
                start_reload(p);
            } else {
                float spread = ((fb_random_u32() & 255) / 255.0f - 0.5f) * 0.16f;
                float yaw = atan2f(dx, dz) + spread;
                p->ammo--;
                p->fire_cd = 0.62f + (fb_random_u32() & 127) / 320.0f;
                fire_shot(p, idx, yaw, 1);
                if (p->ammo <= 0) start_reload(p);
            }
        }
    }

    /* Storm damage. */
    if (sdist > sr) {
        float rem = g.storm.dps * dt;
        if (p->shield > 0) { float s = p->shield < rem ? p->shield : rem; p->shield -= s; rem -= s; }
        p->hp -= rem;
        if (p->hp <= 0) { p->hp = 0; offline_eliminate(idx, -1); }
    }
}

/* ------------------------------------------------------------------------- */
/* Match start                                                               */
/* ------------------------------------------------------------------------- */

void fb_start_offline_match(void) {
    g.online = 0; g.is_host = 0;
    fb_world_prepare_match();
    g.match_seed = fb_random_u32();
    g.match_time = 0;
    g.player_count = 8;
    memset(g.players, 0, sizeof(g.players));
    Player *me = &g.players[0];
    me->active = 1; me->is_bot = 0; me->is_remote = 0; me->style = g.outfit;
    snprintf(me->name, sizeof(me->name), "YOU");
    me->x = 0; me->z = 8; me->yaw = 0; me->hp = 100; me->alive = 1; me->ammo = WEAPON_MAG;
    for (int i = 0; i < 7; i++) {
        Player *b = &g.players[i + 1];
        b->active = 1; b->is_bot = 1; b->style = (i + 1 + (int)(g.match_seed % 5)) % HERO_STYLES;
        snprintf(b->name, sizeof(b->name), "%s", BOT_NAMES[i]);
    }
    reset_player(me, g.match_seed);
    me->x = 0; me->z = 8; me->rx = me->x; me->rz = me->z;
    for (int i = 1; i < g.player_count; i++) reset_player(&g.players[i], g.match_seed);
    fb_storm_eval(g.match_seed, 0, &g.storm);
    g.cam_yaw = 0.0f; g.cam_elev = 0.24f;
    g.result_placement = 0; g.spectating = 0; g.online_phase = 0;
    g.state = GS_PLAYING; g.state_time = 0; g.fade = 1.0f;
    fb_set_banner("DROP IN! LAST BREWER STANDING WINS", fb_hex(0xFFE08A), 3.2f);
    audio_play(SFX_PICKUP, 0.65f);
    fb_add_feed("SOLO DROP - 8 BREWERS ENTER", fb_hex(0xFFE08A));
}

/* ------------------------------------------------------------------------- */
/* Local player update                                                       */
/* ------------------------------------------------------------------------- */

static void update_local_player(float dt) {
    Player *p = &g.players[0];
    if (!p->active) return;
    if (!p->alive) {
        /* Spectate: slowly turn the camera around the arena. */
        g.cam_yaw += dt * 0.35f;
        if (p->is_remote) return;
        if (!g.is_host && (g.pressed & (FB_BTN_BACK | FB_BTN_CONFIRM))) {
            g.result_placement = 0;
            fb_finish_match(0, "ELIMINATED", "YOU LEFT THE MATCH");
        }
        return;
    }

    g.cam_yaw += g.input.look_x * 2.4f * dt;
    g.cam_elev -= g.input.look_y * 1.9f * dt;
    g.cam_elev = fb_clampf(g.cam_elev, -0.10f, 0.78f);
    if (g.cam_yaw > PI) g.cam_yaw -= 2.0f * PI;
    if (g.cam_yaw < -PI) g.cam_yaw += 2.0f * PI;
    p->yaw = g.cam_yaw;

    float mx = g.input.move_x, my = g.input.move_y;
    float len = __builtin_sqrtf(mx * mx + my * my);
    if (len > 1.0f) { mx /= len; my /= len; }
    float fx = __builtin_sinf(g.cam_yaw), fz = __builtin_cosf(g.cam_yaw);
    float rx = __builtin_cosf(g.cam_yaw), rz = -__builtin_sinf(g.cam_yaw);
    float dx = fx * my + rx * mx, dz = fz * my + rz * mx;
    float moving = __builtin_sqrtf(dx * dx + dz * dz);
    if (moving > 0.05f) {
        float sp = 6.4f;
        try_move(p, dx * sp * dt, dz * sp * dt);
        p->anim_phase += dt * 10.5f;
        p->anim_amt = fb_clampf(p->anim_amt + dt * 6.0f, 0.0f, 1.0f);
        p->foot_timer -= dt;
        if (p->foot_timer <= 0.0f) {
            p->foot_timer = 0.34f;
            audio_play(SFX_FOOTSTEP, 0.4f);
        }
    } else {
        p->anim_amt = fb_clampf(p->anim_amt - dt * 7.0f, 0.0f, 1.0f);
    }

    if (g.pressed & FB_BTN_JUMP) {
        if (p->hop <= 0.01f && p->hop_v <= 0.0f) p->hop_v = 4.3f;
    }
    if (p->hop > 0.0f || p->hop_v > 0.0f) {
        p->hop += p->hop_v * dt;
        p->hop_v -= 14.0f * dt;
        if (p->hop <= 0.0f) { p->hop = 0.0f; p->hop_v = 0.0f; }
    }
    p->rx = p->x; p->rz = p->z; p->ryaw = p->yaw;

    if (p->fire_cd > 0) p->fire_cd -= dt;
    if (p->firing_anim > 0) p->firing_anim -= dt;
    if (p->swing_anim > 0) p->swing_anim -= dt;
    if (p->hit_flash > 0) p->hit_flash -= dt;
    if (p->reload_t > 0) {
        p->reload_t -= dt;
        if (p->reload_t <= 0) { p->reload_t = 0; p->ammo = WEAPON_MAG; audio_play(SFX_PICKUP, 0.25f); }
    }

    if ((g.pressed & FB_BTN_RELOAD) && p->reload_t <= 0 && p->ammo < WEAPON_MAG) start_reload(p);
    if (g.pressed & FB_BTN_BUILD) {
        if (!place_build(p, g.cam_yaw)) audio_play(SFX_ERROR, 0.5f);
        else if (g.online) {
            float cx, cz; int axis; compute_build_placement(p->x, p->z, g.cam_yaw, &cx, &cz, &axis);
            char topic[NET_MAX_TOPIC], payload[160];
            snprintf(topic, sizeof(topic), FB_TOPIC_PREFIX "/room/%s/b", g.room_code);
            snprintf(payload, sizeof(payload), "%s|%d|%d|%d", g.self_id, (int)(cx * 100.0f), (int)(cz * 100.0f), axis);
            net_publish(topic, payload, (int)strlen(payload), 0);
        }
    }
    if (g.pressed & FB_BTN_INTERACT) interact_local();

    if ((g.input.buttons & FB_BTN_FIRE) && p->fire_cd <= 0.0f && p->reload_t <= 0.0f) {
        if (p->ammo <= 0) {
            start_reload(p);
            audio_play(SFX_ERROR, 0.35f);
        } else {
            float yaw = aim_assist_yaw(p->x, p->z, g.cam_yaw, 0.12f, 30.0f);
            float spread = ((fb_random_u32() & 255) / 255.0f - 0.5f) * 0.035f;
            p->ammo--;
            p->fire_cd = 0.165f;
            fire_shot(p, 0, yaw + spread, 0);
            audio_play(SFX_SHOOT, 0.9f);
            if (p->ammo <= 0) start_reload(p);
        }
    }

    /* Chest opening in progress. */
    for (int i = 0; i < g.chest_count; i++) {
        Chest *c = &g.chests[i];
        if (c->opening <= 0.0f) continue;
        c->opening -= dt;
        if (c->opening <= 0.0f) {
            c->opening = 0.0f; c->opened = 1;
            open_chest_reward(c->idx, p);
        }
    }

    /* Storm damage to the local player. */
    float sdx = p->x - g.storm.cx, sdz = p->z - g.storm.cz;
    int outside = sdx * sdx + sdz * sdz > g.storm.r * g.storm.r;
    if (outside) {
        p->hp -= g.storm.dps * dt;
        p->hit_flash = 0.12f;
        if (g.storm_audio_cd <= 0.0f) { audio_play(SFX_STORM, 0.45f); g.storm_audio_cd = 3.5f; }
        if (p->hp <= 0.0f) {
            p->hp = 0.0f;
            if (g.online) {
                /* Death is reported by the online module. */
            } else {
                offline_eliminate(0, -1);
            }
        }
    }
    if (g.storm_audio_cd > 0) g.storm_audio_cd -= dt;
}

/* ------------------------------------------------------------------------- */
/* Menus                                                                     */
/* ------------------------------------------------------------------------- */

static void start_attract_time(void) {
    g.attract_t = 0.0f;
}

static int title_item_count(void) { return 5; }

static void activate_title_item(void) {
    switch (g.title_sel) {
        case 0: fb_start_offline_match(); break;
        case 1: online_start_connect(CP_BROWSE, NULL); break;
        case 2: online_start_connect(CP_HOST, NULL); break;
        case 3: g.outfit_sel = g.outfit; g.state = GS_OUTFITS; g.state_time = 0; break;
        case 4: g.state = GS_HELP; g.state_time = 0; break;
        default: break;
    }
}

static void update_title(void) {
    int count = title_item_count();
    if (g.pressed & FB_BTN_UP) { g.title_sel = (g.title_sel + count - 1) % count; audio_play(SFX_HIT, 0.25f); }
    if (g.pressed & FB_BTN_DOWN) { g.title_sel = (g.title_sel + 1) % count; audio_play(SFX_HIT, 0.25f); }
    if (g.pressed & FB_BTN_CONFIRM) { audio_play(SFX_PICKUP, 0.55f); activate_title_item(); }
}

static void update_outfits(void) {
    if (g.pressed & FB_BTN_LEFT) { g.outfit_sel = (g.outfit_sel + HERO_STYLES - 1) % HERO_STYLES; audio_play(SFX_HIT, 0.35f); }
    if (g.pressed & FB_BTN_RIGHT) { g.outfit_sel = (g.outfit_sel + 1) % HERO_STYLES; audio_play(SFX_HIT, 0.35f); }
    if (g.pressed & FB_BTN_CONFIRM) { g.outfit = g.outfit_sel; audio_play(SFX_PICKUP, 0.65f); g.state = GS_TITLE; g.state_time = 0; }
    if (g.pressed & FB_BTN_BACK) { audio_play(SFX_HIT, 0.3f); g.state = GS_TITLE; g.state_time = 0; }
}

static void update_help(void) {
    if (g.pressed & (FB_BTN_BACK | FB_BTN_CONFIRM)) { g.state = GS_TITLE; g.state_time = 0; audio_play(SFX_HIT, 0.25f); }
    if (g.pressed & (FB_BTN_LEFT | FB_BTN_UP)) g.help_page = (g.help_page + 1) % 2;
    if (g.pressed & (FB_BTN_RIGHT | FB_BTN_DOWN)) g.help_page = (g.help_page + 1) % 2;
}

static void update_result(void) {
    if (g.online) online_handle_result();
    if ((g.pressed & (FB_BTN_CONFIRM | FB_BTN_BACK)) && g.state_time > 0.35f) {
        if (g.online) online_leave_room();
        g.state = GS_TITLE; g.state_time = 0; g.online = 0; g.spectating = 0; start_attract_time();
        audio_play(SFX_PICKUP, 0.45f);
    }
}

/* ------------------------------------------------------------------------- */
/* Main update                                                               */
/* ------------------------------------------------------------------------- */

void game_init(void) {
    memset(&g, 0, sizeof(g));
    g.state = GS_TITLE;
    g.outfit = 0; g.outfit_sel = 0; g.title_sel = 0;
    g.attract_t = 0;
    g.player_count = 8;
    g.banner[0] = 0; g.result_title[0] = 0; g.result_sub[0] = 0;
    g.storm.r = 55.0f;
    setup_world();
    g.net_salt = g_net_salt;
    audio_init();
    (void)fb_random_u32();
}

void game_update(const GameInput *input, float dt) {
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.08f) dt = 0.08f;
    g.prev_input = g.input;
    g.input = *input;
    g.pressed = g.input.buttons & ~g.prev_input.buttons;
    g.dt = dt;
    g.state_time += dt;
    g.clock += dt;
    g.clock_ms += dt * 1000.0f;
    g.attract_t += dt;
    update_fx(dt);
    if (g.status_t > 0) g.status_t -= dt;
    if (g.storm_flash_t > 0) g.storm_flash_t -= dt;
    if (g.fade > 0.0f) { g.fade -= dt * 4.5f; if (g.fade < 0.0f) g.fade = 0.0f; }

    switch (g.state) {
        case GS_TITLE:
            update_title();
            break;
        case GS_OUTFITS:
            update_outfits();
            break;
        case GS_HELP:
            update_help();
            break;
        case GS_CONNECTING:
            online_update_connecting();
            break;
        case GS_BROWSER:
            online_update_browser();
            break;
        case GS_LOBBY:
            online_update_lobby();
            break;
        case GS_PLAYING:
            if (g.online) online_update_playing();
            if (g.state == GS_PLAYING) {
                if (!g.online) {
                    g.match_time += dt;
                    fb_storm_eval(g.match_seed, g.match_time, &g.storm);
                    static int last_phase = -1;
                    if (g.storm.phase != last_phase) {
                        if (last_phase >= 0) {
                            fb_set_banner("THE STORM IS CLOSING IN", fb_hex(0xD8B4FF), 2.6f);
                            audio_play(SFX_STORM, 0.6f);
                        }
                        last_phase = g.storm.phase;
                    }
                }
                update_local_player(dt);
                if (g.state == GS_PLAYING && !g.online) {
                    for (int i = 1; i < g.player_count; i++) update_bot(i, dt);
                    if (g.players[0].alive && g.state == GS_PLAYING && alive_count_now() <= 1) {
                        g.result_placement = 1;
                        fb_finish_match(1, "VICTORY ROYALE", "LAST BREWER STANDING - GG!");
                    }
                }
            }
            break;
        case GS_RESULT:
            update_result();
            break;
        default:
            break;
    }
    (void)g.result_online;
}
