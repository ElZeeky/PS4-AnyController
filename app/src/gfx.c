/*
 * app/src/gfx.c - software drawing, no dependencies beyond vsnprintf.
 *
 * Everything is a span fill or a small per-pixel blend area. Rounded corners and
 * circle edges are anti-aliased by computing coverage analytically, which costs
 * a few thousand pixels per shape instead of a blur pass we cannot afford.
 */
#include "gfx.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "font_data.h"
#include "trig.h"

#define OPQ 0x80000000u

static const xcp_font_data *const g_fonts[F_COUNT] = {
    &xcp_font_micro, &xcp_font_small, &xcp_font_body, &xcp_font_bodyb,
    &xcp_font_cardtitle, &xcp_font_title, &xcp_font_hero,
};

/* cp -> glyph index, built once per face. 255 means "not in this face". */
static unsigned char g_map[F_COUNT][128];
static int g_map_ready;

static void build_maps(void)
{
    int f, i, cp;
    if (g_map_ready) return;
    for (f = 0; f < F_COUNT; f++) {
        for (i = 0; i < 128; i++) g_map[f][i] = 255;
        for (i = 0; i < g_fonts[f]->glyph_count; i++) {
            cp = g_fonts[f]->glyphs[i].cp;
            if (cp >= 0 && cp < 128) g_map[f][cp] = (unsigned char)i;
        }
    }
    g_map_ready = 1;
}

static const xcp_glyph *glyph_for(gfx_font f, unsigned cp)
{
    const xcp_font_data *fd = g_fonts[f];
    build_maps();
    if (cp < 128) {
        unsigned idx = g_map[f][cp];
        if (idx != 255) return &fd->glyphs[idx];
        return 0;
    }
    /* A handful of extras; a linear scan is cheaper than a hash table. */
    {
        int i;
        for (i = 0; i < fd->glyph_count; i++)
            if (fd->glyphs[i].cp == cp) return &fd->glyphs[i];
    }
    return 0;
}

