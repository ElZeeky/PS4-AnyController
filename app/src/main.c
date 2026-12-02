/*
 * app/src/main.c - the shell: frame loop, section routing, modal, toast.
 *
 * One frame is: read the pad, clear, draw the rail, draw the section, draw any
 * overlay, flip. Sections are ordinary functions, so adding one is a case in a
 * switch instead of a new event system.
 */
#include "app.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "theme.h"
#include "version.h"

const char *const k_section_names[SEC_COUNT] = {
    "Home", "Controllers", "Settings", "Payload", "Updates", "Diagnostics", "About",
};

static void toast_draw(app *a)
{
    double now = plat_time();
    if (a->toast[0] && now < a->toast_until) {
        int y = a->confirm_open ? 120 : (LAY_H - 150);
        ui_toast(a->ui.t, a->toast, a->toast_tone, y);
    }
}

void app_say(app *a, ui_tone tone, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(a->toast, sizeof(a->toast), fmt, ap);
    va_end(ap);
    a->toast_tone = tone;
    a->toast_until = plat_time() + 4.0;
    plat_log("%s: %s", ui_tone_name(tone), a->toast);
}

void app_goto(app *a, app_section section)
{
    if (section == a->section) return;
    a->section = section;
    a->ui.focus_id = -1;
    a->confirm_open = 0;
    app_reload(a);
}

void app_confirm(app *a, int action, const char *title, const char *body,
                 const char *confirm_label)
{
    a->confirm_open = 1;
    a->confirm_action = action;
    a->confirm_focus = 0;
    snprintf(a->confirm_title, sizeof(a->confirm_title), "%s", title);
    snprintf(a->confirm_body, sizeof(a->confirm_body), "%s", body);
    snprintf(a->confirm_label, sizeof(a->confirm_label), "%s", confirm_label);
}

void app_reload(app *a)
{
    model_refresh(&a->m);
    model_reload_config(&a->m);
    /* Keep the editor bound to disk unless the user has unsaved edits. */
    if (!a->dirty) a->edit = a->m.cfg.s;
}

int app_overall_tone(const app *a, char *label, int cap)
{
    const xcp_model *m = &a->m;

    if (!m->payload.present) {
        snprintf(label, (size_t)cap, "Not installed");
        return TONE_ERR;
    }
    if (m->cfg.pending) {
        snprintf(label, (size_t)cap, "Needs attention");
        return TONE_WARN;
    }
    if (m->hb.fresh && m->hb.config_state[0] && strcmp(m->hb.config_state, "invalid") == 0) {
        snprintf(label, (size_t)cap, "Configuration invalid");
        return TONE_ERR;
    }
    if (m->hb.fresh) {
        snprintf(label, (size_t)cap, "Ready");
        return TONE_OK;
    }
    if (m->hb.present) {
        snprintf(label, (size_t)cap, "Installed, not running");
        return TONE_WARN;
    }
    snprintf(label, (size_t)cap, "Installed");
    return TONE_INFO;
}

void app_progress_screen(app *a, int pct, const char *label)
{
    gfx_target *t = a->ui.t;
    gfx_clear(t, C_BG);
    gfx_vgradient(t, 0, 0, LAY_W, LAY_H, RGB(0x18, 0x0C, 0x22), C_BG);
    gfx_text_center(t, F_MICRO, LAY_W / 2, 400, C_TEXT_FAINT, "WORKING");
    gfx_text_center(t, F_TITLE, LAY_W / 2, 428, C_TEXT, label);
    gfx_rrect(t, 560, 500, 800, 10, 5, C_SURFACE_3);
    gfx_rrect(t, 560, 500, 800 * (pct < 0 ? 0 : pct) / 100 > 10 ? 800 * pct / 100 : 10, 10, 5,
              C_ACCENT);
    gfx_text_center(t, F_SMALL, LAY_W / 2, 528, C_TEXT_FAINT,
                    "The console is busy; the pad will answer again in a moment.");
    plat_frame_end();
}

