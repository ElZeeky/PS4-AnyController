/*
 * app/src/ui.c - chrome, widgets, icons and the geometric focus model.
 *
 * Nothing here knows what a payload is. Screens register focusable rectangles
 * while they draw; the model turns a direction press into "the nearest rectangle
 * on that side", which keeps navigation correct when rows appear, disappear or
 * reorder because of live data.
 */
#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "theme.h"
#include "trig.h"
#include "brand_logo.h"

#define SIDEBAR_NAV_Y 196
#define NAV_ITEM_H 54
#define NAV_GAP 6

void ui_brand_logo(gfx_target *t, int x, int y, int w, int h)
{
    gfx_blit_rgba(t, x, y, w, h, xcp_brand_logo,
                  XCP_BRAND_LOGO_W, XCP_BRAND_LOGO_HEIGHT);
}

uint32_t ui_tone_color(ui_tone tone)
{
    switch (tone) {
        case TONE_OK: return C_OK;
        case TONE_WARN: return C_WARN;
        case TONE_ERR: return C_ERR;
        case TONE_INFO: return C_INFO;
        case TONE_ACCENT: return C_ACCENT;
        default: return C_TEXT_DIM;
    }
}

uint32_t ui_tone_bg(ui_tone tone)
{
    switch (tone) {
        case TONE_OK: return C_OK_SOFT;
        case TONE_WARN: return C_WARN_SOFT;
        case TONE_ERR: return C_ERR_SOFT;
        case TONE_INFO: return C_INFO_SOFT;
        case TONE_ACCENT: return C_ACCENT_SOFT;
        default: return C_SURFACE_2;
    }
}

const char *ui_tone_name(ui_tone tone)
{
    switch (tone) {
        case TONE_OK: return "ok";
        case TONE_WARN: return "warn";
        case TONE_ERR: return "error";
        case TONE_INFO: return "info";
        case TONE_ACCENT: return "accent";
        default: return "neutral";
    }
}

/* ------------------------------------------------------------------ model */

void ui_begin(ui_ctx *u, gfx_target *t)
{
    u->t = t;
    u->n = 0;
    u->found = 0;
    u->first_id = -1;
    u->activated = -1;
    u->back = 0;
    u->section_prev = 0;
    u->section_next = 0;
    u->any_press = 0;
    u->adjust = 0;
    u->nav_lock_x = 0;
    if (u->focus_id == 0) u->focus_id = -1;
}

int ui_focusable(ui_ctx *u, int x, int y, int w, int h, int id, int disabled)
{
    ui_hit *hit;
    if (u->n >= UI_MAX_HITS) return 0;
    hit = &u->hits[u->n++];
    hit->x = x;
    hit->y = y;
    hit->w = w;
    hit->h = h;
    hit->id = id;
    hit->disabled = disabled;
    if (u->first_id < 0 && !disabled) u->first_id = id;
    if (id == u->focus_id) u->found = 1;
    return id == u->focus_id;
}

void ui_focus_id(ui_ctx *u, int id) { u->focus_id = id; u->found = 1; }
int ui_focused_id(const ui_ctx *u) { return u->focus_id; }
int ui_is_focused(const ui_ctx *u, int id) { return u->focus_id == id; }

static int hit_index(const ui_ctx *u, int id)
{
    int i;
    for (i = 0; i < u->n; i++)
        if (u->hits[i].id == id) return i;
    return -1;
}

static int cx_of(const ui_hit *h) { return h->x + h->w / 2; }
static int cy_of(const ui_hit *h) { return h->y + h->h / 2; }

static int pick_direction(ui_ctx *u, int from, int horiz, int sign)
{
    int best = -1, best_score = 1 << 30;
    int i;
    const ui_hit *f = &u->hits[from];
    int fx = cx_of(f), fy = cy_of(f);

    for (i = 0; i < u->n; i++) {
        const ui_hit *c = &u->hits[i];
        int dx, dy, primary, secondary, score;
        if (i == from || c->disabled) continue;
        dx = cx_of(c) - fx;
        dy = cy_of(c) - fy;
        primary = horiz ? dx * sign : dy * sign;
        if (primary <= 6) continue;
        secondary = horiz ? (dy < 0 ? -dy : dy) : (dx < 0 ? -dx : dx);
        /* Stay roughly in the same lane: no diagonal jumps across the screen. */
        if (secondary > primary * 2 + 60) continue;
        score = primary + secondary * 3;
        if (score < best_score) {
            best_score = score;
            best = i;
        }
    }
    return best;
}