static int isqrt_i(int v)
{
    int r = 0, bit = 1 << 30;
    if (v <= 0) return 0;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

void gfx_init(gfx_target *t, uint32_t *pixels, int w, int h)
{
    t->px = pixels;
    t->w = w;
    t->h = h;
    t->cx0 = 0;
    t->cy0 = 0;
    t->cx1 = w;
    t->cy1 = h;
}

void gfx_clip_push(gfx_target *t, int x, int y, int w, int h)
{
    int x1 = x + w, y1 = y + h;
    if (x > t->cx0) t->cx0 = x;
    if (y > t->cy0) t->cy0 = y;
    if (x1 < t->cx1) t->cx1 = x1;
    if (y1 < t->cy1) t->cy1 = y1;
    if (t->cx1 < t->cx0) t->cx1 = t->cx0;
    if (t->cy1 < t->cy0) t->cy1 = t->cy0;
}

void gfx_clip_pop(gfx_target *t)
{
    t->cx0 = 0;
    t->cy0 = 0;
    t->cx1 = t->w;
    t->cy1 = t->h;
}

static void blend_span(gfx_target *t, int x, int y, int w, uint32_t color, int a)
{
    int i;
    uint32_t *row;
    if (y < t->cy0 || y >= t->cy1 || w <= 0) return;
    if (x < t->cx0) { w -= (t->cx0 - x); x = t->cx0; }
    if (x + w > t->cx1) w = t->cx1 - x;
    if (w <= 0) return;
    row = t->px + (size_t)y * (size_t)t->w + (size_t)x;
    if (a >= 255) {
        uint32_t v = OPQ | (color & 0xFFFFFF);
        for (i = 0; i < w; i++) row[i] = v;
        return;
    }
    {
        int ia = 255 - a;
        uint32_t cr = ((color >> 16) & 0xFF) * (uint32_t)a;
        uint32_t cg = ((color >> 8) & 0xFF) * (uint32_t)a;
        uint32_t cb = (color & 0xFF) * (uint32_t)a;
        for (i = 0; i < w; i++) {
            uint32_t bg = row[i];
            uint32_t r = (cr + ((bg >> 16) & 0xFF) * (uint32_t)ia) / 255u;
            uint32_t g = (cg + ((bg >> 8) & 0xFF) * (uint32_t)ia) / 255u;
            uint32_t b = (cb + (bg & 0xFF) * (uint32_t)ia) / 255u;
            row[i] = OPQ | (r << 16) | (g << 8) | b;
        }
    }
}

void gfx_clear(gfx_target *t, uint32_t color)
{
    uint32_t v = OPQ | (color & 0xFFFFFF);
    size_t n = (size_t)t->w * (size_t)t->h, i;
    for (i = 0; i < n; i++) t->px[i] = v;
}

void gfx_rect(gfx_target *t, int x, int y, int w, int h, uint32_t color)
{
    int yy;
    for (yy = y; yy < y + h; yy++) blend_span(t, x, yy, w, color, 255);
}

static unsigned lerp_channel(unsigned a, unsigned b, unsigned weight)
{
    return (a * (65536u - weight) + b * weight + 32768u) >> 16;
}

void gfx_blit_rgba(gfx_target *t, int x, int y, int w, int h,
                   const uint32_t *pixels, int src_w, int src_h)
{
    int dy, dx;
    if (!pixels || w <= 0 || h <= 0 || src_w <= 0 || src_h <= 0) return;

    for (dy = 0; dy < h; dy++) {
        int64_t fy64 = (((int64_t)(2 * dy + 1) * src_h - h) * 32768) / h;
        unsigned fy, sy0, sy1;
        if (fy64 < 0) fy64 = 0;
        if (fy64 > (int64_t)(src_h - 1) * 65536) fy64 = (int64_t)(src_h - 1) * 65536;
        sy0 = (unsigned)(fy64 >> 16);
        sy1 = sy0 + 1 < (unsigned)src_h ? sy0 + 1 : sy0;
        fy = (unsigned)fy64 & 0xFFFFu;

        for (dx = 0; dx < w; dx++) {
            int64_t fx64 = (((int64_t)(2 * dx + 1) * src_w - w) * 32768) / w;
            unsigned fx, sx0, sx1, c;
            uint32_t p00, p10, p01, p11;
            unsigned channels[4];
            if (fx64 < 0) fx64 = 0;
            if (fx64 > (int64_t)(src_w - 1) * 65536) fx64 = (int64_t)(src_w - 1) * 65536;
            sx0 = (unsigned)(fx64 >> 16);
            sx1 = sx0 + 1 < (unsigned)src_w ? sx0 + 1 : sx0;
            fx = (unsigned)fx64 & 0xFFFFu;

            p00 = pixels[(size_t)sy0 * (size_t)src_w + sx0];
            p10 = pixels[(size_t)sy0 * (size_t)src_w + sx1];
            p01 = pixels[(size_t)sy1 * (size_t)src_w + sx0];
            p11 = pixels[(size_t)sy1 * (size_t)src_w + sx1];
            {
                unsigned a00 = p00 >> 24, a10 = p10 >> 24;
                unsigned a01 = p01 >> 24, a11 = p11 >> 24;
                unsigned top = lerp_channel(a00, a10, fx);
                unsigned bot = lerp_channel(a01, a11, fx);
                channels[0] = lerp_channel(top, bot, fy);
            }
            for (c = 1; c < 4; c++) {
                unsigned shift = 24u - c * 8u;
                unsigned a00 = p00 >> 24, a10 = p10 >> 24;
                unsigned a01 = p01 >> 24, a11 = p11 >> 24;
                unsigned v00 = (((p00 >> shift) & 255u) * a00 + 127u) / 255u;
                unsigned v10 = (((p10 >> shift) & 255u) * a10 + 127u) / 255u;
                unsigned v01 = (((p01 >> shift) & 255u) * a01 + 127u) / 255u;
                unsigned v11 = (((p11 >> shift) & 255u) * a11 + 127u) / 255u;
                unsigned top = lerp_channel(v00, v10, fx);
                unsigned bot = lerp_channel(v01, v11, fx);
                channels[c] = lerp_channel(top, bot, fy);
            }
            if (channels[0]) {
                unsigned r = (channels[1] * 255u + channels[0] / 2u) / channels[0];
                unsigned g = (channels[2] * 255u + channels[0] / 2u) / channels[0];
                unsigned b = (channels[3] * 255u + channels[0] / 2u) / channels[0];
                blend_span(t, x + dx, y + dy, 1, RGB(r, g, b), (int)channels[0]);
            }
        }
    }
}

void gfx_rect_a(gfx_target *t, int x, int y, int w, int h, uint32_t color, int alpha)
{
    int yy;
    if (alpha <= 0) return;
    for (yy = y; yy < y + h; yy++) blend_span(t, x, yy, w, color, alpha);
}

void gfx_vgradient(gfx_target *t, int x, int y, int w, int h, uint32_t top, uint32_t bottom)
{
    int yy;
    if (h <= 0) return;
    for (yy = 0; yy < h; yy++) {
        int k = yy * 255 / (h > 1 ? h - 1 : 1);
        unsigned r = ((top >> 16 & 0xFF) * (256 - k) + (bottom >> 16 & 0xFF) * k) >> 8;
        unsigned g = ((top >> 8 & 0xFF) * (256 - k) + (bottom >> 8 & 0xFF) * k) >> 8;
        unsigned b = ((top & 0xFF) * (256 - k) + (bottom & 0xFF) * k) >> 8;
        blend_span(t, x, y + yy, w, RGB(r, g, b), 255);
    }
}

void gfx_hline(gfx_target *t, int x, int y, int w, uint32_t color)
{
    blend_span(t, x, y, w, color, 255);
}

/* Horizontal inset of a rounded corner at row `d` below/above its edge. */
static int corner_inset(int r, int d)
{
    int num, s;
    if (r <= 0 || d >= r) return 0;
    if (d < 0) d = 0;
    /* sqrt(r^2 - (r - d - 0.5)^2), exactly, in quarter units. */
    num = 4 * r * r - (2 * r - 2 * d - 1) * (2 * r - 2 * d - 1);
    s = isqrt_i(num > 0 ? num : 0);
    return r - s / 2;
}

static void rrect_rows(gfx_target *t, int x, int y, int w, int h,
                       int tl, int tr, int br, int bl, uint32_t color, int alpha)
{
    int yy;
    for (yy = 0; yy < h; yy++) {
        int il = corner_inset(tl, yy);
        int ir = corner_inset(tr, yy);
        int bl_i = corner_inset(bl, h - 1 - yy);
        int br_i = corner_inset(br, h - 1 - yy);
        if (bl_i > il) il = bl_i;
        if (br_i > ir) ir = br_i;
        if (il + ir >= w) continue;
        blend_span(t, x + il, y + yy, w - il - ir, color, alpha);
    }
}

static void rrect_clamp(int w, int h, int *tl, int *tr, int *br, int *bl)
{
    int maxr = (w < h ? w : h) / 2;
    if (*tl > maxr) *tl = maxr;
    if (*tr > maxr) *tr = maxr;
    if (*br > maxr) *br = maxr;
    if (*bl > maxr) *bl = maxr;
    if (*tl < 0) *tl = 0;
    if (*tr < 0) *tr = 0;
    if (*br < 0) *br = 0;
    if (*bl < 0) *bl = 0;
}

void gfx_rrect_ex(gfx_target *t, int x, int y, int w, int h,
                  int tl, int tr, int br, int bl, uint32_t color)
{
    if (w <= 0 || h <= 0) return;
    rrect_clamp(w, h, &tl, &tr, &br, &bl);
    if (!tl && !tr && !br && !bl) { gfx_rect(t, x, y, w, h, color); return; }
    rrect_rows(t, x, y, w, h, tl, tr, br, bl, color, 255);
}

void gfx_rrect(gfx_target *t, int x, int y, int w, int h, int r, uint32_t color)
{
    gfx_rrect_ex(t, x, y, w, h, r, r, r, r, color);
}

void gfx_rrect_a(gfx_target *t, int x, int y, int w, int h, int r, uint32_t color, int alpha)
{
    if (w <= 0 || h <= 0 || alpha <= 0) return;
    if (alpha >= 255) { gfx_rrect(t, x, y, w, h, r, color); return; }
    rrect_clamp(w, h, &r, &r, &r, &r);
    rrect_rows(t, x, y, w, h, r, r, r, r, color, alpha);
}

void gfx_rrect_outline(gfx_target *t, int x, int y, int w, int h, int r, int thickness, uint32_t color)
{
    int tmax = thickness > 0 ? thickness : 1;
    int yy;
    if (w <= 0 || h <= 0) return;
    if (r > (w < h ? w : h) / 2) r = (w < h ? w : h) / 2;

    gfx_rect(t, x + r, y, w - 2 * r, tmax, color);
    gfx_rect(t, x + r, y + h - tmax, w - 2 * r, tmax, color);
    gfx_rect(t, x, y + r, tmax, h - 2 * r, color);
    gfx_rect(t, x + w - tmax, y + r, tmax, h - 2 * r, color);

    for (yy = 0; yy < r; yy++) {
        int d = r - 1 - yy;
        int dx = corner_inset(r, yy);
        int dx_in = (d > 0) ? corner_inset(r, d - 1) : r;
        (void)dx_in;
        gfx_rect(t, x + dx, y + yy, tmax, 1, color);
        gfx_rect(t, x + w - dx - tmax, y + yy, tmax, 1, color);
        gfx_rect(t, x + dx, y + h - 1 - yy, tmax, 1, color);
        gfx_rect(t, x + w - dx - tmax, y + h - 1 - yy, tmax, 1, color);
    }
}

void gfx_circle(gfx_target *t, int cx, int cy, int r, uint32_t color)
{
    int dy;
    if (r <= 0) return;
    for (dy = -r; dy <= r; dy++) {
        int dx = isqrt_i(r * r - dy * dy);
        blend_span(t, cx - dx, cy + dy, dx * 2 + 1, color, 255);
    }
}

void gfx_circle_outline(gfx_target *t, int cx, int cy, int r, int thickness, uint32_t color)
{
    int dy, inner = r - (thickness > 0 ? thickness : 1);
    if (r <= 0) return;
    if (inner < 0) inner = 0;
    for (dy = -r; dy <= r; dy++) {
        int dxo = isqrt_i(r * r - dy * dy);
        if (dy >= -inner && dy <= inner) {
            int dxi = isqrt_i(inner * inner - dy * dy);
            blend_span(t, cx - dxo, cy + dy, dxo - dxi, color, 255);
            blend_span(t, cx + dxi + 1, cy + dy, dxo - dxi, color, 255);
        } else {
            blend_span(t, cx - dxo, cy + dy, dxo * 2 + 1, color, 255);
        }
    }
}

void gfx_ring(gfx_target *t, int cx, int cy, int r_out, int thickness, uint32_t color)
{
    gfx_circle_outline(t, cx, cy, r_out, thickness, color);
}

void gfx_arc(gfx_target *t, int cx, int cy, int r, int deg0, int deg1, int thickness, uint32_t color)
{
    int span = deg1 - deg0;
    int step = 2;
    int i;
    if (span == 0) return;
    if (span < 0) span = -span;
    if (r > 24) step = 1;
    if (r > 90) step = 1;
    while (span / step > 720) step++;

    for (i = 0; i <= span; i += step) {
        int d = (deg0 + (deg1 >= deg0 ? i : -i)) % 360;
        int c, s;
        if (d < 0) d += 360;
        c = kCosQ[d];
        s = kCosQ[(d + 270) % 360]; /* sin(d) = cos(d - 90) */
        {
            int px = cx + (r * c) / 1000;
            int py = cy + (r * s) / 1000;
            if (thickness <= 2) gfx_rect(t, px, py, 2, 2, color);
            else gfx_circle(t, px, py, thickness / 2, color);
        }
    }
}

void gfx_line(gfx_target *t, int x0, int y0, int x1, int y1, int thickness, uint32_t color)
{
    int dx = x1 - x0, dy = y1 - y0;
    int steps = (dx < 0 ? -dx : dx);
    if ((dy < 0 ? -dy : dy) > steps) steps = (dy < 0 ? -dy : dy);
    if (steps <= 0) { gfx_rect(t, x0, y0, thickness, thickness, color); return; }
    {
        int i;
        for (i = 0; i <= steps; i++) {
            int x = x0 + dx * i / steps;
            int y = y0 + dy * i / steps;
            gfx_rect(t, x - thickness / 2, y - thickness / 2, thickness, thickness, color);
        }
    }
}

int gfx_text_h(gfx_font f) { return g_fonts[f]->line_height; }

int gfx_text_w(gfx_font f, const char *s)
{
    int w = 0;
    if (!s) return 0;
    for (; *s; s++) {
        const xcp_glyph *g;
        if (*s == '\n') continue;
        g = glyph_for(f, (unsigned char)*s);
        if (g) w += g->adv;
    }
    return w;
}

int gfx_text_tracked_w(gfx_font f, int tracking, const char *s)
{
    int w = gfx_text_w(f, s);
    int n = 0;
    if (s) while (*s++) n++;
    return w + (n > 0 ? tracking * (n - 1) : 0);
}

static int draw_run(gfx_target *t, gfx_font f, int x, int y, uint32_t color, int alpha,
                    const char *s, int len, int tracking)
{
    const unsigned char *bits = xcp_font_bits[f];
    int pen = x;
    int i;

    for (i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)s[i];
        const xcp_glyph *g = glyph_for(f, ch);
        if (!g) continue;
        if (g->w && g->h) {
            int gy, gx;
            const unsigned char *src = bits + g->offset;
            for (gy = 0; gy < g->h; gy++) {
                /* `top` is measured from the line box's top edge, which is `y`. */
                int py = y + g->top + gy;
                if (py < t->cy0 || py >= t->cy1) continue;
                for (gx = 0; gx < g->w; gx++) {
                    int a = src[gy * g->w + gx];
                    int px = pen + g->left + gx;
                    if (a && px >= t->cx0 && px < t->cx1)
                        blend_span(t, px, py, 1, color, (a * alpha) / 255);
                }
            }
        }
        pen += g->adv + tracking;
    }
    return pen - x;
}