/* --------------------------------------------------------------- settings */

static int handle_activation(app *a, int act)
{
    char msg[260];

    if (act == ACT_HOME_INSTALL || act == ACT_PAY_INSTALL) {
        if (a->m.payload.present) {
            app_confirm(a, ACT_PAY_INSTALL,
                        "Replace the installed payload?",
                        "The app will copy its bundled payload to "
                        "/data/payloads/AnyController.elf after keeping the current file as "
                        "AnyController.elf.bak. The copy is read back and hashed before the old "
                        "file is replaced.",
                        "Replace payload");
            return 1;
        }
        if (model_install_payload(&a->m, msg, sizeof(msg))) {
            app_say(a, TONE_OK, "%s", msg);
        } else {
            app_say(a, TONE_ERR, "%s", msg);
        }
        return 1;
    }
    if (act == ACT_HOME_CONFIGURE) { app_goto(a, SEC_SETTINGS); return 1; }
    if (act == ACT_HOME_UPDATES) { app_goto(a, SEC_UPDATES); return 1; }
    if (act == ACT_HOME_LOG || act == ACT_DIAG_LOG) {
        model_load_log(&a->m);
        a->log_open = !a->log_open;
        return 1;
    }
    if (act == ACT_HOME_REFRESH || act == ACT_PAY_REFRESH || act == ACT_DIAG_REFRESH ||
        act == ACT_CTRL_REFRESH) {
        app_reload(a);
        app_say(a, TONE_INFO, "Re-read the payload, its status and the configuration.");
        return 1;
    }
    if (act == ACT_SET_SAVE) {
        if (!a->dirty) {
            app_say(a, TONE_INFO, "Nothing has changed since the last save.");
            return 1;
        }
        if (model_save_config(&a->m, &a->edit, msg, sizeof(msg))) {
            a->dirty = 0;
            app_say(a, TONE_OK, "%s", msg);
        } else {
            app_say(a, TONE_ERR, "%s", msg);
        }
        return 1;
    }
    if (act == ACT_SET_RESET) {
        app_confirm(a, ACT_SET_RESET, "Reset every setting to its default?",
                    "The editor will show the documented defaults and the file is only written "
                    "when you choose Save to console. The payload is not touched until then.",
                    "Reset to defaults");
        return 1;
    }
    if (act == ACT_SET_DISCARD) {
        a->edit = a->m.cfg.s;
        a->dirty = 0;
        model_reload_config(&a->m);
        app_say(a, TONE_INFO, "Pending changes discarded; the editor matches the file again.");
        return 1;
    }
    if (act == ACT_SET_RELOAD) {
        a->edit = a->m.cfg.s;
        a->dirty = 0;
        app_reload(a);
        app_say(a, TONE_INFO, "Re-read %s from the console.", XCP_SETTINGS_PATH);
        return 1;
    }
    if (act == ACT_PAY_VERIFY) {
        int size = 0, mtime = 0;
        if (!a->m.payload.present) {
            app_say(a, TONE_ERR, "No payload is installed at %s", XCP_PATH_PAYLOAD);
        } else if (plat_stat(XCP_PATH_PAYLOAD, &size, &mtime) == 0 &&
                   a->m.payload.manifest_matches) {
            app_say(a, TONE_OK, "Installed file matches the recorded size (%d bytes).", size);
        } else {
            app_say(a, TONE_WARN,
                    "The file differs from what the app recorded; reinstall to restore a known state.");
        }
        return 1;
    }
    if (act == ACT_PAY_RESTORE) {
        app_confirm(a, ACT_PAY_RESTORE, "Restore the previous payload?",
                    "AnyController.elf.bak will replace the installed payload and be verified by "
                    "reading it back. If the backup is not a valid payload, nothing is replaced.",
                    "Restore backup");
        return 1;
    }
    if (act == ACT_PAY_AUTORUN) {
        int want = !a->m.autorun;
        if (model_set_autorun(&a->m, want, msg, sizeof(msg))) {
            app_say(a, TONE_OK, "%s", msg);
        } else {
            app_say(a, TONE_ERR, "%s", msg);
        }
        return 1;
    }
    if (act == ACT_PAY_CONFIG) { app_goto(a, SEC_SETTINGS); return 1; }
    if (act == ACT_UPD_CHECK) {
        app_progress_screen(a, 0, "Checking the release feed");
        if (model_check_updates(&a->m)) {
            if (a->m.upd.available)
                app_say(a, TONE_WARN, "Payload %s is available (installed %s).",
                        a->m.upd.latest, a->m.payload.version);
            else
                app_say(a, TONE_OK, "No newer payload release than %s.", a->m.payload.version);
        } else {
            app_say(a, TONE_ERR, "%s", a->m.upd.error);
        }
        return 1;
    }
    if (act == ACT_UPD_INSTALL) {
        app_confirm(a, ACT_UPD_INSTALL, "Install this update?",
                    "The payload is downloaded to /data, checked to be an ELF, then swapped in "
                    "after the current file is kept as a backup. A failed download changes nothing.",
                    "Download and install");
        return 1;
    }
    return 0;
}