void ui_end(ui_ctx *u, const pad_state *pad)
{
    int idx = hit_index(u, u->focus_id);
    int dir = 0;
    double now = plat_time();

    if (!u->found || idx < 0) {
        u->focus_id = u->first_id;
        idx = hit_index(u, u->focus_id);
    }

    if (pad) {
        int stick_x = pad->lx, stick_y = pad->ly;
        uint32_t b = pad->buttons;

        if (pad->pressed & PAD_CROSS) u->activated = u->focus_id;
        if (pad->pressed & PAD_CIRCLE) u->back = 1;
        if (pad->pressed & PAD_L1) u->section_prev = 1;
        if (pad->pressed & PAD_R1) u->section_next = 1;
        if (pad->pressed) u->any_press = 1;
        if (pad->pressed & (PAD_CROSS | PAD_CIRCLE)) u->adjust = 0;

        /* Left/right may belong to a slider instead of the focus model. */
        if (u->nav_lock_x) {
            if ((b & PAD_LEFT) || stick_x < -64) u->adjust = -1;
            else if ((b & PAD_RIGHT) || stick_x > 64) u->adjust = 1;
        }

        if (b & PAD_UP) dir = 1;
        else if (b & PAD_DOWN) dir = 2;
        else if (b & PAD_LEFT) dir = 3;
        else if (b & PAD_RIGHT) dir = 4;
        else if (stick_y < -64) dir = 1;
        else if (stick_y > 64) dir = 2;
        else if (stick_x < -64) dir = 3;
        else if (stick_x > 64) dir = 4;

        if (u->nav_lock_x && (dir == 3 || dir == 4)) dir = 0;

        if (dir != u->hold_dir) {
            u->hold_dir = dir;
            u->held_since = now;
        } else if (dir && (now - u->held_since) > 0.34) {
            u->held_since = now - 0.22; /* repeat every ~120 ms */
        } else {
            dir = 0;
        }

        if (dir && idx >= 0) {
            int next = -1;
            switch (dir) {
                case 1: next = pick_direction(u, idx, 0, -1); break;
                case 2: next = pick_direction(u, idx, 0, 1); break;
                case 3: next = pick_direction(u, idx, 1, -1); break;
                case 4: next = pick_direction(u, idx, 1, 1); break;
                default: break;
            }
            if (next >= 0) u->focus_id = u->hits[next].id;
            u->any_press = 1;
        }
    }
}

int ui_hit_at(ui_ctx *u, int *out_x, int *out_y, int *out_w, int *out_h)
{
    int idx = hit_index(u, u->focus_id);
    if (idx < 0) return 0;
    if (out_x) *out_x = u->hits[idx].x;
    if (out_y) *out_y = u->hits[idx].y;
    if (out_w) *out_w = u->hits[idx].w;
    if (out_h) *out_h = u->hits[idx].h;
    return 1;
}

/* ----------------------------------------------------------------- chrome */

