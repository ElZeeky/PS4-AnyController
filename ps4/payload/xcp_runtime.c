/*
 * ps4/payload/xcp_runtime.c - configuration and status files for the payload.
 *
 * Both files live directly in /data, next to the log the payload already writes.
 * No directory is created: a payload cannot assume it may mkdir, and /data is
 * the one path the project already knows is writable.
 *
 * The status file is the companion app's only source of truth about the running
 * payload. It is rewritten every couple of seconds on purpose - its age, read
 * from the FTP modification time, is what "is it running?" means. Nothing here
 * invents a state: when a value is unknown it is written as `none`.
 */
#include "xcp_runtime.h"

#include "xcp_log.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>

#include <orbis/libkernel.h>

static xcp_settings g_settings;
static uint32_t     g_revision;
static int          g_ready;

/* "defaults" | "created" | "loaded" | "invalid" | "missing" */
static const char *g_state = "defaults";
static char        g_error[96];

/* --------------------------------------------------------------------------- */

const xcp_settings *xcp_runtime_settings(void)
{
    if (!g_ready) {
        xcp_settings_defaults(&g_settings);
        g_ready = 1;
    }
    return &g_settings;
}

uint32_t xcp_runtime_config_revision(void)
{
    return g_revision;
}

static int xcp_read_file(const char *path, char *buf, size_t cap,
                         size_t *out_len)
{
    int32_t fd;
    size_t  total = 0;

    fd = sceKernelOpen(path, O_RDONLY, (OrbisKernelMode)0);
    if (fd < 0) return -1;

    while (total + 1 < cap) {
        size_t got = sceKernelRead(fd, buf + total, cap - 1 - total);

        if (got > cap - 1 - total) {
            sceKernelClose(fd);
            return -1;
        }
        if (got == 0) break;
        total += got;
    }
    sceKernelClose(fd);
    buf[total] = '\0';
    *out_len = total;
    return 0;
}

void xcp_runtime_apply_device_preset(uint16_t vid, uint16_t pid, xcp_config *cfg)
{
    char path[96], text[XCP_SETTINGS_TEXT_MAX + 2], error[96];
    size_t size;
    xcp_settings preset;
    snprintf(path, sizeof(path), "/data/AnyController/controllers/%04X_%04X.active.ini",
             (unsigned)vid, (unsigned)pid);
    if (xcp_read_file(path, text, sizeof(text), &size) != 0 ||
        size == 0 || size > XCP_SETTINGS_TEXT_MAX || memchr(text, 0, size)) return;
    xcp_settings_defaults(&preset);
    if (xcp_settings_parse(&preset, text, size, error, sizeof(error)) != 0) return;
    cfg->stick_deadzone = preset.stick_deadzone;
    cfg->trigger_threshold = preset.trigger_threshold;
    cfg->swap_ab = preset.swap_ab;
    cfg->swap_xy = preset.swap_xy;
    cfg->touchpad_chord = preset.touchpad_chord;
    cfg->swap_shoulders = preset.swap_shoulders;
    cfg->swap_triggers = preset.swap_triggers;
    memcpy(cfg->button_map, preset.button_map, sizeof(cfg->button_map));
    memcpy(cfg->hid_button_map, preset.hid_button_map, sizeof(cfg->hid_button_map));
    memcpy(cfg->hid_axis_map, preset.hid_axis_map, sizeof(cfg->hid_axis_map));
}

static int xcp_write_file(const char *path, const char *text, size_t len)
{
    int32_t fd;
    size_t  written = 0;

    fd = sceKernelOpen(path, O_WRONLY | O_CREAT | O_TRUNC,
                       (OrbisKernelMode)0666);
    if (fd < 0) return -1;

    while (written < len) {
        size_t n = sceKernelWrite(fd, text + written, len - written);

        if (n == 0 || n > len - written) break;
        written += n;
    }
    sceKernelClose(fd);
    return written == len ? 0 : -1;
}

/*
 * Parse and adopt `text`. On a bad file the last good settings stay in effect:
 * a typo in one line must not take the controller away, and overwriting the
 * file here would destroy the evidence the user needs to see.
 */