/* Runs a confirmed destructive action. */
static void run_confirmed(app *a, int act)
{
    char msg[280];

    switch (act) {
        case ACT_PAY_INSTALL:
            if (model_install_payload(&a->m, msg, sizeof(msg))) app_say(a, TONE_OK, "%s", msg);
            else app_say(a, TONE_ERR, "%s", msg);
            break;
        case ACT_SET_RESET:
            model_config_defaults(&a->edit);
            a->dirty = 1;
            app_say(a, TONE_INFO, "Defaults loaded into the editor. Choose Save to console to write them.");
            break;
        case ACT_PAY_RESTORE:
            if (model_restore_backup(&a->m, msg, sizeof(msg))) app_say(a, TONE_OK, "%s", msg);
            else app_say(a, TONE_ERR, "%s", msg);
            break;
        case ACT_UPD_INSTALL:
            a->dl_running = 1;
            a->dl_pct = 0;
            app_progress_screen(a, 0, "Downloading the payload");
            if (model_apply_update(&a->m, msg, sizeof(msg), NULL)) app_say(a, TONE_OK, "%s", msg);
            else app_say(a, TONE_ERR, "%s", msg);
            a->dl_running = 0;
            break;
        case ACT_UPD_APP_PKG:
            app_say(a, TONE_INFO, "Open the release page on a PC to fetch the companion .pkg.");
            break;
        default:
            break;
    }
    a->confirm_open = 0;
}

/* ------------------------------------------------------------------ frame */

static void draw_overlay(app *a)
{
    if (a->confirm_open) {
        ui_modal(a->ui.t, a->confirm_title, a->confirm_body, a->confirm_label,
                 a->confirm_focus);
    }
    toast_draw(a);
}

