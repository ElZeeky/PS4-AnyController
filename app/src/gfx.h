/*
 * app/src/gfx.h - the software renderer.
 *
 * The app draws into one ordinary RGBA buffer and the platform layer copies it
 * into a video-out framebuffer at flip time. No GL context, no shaders, no
 * texture upload: at 1920x1080 a full-frame copy is a few milliseconds and every
 * primitive here is a span fill, which is the cheapest thing a CPU can do. It
 * also means the exact same drawing code runs on the PC for preview renders,
 * so a layout can be checked without a console in reach.
 */
#ifndef XCP_GFX_H
#define XCP_GFX_H

#include <stdint.h>

#include "theme.h"

typedef struct {
    uint32_t *px;
    int w, h;
    int cx0, cy0, cx1, cy1; /* clip rect, half-open */
} gfx_target;

void gfx_init(gfx_target *t, uint32_t *pixels, int w, int h);

/* Clipping: always restored in pairs. */
void gfx_clip_push(gfx_target *t, int x, int y, int w, int h);
void gfx_clip_pop(gfx_target *t);

/* Solid fills. */
void gfx_clear(gfx_target *t, uint32_t color);
void gfx_rect(gfx_target *t, int x, int y, int w, int h, uint32_t color);
void gfx_rect_a(gfx_target *t, int x, int y, int w, int h, uint32_t color, int alpha);
/* Bilinear RGBA image, source pixels packed as 0xAARRGGBB. */
void gfx_blit_rgba(gfx_target *t, int x, int y, int w, int h,
                   const uint32_t *pixels, int src_w, int src_h);
void gfx_vgradient(gfx_target *t, int x, int y, int w, int h, uint32_t top, uint32_t bottom);
void gfx_rrect(gfx_target *t, int x, int y, int w, int h, int r, uint32_t color);
void gfx_rrect_a(gfx_target *t, int x, int y, int w, int h, int r, uint32_t color, int alpha);
void gfx_rrect_outline(gfx_target *t, int x, int y, int w, int h, int r, int thickness, uint32_t color);
/* Rounded rect with a per-corner radius (selective rounding for stacked rows). */
void gfx_rrect_ex(gfx_target *t, int x, int y, int w, int h,
                  int tl, int tr, int br, int bl, uint32_t color);
void gfx_circle(gfx_target *t, int cx, int cy, int r, uint32_t color);
void gfx_circle_outline(gfx_target *t, int cx, int cy, int r, int thickness, uint32_t color);
void gfx_ring(gfx_target *t, int cx, int cy, int r_out, int thickness, uint32_t color);
/* Arc in degrees, 0 = 3 o'clock, clockwise (screen y grows down). */
void gfx_arc(gfx_target *t, int cx, int cy, int r, int deg0, int deg1, int thickness, uint32_t color);
void gfx_line(gfx_target *t, int x0, int y0, int x1, int y1, int thickness, uint32_t color);
void gfx_hline(gfx_target *t, int x, int y, int w, uint32_t color);

/* Text. `y` is the top of the line box; the baseline is y + ascent. */
int  gfx_text_w(gfx_font f, const char *s);
int  gfx_text_h(gfx_font f);
int  gfx_text(gfx_target *t, gfx_font f, int x, int y, uint32_t color, const char *s);
int  gfx_text_a(gfx_target *t, gfx_font f, int x, int y, uint32_t color, int alpha, const char *s);
int  gfx_textf(gfx_target *t, gfx_font f, int x, int y, uint32_t color, const char *fmt, ...);
int  gfx_text_clip(gfx_target *t, gfx_font f, int x, int y, int maxw, uint32_t color, const char *s);
void gfx_text_center(gfx_target *t, gfx_font f, int cx, int y, uint32_t color, const char *s);
void gfx_text_right(gfx_target *t, gfx_font f, int rx, int y, uint32_t color, const char *s);
void gfx_text_tracked(gfx_target *t, gfx_font f, int x, int y, int tracking, uint32_t color, const char *s);
int  gfx_text_tracked_w(gfx_font f, int tracking, const char *s);
void gfx_text_wrap(gfx_target *t, gfx_font f, int x, int y, int maxw, int maxlines,
                   uint32_t color, const char *s);

#endif
