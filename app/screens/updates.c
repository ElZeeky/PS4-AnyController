/*
 * app/screens/updates.c - two separate things, never merged into one "update".
 *
 * The payload and this companion are released independently, so they get their own
 * cards, their own versions and their own wording. A check happens only when asked
 * for: the app starts immediately and never waits on a network it may not have.
 */
#include "../src/app.h"

#include <stdio.h>
#include <string.h>

#include "theme.h"
#include "../src/version.h"

void screen_updates(app *a)
{
    xcp_model *m = &a->m;
    gfx_target *t = a->ui.t;
    char badge[40], buf[128];
    int cw = (CONTENT_W - 20) / 2;
    int y = 160;

    if (!m->upd.checked) snprintf(badge, sizeof(badge), "Not checked yet");
    else if (m->upd.net_error) snprintf(badge, sizeof(badge), "Offline");
    else if (m->upd.available) snprintf(badge, sizeof(badge), "Update available");
    else snprintf(badge, sizeof(badge), "Up to date");

    ui_header(t, "Updates", "Payload and companion are versioned separately and checked on demand.",
              badge, !m->upd.checked ? TONE_NEUTRAL
                     : (m->upd.net_error ? TONE_WARN : (m->upd.available ? TONE_WARN : TONE_OK)));

    /* ---- payload ---- */
    ui_card_tone(t, CONTENT_X, y, cw, 470, C_ACCENT_DEEP);
    gfx_text(t, F_CARD, CONTENT_X + 24, y + 22, C_TEXT, "Payload");
    gfx_text(t, F_SMALL, CONTENT_X + 24, y + 56, C_TEXT_FAINT,
             "The ELF GoldHEN loads. Installed by this app from a verified download.");

    ui_value_row(t, CONTENT_X + 24, y + 92, cw - 48, "Installed", m->payload.version, TONE_NEUTRAL);
    ui_value_row(t, CONTENT_X + 24, y + 128, cw - 48, "Latest release",
                 m->upd.checked && m->upd.latest[0] ? m->upd.latest : "not checked",
                 TONE_NEUTRAL);
    ui_value_row(t, CONTENT_X + 24, y + 164, cw - 48, "Published",
                 m->upd.published[0] ? m->upd.published : "\u2014", TONE_NEUTRAL);
    ui_value_row(t, CONTENT_X + 24, y + 200, cw - 48, "Download",
                 m->upd.url[0] ? "ELF asset found in that release" : "no payload asset found",
                 TONE_NEUTRAL);

    if (m->upd.net_error) {
        gfx_text_wrap(t, F_SMALL, CONTENT_X + 24, y + 240, cw - 48, 3, C_WARN, m->upd.error);
    } else if (m->upd.checked && m->upd.notes[0]) {
        gfx_text_tracked(t, F_MICRO, CONTENT_X + 24, y + 236, 1, C_TEXT_FAINT, "RELEASE NOTES");
        gfx_text_wrap(t, F_SMALL, CONTENT_X + 24, y + 258, cw - 48, 6, C_TEXT_DIM, m->upd.notes);
    } else if (!m->upd.checked) {
        gfx_text_wrap(t, F_SMALL, CONTENT_X + 24, y + 240, cw - 48, 3, C_TEXT_FAINT,
                      "Nothing has been asked of the network yet. Checking queries the official "
                      "GitHub releases feed for this repository.");
    }

    {
        int by = y + 388, bw = 210, bx = CONTENT_X + 24;
        if (ui_focusable(&a->ui, bx, by, bw, 56, ACT_UPD_CHECK, 0))
            gfx_rrect(t, bx - 3, by - 3, bw + 6, 62, R_MD + 3, C_ACCENT);
        ui_button_icon(t, bx, by, bw, 56, ICON_REFRESH, "Check now", BTN_NEUTRAL,
                       ui_is_focused(&a->ui, ACT_UPD_CHECK), 0);

        bx += bw + 16;
        bw = 250;
        if (ui_focusable(&a->ui, bx, by, bw, 56, ACT_UPD_INSTALL,
                         !(m->upd.available && m->upd.url[0])))
            gfx_rrect(t, bx - 3, by - 3, bw + 6, 62, R_MD + 3, C_ACCENT);
        ui_button_icon(t, bx, by, bw, 56, ICON_DOWNLOAD, "Download and install", BTN_PRIMARY,
                       ui_is_focused(&a->ui, ACT_UPD_INSTALL),
                       !(m->upd.available && m->upd.url[0]));
    }

    /* ---- companion ---- */
    ui_card(t, CONTENT_X + cw + 20, y, cw, 470);
    gfx_text(t, F_CARD, CONTENT_X + cw + 44, y + 22, C_TEXT, "Companion app");
    gfx_text(t, F_SMALL, CONTENT_X + cw + 44, y + 56, C_TEXT_FAINT,
             "This application. Updated by installing a newer .pkg from the release page.");

    ui_value_row(t, CONTENT_X + cw + 44, y + 92, cw - 48, "This build", m->app_version, TONE_NEUTRAL);
    ui_value_row(t, CONTENT_X + cw + 44, y + 128, cw - 48, "Title ID", m->title_id, TONE_NEUTRAL);
    ui_value_row(t, CONTENT_X + cw + 44, y + 164, cw - 48, "Payload bundled",
                 XCP_APP_PAYLOAD_VERSION, TONE_NEUTRAL);

    ui_divider(t, CONTENT_X + cw + 44, y + 200, cw - 48);
    ui_icon(t, ICON_INFO, CONTENT_X + cw + 44, y + 222, 22, C_INFO);
    gfx_text_wrap(t, F_SMALL, CONTENT_X + cw + 78, y + 220, cw - 120, 7, C_TEXT_DIM,
                  "A companion update replaces this application, so it goes through the console's "
                  "Package Installer rather than in place. The app does not patch itself, and it "
                  "will not pretend it did.");

    gfx_text_wrap(t, F_SMALL, CONTENT_X + cw + 44, y + 330, cw - 88, 4, C_TEXT_FAINT,
                  "Both checks use the official repository only. Nothing is installed without a "
                  "click, and a failed download leaves the installed payload untouched.");
    snprintf(buf, sizeof(buf), "Feed: %s", XCP_RELEASE_API);
    gfx_text_clip(t, F_MICRO, CONTENT_X + cw + 44, y + 420, cw - 88, C_TEXT_FAINT, buf);

    ui_hints(t, "\u2715 SELECT    \u25cb BACK    L1/R1 SECTION",
             "Checks never run at startup");
}
