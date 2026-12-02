/*
 * app/screens/controllers.c - what the payload opened, and a real input tester.
 *
 * Two different truths are kept apart on purpose. The left panel is the console's
 * own pad read - the same one driving this menu - so it is live and exact. The
 * right panel is what the *payload* reports in its heartbeat: the controller it
 * captured, whether the virtual pad came up, how many reports it decoded. They
 * can legitimately differ (the payload may own an Xbox pad while a DualSense is
 * driving the UI), and pretending otherwise would be a lie on screen.
 */
#include "../src/app.h"

#include <stdio.h>
#include <string.h>

#include "theme.h"

static void stick_view(gfx_target *t, int x, int y, int size, int lx, int ly,
                       const char *label, int pressed)
{
    int cx = x + size / 2, cy = y + size / 2, r = size / 2;
    int dot_x = cx + lx * (r - 14) / 128;
    int dot_y = cy + ly * (r - 14) / 128;

    gfx_rrect(t, x, y, size, size, R_MD, C_BG_DEEP);
    gfx_rrect_outline(t, x, y, size, size, R_MD, 1, pressed ? C_ACCENT : C_LINE_2);
    gfx_rect(t, cx - 1, y + 10, 1, size - 20, C_LINE);
    gfx_rect(t, x + 10, cy - 1, size - 20, 1, C_LINE);
    gfx_circle(t, cx, cy, 3, C_LINE_3);
    gfx_circle(t, dot_x, dot_y, 9, C_ACCENT);
    gfx_circle_outline(t, dot_x, dot_y, 13, 2, C_ACCENT_DEEP);
    gfx_text_center(t, F_MICRO, cx, y + size + 8, C_TEXT_FAINT, label);
}

static void pad_button(gfx_target *t, int x, int y, int w, const char *label, int down)
{
    gfx_rrect(t, x, y, w, 34, R_SM, down ? C_ACCENT_SOFT : C_SURFACE_2);
    gfx_rrect_outline(t, x, y, w, 34, R_SM, 1, down ? C_ACCENT : C_LINE);
    gfx_text_center(t, F_MICRO, x + w / 2, y + 10, down ? C_TEXT : C_TEXT_FAINT, label);
}

