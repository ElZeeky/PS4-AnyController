/*
 * app/screens/settings.c - one file, edited in place, verified after saving.
 *
 * The editor is a copy. Nothing reaches /data until Save, and the badge above the
 * form is not decoration: it compares the revision of the bytes on disk with the
 * revision the running payload reports, so "applied" means the payload said so.
 */
#include "../src/app.h"

#include <stdio.h>
#include <string.h>

#include "theme.h"

enum {
    ROW_NOTIFICATIONS = 0,
    ROW_CAPTURE,
    ROW_IDLE,
    ROW_DEADZONE,
    ROW_TRIGGER,
    ROW_INV_LEFT,
    ROW_INV_RIGHT,
    ROW_SWAP_AB,
    ROW_SWAP_XY,
    ROW_MANBA,
    ROW_COUNT
};

static int dirty_count(app *a)
{
    const xcp_settings *e = &a->edit, *s = &a->m.cfg.saved;
    int n = 0;
    n += e->notifications != s->notifications;
    n += e->capture_reports != s->capture_reports;
    n += e->idle_poll_ms != s->idle_poll_ms;
    n += e->stick_deadzone != s->stick_deadzone;
    n += e->trigger_threshold != s->trigger_threshold;
    n += e->invert_left_y != s->invert_left_y;
    n += e->invert_right_y != s->invert_right_y;
    n += e->swap_ab != s->swap_ab;
    n += e->swap_xy != s->swap_xy;
    n += e->manba_mode != s->manba_mode;
    return n;
}

void settings_handle_row(app *a, int index)
{
    xcp_settings *e = &a->edit;
    switch (index) {
        case ROW_NOTIFICATIONS: e->notifications = !e->notifications; break;
        case ROW_CAPTURE: e->capture_reports = (uint16_t)(e->capture_reports >= 2000 ? 0 : e->capture_reports + 100); break;
        case ROW_IDLE: e->idle_poll_ms = (uint8_t)(e->idle_poll_ms >= 100 ? 4 : e->idle_poll_ms + 4); break;
        case ROW_DEADZONE: e->stick_deadzone = (uint8_t)(e->stick_deadzone >= 127 ? 0 : e->stick_deadzone + 5); break;
        case ROW_TRIGGER: e->trigger_threshold = (uint8_t)(e->trigger_threshold >= 255 ? 0 : e->trigger_threshold + 10); break;
        case ROW_INV_LEFT: e->invert_left_y = (uint8_t)((e->invert_left_y + 1) % 3); break;
        case ROW_INV_RIGHT: e->invert_right_y = (uint8_t)((e->invert_right_y + 1) % 3); break;
        case ROW_SWAP_AB: e->swap_ab = !e->swap_ab; break;
        case ROW_SWAP_XY: e->swap_xy = !e->swap_xy; break;
        case ROW_MANBA: e->manba_mode = (uint8_t)((e->manba_mode + 1) % 3); break;
        default: return;
    }
    a->dirty = 1;
}

void settings_handle_adjust(app *a, int delta)
{
    int index = a->ui.focus_id - ACT_SET_FIRST;
    xcp_settings *e = &a->edit;
    int step = delta; /* -1 or +1 */

    switch (index) {
        case ROW_CAPTURE:
            e->capture_reports = (uint16_t)((int)e->capture_reports + step * 20 < 0 ? 0
                                   : (int)e->capture_reports + step * 20 > 2000 ? 2000
                                   : (int)e->capture_reports + step * 20);
            break;
        case ROW_IDLE:
            e->idle_poll_ms = (uint8_t)((int)e->idle_poll_ms + step * 2 < 4 ? 4
                              : (int)e->idle_poll_ms + step * 2 > 100 ? 100
                              : (int)e->idle_poll_ms + step * 2);
            break;
        case ROW_DEADZONE:
            e->stick_deadzone = (uint8_t)((int)e->stick_deadzone + step < 0 ? 0
                              : (int)e->stick_deadzone + step > 127 ? 127
                              : (int)e->stick_deadzone + step);
            break;
        case ROW_TRIGGER:
            e->trigger_threshold = (uint8_t)((int)e->trigger_threshold + step * 2 < 0 ? 0
                                 : (int)e->trigger_threshold + step * 2 > 255 ? 255
                                 : (int)e->trigger_threshold + step * 2);
            break;
        case ROW_INV_LEFT:
            e->invert_left_y = (uint8_t)((e->invert_left_y + (step > 0 ? 1 : 2)) % 3);
            break;
        case ROW_INV_RIGHT:
            e->invert_right_y = (uint8_t)((e->invert_right_y + (step > 0 ? 1 : 2)) % 3);
            break;
        case ROW_MANBA:
            e->manba_mode = (uint8_t)((e->manba_mode + (step > 0 ? 1 : 2)) % 3);
            break;
        case ROW_NOTIFICATIONS: e->notifications = !e->notifications; break;
        case ROW_SWAP_AB: e->swap_ab = !e->swap_ab; break;
        case ROW_SWAP_XY: e->swap_xy = !e->swap_xy; break;
        default: return;
    }
    a->dirty = 1;
}

