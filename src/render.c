#include "render.h"
#include "fb.h"
#include <math.h>
#include <string.h>

static float g_zbuf[FB_MAX_W * FB_MAX_H];

typedef struct ViewV { float x, y, z; } ViewV;

static inline ViewV to_view(const Camera *cam, Vec3 p) {
    float dx = p.x - cam->pos.x, dy = p.y - cam->pos.y, dz = p.z - cam->pos.z;
    ViewV v;
    v.x = dx * cam->right.x + dy * cam->right.y + dz * cam->right.z;
    v.y = dx * cam->up.x + dy * cam->up.y + dz * cam->up.z;
    v.z = dx * cam->fwd.x + dy * cam->fwd.y + dz * cam->fwd.z;
    return v;
}

static ViewV lerp_view(ViewV a, ViewV b, float t) {
    ViewV v;
    v.x = a.x + (b.x - a.x) * t;
    v.y = a.y + (b.y - a.y) * t;
    v.z = a.z + (b.z - a.z) * t;
    return v;
}

static void raster_view_tri(const Camera *cam, ViewV a, ViewV b, ViewV c,
                            uint16_t color, int alpha) {
    float x0 = cam->cx + a.x * cam->focal / a.z;
    float y0 = cam->cy - a.y * cam->focal / a.z;
    float x1 = cam->cx + b.x * cam->focal / b.z;
    float y1 = cam->cy - b.y * cam->focal / b.z;
    float x2 = cam->cx + c.x * cam->focal / c.z;
    float y2 = cam->cy - c.y * cam->focal / c.z;
    float iz0 = 1.0f / a.z, iz1 = 1.0f / b.z, iz2 = 1.0f / c.z;

    float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (fabsf(area) < 0.01f) return;

    int minx = (int)floorf(fminf(x0, fminf(x1, x2)));
    int maxx = (int)ceilf(fmaxf(x0, fmaxf(x1, x2)));
    int miny = (int)floorf(fminf(y0, fminf(y1, y2)));
    int maxy = (int)ceilf(fmaxf(y0, fmaxf(y1, y2)));
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx >= g_fb_w) maxx = g_fb_w - 1;
    if (maxy >= g_fb_h) maxy = g_fb_h - 1;
    if (minx > maxx || miny > maxy) return;

    /* Fog is constant across the triangle (cheap and soft). */
    float avg_z = 1.0f / ((iz0 + iz1 + iz2) / 3.0f);
    int fog = 0;
    if (avg_z > cam->fog_start) {
        float f = (avg_z - cam->fog_start) / (cam->fog_end - cam->fog_start);
        if (f > 1.0f) f = 1.0f;
        fog = (int)(f * 255.0f);
        color = fb_blend565(color, cam->fog_color, fog);
    }

    float inv_area = 1.0f / area;
    if (area < 0) {
        /* Normalize winding by swapping sign handling below. */
        inv_area = 1.0f / area;
    }
    int positive = area > 0.0f;
    int opaque = alpha >= 255;

    for (int y = miny; y <= maxy; y++) {
        float py = (float)y + 0.5f;
        float w0_row = (x1 - x0) * (py - y0);
        float w1_row = (x2 - x1) * (py - y1);
        float w2_row = (x0 - x2) * (py - y2);
        uint16_t *dst = &g_fb[y * g_fb_w];
        float *zrow = &g_zbuf[y * g_fb_w];
        for (int x = minx; x <= maxx; x++) {
            float px = (float)x + 0.5f;
            float w0 = w0_row - (y1 - y0) * (px - x0);
            float w1 = w1_row - (y2 - y1) * (px - x1);
            float w2 = w2_row - (y0 - y2) * (px - x2);
            int inside = positive ? (w0 >= 0 && w1 >= 0 && w2 >= 0)
                                  : (w0 <= 0 && w1 <= 0 && w2 <= 0);
            if (!inside) continue;
            float l0 = w0 * inv_area, l1 = w1 * inv_area, l2 = w2 * inv_area;
            /* w0 is opposite vertex 0, so it weights vertex 2; w1 -> v0; w2 -> v1. */
            float invz = l1 * iz0 + l2 * iz1 + l0 * iz2;
            if (invz <= zrow[x]) continue;
            if (opaque) {
                zrow[x] = invz;
                dst[x] = color;
            } else {
                dst[x] = fb_blend565(dst[x], color, alpha);
            }
        }
    }
}

