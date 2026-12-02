/*
 * core/src/settings.c - reading and writing /data/AnyController.ini.
 *
 * The parser is deliberately small and strict about values, forgiving about
 * everything else: comments, blank lines, CRLF, unknown keys from a newer
 * version and inline `#` notes all pass through untouched. A bad *value* is an
 * error and names the key, because silently ignoring it is how a user ends up
 * with a setting that "does not work".
 *
 * Pure C: <string.h> and <stdio.h> (snprintf) only. No platform headers.
 */
#include "xcp/settings.h"
#include "xcp/pad_state.h"

#include <stdio.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Small helpers (no ctype: its tables are locale state the payload need not pull in)
 * ------------------------------------------------------------------------ */

static int xcp_is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static char xcp_lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static int xcp_ci_equal(const char *a, const char *b)
{
    while (*a && *b) {
        if (xcp_lower(*a) != xcp_lower(*b)) return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static size_t xcp_str_len(const char *s)
{
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

/* Copy `n` bytes into a NUL-terminated buffer, clipping to cap-1. */
static void xcp_copy_clip(char *dst, size_t cap, const char *src, size_t n)
{
    size_t i;

    if (cap == 0) return;
    for (i = 0; i < n && i + 1 < cap; i++) dst[i] = src[i];
    dst[i] = '\0';
}

/* Trim leading and trailing whitespace in place. Returns the new start. */
static char *xcp_trim(char *s)
{
    char  *end;
    size_t len;

    while (*s && xcp_is_space(*s)) s++;
    len = xcp_str_len(s);
    end = s + len;
    while (end > s && xcp_is_space(end[-1])) {
        end--;
        *end = '\0';
    }
    return s;
}

static int xcp_parse_uint(const char *v, uint32_t *out)
{
    uint32_t value = 0;
    size_t   i;

    if (!v || !*v) return -1;
    for (i = 0; v[i]; i++) {
        if (v[i] < '0' || v[i] > '9') return -1;
        uint32_t digit = (uint32_t)(v[i] - '0');
        if (value > (UINT32_MAX - digit) / 10u) return -1;
        value = value * 10u + digit;
    }
    *out = value;
    return 0;
}

static int xcp_parse_bool(const char *v, uint8_t *out)
{
    if (xcp_ci_equal(v, "true") || xcp_ci_equal(v, "yes") ||
        xcp_ci_equal(v, "on") || xcp_ci_equal(v, "1")) {
        *out = 1;
        return 0;
    }
    if (xcp_ci_equal(v, "false") || xcp_ci_equal(v, "no") ||
        xcp_ci_equal(v, "off") || xcp_ci_equal(v, "0")) {
        *out = 0;
        return 0;
    }
    return -1;
}

static int xcp_parse_tri(const char *v, uint8_t *out)
{
    if (xcp_ci_equal(v, "auto")) { *out = XCP_TRI_AUTO; return 0; }
    if (xcp_ci_equal(v, "on") || xcp_ci_equal(v, "true") ||
        xcp_ci_equal(v, "yes") || xcp_ci_equal(v, "1")) {
        *out = XCP_TRI_ON;
        return 0;
    }
    if (xcp_ci_equal(v, "off") || xcp_ci_equal(v, "false") ||
        xcp_ci_equal(v, "no") || xcp_ci_equal(v, "0")) {
        *out = XCP_TRI_OFF;
        return 0;
    }
    return -1;
}

static int xcp_set_error(char *err, size_t cap, const char *section,
                         const char *key, const char *msg)
{
    if (err && cap) {
        snprintf(err, cap, "%s.%s: %s", section, key, msg);
    }
    return -1;
}

/* ---------------------------------------------------------------------------
 * Defaults
 * ------------------------------------------------------------------------ */

void xcp_settings_defaults(xcp_settings *s)
{
    if (!s) return;

    memset(s, 0, sizeof(*s));
    s->schema            = XCP_SETTINGS_SCHEMA;
    s->notifications     = 1;
    s->capture_reports   = 400;
    s->idle_poll_ms      = 16;
    s->invert_left_y     = XCP_TRI_AUTO;
    s->invert_right_y    = XCP_TRI_AUTO;
    s->swap_ab           = 0;
    s->swap_xy           = 0;
    s->touchpad_chord    = 0;
    s->swap_shoulders    = 0;
    s->swap_triggers     = 0;
    s->manba_mode        = XCP_TRI_AUTO;
    s->stick_deadzone    = XCP_DEFAULT_STICK_DEADZONE;
    s->trigger_threshold = XCP_DEFAULT_TRIGGER_THRESHOLD;
}

int xcp_settings_schema_ok(uint32_t schema)
{
    return schema == XCP_SETTINGS_SCHEMA;
}

static const struct {
    const char *name;
    uint32_t bit;
} remappable[XCP_REMAP_COUNT] = {
    {"Cross", XCP_BTN_CROSS}, {"Circle", XCP_BTN_CIRCLE},
    {"Square", XCP_BTN_SQUARE}, {"Triangle", XCP_BTN_TRIANGLE},
    {"Up", XCP_BTN_UP}, {"Down", XCP_BTN_DOWN},
    {"Left", XCP_BTN_LEFT}, {"Right", XCP_BTN_RIGHT},
    {"L1", XCP_BTN_L1}, {"R1", XCP_BTN_R1},
    {"L3", XCP_BTN_L3}, {"R3", XCP_BTN_R3},
    {"Options", XCP_BTN_OPTIONS}, {"Share", XCP_BTN_SHARE},
    {"Touchpad", XCP_BTN_TOUCHPAD}
};

const char *xcp_hid_axis_source_name(unsigned selector)
{
    static const char *const names[] = {"Auto","X","Y","Z","Rx","Ry","Rz","Brake","Accelerator","Off"};
    return selector <= XCP_HID_AXIS_OFF ? names[selector] : names[0];
}

const char *xcp_hid_axis_output_name(unsigned index)
{
    static const char *const names[] = {"Left X","Left Y","Right X","Right Y","L2","R2"};
    return index < XCP_HID_AXIS_OUTPUTS ? names[index] : "";
}

const char *xcp_remap_name(unsigned selector)
{
    if (selector == XCP_REMAP_DEFAULT) return "Default";
    if (selector > XCP_REMAP_COUNT) return "Disabled";
    return remappable[selector - 1].name;
}

uint32_t xcp_remap_bit(unsigned selector)
{
    return selector && selector <= XCP_REMAP_COUNT ? remappable[selector - 1].bit : 0;
}

uint32_t xcp_remap_buttons(uint32_t buttons, const uint8_t map[XCP_REMAP_COUNT])
{
    uint32_t removed = 0, added = 0;
    for (unsigned i = 0; i < XCP_REMAP_COUNT; ++i) {
        unsigned target = map[i];
        if (target == XCP_REMAP_DEFAULT || !(buttons & remappable[i].bit)) continue;
        removed |= remappable[i].bit;
        if (target <= XCP_REMAP_COUNT) added |= remappable[target - 1].bit;
    }
    return (buttons & ~removed) | added;
}

/* ---------------------------------------------------------------------------
 * Parse
 * ------------------------------------------------------------------------ */

static int xcp_apply_key(xcp_settings *s, const char *section, const char *key,
                         const char *value, char *err, size_t err_cap)
{
    uint32_t num  = 0;
    uint8_t  flag = 0;

    if (xcp_str_len(section) == 0 || xcp_str_len(key) == 0) {
        return xcp_set_error(err, err_cap, section, key,
                             "needs a [section] and a key");
    }

    if (xcp_ci_equal(section, "general")) {
        if (xcp_ci_equal(key, "schema")) {
            if (xcp_parse_uint(value, &num) != 0) {
                return xcp_set_error(err, err_cap, section, key,
                                     "expected a whole number");
            }
            if (!xcp_settings_schema_ok(num)) {
                return xcp_set_error(err, err_cap, section, key,
                                     "unsupported schema (this build reads 1)");
            }
            s->schema = num;
            return 0;
        }
        if (xcp_ci_equal(key, "notifications")) {
            if (xcp_parse_bool(value, &flag) != 0) {
                return xcp_set_error(err, err_cap, section, key,
                                     "expected true or false");
            }
            s->notifications = flag;
            return 0;
        }
        if (xcp_ci_equal(key, "capture_reports")) {
            if (xcp_parse_uint(value, &num) != 0) {
                return xcp_set_error(err, err_cap, section, key,
                                     "expected a whole number");
            }
            if (num > XCP_SETTINGS_MAX_CAPTURE) {
                return xcp_set_error(err, err_cap, section, key,
                                     "outside 0..2000");
            }
            s->capture_reports = (uint16_t)num;
            return 0;
        }
        return 0; /* unknown key: a newer file must not break this build */
    }

    if (xcp_ci_equal(section, "input")) {
        if (xcp_ci_equal(key, "stick_deadzone")) {
            if (xcp_parse_uint(value, &num) != 0) {
                return xcp_set_error(err, err_cap, section, key,
                                     "expected a whole number");
            }
            if (num > 127u) {
                return xcp_set_error(err, err_cap, section, key,
                                     "outside 0..127");
            }
            s->stick_deadzone = (uint8_t)num;
            return 0;
        }
        if (xcp_ci_equal(key, "trigger_threshold")) {
            if (xcp_parse_uint(value, &num) != 0) {
                return xcp_set_error(err, err_cap, section, key,
                                     "expected a whole number");
            }
            if (num > 255u) {
                return xcp_set_error(err, err_cap, section, key,
                                     "outside 0..255");
            }
            s->trigger_threshold = (uint8_t)num;
            return 0;
        }
        if (xcp_ci_equal(key, "invert_left_y")) {
            if (xcp_parse_tri(value, &flag) != 0) {
                return xcp_set_error(err, err_cap, section, key,
                                     "expected auto, on or off");
            }
            s->invert_left_y = flag;
            return 0;
        }
        if (xcp_ci_equal(key, "invert_right_y")) {
            if (xcp_parse_tri(value, &flag) != 0) {
                return xcp_set_error(err, err_cap, section, key,
                                     "expected auto, on or off");
            }
            s->invert_right_y = flag;
            return 0;
        }
        if (xcp_ci_equal(key, "swap_ab")) {
            if (xcp_parse_bool(value, &flag) != 0) {
                return xcp_set_error(err, err_cap, section, key,
                                     "expected true or false");
            }
            s->swap_ab = flag;
            return 0;
        }
        if (xcp_ci_equal(key, "swap_shoulders") || xcp_ci_equal(key, "swap_triggers")) {
            if (xcp_parse_bool(value, &flag) != 0)
                return xcp_set_error(err, err_cap, section, key, "expected true or false");
            if (xcp_ci_equal(key, "swap_shoulders")) s->swap_shoulders = flag;
            else s->swap_triggers = flag;
            return 0;
        }
        if (xcp_ci_equal(key, "touchpad_chord")) {
            if (xcp_parse_bool(value, &flag) != 0)
                return xcp_set_error(err, err_cap, section, key, "expected true or false");
            s->touchpad_chord = flag;
            return 0;
        }
        if (xcp_ci_equal(key, "swap_xy")) {
            if (xcp_parse_bool(value, &flag) != 0) {
                return xcp_set_error(err, err_cap, section, key,
                                     "expected true or false");
            }
            s->swap_xy = flag;
            return 0;
        }
        return 0;
    }

    if (xcp_ci_equal(section, "hid_axes")) {
        for (unsigned i = 0; i < XCP_HID_AXIS_OUTPUTS; ++i) {
            if (!xcp_ci_equal(key, xcp_hid_axis_output_name(i))) continue;
            for (unsigned src = 0; src <= XCP_HID_AXIS_OFF; ++src) {
                if (xcp_ci_equal(value, xcp_hid_axis_source_name(src))) {
                    s->hid_axis_map[i] = (uint8_t)src;
                    return 0;
                }
            }
            return xcp_set_error(err, err_cap, section, key, "expected Auto, X/Y/Z/Rx/Ry/Rz, Brake, Accelerator or Off");
        }
        return 0;
    }

    if (xcp_ci_equal(section, "hid_buttons")) {
        if (xcp_parse_uint(key, &num) || !num || num > XCP_RAW_HID_BUTTONS)
            return xcp_set_error(err, err_cap, section, key, "expected HID usage 1..24");
        for (unsigned target = 0; target <= XCP_REMAP_DISABLED; ++target) {
            if (xcp_ci_equal(value, xcp_remap_name(target))) {
                s->hid_button_map[num - 1] = (uint8_t)target;
                return 0;
            }
        }
        return xcp_set_error(err, err_cap, section, key, "unknown destination button");
    }

    if (xcp_ci_equal(section, "buttons")) {
        for (unsigned source = 1; source <= XCP_REMAP_COUNT; ++source) {
            if (!xcp_ci_equal(key, xcp_remap_name(source))) continue;
            for (unsigned target = 0; target <= XCP_REMAP_DISABLED; ++target) {
                if (xcp_ci_equal(value, xcp_remap_name(target))) {
                    s->button_map[source - 1] = (uint8_t)target;
                    return 0;
                }
            }
            return xcp_set_error(err, err_cap, section, key, "unknown destination button");
        }
        return 0;
    }

    if (xcp_ci_equal(section, "compat")) {
        if (xcp_ci_equal(key, "manba_layout")) {
            if (xcp_parse_tri(value, &flag) != 0) {
                return xcp_set_error(err, err_cap, section, key,
                                     "expected auto, on or off");
            }
            s->manba_mode = flag;
            return 0;
        }
        return 0;
    }

    if (xcp_ci_equal(section, "performance")) {
        if (xcp_ci_equal(key, "idle_poll_ms")) {
            if (xcp_parse_uint(value, &num) != 0) {
                return xcp_set_error(err, err_cap, section, key,
                                     "expected a whole number");
            }
            if (num < XCP_SETTINGS_MIN_IDLE_MS ||
                num > XCP_SETTINGS_MAX_IDLE_MS) {
                return xcp_set_error(err, err_cap, section, key,
                                     "outside 4..100");
            }
            s->idle_poll_ms = (uint8_t)num;
            return 0;
        }
        return 0;
    }

    return 0; /* unknown section: same reasoning as an unknown key */
}

int xcp_settings_parse(xcp_settings *s, const char *text, size_t len,
                       char *err, size_t err_cap)
{
    xcp_settings work;
    char         section[32];
    char         line[256];
    size_t       pos = 0;

    if (!s) return -1;
    if (!text) len = 0;

    /* Parse into a copy: one bad value must not leave half a file applied. */
    work = *s;

    section[0] = '\0';

    while (pos < len) {
        size_t start = pos;
        size_t end   = pos;
        size_t len_line;
        char  *body;
        char  *eq;
        char  *key;
        char  *value;

        while (end < len && text[end] != '\n') end++;
        len_line = end - start;
        pos = (end < len) ? end + 1 : len;

        if (len_line >= sizeof(line)) {
            snprintf(err, err_cap, "a line is longer than 255 characters");
            return -1;
        }
        xcp_copy_clip(line, sizeof(line), text + start, len_line);

        body = xcp_trim(line);
        if (*body == '\0' || *body == '#' || *body == ';') continue;

        if (*body == '[') {
            char *close = strchr(body, ']');
            if (!close) {
                snprintf(err, err_cap, "line starting with '[' has no ']'");
                return -1;
            }
            xcp_copy_clip(section, sizeof(section), body + 1,
                          (size_t)(close - (body + 1)));
            xcp_trim(section);
            continue;
        }

        eq = strchr(body, '=');
        if (!eq) {
            snprintf(err, err_cap, "%s: expected 'key = value'", section);
            return -1;
        }
        *eq    = '\0';
        key    = xcp_trim(body);
        value  = xcp_trim(eq + 1);

        /* "key = # note" is a key with no value; treat it as absent. */
        if (*value == '#' || *value == ';') continue;

        if (xcp_apply_key(&work, section, key, value, err, err_cap) != 0) {
            return -1;
        }
    }

    *s = work;
    return 0;
}

/* ---------------------------------------------------------------------------
 * Serialize
 * ------------------------------------------------------------------------ */

typedef struct xcp_writer {
    char  *buf;
    size_t cap;
    size_t used;
} xcp_writer;

static void xcp_w_str(xcp_writer *w, const char *s)
{
    size_t n = xcp_str_len(s);

    if (w->buf && w->used + 1 < w->cap) {
        size_t room = w->cap - w->used - 1;
        size_t take = n < room ? n : room;
        memcpy(w->buf + w->used, s, take);
    }
    w->used += n;
}

static void xcp_w_uint(xcp_writer *w, uint32_t v)
{
    char tmp[12];
    snprintf(tmp, sizeof(tmp), "%u", (unsigned)v);
    xcp_w_str(w, tmp);
}

static void xcp_w_bool(xcp_writer *w, uint8_t v)
{
    xcp_w_str(w, v ? "true" : "false");
}

static void xcp_w_tri(xcp_writer *w, uint8_t v)
{
    if (v == XCP_TRI_ON)       xcp_w_str(w, "on");
    else if (v == XCP_TRI_OFF) xcp_w_str(w, "off");
    else                       xcp_w_str(w, "auto");
}

static void xcp_w_remap(xcp_writer *w, const uint8_t map[XCP_REMAP_COUNT])
{
    xcp_w_str(w, "\n[buttons]\n");
    for (unsigned i = 0; i < XCP_REMAP_COUNT; ++i) {
        xcp_w_str(w, xcp_remap_name(i + 1));
        xcp_w_str(w, " = ");
        xcp_w_str(w, xcp_remap_name(map[i]));
        xcp_w_str(w, "\n");
    }
}

size_t xcp_remap_serialize(const uint8_t map[XCP_REMAP_COUNT], char *out, size_t cap)
{
    xcp_writer writer = {out, cap, 0};
    xcp_w_remap(&writer, map);
    if (out && cap) out[writer.used < cap ? writer.used : cap - 1] = '\0';
    return writer.used;
}

size_t xcp_settings_serialize(const xcp_settings *s, char *out, size_t cap)
{
    xcp_writer w;

    w.buf  = out;
    w.cap  = cap;
    w.used = 0;

    xcp_w_str(&w,
        "# AnyController configuration\n"
        "# Written by the payload on first run and edited by the AnyController\n"
        "# Hub. The payload re-reads this file every 2 s, so saved changes apply\n"
        "# without restarting it.\n"
        "#\n"
        "# auto  = keep the default that this controller family needs\n"
        "# on/off = force it, whatever the family default is\n"
        "\n"
        "[general]\n"
        "schema = ");
    xcp_w_uint(&w, s->schema);
    xcp_w_str(&w, "\nnotifications = ");
    xcp_w_bool(&w, s->notifications);
    xcp_w_str(&w, "\ncapture_reports = ");
    xcp_w_uint(&w, s->capture_reports);

    xcp_w_str(&w, "\n\n[input]\nstick_deadzone = ");
    xcp_w_uint(&w, s->stick_deadzone);
    xcp_w_str(&w, "\ntrigger_threshold = ");
    xcp_w_uint(&w, s->trigger_threshold);
    xcp_w_str(&w, "\ninvert_left_y = ");
    xcp_w_tri(&w, s->invert_left_y);
    xcp_w_str(&w, "\ninvert_right_y = ");
    xcp_w_tri(&w, s->invert_right_y);
    xcp_w_str(&w, "\nswap_ab = ");
    xcp_w_bool(&w, s->swap_ab);
    xcp_w_str(&w, "\nswap_xy = ");
    xcp_w_bool(&w, s->swap_xy);
    xcp_w_str(&w, "\ntouchpad_chord = ");
    xcp_w_bool(&w, s->touchpad_chord);
    xcp_w_str(&w, "\nswap_shoulders = ");
    xcp_w_bool(&w, s->swap_shoulders);
    xcp_w_str(&w, "\nswap_triggers = ");
    xcp_w_bool(&w, s->swap_triggers);

    xcp_w_str(&w, "\n");
    xcp_w_remap(&w, s->button_map);
    xcp_w_str(&w, "\n[hid_buttons]\n");
    for (unsigned i = 0; i < XCP_RAW_HID_BUTTONS; ++i) {
        if (s->hid_button_map[i] == XCP_REMAP_DEFAULT) continue;
        xcp_w_uint(&w, i + 1);
        xcp_w_str(&w, " = ");
        xcp_w_str(&w, xcp_remap_name(s->hid_button_map[i]));
        xcp_w_str(&w, "\n");
    }
    xcp_w_str(&w, "\n[hid_axes]\n");
    for (unsigned i = 0; i < XCP_HID_AXIS_OUTPUTS; ++i) {
        if (!s->hid_axis_map[i]) continue;
        xcp_w_str(&w, xcp_hid_axis_output_name(i));
        xcp_w_str(&w, " = ");
        xcp_w_str(&w, xcp_hid_axis_source_name(s->hid_axis_map[i]));
        xcp_w_str(&w, "\n");
    }
    xcp_w_str(&w, "\n[compat]\nmanba_layout = ");
    xcp_w_tri(&w, s->manba_mode);

    xcp_w_str(&w, "\n\n[performance]\nidle_poll_ms = ");
    xcp_w_uint(&w, s->idle_poll_ms);
    xcp_w_str(&w, "\n");

    if (w.buf && w.cap) {
        size_t nul = w.used < w.cap ? w.used : w.cap - 1;
        w.buf[nul] = '\0';
    }
    return w.used;
}

/* ---------------------------------------------------------------------------
 * Revision
 * ------------------------------------------------------------------------ */

uint32_t xcp_settings_revision(const char *text, size_t len)
{
    uint32_t hash = 2166136261u;
    size_t   i;

    if (!text) return 0;
    for (i = 0; i < len; i++) {
        hash ^= (uint32_t)(uint8_t)text[i];
        hash *= 16777619u;
    }
    return hash;
}

void xcp_settings_format_revision(uint32_t rev, char *out, size_t cap)
{
    if (!out || cap == 0) return;
    snprintf(out, cap, "%08X", (unsigned)rev);
}

/* ---------------------------------------------------------------------------
 * Applying to a decoder config
 * ------------------------------------------------------------------------ */

void xcp_settings_apply(const xcp_settings *s, xcp_config *cfg)
{
    if (!s || !cfg) return;

    cfg->stick_deadzone    = s->stick_deadzone;
    cfg->trigger_threshold = s->trigger_threshold;
    cfg->swap_ab           = s->swap_ab;
    cfg->swap_xy           = s->swap_xy;
    cfg->touchpad_chord    = s->touchpad_chord;
    cfg->swap_shoulders    = s->swap_shoulders;
    cfg->swap_triggers     = s->swap_triggers;
    memcpy(cfg->button_map, s->button_map, sizeof(cfg->button_map));

    if (s->invert_left_y == XCP_TRI_ON)       cfg->invert_left_y = 1;
    else if (s->invert_left_y == XCP_TRI_OFF) cfg->invert_left_y = 0;

    if (s->invert_right_y == XCP_TRI_ON)       cfg->invert_right_y = 1;
    else if (s->invert_right_y == XCP_TRI_OFF) cfg->invert_right_y = 0;

    if (s->manba_mode == XCP_TRI_ON)       cfg->manba_post_switch_layout = 1;
    else if (s->manba_mode == XCP_TRI_OFF) cfg->manba_post_switch_layout = 0;
}