void screen_controllers(app *a)
{
    xcp_model *m = &a->m;
    gfx_target *t = a->ui.t;
    char badge[40], buf[96];
    int lw = 700, rw = CONTENT_W - lw - 20;
    int y = 160;

    if (m->hb.fresh && m->hb.controller[0] && strcmp(m->hb.controller, "none") != 0)
        snprintf(badge, sizeof(badge), "%s", m->hb.controller);
    else
        snprintf(badge, sizeof(badge), "Not reported");

    ui_header(t, "Controllers", "Live input from the pad in your hands, and what the payload sees.",
              badge, m->hb.fresh ? TONE_OK : TONE_NEUTRAL);

    /* ---- live tester ---- */
    ui_card(t, CONTENT_X, y, lw, 470);
    gfx_text(t, F_BODYB, CONTENT_X + 24, y + 20, C_TEXT, "Live input");
    gfx_text(t, F_SMALL, CONTENT_X + 24, y + 48, C_TEXT_FAINT,
             a->pad.connected ? "Read from the console's pad service, updated every frame."
                              : "No pad is connected to this user.");

    if (a->pad.connected) {
        stick_view(t, CONTENT_X + 40, y + 92, 170, a->pad.lx, a->pad.ly, "LEFT STICK", 0);
        stick_view(t, CONTENT_X + 240, y + 92, 170, a->pad.rx, a->pad.ry, "RIGHT STICK",
                   (a->pad.buttons & PAD_R3) != 0);

        {
            int bx = CONTENT_X + 460, by = y + 96, bw = 96, gap = 8;
            pad_button(t, bx + bw + gap, by, bw, "UP", (a->pad.buttons & PAD_UP) != 0);
            pad_button(t, bx, by + 42, bw, "LEFT", (a->pad.buttons & PAD_LEFT) != 0);
            pad_button(t, bx + bw + gap, by + 42, bw, "DOWN", (a->pad.buttons & PAD_DOWN) != 0);
            pad_button(t, bx + (bw + gap) * 2, by + 42, bw, "RIGHT",
                       (a->pad.buttons & PAD_RIGHT) != 0);

            pad_button(t, CONTENT_X + 40, y + 300, 110, "CROSS",
                       (a->pad.buttons & PAD_CROSS) != 0);
            pad_button(t, CONTENT_X + 158, y + 300, 110, "CIRCLE",
                       (a->pad.buttons & PAD_CIRCLE) != 0);
            pad_button(t, CONTENT_X + 276, y + 300, 110, "SQUARE",
                       (a->pad.buttons & PAD_SQUARE) != 0);
            pad_button(t, CONTENT_X + 394, y + 300, 110, "TRIANGLE",
                       (a->pad.buttons & PAD_TRIANGLE) != 0);

            pad_button(t, CONTENT_X + 40, y + 344, 110, "L1", (a->pad.buttons & PAD_L1) != 0);
            pad_button(t, CONTENT_X + 158, y + 344, 110, "R1", (a->pad.buttons & PAD_R1) != 0);
            pad_button(t, CONTENT_X + 276, y + 344, 110, "L2", (a->pad.buttons & PAD_L2) != 0);
            pad_button(t, CONTENT_X + 394, y + 344, 110, "R2", (a->pad.buttons & PAD_R2) != 0);
            pad_button(t, CONTENT_X + 512, y + 344, 130, "OPTIONS",
                       (a->pad.buttons & PAD_OPTIONS) != 0);
        }

        gfx_textf(t, F_MICRO, CONTENT_X + 40, y + 404, C_TEXT_FAINT,
                  "LEFT %d, %d    RIGHT %d, %d", a->pad.lx, a->pad.ly, a->pad.rx, a->pad.ry);
        gfx_text(t, F_SMALL, CONTENT_X + 40, y + 424, C_TEXT_FAINT,
                 "Buttons light up as you hold them. This panel never leaves the pad with the app.");
    } else {
        ui_empty(t, CONTENT_X + 40, y + 200, lw - 80, "The pad service has no device for this user.",
                 "Reconnect the controller and press the PS button.");
    }

    /* ---- payload's view ---- */
    ui_card(t, CONTENT_X + lw + 20, y, rw, 470);
    gfx_text(t, F_BODYB, CONTENT_X + lw + 44, y + 20, C_TEXT, "Payload view");
    gfx_text(t, F_SMALL, CONTENT_X + lw + 44, y + 48, C_TEXT_FAINT,
             m->hb.fresh ? "From the heartbeat the payload writes." : "The payload is not running.");
    ui_divider(t, CONTENT_X + lw + 44, y + 78, rw - 48);

    snprintf(buf, sizeof(buf), "%s", m->hb.fresh && m->hb.controller[0] ? m->hb.controller : "unknown");
    ui_value_row(t, CONTENT_X + lw + 44, y + 96, rw - 48, "Captured", buf,
                 m->hb.fresh ? TONE_NEUTRAL : TONE_NEUTRAL);
    snprintf(buf, sizeof(buf), "%s", m->hb.fresh && m->hb.ids[0] ? m->hb.ids : "unknown");
    ui_value_row(t, CONTENT_X + lw + 44, y + 132, rw - 48, "Vendor:product", buf, TONE_NEUTRAL);
    snprintf(buf, sizeof(buf), "%s", m->hb.fresh && m->hb.pad[0] ? m->hb.pad : "unknown");
    ui_value_row(t, CONTENT_X + lw + 44, y + 168, rw - 48, "Virtual pad", buf,
                 m->hb.fresh && strcmp(m->hb.pad, "ready") == 0 ? TONE_OK : TONE_NEUTRAL);
    snprintf(buf, sizeof(buf), "%s", m->hb.fresh ? m->hb.firmware : "unknown");
    ui_value_row(t, CONTENT_X + lw + 44, y + 204, rw - 48, "Firmware", buf, TONE_NEUTRAL);
    snprintf(buf, sizeof(buf), "%s", m->hb.fresh ? m->hb.config_state : "unknown");
    ui_value_row(t, CONTENT_X + lw + 44, y + 240, rw - 48, "Config state", buf, TONE_NEUTRAL);

    ui_divider(t, CONTENT_X + lw + 44, y + 276, rw - 48);
    gfx_text_tracked(t, F_MICRO, CONTENT_X + lw + 44, y + 292, 1, C_TEXT_FAINT,
                     "INPUT SETTINGS IN EFFECT");
    snprintf(buf, sizeof(buf), "%d / 127", (int)m->cfg.s.stick_deadzone);
    ui_value_row(t, CONTENT_X + lw + 44, y + 320, rw - 48, "Deadzone", buf, TONE_NEUTRAL);
    snprintf(buf, sizeof(buf), "%d / 255", (int)m->cfg.s.trigger_threshold);
    ui_value_row(t, CONTENT_X + lw + 44, y + 352, rw - 48, "Trigger threshold", buf, TONE_NEUTRAL);
    {
        static const char *tri[3] = {"auto", "on", "off"};
        snprintf(buf, sizeof(buf), "%s", tri[m->cfg.s.invert_left_y < 3 ? m->cfg.s.invert_left_y : 0]);
        ui_value_row(t, CONTENT_X + lw + 44, y + 384, rw - 48, "Invert left Y", buf, TONE_NEUTRAL);
        snprintf(buf, sizeof(buf), "%s", tri[m->cfg.s.invert_right_y < 3 ? m->cfg.s.invert_right_y : 0]);
        ui_value_row(t, CONTENT_X + lw + 44, y + 412, rw - 48, "Invert right Y", buf, TONE_NEUTRAL);
    }

    /* ---- actions ---- */
    {
        int bx = CONTENT_X, by = y + 494, bw = 300;
        if (ui_focusable(&a->ui, bx, by, bw, 56, ACT_CTRL_CONFIG, 0))
            gfx_rrect(t, bx - 3, by - 3, bw + 6, 62, R_MD + 3, C_ACCENT);
        ui_button_icon(t, bx, by, bw, 56, ICON_GEAR, "Edit input settings", BTN_PRIMARY,
                       ui_is_focused(&a->ui, ACT_CTRL_CONFIG), 0);

        bx += bw + 20;
        if (ui_focusable(&a->ui, bx, by, bw, 56, ACT_CTRL_REFRESH, 0))
            gfx_rrect(t, bx - 3, by - 3, bw + 6, 62, R_MD + 3, C_ACCENT);
        ui_button_icon(t, bx, by, bw, 56, ICON_REFRESH, "Refresh", BTN_NEUTRAL,
                       ui_is_focused(&a->ui, ACT_CTRL_REFRESH), 0);

        gfx_text(t, F_SMALL, CONTENT_X + bw * 2 + 40, by + 14, C_TEXT_FAINT,
                 "Remapping and rumble are not part of this payload: it creates an input-only pad.");
    }

    ui_hints(t, "\u2715 SELECT    \u25cb BACK    L1/R1 SECTION    \u2190/\u2192 as in game",
             "Live values update every frame");
}