/* Clips a view-space polygon against the near plane and fans it into triangles. */
static void draw_view_poly(const Camera *cam, ViewV *poly, int n, uint16_t color, int alpha) {
    ViewV clipped[8];
    int m = 0;
    float near_z = cam->near_z;
    for (int i = 0; i < n; i++) {
        ViewV a = poly[i];
        ViewV b = poly[(i + 1) % n];
        int ina = a.z >= near_z;
        int inb = b.z >= near_z;
        if (ina) {
            if (m < 8) clipped[m++] = a;
            if (!inb) {
                float t = (near_z - a.z) / (b.z - a.z);
                if (m < 8) clipped[m++] = lerp_view(a, b, t);
            }
        } else if (inb) {
            float t = (near_z - a.z) / (b.z - a.z);
            if (m < 8) clipped[m++] = lerp_view(a, b, t);
        }
    }
    for (int i = 1; i + 1 < m; i++) {
        raster_view_tri(cam, clipped[0], clipped[i], clipped[i + 1], color, alpha);
    }
}

void render_tri_world(const Camera *cam, Vec3 a, Vec3 b, Vec3 c, uint16_t color, int alpha) {
    ViewV p[3];
    p[0] = to_view(cam, a);
    p[1] = to_view(cam, b);
    p[2] = to_view(cam, c);
    if (p[0].z < cam->near_z && p[1].z < cam->near_z && p[2].z < cam->near_z) return;
    draw_view_poly(cam, p, 3, color, alpha);
}

void render_begin(const Camera *cam, uint16_t sky_top, uint16_t sky_mid, uint16_t sky_horizon) {
    memset(g_zbuf, 0, sizeof(float) * (size_t)(g_fb_w * g_fb_h));
    int hy = (int)cam->horizon_y;
    for (int y = 0; y < g_fb_h; y++) {
        uint16_t c;
        if (y < hy) {
            if (hy > 0 && y < hy / 2) {
                c = fb_blend565(sky_top, sky_mid, y * 255 / (hy / 2 > 0 ? hy / 2 : 1));
            } else {
                int a = hy > 0 ? (y - hy / 2) * 255 / (hy - hy / 2 > 0 ? hy - hy / 2 : 1) : 255;
                c = fb_blend565(sky_mid, sky_horizon, a);
            }
        } else {
            /* Under the horizon the ground tiles and fog cover this fill. */
            c = fb_blend565(sky_horizon, fb_hex(0x2f6f7d), 120);
        }
        uint16_t *row = &g_fb[y * g_fb_w];
        for (int x = 0; x < g_fb_w; x++) row[x] = c;
    }
}

float camera_horizon_y(const Camera *cam) {
    float horizontal = __builtin_sqrtf(cam->fwd.x * cam->fwd.x + cam->fwd.z * cam->fwd.z);
    if (horizontal < 1e-5f) horizontal = 1e-5f;
    return cam->cy + cam->focal * (cam->fwd.y / horizontal);
}

void camera_setup(Camera *cam, Vec3 pos, Vec3 target, float fov_deg, float fog_start, float fog_end, uint16_t fog_color) {
    cam->pos = pos;
    cam->fwd = v3_norm(v3_sub(target, pos));
    cam->right = v3_norm(v3_cross(v3(0, 1, 0), cam->fwd));
    cam->up = v3_cross(cam->fwd, cam->right);
    cam->focal = (g_fb_h * 0.5f) / tanf(fov_deg * 0.5f * 3.14159265f / 180.0f);
    cam->cx = g_fb_w * 0.5f;
    cam->cy = g_fb_h * 0.5f;
    cam->near_z = 0.18f;
    cam->fog_start = fog_start;
    cam->fog_end = fog_end;
    cam->fog_color = fog_color;
    cam->horizon_y = camera_horizon_y(cam);
}

int render_project(const Camera *cam, Vec3 p, float *sx, float *sy, float *depth) {
    ViewV v = to_view(cam, p);
    if (v.z < cam->near_z) return 0;
    if (sx) *sx = cam->cx + v.x * cam->focal / v.z;
    if (sy) *sy = cam->cy - v.y * cam->focal / v.z;
    if (depth) *depth = v.z;
    return 1;
}

typedef struct FaceDef { int axis; float sign; float shade; } FaceDef;
static const FaceDef BOX_FACES[6] = {
    {1,  1.0f, 1.00f}, /* top */
    {1, -1.0f, 0.45f}, /* bottom */
    {0,  1.0f, 0.84f}, /* +X */
    {0, -1.0f, 0.68f}, /* -X */
    {2,  1.0f, 0.92f}, /* +Z */
    {2, -1.0f, 0.74f}  /* -Z */
};

