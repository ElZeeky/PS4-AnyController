/*
 * xcp/settings.h - the user-facing configuration file.
 *
 * Before this existed the decoder knobs were compile-time only: changing the
 * deadzone meant rebuilding the payload. Now they live in one plain-text file
 * that the payload reads on start and re-reads while it runs, and that the
 * companion app edits over FTP. One source of truth, one format, both sides.
 *
 * Why INI and not JSON
 * --------------------
 *  * The payload has no JSON parser and no malloc-heavy libc: the only libc
 *    symbols it resolves are the printf family plus memset/memcpy. A JSON
 *    subset parser would be more code and more failure modes than a line
 *    scanner over `key = value`.
 *  * The file has to be editable by hand over FTP when the companion is not
 *    available, and it has to survive a partially written upload. A line-based
 *    format degrades one setting at a time; a truncated JSON document is
 *    entirely unreadable.
 *  * Python's stdlib can read and write it with no dependency at all.
 *
 * Everything here is pure C: no platform headers, no allocation, no floats, so
 * the same code is unit tested on the PC and linked into the payload unchanged.
 */
#ifndef XCP_SETTINGS_H
#define XCP_SETTINGS_H

#include <stddef.h>
#include <stdint.h>

#include "xcp/config.h"

/* Bumped only when a change cannot be read by an older parser. */
#define XCP_SETTINGS_SCHEMA 1u

/*
 * Files on the console. Everything lives directly in /data, next to the log the
 * payload already writes, because a payload cannot rely on being able to create
 * a directory and /data itself is known to exist.
 */
#define XCP_SETTINGS_PATH "/data/AnyController.ini"
#define XCP_STATUS_PATH   "/data/AnyController.status"

/* Largest file this parser accepts. The generated file is well under 1 KiB. */
#define XCP_SETTINGS_TEXT_MAX 4096u

#define XCP_SETTINGS_MAX_CAPTURE 2000u
#define XCP_SETTINGS_MIN_IDLE_MS 4u
#define XCP_SETTINGS_MAX_IDLE_MS 100u

/*
 * Three-state settings. AUTO is not the same as OFF: it means "whatever this
 * controller family needs", which is how the payload behaved before the file
 * existed (Xbox needs inverted Y, DualSense does not). Writing `false` there
 * would silently break every DualSense, so the file speaks in auto/on/off.
 */
#define XCP_TRI_AUTO 0u
#define XCP_TRI_ON   1u
#define XCP_TRI_OFF  2u

typedef struct xcp_settings {
    uint32_t   schema;            /* XCP_SETTINGS_SCHEMA when the file is current */
    uint8_t    notifications;     /* on-screen notices on connect/disconnect */
    uint16_t   capture_reports;   /* 0 disables the --play capture entirely */
    uint8_t    idle_poll_ms;      /* something is open but no input is arriving */
    uint8_t    invert_left_y;     /* XCP_TRI_* */
    uint8_t    invert_right_y;    /* XCP_TRI_* */
    uint8_t    swap_ab;           /* plain boolean: no family default differs */
    uint8_t    swap_xy;
    uint8_t    touchpad_chord;
    uint8_t    swap_shoulders;
    uint8_t    swap_triggers;
    uint8_t    manba_mode;        /* XCP_TRI_*: force the post-Switch workaround */
    uint8_t    stick_deadzone;
    uint8_t    trigger_threshold;
    uint8_t    button_map[XCP_REMAP_COUNT];
    uint8_t    hid_button_map[XCP_RAW_HID_BUTTONS];
    uint8_t    hid_axis_map[XCP_HID_AXIS_OUTPUTS];
} xcp_settings;

/* Selectors 1..XCP_REMAP_COUNT name a source or destination. */
const char *xcp_remap_name(unsigned selector);
const char *xcp_hid_axis_source_name(unsigned selector);
const char *xcp_hid_axis_output_name(unsigned index);
uint32_t xcp_remap_bit(unsigned selector);
uint32_t xcp_remap_buttons(uint32_t buttons, const uint8_t map[XCP_REMAP_COUNT]);
size_t xcp_remap_serialize(const uint8_t map[XCP_REMAP_COUNT], char *out, size_t cap);

/* The documented defaults. Same values as the decoders used before. */
void xcp_settings_defaults(xcp_settings *s);

/*
 * Parse `len` bytes of INI text into `s`. `s` is only modified on success, so a
 * corrupt file leaves the caller's last-good settings in place.
 *
 * Returns 0 on success, -1 on error with a one-line reason in `err` naming the
 * offending key, e.g. "input.stick_deadzone: 200 is outside 0..127".
 */
int xcp_settings_parse(xcp_settings *s, const char *text, size_t len,
                       char *err, size_t err_cap);

/*
 * Render `s` as the documented file, including its header comment. Returns the
 * length that would be written (like snprintf), so a caller with a short buffer
 * can detect truncation by comparing against `cap`.
 */
size_t xcp_settings_serialize(const xcp_settings *s, char *out, size_t cap);

/*
 * FNV-1a over the raw bytes. The companion writes the file, the payload echoes
 * this number back in its status file, and the companion compares the two: that
 * is how "the payload really read the file I just saved" is verified instead of
 * assumed.
 */
uint32_t xcp_settings_revision(const char *text, size_t len);

/* Same number as 8 upper-case hex characters, for the status file and logs. */
void xcp_settings_format_revision(uint32_t rev, char *out, size_t cap);

/*
 * Overlay the settings onto a config that was just built for a controller
 * family. AUTO entries keep the family default; explicit ones overwrite it.
 */
void xcp_settings_apply(const xcp_settings *s, xcp_config *cfg);

/* Is `schema` a file this build understands? */
int xcp_settings_schema_ok(uint32_t schema);

#endif /* XCP_SETTINGS_H */