int gfx_text(gfx_target *t, gfx_font f, int x, int y, uint32_t color, const char *s)
{
    return draw_run(t, f, x, y, color, 255, s, (int)strlen(s), 0);
}

int gfx_text_a(gfx_target *t, gfx_font f, int x, int y, uint32_t color, int alpha, const char *s)
{
    return draw_run(t, f, x, y, color, alpha, s, (int)strlen(s), 0);
}

int gfx_textf(gfx_target *t, gfx_font f, int x, int y, uint32_t color, const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return gfx_text(t, f, x, y, color, buf);
}

void gfx_text_center(gfx_target *t, gfx_font f, int cx, int y, uint32_t color, const char *s)
{
    gfx_text(t, f, cx - gfx_text_w(f, s) / 2, y, color, s);
}

void gfx_text_right(gfx_target *t, gfx_font f, int rx, int y, uint32_t color, const char *s)
{
    gfx_text(t, f, rx - gfx_text_w(f, s), y, color, s);
}

void gfx_text_tracked(gfx_target *t, gfx_font f, int x, int y, int tracking, uint32_t color, const char *s)
{
    draw_run(t, f, x, y, color, 255, s, (int)strlen(s), tracking);
}

int gfx_text_clip(gfx_target *t, gfx_font f, int x, int y, int maxw, uint32_t color, const char *s)
{
    char buf[256];
    size_t n = strlen(s);
    int w;

    if (n >= sizeof(buf)) n = sizeof(buf) - 1;
    memcpy(buf, s, n);
    buf[n] = 0;

    w = gfx_text_w(f, buf);
    if (w <= maxw) return gfx_text(t, f, x, y, color, buf);

    while (n > 1) {
        buf[--n] = 0;
        /* Trim to a character boundary, then measure with the ellipsis. */
        if ((unsigned char)buf[n] >= 0x80) continue;
        {
            char trial[260];
            snprintf(trial, sizeof(trial), "%s\u2026", buf);
            if (gfx_text_w(f, trial) <= maxw) return gfx_text(t, f, x, y, color, trial);
        }
    }
    return gfx_text(t, f, x, y, color, buf);
}