#ifndef XCP_HOST_PREVIEW
int main(void)
{
    static app a;

    if (plat_init() != 0) return 1;

    memset(&a, 0, sizeof(a));
    model_init(&a.m);
    model_refresh(&a.m);
    model_reload_config(&a.m);
    a.edit = a.m.cfg.s;
    a.section = SEC_HOME;
    a.running = 1;
    a.first_run = !a.m.payload.present && !a.m.cfg.exists;
    ui_begin(&a.ui, 0);

    while (a.running) {
        gfx_target t;
        uint32_t *fb = plat_frame_begin();
        pad_state pad;

        gfx_init(&t, fb, plat_width(), plat_height());
        plat_pad(&pad);
        a.pad = pad;
        ui_begin(&a.ui, &t);
        a.frame++;

        gfx_clear(&t, C_BG);
        gfx_vgradient(&t, 0, 0, LAY_W, 260, RGB(0x18, 0x0C, 0x22), C_BG);

        ui_sidebar(&a.ui, a.section, k_section_names, SEC_COUNT);
        {
            char detail[64];
            char label[32];
            ui_tone tone;
            if (a.m.payload.present && a.m.hb.fresh) {
                snprintf(detail, sizeof(detail), "Running");
                tone = TONE_OK;
            } else if (a.m.payload.present) {
                snprintf(detail, sizeof(detail), "Installed, not running");
                tone = TONE_WARN;
            } else {
                snprintf(detail, sizeof(detail), "No payload installed");
                tone = TONE_ERR;
            }
            snprintf(label, sizeof(label), "PAYLOAD %s", a.m.payload.version);
            ui_sidebar_footer(&t, label, detail, tone);
        }

        if (a.confirm_open) {
            /* The overlay owns input: the screen underneath is frozen. */
            if (pad.pressed & (PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN))
                a.confirm_focus = !a.confirm_focus;
            if (pad.pressed & PAD_CROSS) {
                if (a.confirm_focus) run_confirmed(&a, a.confirm_action);
                else {
                    a.confirm_open = 0;
                    app_say(&a, TONE_INFO, "Cancelled; nothing was changed.");
                }
            }
            if (pad.pressed & PAD_CIRCLE) {
                a.confirm_open = 0;
                app_say(&a, TONE_INFO, "Cancelled; nothing was changed.");
            }
            switch (a.section) {
                case SEC_HOME: screen_home(&a); break;
                case SEC_CONTROLLERS: screen_controllers(&a); break;
                case SEC_SETTINGS: screen_settings(&a); break;
                case SEC_PAYLOAD: screen_payload(&a); break;
                case SEC_UPDATES: screen_updates(&a); break;
                case SEC_DIAGNOSTICS: screen_diagnostics(&a); break;
                default: screen_about(&a); break;
            }
            draw_overlay(&a);
            plat_frame_end();
            continue;
        }

        switch (a.section) {
            case SEC_HOME: screen_home(&a); break;
            case SEC_CONTROLLERS: screen_controllers(&a); break;
            case SEC_SETTINGS: screen_settings(&a); break;
            case SEC_PAYLOAD: screen_payload(&a); break;
            case SEC_UPDATES: screen_updates(&a); break;
            case SEC_DIAGNOSTICS: screen_diagnostics(&a); break;
            default: screen_about(&a); break;
        }

        ui_end(&a.ui, &pad);

        if (a.ui.section_prev) {
            int s = (a.section + SEC_COUNT - 1) % SEC_COUNT;
            app_goto(&a, (app_section)s);
        }
        if (a.ui.section_next) {
            int s = (a.section + 1) % SEC_COUNT;
            app_goto(&a, (app_section)s);
        }

        if (a.ui.activated >= 0) {
            int act = a.ui.activated;
            if (act >= UI_ID_SECTION_BASE && act < UI_ID_SECTION_BASE + SEC_COUNT) {
                app_goto(&a, (app_section)(act - UI_ID_SECTION_BASE));
            } else if (act >= ACT_SET_FIRST && act < ACT_SET_LAST) {
                /* handled by the settings screen through a->edit */
            } else {
                handle_activation(&a, act);
            }
        }

        if (pad.pressed & PAD_OPTIONS) {
            model_load_log(&a.m);
            a.log_open = !a.log_open;
        }
        if (pad.pressed & PAD_CIRCLE) {
            if (a.log_open) {
                a.log_open = 0;
            } else if (a.section != SEC_HOME) {
                app_goto(&a, SEC_HOME);
            }
        }

        draw_overlay(&a);
        plat_frame_end();
    }

    plat_shutdown();
    return 0;
}
#endif /* XCP_HOST_PREVIEW */