/* Draws one row and registers it. Sliders and three-state rows lock left/right. */
static void row_toggle(app *a, int index, int x, int y, int w, const char *label,
                       const char *note, int value)
{
    int id = ACT_SET_FIRST + index;
    int focused = ui_focusable(&a->ui, x, y, w, 76, id, 0);
    ui_toggle(a->ui.t, x, y, w, value, label, note, focused);
}

static void row_slider(app *a, int index, int x, int y, int w, const char *label,
                       const char *note, int value, int min, int max, const char *suffix)
{
    int id = ACT_SET_FIRST + index;
    int focused = ui_focusable(&a->ui, x, y, w, 84, id, 0);
    if (focused) a->ui.nav_lock_x = 1;
    ui_slider(a->ui.t, x, y, w, value, min, max, label, suffix, note, focused);
}

static void row_tri(app *a, int index, int x, int y, int w, const char *label,
                    const char *note, int value)
{
    int id = ACT_SET_FIRST + index;
    int focused = ui_focusable(&a->ui, x, y, w, 76, id, 0);
    if (focused) a->ui.nav_lock_x = 1;
    ui_tri(a->ui.t, x, y, w, value, label, note, focused);
}

void screen_settings(app *a)
{
    xcp_model *m = &a->m;
    gfx_target *t = a->ui.t;
    char badge[48], buf[96];
    int y = 152;
    int dirty = dirty_count(a);

    snprintf(badge, sizeof(badge), "%s",
             m->cfg.pending ? "Saved, not yet confirmed"
             : (!m->cfg.exists ? "Not created" : (m->hb.fresh ? "In effect" : "Saved")));

    ui_header(t, "Settings", "One configuration file, read by the payload itself.",
              badge, m->cfg.pending ? TONE_WARN : (m->cfg.exists ? TONE_OK : TONE_NEUTRAL));

    /* ---- file state ---- */
    ui_card(t, CONTENT_X, y, CONTENT_W, 132);
    gfx_text(t, F_BODYB, CONTENT_X + 24, y + 18, C_TEXT, XCP_SETTINGS_PATH);
    gfx_text(t, F_SMALL, CONTENT_X + 24, y + 46, C_TEXT_FAINT,
             m->cfg.exists ? "The payload re-reads this file every 2 seconds."
                           : "The payload writes the documented defaults on its first run.");

    snprintf(buf, sizeof(buf), "%s", m->cfg.rev[0] ? m->cfg.rev : "\u2014");
    ui_value_row(t, CONTENT_X + 24, y + 86, 300, "File revision", buf, TONE_NEUTRAL);
    snprintf(buf, sizeof(buf), "%s",
             m->hb.fresh && m->hb.config_rev[0] ? m->hb.config_rev : "payload not running");
    ui_value_row(t, CONTENT_X + 24, y + 108, 300, "Payload read", buf, TONE_NEUTRAL);

    if (m->cfg.pending) {
        ui_badge(t, CONTENT_X + 760, y + 20, "WAITING FOR THE PAYLOAD", TONE_WARN);
        gfx_text(t, F_SMALL, CONTENT_X + 760, y + 54, C_TEXT_DIM,
                 "The file on disk and the revision the payload reports differ.");
        gfx_text(t, F_SMALL, CONTENT_X + 760, y + 78, C_TEXT_FAINT,
                 "If the payload is stopped, start it and it will pick this up.");
    } else if (m->cfg.error[0]) {
        ui_badge(t, CONTENT_X + 760, y + 20, "INVALID FILE", TONE_ERR);
        gfx_text_clip(t, F_SMALL, CONTENT_X + 760, y + 54, CONTENT_W - 800, C_TEXT_DIM,
                      m->cfg.error);
    } else if (m->cfg.exists) {
        ui_badge(t, CONTENT_X + 760, y + 20, "REVISION MATCHES", TONE_OK);
        gfx_text(t, F_SMALL, CONTENT_X + 760, y + 54, C_TEXT_DIM,
                 "The payload parsed exactly the bytes saved here.");
    }

    if (dirty) {
        snprintf(buf, sizeof(buf), "%d UNSAVED CHANGE%s", dirty, dirty == 1 ? "" : "S");
        ui_badge(t, CONTENT_X + CONTENT_W - 260, y + 20, buf, TONE_ACCENT);
    }

    y = 306;

    /* Three columns: general behaviour, raw input, and axes/layout. */
    {
        int cw = (CONTENT_W - 40) / 3;
        int ax = CONTENT_X;
        int bx = CONTENT_X + cw + 20;
        int cx = CONTENT_X + (cw + 20) * 2;

        /* ---- general ---- */
        ui_card(t, ax, y, cw, 356);
        gfx_text(t, F_CARD, ax + 24, y + 18, C_TEXT, "General");
        gfx_text(t, F_SMALL, ax + 24, y + 52, C_TEXT_FAINT,
                 "Around the virtual pad, not inside it.");
        ui_divider(t, ax + 24, y + 82, cw - 48);
        row_toggle(a, ROW_NOTIFICATIONS, ax + 24, y + 96, cw - 48, "Notifications",
                   "Shown when the pad appears, is lost, or settings arrive.", a->edit.notifications);
        ui_divider(t, ax + 24, y + 176, cw - 48);
        row_slider(a, ROW_CAPTURE, ax + 24, y + 188, cw - 48, "Capture length",
                   "Reports kept for the PC inspector. 0 disables capture.",
                   a->edit.capture_reports, 0, 2000, "");
        row_slider(a, ROW_IDLE, ax + 24, y + 272, cw - 48, "Idle poll interval",
                   "How often to look for input while the pad is quiet.",
                   a->edit.idle_poll_ms, 4, 100, " ms");

        /* ---- input ---- */
        ui_card(t, bx, y, cw, 356);
        gfx_text(t, F_CARD, bx + 24, y + 18, C_TEXT, "Input");
        gfx_text(t, F_SMALL, bx + 24, y + 52, C_TEXT_FAINT,
                 "Raw reports become sticks and triggers.");
        ui_divider(t, bx + 24, y + 82, cw - 48);
        row_slider(a, ROW_DEADZONE, bx + 24, y + 94, cw - 48, "Stick deadzone",
                   "Travel below this is ignored, so worn sticks stop drifting.",
                   a->edit.stick_deadzone, 0, 127, "");
        row_slider(a, ROW_TRIGGER, bx + 24, y + 188, cw - 48, "Trigger threshold",
                   "How far a trigger travels before it reads as pressed.",
                   a->edit.trigger_threshold, 0, 255, "");
        row_tri(a, ROW_MANBA, bx + 24, y + 282, cw - 48, "Manba workaround",
                "Force the post-hub fix when a pad's report rate collapses.",
                a->edit.manba_mode);

        /* ---- axes and layout ---- */
        ui_card(t, cx, y, cw, 420);
        gfx_text(t, F_CARD, cx + 24, y + 18, C_TEXT, "Axes and layout");
        gfx_text(t, F_SMALL, cx + 24, y + 52, C_TEXT_FAINT,
                 "Auto keeps each family's own convention.");
        ui_divider(t, cx + 24, y + 82, cw - 48);
        row_tri(a, ROW_INV_LEFT, cx + 24, y + 94, cw - 48, "Invert left Y",
                "Xbox pads invert Y; a DualSense does not.", a->edit.invert_left_y);
        row_tri(a, ROW_INV_RIGHT, cx + 24, y + 178, cw - 48, "Invert right Y",
                "The same rule for the right stick.", a->edit.invert_right_y);
        ui_divider(t, cx + 24, y + 258, cw - 48);
        row_toggle(a, ROW_SWAP_AB, cx + 24, y + 268, cw - 48, "Swap A / B",
                   "For pads whose face buttons sit in Nintendo order.", a->edit.swap_ab);
        row_toggle(a, ROW_SWAP_XY, cx + 24, y + 340, cw - 48, "Swap X / Y",
                   "The same swap for the other pair.", a->edit.swap_xy);
    }

    /* ---- explanation strip ---- */
    {
        int ey = 748;
        ui_card(t, CONTENT_X, ey, CONTENT_W, 104);
        ui_icon(t, ICON_INFO, CONTENT_X + 24, ey + 40, 22, C_INFO);
        gfx_text(t, F_SMALL, CONTENT_X + 58, ey + 20, C_TEXT_DIM,
                 "AUTO is not the same as OFF. It means \"whatever this controller family needs\", "
                 "so a DualSense is never given the Xbox inversion by accident.");
        gfx_text(t, F_SMALL, CONTENT_X + 58, ey + 46, C_TEXT_FAINT,
                 "Every value here is validated by the payload. A rejected file is named in the "
                 "payload log and the last good settings stay in effect.");
        gfx_text(t, F_MICRO, CONTENT_X + 58, ey + 74, C_TEXT_FAINT,
                 "FILE: /data/AnyController.ini    SCHEMA 1");
    }

    /* ---- save bar ---- */
    {
        int by = 872, bh = 96;
        ui_card(t, CONTENT_X, by, CONTENT_W, bh);
        if (dirty) {
            snprintf(buf, sizeof(buf), "%d change%s not on the console yet", dirty,
                     dirty == 1 ? "" : "s");
            gfx_text(t, F_BODY, CONTENT_X + 24, by + 34, C_TEXT, buf);
        } else {
            gfx_text(t, F_BODY, CONTENT_X + 24, by + 34, C_TEXT_DIM,
                     "The editor matches the file on disk.");
        }
        gfx_text(t, F_SMALL, CONTENT_X + 24, by + 62, C_TEXT_FAINT,
                 "Saving applies without a restart: the payload re-reads the file every 2 s.");

        {
            int bw = 190, bx = CONTENT_X + CONTENT_W - 24 - bw;
            if (ui_focusable(&a->ui, bx, by + 22, bw, 52, ACT_SET_SAVE, !dirty))
                gfx_rrect(t, bx - 3, by + 19, bw + 6, 58, R_MD + 3, C_ACCENT);
            ui_button(t, bx, by + 22, bw, 52, "Save to console", BTN_PRIMARY,
                      ui_is_focused(&a->ui, ACT_SET_SAVE), !dirty);

            bx -= bw + 16;
            if (ui_focusable(&a->ui, bx, by + 22, bw, 52, ACT_SET_DISCARD, !dirty))
                gfx_rrect(t, bx - 3, by + 19, bw + 6, 58, R_MD + 3, C_ACCENT);
            ui_button(t, bx, by + 22, bw, 52, "Discard changes", BTN_NEUTRAL,
                      ui_is_focused(&a->ui, ACT_SET_DISCARD), !dirty);

            bw = 210;
            bx -= bw + 16;
            if (ui_focusable(&a->ui, bx, by + 22, bw, 52, ACT_SET_RESET, 0))
                gfx_rrect(t, bx - 3, by + 19, bw + 6, 58, R_MD + 3, C_ACCENT);
            ui_button(t, bx, by + 22, bw, 52, "Reset to defaults", BTN_NEUTRAL,
                      ui_is_focused(&a->ui, ACT_SET_RESET), 0);
        }
    }

    ui_hints(t, "\u2715 CHANGE    \u2190/\u2192 ADJUST    \u25cb BACK    L1/R1 SECTION",
             dirty ? "Unsaved changes" : "Everything saved");
}