void gfx_text_wrap(gfx_target *t, gfx_font f, int x, int y, int maxw, int maxlines,
                   uint32_t color, const char *s)
{
    int line = 0;
    int lh = gfx_text_h(f);
    const char *p = s;

    while (*p && line < maxlines) {
        const char *end = p, *last_space = 0;
        int w = 0;

        while (*end) {
            int adv;
            const xcp_glyph *g;
            if (*end == '\n') break;
            g = glyph_for(f, (unsigned char)*end);
            adv = g ? g->adv : 0;
            if (w + adv > maxw) break;
            if (*end == ' ') last_space = end;
            w += adv;
            end++;
        }
        if (*end && *end != '\n' && last_space && last_space > p) end = last_space;
        if (end == p) end = p + 1; /* never stall on a too-long token */

        {
            int len = (int)(end - p);
            if (line == maxlines - 1 && *end && *end != '\n') {
                char buf[512];
                if (len > (int)sizeof(buf) - 2) len = (int)sizeof(buf) - 2;
                memcpy(buf, p, (size_t)len);
                buf[len] = 0;
                gfx_text_clip(t, f, x, y + line * lh, maxw, color, buf);
            } else {
                draw_run(t, f, x, y + line * lh, color, 255, p, len, 0);
            }
        }
        line++;
        while (*end == ' ') end++;
        if (*end == '\n') end++;
        p = end;
    }
}