void ui_sidebar(ui_ctx *u, int active_section, const char *const *labels, int count)
{
    gfx_target *t = u->t;
    int i, y = SIDEBAR_NAV_Y;
    static const ui_icon_id icons[7] = {
        ICON_HOME, ICON_PAD, ICON_GEAR, ICON_BOX, ICON_DOWNLOAD, ICON_PULSE, ICON_INFO,
    };

    gfx_vgradient(t, 0, 0, SIDEBAR_W, LAY_H, RGB(0x0B, 0x0D, 0x12), RGB(0x08, 0x09, 0x0D));
    gfx_rect(t, SIDEBAR_W - 1, 0, 1, LAY_H, C_LINE);

    ui_brand_logo(t, 34, 36, 54, 54);
    gfx_text(t, F_BODYB, 100, 42, C_TEXT, "AnyController");
    gfx_text(t, F_MICRO, 100, 68, C_TEXT_FAINT, "CONTROL CENTER");

    for (i = 0; i < count; i++) {
        int id = UI_ID_SECTION_BASE + i;
        int focused, active;
        if (i == 0) {
            gfx_text_tracked(t, F_MICRO, 42, y - 30, 1, C_TEXT_FAINT, "CONSOLE");
        }
        if (i == 3) {
            y += 40;
            gfx_text_tracked(t, F_MICRO, 42, y - 30, 1, C_TEXT_FAINT, "MAINTENANCE");
        }
        focused = ui_focusable(u, 24, y, SIDEBAR_W - 48, NAV_ITEM_H, id, 0);
        active = (i == active_section);

        if (active) {
            gfx_rrect(t, 24, y, SIDEBAR_W - 48, NAV_ITEM_H, R_MD, C_SEL_2);
            gfx_vgradient(t, 24, y, 3, NAV_ITEM_H, C_ACCENT, C_ACCENT_HI);
        } else if (focused) {
            gfx_rrect(t, 24, y, SIDEBAR_W - 48, NAV_ITEM_H, R_MD, C_SEL);
            gfx_rrect_outline(t, 24, y, SIDEBAR_W - 48, NAV_ITEM_H, R_MD, 1, C_ACCENT_DEEP);
        }

        ui_icon(t, i < 7 ? icons[i] : ICON_INFO, 46, y + 16, 22,
                active ? C_TEXT : (focused ? C_TEXT : C_TEXT_DIM));
        gfx_text(t, active ? F_BODYB : F_BODY, 86, y + 14,
                 active ? C_TEXT : (focused ? C_TEXT : C_TEXT_DIM), labels[i]);
        y += NAV_ITEM_H + NAV_GAP;
    }
}

void ui_sidebar_footer(gfx_target *t, const char *label, const char *detail, ui_tone tone)
{
    int x = 24, y = LAY_H - 132, w = SIDEBAR_W - 48, h = 92;
    gfx_rrect(t, x, y, w, h, R_MD, C_SURFACE);
    gfx_rrect_outline(t, x, y, w, h, R_MD, 1, C_LINE);
    gfx_circle(t, x + 22, y + 26, 5, ui_tone_color(tone));
    gfx_text_tracked(t, F_MICRO, x + 38, y + 19, 1, C_TEXT_FAINT, label);
    gfx_text_clip(t, F_BODY, x + 20, y + 44, w - 40, C_TEXT, detail);
}

void ui_header(gfx_target *t, const char *title, const char *subtitle,
               const char *badge, ui_tone badge_tone)
{
    gfx_text(t, F_TITLE, CONTENT_X, 44, C_TEXT, title);
    if (subtitle && subtitle[0]) gfx_text(t, F_SMALL, CONTENT_X, 88, C_TEXT_FAINT, subtitle);
    if (badge && badge[0]) ui_badge(t, LAY_W - 56 - 200, 52, badge, badge_tone);
    gfx_rect(t, CONTENT_X, 132, CONTENT_W, 1, C_LINE);
}

void ui_hints(gfx_target *t, const char *left_hint, const char *right_hint)
{
    gfx_rect(t, CONTENT_X, 1012, CONTENT_W, 1, C_LINE);
    if (left_hint && left_hint[0])
        gfx_text(t, F_MICRO, CONTENT_X, 1030, C_TEXT_FAINT, left_hint);
    if (right_hint && right_hint[0])
        gfx_text_right(t, F_MICRO, LAY_W - 56, 1030, C_TEXT_FAINT, right_hint);
}

/* --------------------------------------------------------------- surfaces */

void ui_card(gfx_target *t, int x, int y, int w, int h)
{
    gfx_rrect(t, x, y, w, h, R_LG, C_SURFACE);
    gfx_rrect_outline(t, x, y, w, h, R_LG, 1, C_LINE);
}

void ui_card_tone(gfx_target *t, int x, int y, int w, int h, uint32_t edge)
{
    gfx_rrect(t, x, y, w, h, R_LG, C_SURFACE);
    gfx_rrect_outline(t, x, y, w, h, R_LG, 1, C_LINE);
    gfx_rrect_ex(t, x, y, 3, h, 2, 0, 0, 2, edge);
}

void ui_divider(gfx_target *t, int x, int y, int w)
{
    gfx_rect(t, x, y, w, 1, C_LINE);
}

