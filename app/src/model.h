/*
 * app/src/model.h - everything the app knows, and every write it can perform.
 *
 * The app owns no state of its own beyond this struct. It is filled from files
 * on the console (the payload, its manifest, its status heartbeat, its config)
 * and from one HTTPS request; every action in the UI is a function here, so the
 * screens stay presentation only.
 */
#ifndef XCP_MODEL_H
#define XCP_MODEL_H

#include <stdint.h>

#include "xcp/settings.h"

#define XCP_PATH_PAYLOAD  "/data/payloads/AnyController.elf"
#define XCP_PATH_BACKUP   "/data/payloads/AnyController.elf.bak"
#define XCP_PATH_INCOMING "/data/payloads/AnyController.elf.new"
#define XCP_PATH_MANIFEST "/data/AnyController.installed"
#define XCP_PATH_AUTORUN  "/data/GoldHEN/payloads.ini"
#define XCP_PATH_BUNDLED  "/app0/assets/payload/AnyController.elf"
#define XCP_PATH_LOG      "/data/AnyController.log"
#define XCP_PATH_APP_LOG  "/data/AnyController.app.log"

#define XCP_HEARTBEAT_FRESH_S 15

typedef struct {
    int present;
    int size;
    int mtime;
    char version[32];   /* manifest first, heartbeat second */
    char sha[65];
    char installed_at[24];
    int manifest_matches; /* recorded size equals the file on disk */
} xcp_payload;

typedef struct {
    int present;
    int age_s;      /* -1 when the console cannot report a modification time */
    int fresh;      /* age known and recent: the only evidence of "running" */
    char version[32];
    char build[64];
    char firmware[16];
    char controller[32];
    char ids[16];
    char pad[12];
    char config_state[24];
    char config_error[160];
    char config_rev[16];
    unsigned uptime_s;
    unsigned reports;
} xcp_heartbeat;

typedef struct {
    int exists;
    char rev[16];
    char error[220];
    int pending;       /* saved bytes differ from what the payload reports */
    xcp_settings s;    /* what the editor is bound to */
    xcp_settings saved;/* what is on disk */
} xcp_cfgstate;

typedef struct {
    int checked;
    int available;
    int net_error;
    char latest[32];
    char published[32];
    char notes[900];
    char url[320];
    int asset_size;
    char error[220];
} xcp_update;

typedef struct {
    xcp_payload payload;
    xcp_heartbeat hb;
    xcp_cfgstate cfg;
    xcp_update upd;
    int autorun;
    char app_version[24];
    char title_id[16];
    char log_tail[1400];
} xcp_model;

void model_init(xcp_model *m);
void model_refresh(xcp_model *m);
void model_reload_config(xcp_model *m);

/* Serialises, writes, re-reads and reports what actually happened. */
int model_save_config(xcp_model *m, const xcp_settings *s, char *msg, int cap);
void model_config_defaults(xcp_settings *s);

/* Install the bundled payload. `keep_backup` 0 skips the rollback point. */
int model_install_payload(xcp_model *m, char *msg, int cap);
int model_restore_backup(xcp_model *m, char *msg, int cap);
int model_set_autorun(xcp_model *m, int on, char *msg, int cap);

int model_check_updates(xcp_model *m);
int model_apply_update(xcp_model *m, char *msg, int cap,
                       void (*on_progress)(int got, int total));
void model_load_log(xcp_model *m);

int  xcp_version_cmp(const char *a, const char *b);
void xcp_sha256_hex(const void *data, int len, char *out);

#endif
