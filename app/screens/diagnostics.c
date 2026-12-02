/*
 * app/screens/diagnostics.c - the log, the raw status and the paths.
 *
 * When something is wrong this is the screen that says why: the payload's own log
 * tail, every field of the status file with no interpretation, and the exact paths
 * the app reads and writes.
 */
#include "../src/app.h"

#include <stdio.h>
#include <string.h>

#include "theme.h"

void screen_diagnostics(app *a)
{
    xcp_model *m = &a->m;
    gfx_target *t = a->ui.t;
    char buf[128];
    int lw = 860, rw = CONTENT_W - lw - 20;
    int y = 160;

    ui_header(t, "Diagnostics", "The payload log, the raw heartbeat, and where everything lives.",
              m->hb.fresh ? "Heartbeat live" : "No heartbeat",
              m->hb.fresh ? TONE_OK : TONE_WARN);

    /* ---- log ---- */
    ui_card(t, CONTENT_X, y, lw, 560);
    gfx_text(t, F_BODYB, CONTENT_X + 24, y + 20, C_TEXT, "Payload log");
    gfx_text(t, F_SMALL, CONTENT_X + 24, y + 48, C_TEXT_FAINT, XCP_PATH_LOG);
    ui_divider(t, CONTENT_X + 24, y + 78, lw - 48);

    gfx_clip_push(t, CONTENT_X + 24, y + 92, lw - 48, 420);
    {
        /* Draw the tail line by line, oldest first, clipped to the panel. */
        const char *p = m->log_tail;
        int line = 0;
        while (p && *p && line < 20) {
            const char *nl = strchr(p, '\n');
            int len = nl ? (int)(nl - p) : (int)strlen(p);
            char tmp[160];
            if (len > (int)sizeof(tmp) - 1) len = (int)sizeof(tmp) - 1;
            memcpy(tmp, p, (size_t)len);
            tmp[len] = 0;
            gfx_text_clip(t, F_SMALL, CONTENT_X + 24, y + 92 + line * 21, lw - 48,
                          strstr(tmp, "error") || strstr(tmp, "failed") ? C_ERR : C_TEXT_DIM, tmp);
            line++;
            if (!nl) break;
            p = nl + 1;
        }
        if (line == 0)
            gfx_text(t, F_SMALL, CONTENT_X + 24, y + 92, C_TEXT_FAINT,
                     "The payload has not written anything yet.");
    }
    gfx_clip_pop(t);

    {
        int by = y + 480, bw = 220;
        if (ui_focusable(&a->ui, CONTENT_X + 24, by, bw, 52, ACT_DIAG_LOG, 0))
            gfx_rrect(t, CONTENT_X + 21, by - 3, bw + 6, 58, R_MD + 3, C_ACCENT);
        ui_button_icon(t, CONTENT_X + 24, by, bw, 52, ICON_REFRESH, "Reload log", BTN_NEUTRAL,
                       ui_is_focused(&a->ui, ACT_DIAG_LOG), 0);

        if (ui_focusable(&a->ui, CONTENT_X + 24 + bw + 16, by, bw, 52, ACT_DIAG_REFRESH, 0))
            gfx_rrect(t, CONTENT_X + 21 + bw + 16, by - 3, bw + 6, 58, R_MD + 3, C_ACCENT);
        ui_button_icon(t, CONTENT_X + 24 + bw + 16, by, bw, 52, ICON_PULSE, "Re-read status",
                       BTN_NEUTRAL, ui_is_focused(&a->ui, ACT_DIAG_REFRESH), 0);
    }

    gfx_text_wrap(t, F_SMALL, CONTENT_X + 24, y + 540 - 8, lw - 48, 1, C_TEXT_FAINT,
                  "Printed to klog as well, so it also lands in GoldHEN's own log.");

    /* ---- status ---- */
    ui_card(t, CONTENT_X + lw + 20, y, rw, 300);
    gfx_text(t, F_BODYB, CONTENT_X + lw + 44, y + 20, C_TEXT, "Status file");
    gfx_text(t, F_SMALL, CONTENT_X + lw + 44, y + 48, C_TEXT_FAINT, XCP_STATUS_PATH);
    ui_divider(t, CONTENT_X + lw + 44, y + 78, rw - 48);

    ui_value_row(t, CONTENT_X + lw + 44, y + 94, rw - 48, "Written",
                 m->hb.present ? "present" : "missing", TONE_NEUTRAL);
    snprintf(buf, sizeof(buf), "%d", m->hb.age_s);
    ui_value_row(t, CONTENT_X + lw + 44, y + 126, rw - 48, "Age (seconds)", buf, TONE_NEUTRAL);
    snprintf(buf, sizeof(buf), "%s", m->hb.config_rev[0] ? m->hb.config_rev : "\u2014");
    ui_value_row(t, CONTENT_X + lw + 44, y + 158, rw - 48, "Configuration revision", buf,
                 TONE_NEUTRAL);
    ui_value_row(t, CONTENT_X + lw + 44, y + 190, rw - 48, "Parser verdict",
                 m->hb.config_error[0] && strcmp(m->hb.config_error, "none") != 0
                     ? m->hb.config_error : "no error reported",
                 TONE_NEUTRAL);
    snprintf(buf, sizeof(buf), "%u s", m->hb.uptime_s);
    ui_value_row(t, CONTENT_X + lw + 44, y + 222, rw - 48, "Uptime", m->hb.fresh ? buf : "unknown",
                 TONE_NEUTRAL);
    snprintf(buf, sizeof(buf), "%u", m->hb.reports);
    ui_value_row(t, CONTENT_X + lw + 44, y + 254, rw - 48, "Reports", m->hb.fresh ? buf : "unknown",
                 TONE_NEUTRAL);

    /* ---- environment ---- */
    ui_card(t, CONTENT_X + lw + 20, y + 320, rw, 240);
    gfx_text(t, F_BODYB, CONTENT_X + lw + 44, y + 340, C_TEXT, "Environment");
    ui_divider(t, CONTENT_X + lw + 44, y + 370, rw - 48);
    ui_value_row(t, CONTENT_X + lw + 44, y + 388, rw - 48, "Companion", m->app_version, TONE_NEUTRAL);
    ui_value_row(t, CONTENT_X + lw + 44, y + 420, rw - 48, "Firmware",
                 m->hb.firmware[0] ? m->hb.firmware : "unknown", TONE_NEUTRAL);
    ui_value_row(t, CONTENT_X + lw + 44, y + 452, rw - 48, "Network",
                 plat_net_ready() ? "connected" : "no address", 
                 plat_net_ready() ? TONE_OK : TONE_WARN);
    ui_value_row(t, CONTENT_X + lw + 44, y + 484, rw - 48, "App log", XCP_PATH_APP_LOG,
                 TONE_NEUTRAL);

    ui_hints(t, "\u2715 SELECT    \u25cb BACK    OPTIONS LOG    L1/R1 SECTION",
             "Nothing here is interpreted");
}