/* ------------------------------------------------------------------ icons */

void ui_icon(gfx_target *t, ui_icon_id id, int x, int y, int s, uint32_t color)
{
    int c = s / 2;
    int cx = x + c, cy = y + c;
    int th = s >= 20 ? 2 : 1;

    switch (id) {
        case ICON_HOME:
            gfx_line(t, x + 1, y + c, cx, y + 2, th, color);
            gfx_line(t, cx, y + 2, x + s - 1, y + c, th, color);
            gfx_line(t, x + 3, y + c, x + 3, y + s - 2, th, color);
            gfx_line(t, x + s - 3, y + c, x + s - 3, y + s - 2, th, color);
            gfx_line(t, x + 3, y + s - 2, x + s - 3, y + s - 2, th, color);
            gfx_rect(t, cx - 2, y + s - 6, 4, 4, color);
            break;
        case ICON_PAD:
            gfx_rrect_outline(t, x + 1, y + c - 5, s - 2, 12, 5, th, color);
            gfx_rect(t, x + 5, cy - 2, 5, 1, color);
            gfx_rect(t, x + 7, cy - 4, 1, 5, color);
            gfx_circle(t, x + s - 7, cy - 2, 1, color);
            gfx_circle(t, x + s - 10, cy + 1, 1, color);
            break;
        case ICON_GEAR:
            gfx_circle_outline(t, cx, cy, c - 4, th, color);
            gfx_circle(t, cx, cy, 2, color);
            {
                int k;
                for (k = 0; k < 6; k++) {
                    int dx = kCosQ[(k * 60) % 360] * (c - 2) / 1000;
                    int dy = kCosQ[(k * 60 + 270) % 360] * (c - 2) / 1000;
                    int ix = dx * 7 / 10, iy = dy * 7 / 10;
                    gfx_line(t, cx + ix, cy + iy, cx + dx, cy + dy, th, color);
                }
            }
            break;
        case ICON_BOX:
            gfx_rrect_outline(t, x + 2, y + c - 4, s - 8, s - 8, 2, th, color);
            gfx_line(t, x + 6, y + c - 4, x + 10, y + 3, th, color);
            gfx_line(t, x + s - 6, y + c - 4, x + 10, y + 3, th, color);
            gfx_line(t, x + 10, y + 3, x + s - 2, y + c - 2, th, color);
            break;
        case ICON_DOWNLOAD:
            gfx_line(t, cx, y + 2, cx, y + s - 7, th, color);
            gfx_line(t, cx - 4, y + s - 11, cx, y + s - 7, th, color);
            gfx_line(t, cx + 4, y + s - 11, cx, y + s - 7, th, color);
            gfx_line(t, x + 3, y + s - 2, x + s - 3, y + s - 2, th, color);
            break;
        case ICON_REFRESH:
            gfx_arc(t, cx, cy, c - 2, 40, 320, th, color);
            gfx_line(t, cx + c - 6, y + 2, cx + c - 2, y + 6, th, color);
            gfx_line(t, cx + c - 6, y + 10, cx + c - 2, y + 6, th, color);
            break;
        case ICON_PULSE:
            gfx_line(t, x + 1, cy, x + 5, cy, th, color);
            gfx_line(t, x + 5, cy, x + 8, cy - 6, th, color);
            gfx_line(t, x + 8, cy - 6, x + 11, cy + 6, th, color);
            gfx_line(t, x + 11, cy + 6, x + 14, cy, th, color);
            gfx_line(t, x + 14, cy, x + s - 1, cy, th, color);
            break;
        case ICON_INFO:
            gfx_circle_outline(t, cx, cy, c - 1, th, color);
            gfx_rect(t, cx - 1, cy - 5, 2, 2, color);
            gfx_rect(t, cx - 1, cy - 2, 2, 6, color);
            break;
        case ICON_CHECK:
            gfx_line(t, x + 2, cy, x + c - 2, y + s - 4, th, color);
            gfx_line(t, x + c - 2, y + s - 4, x + s - 2, y + 4, th, color);
            break;
        case ICON_WARN:
            gfx_line(t, cx, y + 2, x + s - 1, y + s - 3, th, color);
            gfx_line(t, cx, y + 2, x + 1, y + s - 3, th, color);
            gfx_line(t, x + 1, y + s - 3, x + s - 1, y + s - 3, th, color);
            gfx_rect(t, cx - 1, y + 7, 2, 5, color);
            gfx_rect(t, cx - 1, y + 14, 2, 2, color);
            break;
        case ICON_X:
            gfx_line(t, x + 3, y + 3, x + s - 3, y + s - 3, th, color);
            gfx_line(t, x + s - 3, y + 3, x + 3, y + s - 3, th, color);
            break;
        case ICON_PLAY:
            gfx_line(t, x + 4, y + 2, x + 4, y + s - 2, th, color);
            gfx_line(t, x + 4, y + 2, x + s - 3, cy, th, color);
            gfx_line(t, x + 4, y + s - 2, x + s - 3, cy, th, color);
            break;
        case ICON_SAVE:
            gfx_rrect_outline(t, x + 2, y + 2, s - 4, s - 4, 2, th, color);
            gfx_rect(t, x + 6, y + 2, s - 12, 5, color);
            gfx_rrect_outline(t, x + 6, y + s - 9, s - 12, 6, 1, th, color);
            break;
        default:
            gfx_circle_outline(t, cx, cy, c - 1, th, color);
            break;
    }
}

