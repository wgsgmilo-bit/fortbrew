#include "fb.h"
#include <string.h>
#include <stdio.h>
#include <ctype.h>

int g_fb_w = 480;
int g_fb_h = 270;
uint16_t g_fb[FB_MAX_W * FB_MAX_H];

void fb_init_surface(int w, int h) {
    if (w > FB_MAX_W) w = FB_MAX_W;
    if (h > FB_MAX_H) h = FB_MAX_H;
    if (w < 64) w = 64;
    if (h < 64) h = 64;
    g_fb_w = w;
    g_fb_h = h;
}

static inline int in_bounds(int x, int y) {
    return (unsigned)x < (unsigned)g_fb_w && (unsigned)y < (unsigned)g_fb_h;
}

void fb_clear(uint16_t color) {
    int n = g_fb_w * g_fb_h;
    for (int i = 0; i < n; i++) g_fb[i] = color;
}

void fb_pixel(int x, int y, uint16_t color) {
    if (in_bounds(x, y)) g_fb[y * g_fb_w + x] = color;
}

void fb_blend_pixel(int x, int y, uint16_t color, int alpha) {
    if (!in_bounds(x, y) || alpha <= 0) return;
    int i = y * g_fb_w + x;
    g_fb[i] = fb_blend565(g_fb[i], color, alpha);
}

void fb_rect(int x, int y, int w, int h, uint16_t color) {
    if (w <= 0 || h <= 0) return;
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > g_fb_w ? g_fb_w : x + w;
    int y1 = y + h > g_fb_h ? g_fb_h : y + h;
    for (int yy = y0; yy < y1; yy++) {
        uint16_t *row = &g_fb[yy * g_fb_w];
        for (int xx = x0; xx < x1; xx++) row[xx] = color;
    }
}

void fb_rect_alpha(int x, int y, int w, int h, uint16_t color, int alpha) {
    if (w <= 0 || h <= 0 || alpha <= 0) return;
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > g_fb_w ? g_fb_w : x + w;
    int y1 = y + h > g_fb_h ? g_fb_h : y + h;
    for (int yy = y0; yy < y1; yy++) {
        uint16_t *row = &g_fb[yy * g_fb_w];
        for (int xx = x0; xx < x1; xx++) row[xx] = fb_blend565(row[xx], color, alpha);
    }
}

void fb_rect_outline(int x, int y, int w, int h, uint16_t color, int thickness) {
    if (thickness < 1) thickness = 1;
    fb_rect(x, y, w, thickness, color);
    fb_rect(x, y + h - thickness, w, thickness, color);
    fb_rect(x, y, thickness, h, color);
    fb_rect(x + w - thickness, y, thickness, h, color);
}

void fb_line(int x0, int y0, int x1, int y1, uint16_t color, int thickness) {
    int dx = x1 - x0, dy = y1 - y0;
    int steps = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
    if (steps == 0) {
        fb_rect(x0 - thickness / 2, y0 - thickness / 2, thickness, thickness, color);
        return;
    }
    if (thickness < 1) thickness = 1;
    int half = thickness / 2;
    for (int i = 0; i <= steps; i++) {
        int x = x0 + dx * i / steps;
        int y = y0 + dy * i / steps;
        if (thickness == 1) fb_pixel(x, y, color);
        else fb_rect(x - half, y - half, thickness, thickness, color);
    }
}

void fb_circle(int cx, int cy, int r, uint16_t color) {
    if (r <= 0) return;
    if (r > 4000) r = 4000;
    for (int y = -r; y <= r; y++) {
        int span = (int)__builtin_sqrtf((float)(r * r - y * y));
        fb_rect(cx - span, cy + y, span * 2 + 1, 1, color);
    }
}

