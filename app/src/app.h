/*
 * app/src/app.h - shared state between the shell and the screens.
 *
 * The shell owns the frame loop, the pad, the modal and the toast. A screen is a
 * function that draws the content area and returns; it acts by calling the model
 * and then `app_say()` with what actually happened.
 */
#ifndef XCP_APP_H
#define XCP_APP_H

#include "gfx.h"
#include "model.h"
#include "ui.h"

typedef enum {
    SEC_HOME = 0,
    SEC_CONTROLLERS,
    SEC_SETTINGS,
    SEC_PAYLOAD,
    SEC_UPDATES,
    SEC_DIAGNOSTICS,
    SEC_ABOUT,
    SEC_COUNT
} app_section;

/* Action ids, grouped by screen so a stray id can never match two things. */
enum {
    ACT_HOME_INSTALL = 100, ACT_HOME_CONFIGURE, ACT_HOME_UPDATES, ACT_HOME_LOG,
    ACT_HOME_REFRESH,

    ACT_CTRL_REFRESH = 120, ACT_CTRL_DEADZONE, ACT_CTRL_THRESHOLD, ACT_CTRL_CONFIG,

    ACT_SET_FIRST = 140,              /* + index over the setting rows */
    ACT_SET_LAST = ACT_SET_FIRST + 15,
    ACT_SET_SAVE = 160, ACT_SET_RESET, ACT_SET_DISCARD, ACT_SET_RELOAD,

    ACT_PAY_INSTALL = 180, ACT_PAY_VERIFY, ACT_PAY_RESTORE, ACT_PAY_AUTORUN,
    ACT_PAY_REFRESH, ACT_PAY_CONFIG,

    ACT_UPD_CHECK = 200, ACT_UPD_INSTALL, ACT_UPD_APP_PKG,

    ACT_DIAG_REFRESH = 220, ACT_DIAG_LOG, ACT_DIAG_STATUS,

    ACT_ABOUT_LICENSE = 240,
};

typedef struct {
    xcp_model m;
    ui_ctx ui;
    pad_state pad;

    int section;
    int running;
    int frame;

    /* Toast: text shown for a couple of seconds over everything. */
    char toast[220];
    ui_tone toast_tone;
    double toast_until;

    /* Modal confirmation, used before anything destructive. */
    int confirm_open;
    int confirm_action;
    int confirm_focus;   /* 0 = cancel, 1 = confirm */
    char confirm_title[80];
    char confirm_body[320];
    char confirm_label[40];

    /* Settings editing: a copy the user mutates, and a dirty flag. */
    xcp_settings edit;
    int dirty;
    char edit_note[220];

    /* Long operations that draw their own progress. */
    int busy;
    int busy_pct;
    char busy_label[80];

    /* Update download progress, drawn from the HTTP callback. */
    int dl_pct;
    int dl_running;

    int log_open;
    int first_run;
} app;

/* Shell services available to screens. */
void app_say(app *a, ui_tone tone, const char *fmt, ...);
void app_goto(app *a, app_section section);
void app_confirm(app *a, int action, const char *title, const char *body,
                 const char *confirm_label);
void app_reload(app *a);
int  app_overall_tone(const app *a, char *label, int cap);
void app_progress_screen(app *a, int pct, const char *label);

/* Screens. Each draws the content area and handles its own activation. */
void screen_home(app *a);
void screen_controllers(app *a);
void screen_settings(app *a);
void screen_payload(app *a);
void screen_updates(app *a);
void screen_diagnostics(app *a);
void screen_about(app *a);

/* Settings rows and sliders are applied after input is resolved, by the shell. */
void settings_handle_row(app *a, int index);
void settings_handle_adjust(app *a, int delta);

extern const char *const k_section_names[SEC_COUNT];

#endif