/* ----------------------------------------------------------------- badges */

int ui_badge(gfx_target *t, int x, int y, const char *text, ui_tone tone)
{
    int tw = gfx_text_w(F_MICRO, text);
    int w = tw + 26;
    uint32_t fg = ui_tone_color(tone);
    gfx_rrect(t, x, y, w, 24, 12, ui_tone_bg(tone));
    gfx_circle(t, x + 11, y + 12, 3, fg);
    gfx_text(t, F_MICRO, x + 19, y + 5, fg, text);
    return w;
}

void ui_badge_centered(gfx_target *t, int cx, int y, const char *text, ui_tone tone)
{
    int tw = gfx_text_w(F_MICRO, text);
    ui_badge(t, cx - (tw + 26) / 2, y, text, tone);
}

void ui_value_row(gfx_target *t, int x, int y, int w, const char *label,
                  const char *value, ui_tone tone)
{
    gfx_text(t, F_SMALL, x, y, C_TEXT_FAINT, label);
    gfx_text_right(t, F_SMALL, x + w, y, tone == TONE_NEUTRAL ? C_TEXT : ui_tone_color(tone),
                   value && value[0] ? value : "\u2014");
}

/* ---------------------------------------------------------------- buttons */

static uint32_t lighten(uint32_t c, int amount)
{
    unsigned r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
    r = r + (255 - r) * (unsigned)amount / 100;
    g = g + (255 - g) * (unsigned)amount / 100;
    b = b + (255 - b) * (unsigned)amount / 100;
    return RGB(r, g, b);
}

void ui_button(gfx_target *t, int x, int y, int w, int h, const char *label,
               btn_kind kind, int focused, int disabled)
{
    uint32_t bg, fg, border;
    switch (kind) {
        case BTN_PRIMARY:
            bg = focused && !disabled ? lighten(C_ACCENT, 12) : C_ACCENT;
            fg = C_TEXT;
            border = 0;
            break;
        case BTN_DANGER:
            bg = focused && !disabled ? RGB(0x3A, 0x1A, 0x20) : C_ERR_SOFT;
            fg = C_ERR;
            border = C_ERR;
            break;
        case BTN_GHOST:
            bg = focused && !disabled ? C_SEL : C_SURFACE;
            fg = disabled ? C_TEXT_FAINT : (focused ? C_TEXT : C_TEXT_DIM);
            border = C_LINE;
            break;
        default:
            bg = focused && !disabled ? C_SURFACE_4 : C_SURFACE_2;
            fg = disabled ? C_TEXT_FAINT : C_TEXT;
            border = focused ? C_ACCENT : C_LINE_2;
            break;
    }
    if (disabled) {
        bg = C_SURFACE;
        fg = C_TEXT_FAINT;
    }

    gfx_rrect(t, x, y, w, h, R_MD, bg);
    if (border) gfx_rrect_outline(t, x, y, w, h, R_MD, focused && !disabled ? 2 : 1, border);
    if (focused && !disabled) gfx_rrect_outline(t, x - 3, y - 3, w + 6, h + 6, R_MD + 3, 2, C_ACCENT);

    gfx_text_center(t, F_BODY, x + w / 2, y + (h - gfx_text_h(F_BODY)) / 2 + 1, fg, label);
}