void fb_circle_alpha(int cx, int cy, int r, uint16_t color, int alpha) {
    if (r <= 0 || alpha <= 0) return;
    if (alpha > 255) alpha = 255;
    int y0 = cy - r < 0 ? 0 : cy - r;
    int y1 = cy + r >= g_fb_h ? g_fb_h - 1 : cy + r;
    for (int y = y0; y <= y1; y++) {
        int dy = y - cy;
        int v = r * r - dy * dy;
        if (v < 0) continue;
        int span = (int)__builtin_sqrtf((float)v);
        int x0 = cx - span < 0 ? 0 : cx - span;
        int x1 = cx + span >= g_fb_w ? g_fb_w - 1 : cx + span;
        uint16_t *row = &g_fb[y * g_fb_w];
        for (int x = x0; x <= x1; x++) row[x] = fb_blend565(row[x], color, alpha);
    }
}

void fb_ring(int cx, int cy, int r, int thickness, uint16_t color) {
    if (r <= 0 || thickness <= 0) return;
    for (int y = -r; y <= r; y++) {
        int outer = (int)__builtin_sqrtf((float)(r * r - y * y));
        int inner_r = r - thickness;
        int inner = inner_r > 0 && inner_r * inner_r - y * y > 0
                        ? (int)__builtin_sqrtf((float)(inner_r * inner_r - y * y))
                        : -1;
        if (inner < 0) {
            fb_rect(cx - outer, cy + y, outer * 2 + 1, 1, color);
        } else {
            fb_rect(cx - outer, cy + y, outer - inner, 1, color);
            fb_rect(cx + inner + 1, cy + y, outer - inner, 1, color);
        }
    }
}

void fb_ring_alpha(int cx, int cy, int r, int thickness, uint16_t color, int alpha) {
    if (r <= 0 || thickness <= 0 || alpha <= 0) return;
    int y0 = cy - r < 0 ? 0 : cy - r;
    int y1 = cy + r >= g_fb_h ? g_fb_h - 1 : cy + r;
    for (int y = y0; y <= y1; y++) {
        int dy = y - cy;
        int v = r * r - dy * dy;
        if (v < 0) continue;
        int outer = (int)__builtin_sqrtf((float)v);
        int ir = r - thickness;
        int inner = (ir > 0 && ir * ir - dy * dy > 0) ? (int)__builtin_sqrtf((float)(ir * ir - dy * dy)) : -1;
        int x0 = cx - outer < 0 ? 0 : cx - outer;
        int x1 = cx + outer >= g_fb_w ? g_fb_w - 1 : cx + outer;
        uint16_t *row = &g_fb[y * g_fb_w];
        for (int x = x0; x <= x1; x++) {
            int ax = x - cx;
            if (inner >= 0 && ax >= -inner && ax <= inner) continue;
            row[x] = fb_blend565(row[x], color, alpha);
        }
    }
}

void fb_triangle_2d(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color) {
    int minx = x0 < x1 ? x0 : x1; if (x2 < minx) minx = x2;
    int maxx = x0 > x1 ? x0 : x1; if (x2 > maxx) maxx = x2;
    int miny = y0 < y1 ? y0 : y1; if (y2 < miny) miny = y2;
    int maxy = y0 > y1 ? y0 : y1; if (y2 > maxy) maxy = y2;
    if (minx < 0) minx = 0; if (miny < 0) miny = 0;
    if (maxx >= g_fb_w) maxx = g_fb_w - 1; if (maxy >= g_fb_h) maxy = g_fb_h - 1;
    int area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (area == 0) return;
    for (int y = miny; y <= maxy; y++) {
        for (int x = minx; x <= maxx; x++) {
            int w0 = (x1 - x0) * (y - y0) - (y1 - y0) * (x - x0);
            int w1 = (x2 - x1) * (y - y1) - (y2 - y1) * (x - x1);
            int w2 = (x0 - x2) * (y - y2) - (y0 - y2) * (x - x2);
            if (area > 0) {
                if (w0 >= 0 && w1 >= 0 && w2 >= 0) g_fb[y * g_fb_w + x] = color;
            } else {
                if (w0 <= 0 && w1 <= 0 && w2 <= 0) g_fb[y * g_fb_w + x] = color;
            }
        }
    }
}

void fb_vertical_gradient(int x, int y, int w, int h, uint16_t top, uint16_t bottom) {
    if (h <= 0) return;
    for (int yy = 0; yy < h; yy++) {
        int a = h > 1 ? yy * 255 / (h - 1) : 0;
        uint16_t c = fb_blend565(top, bottom, a);
        fb_rect(x, y + yy, w, 1, c);
    }
}

