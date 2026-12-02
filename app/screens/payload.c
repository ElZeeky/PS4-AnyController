/*
 * app/screens/payload.c - install, verify, roll back, autorun.
 *
 * Everything shown here is read from the console: file size and time from stat,
 * the version from the running payload when it is alive and from the install
 * manifest otherwise, integrity from comparing the recorded size with the file
 * that is actually there.
 */
#include "../src/app.h"

#include <stdio.h>
#include <string.h>

#include "theme.h"

void screen_payload(app *a)
{
    xcp_model *m = &a->m;
    gfx_target *t = a->ui.t;
    char badge[40], buf[128], when[32];
    int lw = 900, rw = CONTENT_W - lw - 20;
    int y = 160;

    snprintf(badge, sizeof(badge), "%s", m->payload.present ? "Installed" : "Not installed");
    ui_header(t, "Payload", "The background component that turns this console's USB pad into a DS4.",
              badge, m->payload.present ? (m->payload.manifest_matches ? TONE_OK : TONE_WARN)
                                        : TONE_ERR);

    /* ---- installed file ---- */
    ui_card(t, CONTENT_X, y, lw, 430);
    gfx_text(t, F_BODYB, CONTENT_X + 24, y + 20, C_TEXT, "Installed payload");
    gfx_text(t, F_SMALL, CONTENT_X + 24, y + 48, C_TEXT_FAINT, XCP_PATH_PAYLOAD);
    ui_divider(t, CONTENT_X + 24, y + 78, lw - 48);

    ui_value_row(t, CONTENT_X + 24, y + 96, lw - 48, "Version", m->payload.version, TONE_NEUTRAL);
    ui_value_row(t, CONTENT_X + 24, y + 132, lw - 48, "Reported at runtime",
                 m->hb.fresh && m->hb.version[0] ? m->hb.version : "payload not running",
                 TONE_NEUTRAL);
    snprintf(buf, sizeof(buf), "%d KiB", (m->payload.size + 1023) / 1024);
    ui_value_row(t, CONTENT_X + 24, y + 168, lw - 48, "Size",
                 m->payload.present ? buf : "\u2014", TONE_NEUTRAL);

    if (m->payload.mtime > 0) {
        /* Raw epoch is ugly but honest; the console's clock is the source. */
        snprintf(when, sizeof(when), "%d", m->payload.mtime);
        ui_value_row(t, CONTENT_X + 24, y + 204, lw - 48, "Written (unix time)", when,
                     TONE_NEUTRAL);
    } else {
        ui_value_row(t, CONTENT_X + 24, y + 204, lw - 48, "Written", "unknown", TONE_NEUTRAL);
    }

    ui_value_row(t, CONTENT_X + 24, y + 240, lw - 48, "Integrity",
                 !m->payload.present ? "no file"
                 : (m->payload.manifest_matches ? "matches the recorded install" : "differs from the recorded install"),
                 !m->payload.present ? TONE_ERR
                 : (m->payload.manifest_matches ? TONE_OK : TONE_WARN));
    ui_value_row(t, CONTENT_X + 24, y + 276, lw - 48, "SHA-256",
                 m->payload.sha[0] ? m->payload.sha : "unknown", TONE_NEUTRAL);
    ui_value_row(t, CONTENT_X + 24, y + 312, lw - 48, "Installed at",
                 m->payload.installed_at[0] ? m->payload.installed_at : "unknown", TONE_NEUTRAL);
    ui_value_row(t, CONTENT_X + 24, y + 348, lw - 48, "Rollback point",
                 plat_exists(XCP_PATH_BACKUP) ? "AnyController.elf.bak present" : "none yet",
                 TONE_NEUTRAL);
    gfx_text(t, F_SMALL, CONTENT_X + 24, y + 386, C_TEXT_FAINT,
             "The app installs from its own bundled copy, then reads the file back and hashes it.");

    /* ---- runtime + autorun ---- */
    ui_card(t, CONTENT_X + lw + 20, y, rw, 430);
    gfx_text(t, F_BODYB, CONTENT_X + lw + 44, y + 20, C_TEXT, "Runtime");
    gfx_text(t, F_SMALL, CONTENT_X + lw + 44, y + 48, C_TEXT_FAINT,
             m->hb.fresh ? "The payload is writing its heartbeat." : "No live heartbeat.");
    ui_divider(t, CONTENT_X + lw + 44, y + 78, rw - 48);

    snprintf(buf, sizeof(buf), "%s",
             m->hb.fresh ? "running" : (m->hb.present ? "stopped" : "never started"));
    ui_value_row(t, CONTENT_X + lw + 44, y + 96, rw - 48, "State", buf,
                 m->hb.fresh ? TONE_OK : TONE_NEUTRAL);
    snprintf(buf, sizeof(buf), "%s",
             m->hb.age_s >= 0 ? "heartbeat age known" : "heartbeat age unknown");
    ui_value_row(t, CONTENT_X + lw + 44, y + 132, rw - 48, "Evidence", buf, TONE_NEUTRAL);
    ui_value_row(t, CONTENT_X + lw + 44, y + 168, rw - 48, "Configuration",
                 m->hb.fresh && m->hb.config_state[0] ? m->hb.config_state : "unknown",
                 TONE_NEUTRAL);
    ui_value_row(t, CONTENT_X + lw + 44, y + 204, rw - 48, "Virtual pad",
                 m->hb.fresh && m->hb.pad[0] ? m->hb.pad : "unknown", TONE_NEUTRAL);

    ui_divider(t, CONTENT_X + lw + 44, y + 240, rw - 48);
    {
        int id = ACT_PAY_AUTORUN;
        int focused = ui_focusable(&a->ui, CONTENT_X + lw + 44, y + 256, rw - 48, 76, id, 0);
        ui_toggle(t, CONTENT_X + lw + 44, y + 256, rw - 48, m->autorun, "Start with GoldHEN",
                  "Adds this payload to /data/GoldHEN/payloads.ini, keeping the others.",
                  focused);
    }
    gfx_text(t, F_SMALL, CONTENT_X + lw + 44, y + 350, C_TEXT_FAINT,
             "GoldHEN loads the payload at boot; the app never starts it behind your back.");

    /* ---- actions ---- */
    {
        int by = y + 456, bw = 260;
        int bx = CONTENT_X;

        if (ui_focusable(&a->ui, bx, by, bw, 56, ACT_PAY_INSTALL, 0))
            gfx_rrect(t, bx - 3, by - 3, bw + 6, 62, R_MD + 3, C_ACCENT);
        ui_button_icon(t, bx, by, bw, 56, ICON_BOX,
                       m->payload.present ? "Reinstall" : "Install payload", BTN_PRIMARY,
                       ui_is_focused(&a->ui, ACT_PAY_INSTALL), 0);

        bx += bw + 16;
        if (ui_focusable(&a->ui, bx, by, bw, 56, ACT_PAY_VERIFY, !m->payload.present))
            gfx_rrect(t, bx - 3, by - 3, bw + 6, 62, R_MD + 3, C_ACCENT);
        ui_button_icon(t, bx, by, bw, 56, ICON_CHECK, "Verify install", BTN_NEUTRAL,
                       ui_is_focused(&a->ui, ACT_PAY_VERIFY), !m->payload.present);

        bx += bw + 16;
        if (ui_focusable(&a->ui, bx, by, bw, 56, ACT_PAY_RESTORE,
                         !plat_exists(XCP_PATH_BACKUP)))
            gfx_rrect(t, bx - 3, by - 3, bw + 6, 62, R_MD + 3, C_ACCENT);
        ui_button(t, bx, by, bw, 56, "Restore backup", BTN_DANGER,
                  ui_is_focused(&a->ui, ACT_PAY_RESTORE), !plat_exists(XCP_PATH_BACKUP));

        bx += bw + 16;
        bw = 230;
        if (ui_focusable(&a->ui, bx, by, bw, 56, ACT_PAY_CONFIG, 0))
            gfx_rrect(t, bx - 3, by - 3, bw + 6, 62, R_MD + 3, C_ACCENT);
        ui_button_icon(t, bx, by, bw, 56, ICON_GEAR, "Configure", BTN_NEUTRAL,
                       ui_is_focused(&a->ui, ACT_PAY_CONFIG), 0);
    }

    ui_hints(t, "\u2715 SELECT    \u25cb BACK    L1/R1 SECTION",
             "Installs are verified before the old file is replaced");
}