void ui_button_icon(gfx_target *t, int x, int y, int w, int h, ui_icon_id icon,
                    const char *label, btn_kind kind, int focused, int disabled)
{
    int tw = gfx_text_w(F_BODY, label);
    int total = tw + 26;
    int tx = x + (w - total) / 2;
    uint32_t fg;
    ui_button(t, x, y, w, h, "", kind, focused, disabled);
    switch (kind) {
        case BTN_PRIMARY: fg = C_TEXT; break;
        case BTN_DANGER: fg = C_ERR; break;
        default: fg = disabled ? C_TEXT_FAINT : C_TEXT; break;
    }
    ui_icon(t, icon, tx, y + (h - 20) / 2, 20, fg);
    gfx_text(t, F_BODY, tx + 26, y + (h - gfx_text_h(F_BODY)) / 2 + 1, fg, label);
}

/* ---------------------------------------------------------------- controls */

void ui_toggle(gfx_target *t, int x, int y, int w, int on, const char *label,
               const char *note, int focused)
{
    int track_w = 64, track_h = 34;
    int tx = x + w - track_w, ty = y + 8;
    if (focused) {
        gfx_rrect(t, x - 16, y - 4, w + 32, 76, R_MD, C_SEL);
        gfx_rect(t, x - 16, y - 4, 3, 76, C_ACCENT);
    }
    gfx_text(t, F_BODY, x, y + 6, focused ? C_TEXT : C_TEXT, label);
    if (note && note[0])
        gfx_text_clip(t, F_SMALL, x, y + 34, w - 190, C_TEXT_FAINT, note);

    gfx_rrect(t, tx, ty, track_w, track_h, track_h / 2, on ? C_ACCENT : C_SURFACE_4);
    if (focused) gfx_rrect_outline(t, tx - 2, ty - 2, track_w + 4, track_h + 4, track_h / 2 + 2, 2, C_ACCENT);
    gfx_circle(t, on ? tx + track_w - track_h / 2 : tx + track_h / 2, ty + track_h / 2, 12,
               on ? RGB(0x0A, 0x0D, 0x14) : C_TEXT_DIM);
    gfx_text(t, F_MICRO, tx - 34, ty + 10, on ? C_ACCENT : C_TEXT_FAINT, on ? "ON" : "OFF");
}

void ui_tri(gfx_target *t, int x, int y, int w, int value, const char *label,
            const char *note, int focused)
{
    static const char *opts[3] = {"AUTO", "ON", "OFF"};
    int seg_w = 62, seg_h = 32, total = seg_w * 3;
    int tx = x + w - total, ty = y + 6;
    int i;
    if (focused) {
        gfx_rrect(t, x - 16, y - 4, w + 32, 76, R_MD, C_SEL);
        gfx_rect(t, x - 16, y - 4, 3, 76, C_ACCENT);
    }
    gfx_text(t, F_BODY, x, y + 6, C_TEXT, label);
    if (note && note[0])
        gfx_text_clip(t, F_SMALL, x, y + 34, w - total - 24, C_TEXT_FAINT, note);

    gfx_rrect(t, tx, ty, total, seg_h, R_SM, C_SURFACE_3);
    for (i = 0; i < 3; i++) {
        int sx = tx + i * seg_w;
        int on = ((int)value == i);
        if (on) gfx_rrect(t, sx + 2, ty + 2, seg_w - 4, seg_h - 4, R_SM - 2, C_ACCENT_SOFT);
        gfx_text_center(t, F_MICRO, sx + seg_w / 2, ty + 10, on ? C_TEXT : C_TEXT_FAINT, opts[i]);
    }
    if (focused) gfx_rrect_outline(t, tx - 2, ty - 2, total + 4, seg_h + 4, R_SM + 2, 2, C_ACCENT);
}