static int xcp_adopt_config(const char *text, size_t len, int announce)
{
    xcp_settings parsed = *xcp_runtime_settings();
    char         err[96];

    err[0] = '\0';
    if (xcp_settings_parse(&parsed, text, len, err, sizeof(err)) != 0) {
        /* Same failure as last time: say it once, not every 2 seconds. */
        if (strcmp(err, g_error) != 0) {
            snprintf(g_error, sizeof(g_error), "%s", err);
            printf(XCP_TAG "config: %s - keeping the last good values\n", err);
        }
        g_state = "invalid";
        return -1;
    }

    g_settings = parsed;
    g_revision = xcp_settings_revision(text, len);
    g_error[0] = '\0';
    g_state    = "loaded";

    if (announce) {
        char rev[16];

        xcp_settings_format_revision(g_revision, rev, sizeof(rev));
        printf(XCP_TAG "config: loaded %s (revision %s, deadzone %u, "
                       "threshold %u, idle %u ms)\n",
               XCP_SETTINGS_PATH, rev, (unsigned)g_settings.stick_deadzone,
               (unsigned)g_settings.trigger_threshold,
               (unsigned)g_settings.idle_poll_ms);
    }
    return 0;
}

int xcp_runtime_init(void)
{
    char   text[XCP_SETTINGS_TEXT_MAX];
    size_t len = 0;

    (void)xcp_runtime_settings();

    if (xcp_read_file(XCP_SETTINGS_PATH, text, sizeof(text), &len) == 0) {
        return xcp_adopt_config(text, len, 1);
    }

    /* First run: write the documented defaults so the companion has a file to
     * show and the user has something to edit over FTP. */
    {
        char   out[XCP_SETTINGS_TEXT_MAX];
        size_t n = xcp_settings_serialize(xcp_runtime_settings(), out,
                                          sizeof(out));

        if (n < sizeof(out) && xcp_write_file(XCP_SETTINGS_PATH, out, n) == 0) {
            g_revision = xcp_settings_revision(out, n);
            g_state    = "created";
            printf(XCP_TAG "config: created %s with the default settings\n",
                   XCP_SETTINGS_PATH);
            return 0;
        }
    }

    g_state = "missing";
    printf(XCP_TAG "config: %s is absent and could not be created; running on "
                   "the built-in defaults\n", XCP_SETTINGS_PATH);
    return -1;
}

int xcp_runtime_poll_config(void)
{
    char     text[XCP_SETTINGS_TEXT_MAX];
    size_t   len = 0;
    uint32_t rev;

    if (xcp_read_file(XCP_SETTINGS_PATH, text, sizeof(text), &len) != 0) {
        if (strcmp(g_state, "missing") != 0) {
            g_state = "missing";
            printf(XCP_TAG "config: %s disappeared; keeping the active "
                           "settings\n", XCP_SETTINGS_PATH);
        }
        return 0;
    }

    rev = xcp_settings_revision(text, len);
    if (rev == g_revision) return 0;
    if (xcp_adopt_config(text, len, 0) != 0) return 0;

    {
        char hex[16];

        xcp_settings_format_revision(g_revision, hex, sizeof(hex));
        printf(XCP_TAG "config: reloaded (revision %s)\n", hex);
    }
    return 1;
}

void xcp_runtime_write_status(const xcp_runtime_status *st)
{
    char text[512];
    char rev[16];
    int  n;

    if (!st) return;

    xcp_settings_format_revision(g_revision, rev, sizeof(rev));

    n = snprintf(text, sizeof(text),
                 "schema=1\n"
                 "version=%s\n"
                 "build=%s\n"
                 "uptime_s=%u\n"
                 "firmware=%s\n"
                 "config_rev=%s\n"
                 "config_state=%s\n"
                 "config_error=%s\n"
                 "controller=%s\n"
                 "ids=%s\n"
                 "pad=%s\n"
                 "reports=%u\n"
                 "connection_reports=%u\n"
                 "hid_buttons=%06X\n"
                 "hid_pressed=%06X\n",
                 st->version && st->version[0] ? st->version : "unknown",
                 st->build && st->build[0] ? st->build : "unknown",
                 (unsigned)st->uptime_s,
                 st->firmware && st->firmware[0] ? st->firmware : "unknown",
                 rev, g_state,
                 g_error[0] ? g_error : "none",
                 st->controller && st->controller[0] ? st->controller : "none",
                 st->ids && st->ids[0] ? st->ids : "none",
                 st->pad && st->pad[0] ? st->pad : "absent",
                 (unsigned)st->reports,
                 (unsigned)st->connection_reports,
                 (unsigned)st->hid_buttons,
                 (unsigned)st->hid_pressed);

    if (n <= 0) return;
    if ((size_t)n >= sizeof(text)) n = (int)sizeof(text) - 1;

    (void)xcp_write_file(XCP_STATUS_PATH, text, (size_t)n);
}