static void draw_box_ex(const Camera *cam, float cx, float cy, float cz,
                        float hx, float hy, float hz, float yaw, uint16_t color, int alpha) {
    float c = cosf(yaw), s = sinf(yaw);
    Vec3 ax = v3(c, 0, -s);     /* local +X */
    Vec3 ay = v3(0, 1, 0);      /* local +Y */
    Vec3 az = v3(s, 0, c);      /* local +Z (forward) */
    Vec3 center = v3(cx, cy, cz);
    Vec3 half = v3(hx, hy, hz);
    Vec3 axes[3] = {ax, ay, az};

    for (int f = 0; f < 6; f++) {
        int axis = BOX_FACES[f].axis;
        float sign = BOX_FACES[f].sign;
        Vec3 n = v3_scale(axes[axis], sign);
        Vec3 fc = v3_add(center, v3_scale(n, axis == 0 ? hx : (axis == 1 ? hy : hz)));
        /* Back-face cull: face must point toward the camera. */
        if (n.x * (cam->pos.x - fc.x) + n.y * (cam->pos.y - fc.y) + n.z * (cam->pos.z - fc.z) <= 0.0f) continue;

        int a1 = (axis + 1) % 3;
        int a2 = (axis + 2) % 3;
        Vec3 e1 = v3_scale(axes[a1], a1 == 0 ? hx : (a1 == 1 ? hy : hz));
        Vec3 e2 = v3_scale(axes[a2], a2 == 0 ? hx : (a2 == 1 ? hy : hz));
        Vec3 p0 = v3_sub(v3_sub(fc, e1), e2);
        Vec3 p1 = v3_sub(v3_add(fc, e1), e2);
        Vec3 p2 = v3_add(v3_add(fc, e1), e2);
        Vec3 p3 = v3_add(v3_sub(fc, e1), e2);
        uint16_t shaded = fb_shade(color, BOX_FACES[f].shade);
        render_tri_world(cam, p0, p1, p2, shaded, alpha);
        render_tri_world(cam, p0, p2, p3, shaded, alpha);
    }
    (void)half;
}

void render_box(const Camera *cam, float cx, float cy, float cz,
                float hx, float hy, float hz, float yaw, uint16_t color) {
    draw_box_ex(cam, cx, cy, cz, hx, hy, hz, yaw, color, 255);
}

void render_box_alpha(const Camera *cam, float cx, float cy, float cz,
                      float hx, float hy, float hz, float yaw, uint16_t color, int alpha) {
    draw_box_ex(cam, cx, cy, cz, hx, hy, hz, yaw, color, alpha);
}

void render_quad(const Camera *cam, Vec3 a, Vec3 b, Vec3 c, Vec3 d, uint16_t color, int alpha) {
    render_tri_world(cam, a, b, c, color, alpha);
    render_tri_world(cam, a, c, d, color, alpha);
}

void render_billboard(const Camera *cam, Vec3 center, float w, float h, uint16_t color, int alpha) {
    Vec3 r = v3_scale(cam->right, w * 0.5f);
    Vec3 u = v3(0, h * 0.5f, 0);
    Vec3 a = v3_sub(v3_sub(center, r), u);
    Vec3 b = v3_sub(v3_add(center, r), u);
    Vec3 c = v3_add(v3_add(center, r), u);
    Vec3 d = v3_add(v3_sub(center, r), u);
    render_quad(cam, a, b, c, d, color, alpha);
}

void render_line3d(const Camera *cam, Vec3 a, Vec3 b, float thickness, uint16_t color, int alpha) {
    Vec3 mid = v3_scale(v3_add(a, b), 0.5f);
    Vec3 dir = v3_norm(v3_sub(b, a));
    Vec3 to_cam = v3_norm(v3_sub(cam->pos, mid));
    Vec3 side = v3_cross(dir, to_cam);
    if (v3_len(side) < 1e-4f) side = cam->right;
    side = v3_scale(v3_norm(side), thickness * 0.5f);
    Vec3 p0 = v3_sub(a, side), p1 = v3_add(a, side);
    Vec3 p2 = v3_add(b, side), p3 = v3_sub(b, side);
    render_quad(cam, p0, p1, p2, p3, color, alpha);
}

void render_pyramid(const Camera *cam, float cx, float base_y, float cz, float half_w, float height, uint16_t color) {
    Vec3 apex = v3(cx, base_y + height, cz);
    Vec3 base[4] = {
        v3(cx - half_w, base_y, cz - half_w), v3(cx + half_w, base_y, cz - half_w),
        v3(cx + half_w, base_y, cz + half_w), v3(cx - half_w, base_y, cz + half_w)
    };
    for (int i = 0; i < 4; i++) {
        Vec3 a = base[i], b = base[(i + 1) % 4];
        Vec3 n = v3_norm(v3_cross(v3_sub(b, a), v3_sub(apex, a)));
        Vec3 fc = v3_scale(v3_add(v3_add(a, b), apex), 1.0f / 3.0f);
        if (v3_dot(n, v3_sub(cam->pos, fc)) <= 0) continue;
        uint16_t col = fb_shade(color, (i == 0 || i == 3) ? 0.86f : 0.70f);
        render_tri_world(cam, a, b, apex, col, 255);
    }
}
