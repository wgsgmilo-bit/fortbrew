#ifndef FB_RENDER_H
#define FB_RENDER_H

#include <stdint.h>

typedef struct Vec3 { float x, y, z; } Vec3;

typedef struct Camera {
    Vec3 pos;
    Vec3 fwd, right, up;
    float focal;
    float cx, cy;
    float near_z;
    float fog_start, fog_end;
    uint16_t fog_color;
    float horizon_y;
} Camera;

static inline Vec3 v3(float x, float y, float z) { Vec3 v = {x, y, z}; return v; }
static inline Vec3 v3_add(Vec3 a, Vec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline Vec3 v3_sub(Vec3 a, Vec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline Vec3 v3_scale(Vec3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float v3_dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline Vec3 v3_cross(Vec3 a, Vec3 b) {
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static inline float v3_len(Vec3 a) { return __builtin_sqrtf(v3_dot(a, a)); }
static inline Vec3 v3_norm(Vec3 a) {
    float l = v3_len(a);
    return l > 1e-6f ? v3_scale(a, 1.0f / l) : v3(0, 0, 1);
}

/* Begins a full-screen scene: sky gradient, ground haze and a cleared z-buffer. */
void render_begin(const Camera *cam, uint16_t sky_top, uint16_t sky_mid, uint16_t sky_horizon);
void camera_setup(Camera *cam, Vec3 pos, Vec3 target, float fov_deg, float fog_start, float fog_end, uint16_t fog_color);
float camera_horizon_y(const Camera *cam);

/* Axis-aligned/rotated boxes, drawn with back-face culling and face lighting. */
void render_box(const Camera *cam, float cx, float cy, float cz,
                float hx, float hy, float hz, float yaw, uint16_t color);
void render_box_alpha(const Camera *cam, float cx, float cy, float cz,
                      float hx, float hy, float hz, float yaw, uint16_t color, int alpha);
void render_quad(const Camera *cam, Vec3 a, Vec3 b, Vec3 c, Vec3 d, uint16_t color, int alpha);
void render_billboard(const Camera *cam, Vec3 center, float w, float h, uint16_t color, int alpha);
void render_line3d(const Camera *cam, Vec3 a, Vec3 b, float thickness, uint16_t color, int alpha);
void render_pyramid(const Camera *cam, float cx, float base_y, float cz, float half_w, float height, uint16_t color);
int render_project(const Camera *cam, Vec3 p, float *sx, float *sy, float *depth);

/* Clip-space helpers exposed for the hero/scene builders. */
void render_tri_world(const Camera *cam, Vec3 a, Vec3 b, Vec3 c, uint16_t color, int alpha);

#endif