/* Compact 5x7 pixel font, ASCII 32..95. Lowercase is folded to uppercase. */
static const uint8_t FONT5X7[64][5] = {
    {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00}, {0x00,0x07,0x00,0x07,0x00},
    {0x14,0x7F,0x14,0x7F,0x14}, {0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62},
    {0x36,0x49,0x55,0x22,0x50}, {0x00,0x05,0x03,0x00,0x00}, {0x00,0x1C,0x22,0x41,0x00},
    {0x00,0x41,0x22,0x1C,0x00}, {0x14,0x08,0x3E,0x08,0x14}, {0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08}, {0x00,0x60,0x60,0x00,0x00},
    {0x20,0x10,0x08,0x04,0x02}, {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31}, {0x18,0x14,0x12,0x7F,0x10},
    {0x27,0x45,0x45,0x45,0x39}, {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}, {0x00,0x36,0x36,0x00,0x00},
    {0x00,0x56,0x36,0x00,0x00}, {0x08,0x14,0x22,0x41,0x00}, {0x14,0x14,0x14,0x14,0x14},
    {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x51,0x09,0x06}, {0x32,0x49,0x79,0x41,0x3E},
    {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01},
    {0x3E,0x41,0x49,0x49,0x7A}, {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00},
    {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41}, {0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31}, {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F},
    {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F}, {0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}, {0x00,0x7F,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20}, {0x00,0x41,0x41,0x7F,0x00}, {0x04,0x02,0x01,0x02,0x04},
    {0x40,0x40,0x40,0x40,0x40}
};

int fb_text_width(const char *text, int scale) {
    int n = (int)strlen(text);
    if (n <= 0) return 0;
    return n * 6 * scale - scale;
}

int fb_text(int x, int y, int scale, uint16_t color, const char *text) {
    if (!text || scale < 1) return x;
    int cx = x;
    for (const char *p = text; *p; p++) {
        if (*p == '\n') {
            cx = x;
            y += 8 * scale;
            continue;
        }
        int ch = (unsigned char)*p;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch < 32 || ch > 95) ch = '?';
        const uint8_t *g = FONT5X7[ch - 32];
        for (int col = 0; col < 5; col++) {
            uint8_t bits = g[col];
            for (int row = 0; row < 7; row++) {
                if (bits & (1 << row)) {
                    if (scale == 1) fb_pixel(cx + col, y + row, color);
                    else fb_rect(cx + col * scale, y + row * scale, scale, scale, color);
                }
            }
        }
        cx += 6 * scale;
    }
    return cx;
}

int fb_text_shadow(int x, int y, int scale, uint16_t color, const char *text) {
    fb_text(x + scale, y + scale, scale, fb_hex(0x07101f), text);
    return fb_text(x, y, scale, color, text);
}

int fb_text_center(int cx, int y, int scale, uint16_t color, const char *text) {
    return fb_text(cx - fb_text_width(text, scale) / 2, y, scale, color, text);
}

int fb_text_right(int rx, int y, int scale, uint16_t color, const char *text) {
    return fb_text(rx - fb_text_width(text, scale), y, scale, color, text);
}

int fb_textf(int x, int y, int scale, uint16_t color, const char *fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return fb_text(x, y, scale, color, buf);
}

int fb_textf_center(int cx, int y, int scale, uint16_t color, const char *fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return fb_text_center(cx, y, scale, color, buf);
}

void fb_convert_rgba(uint8_t *dst) {
    int n = g_fb_w * g_fb_h;
    for (int i = 0; i < n; i++) {
        uint16_t c = g_fb[i];
        int r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
        dst[i * 4 + 0] = (uint8_t)((r << 3) | (r >> 2));
        dst[i * 4 + 1] = (uint8_t)((g << 2) | (g >> 4));
        dst[i * 4 + 2] = (uint8_t)((b << 3) | (b >> 2));
        dst[i * 4 + 3] = 255;
    }
}
