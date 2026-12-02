/*
 * ps4/include/xcp_runtime.h - the payload's link to the companion app.
 *
 * Two files, one direction each:
 *
 *   /data/AnyController.ini     companion writes, payload reads (and re-reads)
 *   /data/AnyController.status  payload writes, companion reads
 *
 * There is no socket and no handshake between the two. The payload already has
 * to run inside a hijacked system process where opening a listening socket is
 * both unnecessary and risky, and the console's FTP server already exposes
 * /data. Two files give the companion everything it needs:
 *
 *  * whether the payload is running (the status file is rewritten every couple
 *    of seconds, so its FTP modification time says how old the heartbeat is);
 *  * which controller is attached and whether the virtual pad is up;
 *  * whether the settings it just saved were really read, because the payload
 *    echoes the revision (FNV-1a of the file's bytes) of the text it parsed.
 *
 * That last one is the point: "applied" is verified by comparing two numbers,
 * not assumed because the upload returned success.
 */
#ifndef XCP_RUNTIME_H
#define XCP_RUNTIME_H

#include <stdint.h>

#include "xcp/settings.h"

typedef struct xcp_runtime_status {
    const char *version;    /* payload version string */
    const char *build;      /* compile date/time */
    const char *firmware;   /* "11.00" */
    const char *controller; /* controller-type name, or "" */
    const char *ids;        /* "045E:028E", or "" */
    const char *pad;        /* "ready", "pending" or "absent" */
    uint32_t    uptime_s;
    uint32_t    reports;
    uint32_t    connection_reports;
    uint32_t    hid_buttons;
    uint32_t    hid_pressed;
} xcp_runtime_status;

/*
 * Read the config file, creating it from the defaults when it is absent.
 * Returns 0 when a file is in place (created or loaded), -1 when the payload
 * has to run on built-in defaults. Never fatal: a controller that works with
 * default settings beats no controller.
 */
int xcp_runtime_init(void);

/*
 * The active settings. Safe to call before xcp_runtime_init(); it initialises
 * to the defaults so the very first notification still has a policy.
 */
const xcp_settings *xcp_runtime_settings(void);

/* Revision of the text currently in effect (0 when running on defaults). */
uint32_t xcp_runtime_config_revision(void);

/*
 * Re-read the file and apply it if its bytes changed.
 * Returns 1 when new settings were applied, 0 otherwise.
 */
int xcp_runtime_poll_config(void);

/* Apply the five input values stored in an explicitly activated device preset. */
void xcp_runtime_apply_device_preset(uint16_t vid, uint16_t pid, xcp_config *cfg);

/* Rewrite /data/AnyController.status. Called every couple of seconds. */
void xcp_runtime_write_status(const xcp_runtime_status *st);

#endif /* XCP_RUNTIME_H */
