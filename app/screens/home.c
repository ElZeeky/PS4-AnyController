/*
 * app/screens/home.c - the answer to "is everything all right?" in one glance.
 *
 * Four status cards state what is installed, whether it is running, whether the
 * configuration is in effect and what controller the payload sees. Anything that
 * is not known is shown as unknown rather than guessed, and the only actions
 * offered are ones the app can really perform.
 */
#include "../src/app.h"

#include <stdio.h>
#include <string.h>

#include "theme.h"

static void stat_card(gfx_target *t, int x, int y, int w, const char *label,
                      const char *value, const char *note, ui_tone tone)
{
    ui_card_tone(t, x, y, w, 146, ui_tone_color(tone));
    gfx_text_tracked(t, F_MICRO, x + 24, y + 22, 1, C_TEXT_FAINT, label);
    gfx_text_clip(t, F_CARD, x + 24, y + 48, w - 48, C_TEXT, value);
    if (note && note[0])
        gfx_text_clip(t, F_SMALL, x + 24, y + 96, w - 48, C_TEXT_FAINT, note);
}

static void panel_row(gfx_target *t, int x, int y, int w, const char *k, const char *v,
                      ui_tone tone)
{
    ui_value_row(t, x, y, w, k, v, tone);
}

void screen_home(app *a)
{
    xcp_model *m = &a->m;
    gfx_target *t = a->ui.t;
    char badge[40], value[64], note[96];
    ui_tone overall = app_overall_tone(a, badge, sizeof(badge));
    int cw, i, y;
    const int gap = 20;

    ui_header(t, "Home", "Everything about this console in one place.", badge, overall);

    cw = (CONTENT_W - gap * 3) / 4;
    y = 160;

    /* ---- payload ---- */
    if (m->payload.present) {
        snprintf(value, sizeof(value), "%s", m->payload.version);
        snprintf(note, sizeof(note), "%d KiB in /data/payloads", (m->payload.size + 1023) / 1024);
        stat_card(t, CONTENT_X, y, cw, "PAYLOAD", value, note,
                  m->payload.manifest_matches ? TONE_OK : TONE_WARN);
    } else {
        stat_card(t, CONTENT_X, y, cw, "PAYLOAD", "Not installed",
                  "No file at /data/payloads/AnyController.elf", TONE_ERR);
    }

    /* ---- runtime ---- */
    if (m->hb.fresh) {
        snprintf(value, sizeof(value), "Running");
        if (m->hb.age_s >= 0) snprintf(note, sizeof(note), "Heartbeat %d s ago", m->hb.age_s);
        else snprintf(note, sizeof(note), "Heartbeat present");
        stat_card(t, CONTENT_X + (cw + gap), y, cw, "RUNTIME", value, note, TONE_OK);
    } else if (m->hb.present) {
        stat_card(t, CONTENT_X + (cw + gap), y, cw, "RUNTIME", "Stopped",
                  m->hb.age_s >= 0 ? "The heartbeat is stale" : "Heartbeat age unknown",
                  TONE_WARN);
    } else {
        stat_card(t, CONTENT_X + (cw + gap), y, cw, "RUNTIME", "Unknown",
                  "No status file: the payload has not run yet", TONE_NEUTRAL);
    }

    /* ---- configuration ---- */
    if (m->cfg.pending) {
        snprintf(note, sizeof(note), "Saved revision %s, payload reports %s", m->cfg.rev,
                 m->hb.config_rev);
        stat_card(t, CONTENT_X + (cw + gap) * 2, y, cw, "CONFIGURATION", "Pending", note,
                  TONE_WARN);
    } else if (m->cfg.exists && m->cfg.error[0]) {
        stat_card(t, CONTENT_X + (cw + gap) * 2, y, cw, "CONFIGURATION", "Invalid",
                  m->cfg.error, TONE_ERR);
    } else if (m->cfg.exists) {
        snprintf(note, sizeof(note), "Revision %s", m->cfg.rev);
        stat_card(t, CONTENT_X + (cw + gap) * 2, y, cw, "CONFIGURATION",
                  m->hb.fresh ? "In effect" : "Saved",
                  m->hb.fresh ? note : "The payload will read it on its next start", TONE_OK);
    } else {
        stat_card(t, CONTENT_X + (cw + gap) * 2, y, cw, "CONFIGURATION", "Not created",
                  "The payload writes the defaults on first run", TONE_NEUTRAL);
    }

    /* ---- controller ---- */
    if (m->hb.fresh && m->hb.controller[0] && strcmp(m->hb.controller, "none") != 0) {
        snprintf(note, sizeof(note), "%s \u00b7 pad %s", m->hb.ids, m->hb.pad);
        stat_card(t, CONTENT_X + (cw + gap) * 3, y, cw, "CONTROLLER", m->hb.controller, note,
                  TONE_INFO);
    } else {
        stat_card(t, CONTENT_X + (cw + gap) * 3, y, cw, "CONTROLLER", "Not reported",
                  "Only a running payload knows what it has opened", TONE_NEUTRAL);
    }

    /* ---- attention strip ---- */
    y = 326;
    {
        const char *warn = 0;
        ui_tone wtone = TONE_WARN;
        if (!m->payload.present) {
            warn = "The payload is not installed. Nothing will process controllers until it is.";
            wtone = TONE_ERR;
        } else if (m->hb.fresh && m->hb.config_state[0] &&
                   strcmp(m->hb.config_state, "invalid") == 0) {
            warn = m->hb.config_error[0] && strcmp(m->hb.config_error, "none") != 0
                       ? m->hb.config_error
                       : "The payload rejected the configuration file and kept the last good values.";
            wtone = TONE_ERR;
        } else if (m->cfg.pending) {
            warn = "The configuration was saved but the payload has not confirmed that revision yet.";
        } else if (!m->hb.fresh) {
            warn = "The payload is not running. Settings and controller info below come from files.";
            wtone = TONE_INFO;
        } else if (m->upd.available) {
            warn = "A newer payload release is available in the Updates section.";
        }
        if (warn) {
            ui_card(t, CONTENT_X, y, CONTENT_W, 64);
            ui_icon(t, wtone == TONE_ERR ? ICON_WARN : ICON_INFO, CONTENT_X + 22, y + 21, 22,
                    ui_tone_color(wtone));
            gfx_text_clip(t, F_SMALL, CONTENT_X + 58, y + 22, CONTENT_W - 90, C_TEXT, warn);
            y += 84;
        }
    }

    /* ---- quick actions ---- */
    {
        int bw = (CONTENT_W - gap * 3) / 4;
        int bx = CONTENT_X;
        gfx_text_tracked(t, F_MICRO, CONTENT_X, y, 1, C_TEXT_FAINT, "QUICK ACTIONS");
        y += 26;

        if (ui_focusable(&a->ui, bx, y, bw, 84, ACT_HOME_INSTALL, 0))
            gfx_rrect(t, bx - 3, y - 3, bw + 6, 90, R_MD + 3, C_ACCENT);
        ui_button_icon(t, bx, y, bw, 84, ICON_BOX,
                       m->payload.present ? "Reinstall payload" : "Install payload",
                       BTN_PRIMARY, ui_is_focused(&a->ui, ACT_HOME_INSTALL), 0);

        bx += bw + gap;
        if (ui_focusable(&a->ui, bx, y, bw, 84, ACT_HOME_CONFIGURE, 0))
            gfx_rrect(t, bx - 3, y - 3, bw + 6, 90, R_MD + 3, C_ACCENT);
        ui_button_icon(t, bx, y, bw, 84, ICON_GEAR, "Configure", BTN_NEUTRAL,
                       ui_is_focused(&a->ui, ACT_HOME_CONFIGURE), 0);

        bx += bw + gap;
        if (ui_focusable(&a->ui, bx, y, bw, 84, ACT_HOME_UPDATES, 0))
            gfx_rrect(t, bx - 3, y - 3, bw + 6, 90, R_MD + 3, C_ACCENT);
        ui_button_icon(t, bx, y, bw, 84, ICON_DOWNLOAD, "Check for updates", BTN_NEUTRAL,
                       ui_is_focused(&a->ui, ACT_HOME_UPDATES), 0);

        bx += bw + gap;
        if (ui_focusable(&a->ui, bx, y, bw, 84, ACT_HOME_LOG, 0))
            gfx_rrect(t, bx - 3, y - 3, bw + 6, 90, R_MD + 3, C_ACCENT);
        ui_button_icon(t, bx, y, bw, 84, ICON_PULSE, "Payload log", BTN_NEUTRAL,
                       ui_is_focused(&a->ui, ACT_HOME_LOG), 0);

        y += 108;
    }

    /* ---- setup guide on a fresh install, then the detail panels ---- */
    if (a->first_run) {
        ui_card(t, CONTENT_X, y, CONTENT_W, 300);
        gfx_text(t, F_CARD, CONTENT_X + 28, y + 24, C_TEXT, "Set up AnyController");
        gfx_text(t, F_SMALL, CONTENT_X + 28, y + 60, C_TEXT_DIM,
                 "Two steps, both reversible. Nothing is written until you choose it.");
        for (i = 0; i < 2; i++) {
            int sy = y + 100 + i * 74;
            gfx_circle(t, CONTENT_X + 42, sy + 26, 15, C_ACCENT_SOFT);
            gfx_text_center(t, F_BODYB, CONTENT_X + 42, sy + 14, C_ACCENT, i == 0 ? "1" : "2");
            gfx_text(t, F_BODY, CONTENT_X + 72, sy + 10, C_TEXT,
                     i == 0 ? "Install the payload from this app"
                            : "Write a configuration with the documented defaults");
            gfx_text(t, F_SMALL, CONTENT_X + 72, sy + 36, C_TEXT_FAINT,
                     i == 0 ? "Copied to /data/payloads, read back and verified"
                            : "Saved to /data/AnyController.ini");
            {
                int bw2 = 220;
                int bx2 = CONTENT_X + CONTENT_W - 28 - bw2;
                int id = i == 0 ? ACT_HOME_INSTALL : ACT_HOME_CONFIGURE;
                if (ui_focusable(&a->ui, bx2, sy, bw2, 52, id, 0))
                    gfx_rrect(t, bx2 - 3, sy - 3, bw2 + 6, 58, R_MD + 3, C_ACCENT);
                ui_button(t, bx2, sy, bw2, 52, i == 0 ? "Install payload" : "Open settings",
                          i == 0 ? BTN_PRIMARY : BTN_NEUTRAL, ui_is_focused(&a->ui, id), 0);
            }
        }
    } else {
        int pw = (CONTENT_W - gap) / 2;
        ui_card(t, CONTENT_X, y, pw, 286);
        gfx_text(t, F_BODYB, CONTENT_X + 24, y + 20, C_TEXT, "System");
        gfx_text(t, F_SMALL, CONTENT_X + 24, y + 48, C_TEXT_FAINT,
                 "Reported by the payload's status file.");
        ui_divider(t, CONTENT_X + 24, y + 78, pw - 48);
        panel_row(t, CONTENT_X + 24, y + 96, pw - 48, "Firmware",
                  m->hb.firmware[0] ? m->hb.firmware : "unknown", TONE_NEUTRAL);
        panel_row(t, CONTENT_X + 24, y + 132, pw - 48, "Payload build",
                  m->hb.build[0] ? m->hb.build : "unknown", TONE_NEUTRAL);
        panel_row(t, CONTENT_X + 24, y + 168, pw - 48, "Uptime",
                  m->hb.fresh ? "" : "unknown", TONE_NEUTRAL);
        if (m->hb.fresh) {
            snprintf(value, sizeof(value), "%u min %u s", m->hb.uptime_s / 60, m->hb.uptime_s % 60);
            gfx_text_right(t, F_SMALL, CONTENT_X + 24 + pw - 48, y + 168, C_TEXT, value);
        }
        panel_row(t, CONTENT_X + 24, y + 204, pw - 48, "Reports decoded",
                  m->hb.fresh ? "" : "unknown", TONE_NEUTRAL);
        if (m->hb.fresh) {
            snprintf(value, sizeof(value), "%u", m->hb.reports);
            gfx_text_right(t, F_SMALL, CONTENT_X + 24 + pw - 48, y + 204, C_TEXT, value);
        }

        ui_card(t, CONTENT_X + pw + gap, y, pw, 286);
        gfx_text(t, F_BODYB, CONTENT_X + pw + gap + 24, y + 20, C_TEXT, "Files");
        gfx_text(t, F_SMALL, CONTENT_X + pw + gap + 24, y + 48, C_TEXT_FAINT,
                 "All on internal storage, readable over FTP.");
        ui_divider(t, CONTENT_X + pw + gap + 24, y + 78, pw - 48);
        panel_row(t, CONTENT_X + pw + gap + 24, y + 96, pw - 48, "Payload",
                  XCP_PATH_PAYLOAD, TONE_NEUTRAL);
        panel_row(t, CONTENT_X + pw + gap + 24, y + 132, pw - 48, "Configuration",
                  XCP_SETTINGS_PATH, TONE_NEUTRAL);
        panel_row(t, CONTENT_X + pw + gap + 24, y + 168, pw - 48, "AutoRun",
                  m->autorun ? "enabled" : "disabled", m->autorun ? TONE_OK : TONE_NEUTRAL);
        panel_row(t, CONTENT_X + pw + gap + 24, y + 204, pw - 48, "Log",
                  XCP_PATH_LOG, TONE_NEUTRAL);
    }

    ui_hints(t, "\u2715 SELECT    \u25cb BACK    L1/R1 SECTION",
             a->first_run ? "First run" : "Options: payload log");
}