void ui_slider(gfx_target *t, int x, int y, int w, int value, int min, int max,
               const char *label, const char *suffix, const char *note, int focused)
{
    int track_x = x, track_y = y + 52, track_w = w;
    int pct = max > min ? (value - min) * 100 / (max - min) : 0;
    int knob = track_x + track_w * pct / 100;

    if (focused) {
        gfx_rrect(t, x - 16, y - 4, w + 32, 92, R_MD, C_SEL);
        gfx_rect(t, x - 16, y - 4, 3, 92, C_ACCENT);
    }
    gfx_text(t, F_BODY, x, y, C_TEXT, label);
    if (note && note[0]) gfx_text(t, F_SMALL, x, y + 26, C_TEXT_FAINT, note);
    gfx_textf(t, F_BODYB, x + w - 80, y, focused ? C_ACCENT : C_TEXT, "%d%s", value, suffix);

    gfx_rrect(t, track_x, track_y, track_w, 8, 4, C_SURFACE_4);
    gfx_rrect(t, track_x, track_y, track_x + track_w * pct / 100 - track_x > 8 ? track_w * pct / 100 : 8,
              8, 4, C_ACCENT);
    gfx_circle(t, knob, track_y + 4, 11, RGB(0xF3, 0xF6, 0xFF));
    if (focused) {
        gfx_circle_outline(t, knob, track_y + 4, 15, 2, C_ACCENT);
        gfx_text(t, F_MICRO, x, track_y + 16, C_TEXT_FAINT, "\u2190 \u2192  ADJUST");
    }
}

void ui_progress(gfx_target *t, int x, int y, int w, int pct, uint32_t color)
{
    int fill;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    fill = w * pct / 100;
    gfx_rrect(t, x, y, w, 6, 3, C_SURFACE_4);
    if (fill > 0) gfx_rrect(t, x, y, fill < 6 ? 6 : fill, 6, 3, color);
}

void ui_spinner(gfx_target *t, int cx, int cy, int r, int phase, uint32_t color)
{
    int start = (phase * 6) % 360;
    gfx_circle_outline(t, cx, cy, r, 3, C_SURFACE_4);
    gfx_arc(t, cx, cy, r, start, start + 90, 3, color);
}

/* ---------------------------------------------------------------- overlays */

void ui_modal(gfx_target *t, const char *title, const char *body,
              const char *confirm_label, int focus_confirm)
{
    int w = 780, h = 340;
    int x = (LAY_W - w) / 2, y = (LAY_H - h) / 2;
    gfx_rect_a(t, 0, 0, LAY_W, LAY_H, RGB(0, 0, 0), 190);
    gfx_rrect(t, x, y, w, h, R_LG, C_SURFACE_2);
    gfx_rrect_outline(t, x, y, w, h, R_LG, 1, C_LINE_2);
    gfx_text(t, F_CARD, x + 36, y + 32, C_TEXT, title);
    gfx_text_wrap(t, F_BODY, x + 36, y + 82, w - 72, 4, C_TEXT_DIM, body);
    ui_button(t, x + w - 300, y + h - 84, 264, 56, confirm_label, BTN_PRIMARY, focus_confirm, 0);
    ui_button(t, x + w - 300 - 24 - 176, y + h - 84, 176, 56, "Cancel", BTN_NEUTRAL, !focus_confirm, 0);
}

void ui_toast(gfx_target *t, const char *text, ui_tone tone, int y)
{
    int tw = gfx_text_w(F_SMALL, text);
    int w = tw + 66;
    int x = (LAY_W - w) / 2;
    gfx_rrect_a(t, x - 2, y - 2, w + 4, 56, 30, ui_tone_color(tone), 40);
    gfx_rrect(t, x, y, w, 52, 26, C_SURFACE_4);
    gfx_rrect_outline(t, x, y, w, 52, 26, 1, ui_tone_color(tone));
    gfx_circle(t, x + 26, y + 26, 5, ui_tone_color(tone));
    gfx_text(t, F_SMALL, x + 42, y + 17, C_TEXT, text);
}

void ui_empty(gfx_target *t, int x, int y, int w, const char *line1, const char *line2)
{
    gfx_text_center(t, F_BODY, x + w / 2, y, C_TEXT_DIM, line1);
    if (line2 && line2[0]) gfx_text_center(t, F_SMALL, x + w / 2, y + 28, C_TEXT_FAINT, line2);
}
