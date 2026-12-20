#ifndef FB_FB_H
#define FB_FB_H

#include <stdint.h>
#include <stdarg.h>

#define FB_MAX_W 1024
#define FB_MAX_H 600

extern int g_fb_w;
extern int g_fb_h;
extern uint16_t g_fb[FB_MAX_W * FB_MAX_H];

/* RGB565 helpers. */
static inline uint16_t fb_rgb(int r, int g, int b) {
    if (r < 0) r = 0;
    if (r > 255) r = 255;
    if (g < 0) g = 0;
    if (g > 255) g = 255;
    if (b < 0) b = 0;
    if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
#define FB_HEX_CONST(c) ((uint16_t)(((((c) >> 16) & 0xF8u) << 8) | ((((c) >> 8) & 0xFCu) << 3) | (((c) & 0xFFu) >> 3)))
static inline uint16_t fb_hex(uint32_t c) {
    return fb_rgb((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}
static inline uint16_t fb_blend565(uint16_t dst, uint16_t src, int alpha) {
    if (alpha >= 255) return src;
    if (alpha <= 0) return dst;
    int dr = (dst >> 11) & 0x1F, dg = (dst >> 5) & 0x3F, db = dst & 0x1F;
    int sr = (src >> 11) & 0x1F, sg = (src >> 5) & 0x3F, sb = src & 0x1F;
    int r = (dr * (255 - alpha) + sr * alpha + 127) / 255;
    int g = (dg * (255 - alpha) + sg * alpha + 127) / 255;
    int b = (db * (255 - alpha) + sb * alpha + 127) / 255;
    return (uint16_t)((r << 11) | (g << 5) | b);
}
static inline uint16_t fb_shade(uint16_t c, float light) {
    int r = (int)(((c >> 11) & 0x1F) * 255.0f / 31.0f * light);
    int g = (int)(((c >> 5) & 0x3F) * 255.0f / 63.0f * light);
    int b = (int)((c & 0x1F) * 255.0f / 31.0f * light);
    return fb_rgb(r, g, b);
}

void fb_init_surface(int w, int h);
void fb_clear(uint16_t color);
void fb_pixel(int x, int y, uint16_t color);
void fb_blend_pixel(int x, int y, uint16_t color, int alpha);
void fb_rect(int x, int y, int w, int h, uint16_t color);
void fb_rect_alpha(int x, int y, int w, int h, uint16_t color, int alpha);
void fb_rect_outline(int x, int y, int w, int h, uint16_t color, int thickness);
void fb_line(int x0, int y0, int x1, int y1, uint16_t color, int thickness);
void fb_circle(int cx, int cy, int r, uint16_t color);
void fb_circle_alpha(int cx, int cy, int r, uint16_t color, int alpha);
void fb_ring(int cx, int cy, int r, int thickness, uint16_t color);
void fb_ring_alpha(int cx, int cy, int r, int thickness, uint16_t color, int alpha);
void fb_triangle_2d(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color);
void fb_vertical_gradient(int x, int y, int w, int h, uint16_t top, uint16_t bottom);

int fb_text(int x, int y, int scale, uint16_t color, const char *text);
int fb_text_shadow(int x, int y, int scale, uint16_t color, const char *text);
int fb_text_center(int cx, int y, int scale, uint16_t color, const char *text);
int fb_text_right(int rx, int y, int scale, uint16_t color, const char *text);
int fb_textf(int x, int y, int scale, uint16_t color, const char *fmt, ...);
int fb_textf_center(int cx, int y, int scale, uint16_t color, const char *fmt, ...);
int fb_text_width(const char *text, int scale);

/* Convert the RGB565 framebuffer to RGBA8888 for the web canvas. */
void fb_convert_rgba(uint8_t *dst);

#endif
