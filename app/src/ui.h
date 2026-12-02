/*
 * app/src/ui.h - focus model, widgets, icons.
 *
 * The focus model is deliberately geometric rather than a declared grid: every
 * focusable thing registers its rectangle while it draws, and a direction press
 * picks the nearest rectangle on that side. Screens therefore need no navigation
 * tables, columns and rows can change with the data, and a control that appears
 * only sometimes (a rollback button, an update banner) joins the focus order by
 * existing. Focus is tracked by id, not index, so it survives rows appearing or
 * disappearing above it.
 *
 * Input map: d-pad / left stick move, cross activates, circle goes back,
 * L1 and R1 change section, options opens the log.
 */
#ifndef XCP_UI_H
#define XCP_UI_H

#include <stdint.h>

#include "gfx.h"
#include "platform.h"

#define UI_MAX_HITS 128

/* Chrome ids; content ids start at 100 so screens never collide with the rail. */
#define UI_ID_SECTION_BASE 10

typedef struct {
    int x, y, w, h;
    int id;
    int disabled;
} ui_hit;

typedef struct {
    gfx_target *t;
    ui_hit hits[UI_MAX_HITS];
    int n;
    int focus_id;
    int first_id;
    int found;
    int activated;      /* id activated this frame, or -1 */
    int back;
    int section_prev;
    int section_next;
    int any_press;
    int adjust;         /* -1 / +1 when the focused control eats left/right */
    int nav_lock_x;     /* set by sliders and segmented controls */
    double held_since;
    int hold_dir;
} ui_ctx;

typedef enum { BTN_PRIMARY, BTN_NEUTRAL, BTN_GHOST, BTN_DANGER } btn_kind;

typedef enum {
    ICON_HOME, ICON_PAD, ICON_GEAR, ICON_BOX, ICON_DOWNLOAD, ICON_REFRESH,
    ICON_PULSE, ICON_INFO, ICON_CHECK, ICON_WARN, ICON_X, ICON_PLAY,
    ICON_SAVE, ICON_COUNT
} ui_icon_id;

typedef enum { TONE_NEUTRAL, TONE_OK, TONE_WARN, TONE_ERR, TONE_INFO, TONE_ACCENT } ui_tone;

void ui_begin(ui_ctx *u, gfx_target *t);
void ui_end(ui_ctx *u, const pad_state *pad);

int  ui_focusable(ui_ctx *u, int x, int y, int w, int h, int id, int disabled);
void ui_focus_id(ui_ctx *u, int id);
int  ui_focused_id(const ui_ctx *u);
int  ui_is_focused(const ui_ctx *u, int id);
int  ui_hit_at(ui_ctx *u, int *out_x, int *out_y, int *out_w, int *out_h);

/* Chrome */
void ui_brand_logo(gfx_target *t, int x, int y, int w, int h);
void ui_sidebar(ui_ctx *u, int active_section, const char *const *labels, int count);
void ui_sidebar_footer(gfx_target *t, const char *label, const char *detail, ui_tone tone);
void ui_header(gfx_target *t, const char *title, const char *subtitle,
               const char *badge, ui_tone badge_tone);
void ui_hints(gfx_target *t, const char *left_hint, const char *right_hint);

/* Surfaces and structure */
void ui_card(gfx_target *t, int x, int y, int w, int h);
void ui_card_tone(gfx_target *t, int x, int y, int w, int h, uint32_t edge);
void ui_divider(gfx_target *t, int x, int y, int w);
void ui_icon(gfx_target *t, ui_icon_id id, int x, int y, int size, uint32_t color);
int  ui_badge(gfx_target *t, int x, int y, const char *text, ui_tone tone);
void ui_badge_centered(gfx_target *t, int cx, int y, const char *text, ui_tone tone);
void ui_value_row(gfx_target *t, int x, int y, int w, const char *label,
                  const char *value, ui_tone tone);
void ui_button(gfx_target *t, int x, int y, int w, int h, const char *label,
               btn_kind kind, int focused, int disabled);
void ui_button_icon(gfx_target *t, int x, int y, int w, int h, ui_icon_id icon,
                    const char *label, btn_kind kind, int focused, int disabled);
void ui_toggle(gfx_target *t, int x, int y, int w, int on, const char *label,
               const char *note, int focused);
void ui_tri(gfx_target *t, int x, int y, int w, int value, const char *label,
            const char *note, int focused);
void ui_slider(gfx_target *t, int x, int y, int w, int value, int min, int max,
               const char *label, const char *suffix, const char *note, int focused);
void ui_progress(gfx_target *t, int x, int y, int w, int pct, uint32_t color);
void ui_spinner(gfx_target *t, int cx, int cy, int r, int phase, uint32_t color);

/* Overlays */
void ui_modal(gfx_target *t, const char *title, const char *body,
              const char *confirm_label, int focus_confirm);
void ui_toast(gfx_target *t, const char *text, ui_tone tone, int y);
void ui_empty(gfx_target *t, int x, int y, int w, const char *line1, const char *line2);

uint32_t ui_tone_color(ui_tone tone);
uint32_t ui_tone_bg(ui_tone tone);
const char *ui_tone_name(ui_tone tone);

#endif
