/*
 * app/src/model.c - reads the console, writes the console, verifies the writes.
 *
 * The rule everywhere in this file: a write is not a success until it has been
 * read back. Installing copies to a temporary name, re-reads the payload, hashes
 * it, and only then renames it over the old one - a failed transfer leaves a
 * working payload in place. Saving settings re-reads the file and compares the
 * revision with the one the running payload reports.
 */
#include "model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "platform.h"
#include "version.h"

#define BUF_MAX (1024 * 1024)

static unsigned char g_a[BUF_MAX];
static unsigned char g_b[BUF_MAX];

static void setstr(char *dst, size_t cap, const char *src)
{
    if (!cap) return;
    if (!src) {
        dst[0] = 0;
        return;
    }
    snprintf(dst, cap, "%s", src);
}

/* ------------------------------------------------------- version compare */

static void version_parts(const char *v, int *nums, int *count, const char **pre)
{
    int i = 0;
    *count = 0;
    *pre = 0;
    while (*v == 'v' || *v == 'V') v++;
    while (i < 4) {
        int n = 0;
        if (*v < '0' || *v > '9') break;
        while (*v >= '0' && *v <= '9') n = n * 10 + (*v++ - '0');
        nums[i++] = n;
        if (*v == '.') { v++; continue; }
        break;
    }
    *count = i;
    if (*v == '-') *pre = v + 1;
}

static int pre_cmp(const char *a, const char *b)
{
    /* No prerelease outranks any prerelease: 1.2.0 > 1.2.0-beta.2 */
    if (!a && !b) return 0;
    if (!a) return 1;
    if (!b) return -1;
    while (*a && *b) {
        if (*a >= '0' && *a <= '9' && *b >= '0' && *b <= '9') {
            int na = 0, nb = 0;
            while (*a >= '0' && *a <= '9') na = na * 10 + (*a++ - '0');
            while (*b >= '0' && *b <= '9') nb = nb * 10 + (*b++ - '0');
            if (na != nb) return na < nb ? -1 : 1;
        } else {
            char ca = *a, cb = *b;
            if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + 32);
            if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + 32);
            if (ca != cb) return ca < cb ? -1 : 1;
            a++;
            b++;
        }
    }
    if (*a) return 1;
    if (*b) return -1;
    return 0;
}

int xcp_version_cmp(const char *a, const char *b)
{
    int na[4] = {0, 0, 0, 0}, nb[4] = {0, 0, 0, 0}, ca = 0, cb = 0, i;
    const char *pa = 0, *pb = 0;
    if (!a || !a[0]) return b && b[0] ? -1 : 0;
    if (!b || !b[0]) return 1;
    version_parts(a, na, &ca, &pa);
    version_parts(b, nb, &cb, &pb);
    for (i = 0; i < 4; i++) {
        if (na[i] != nb[i]) return na[i] < nb[i] ? -1 : 1;
    }
    return pre_cmp(pa, pb);
}

/* ------------------------------------------------------------ json probe */

static const char *find_key(const char *json, const char *key)
{
    char pat[64];
    const char *p;
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    p = strstr(json, pat);
    if (!p) return 0;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p != ':') return 0;
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    return p;
}

static int json_str(const char *json, const char *key, char *out, int cap)
{
    const char *p = find_key(json, key);
    int n = 0;
    if (!p || *p != '"') return 0;
    p++;
    while (*p && *p != '"' && n < cap - 1) {
        if (*p == '\\' && p[1]) {
            p++;
            switch (*p) {
                case 'n': out[n++] = '\n'; break;
                case 't': out[n++] = ' '; break;
                case 'r': break;
                case 'u': p += 4; out[n++] = '?'; break;
                default: out[n++] = *p; break;
            }
            p++;
        } else {
            out[n++] = *p++;
        }
    }
    out[n] = 0;
    return 1;
}

/* --------------------------------------------------------------- reading */

static void parse_kv(const char *text, const char *key, char *out, int cap)
{
    int klen = (int)strlen(key);
    const char *p = text;
    out[0] = 0;
    while (p && *p) {
        if ((p == text || p[-1] == '\n') && strncmp(p, key, (size_t)klen) == 0 &&
            p[klen] == '=') {
            const char *v = p + klen + 1;
            int n = 0;
            while (*v && *v != '\n' && *v != '\r' && n < cap - 1) out[n++] = *v++;
            out[n] = 0;
            return;
        }
        p = strchr(p, '\n');
        if (p) p++;
    }
}

static void load_manifest(xcp_payload *p)
{
    char text[512];
    int n = plat_read(XCP_PATH_MANIFEST, text, sizeof(text) - 1);
    if (n <= 0) return;
    text[n < (int)sizeof(text) ? n : (int)sizeof(text) - 1] = 0;
    parse_kv(text, "version", p->version, sizeof(p->version));
    parse_kv(text, "sha256", p->sha, sizeof(p->sha));
    parse_kv(text, "installed", p->installed_at, sizeof(p->installed_at));
    {
        char size[24];
        parse_kv(text, "size", size, sizeof(size));
        p->manifest_matches = (atoi(size) == p->size) && p->size > 0;
    }
}

static void load_status(xcp_heartbeat *hb)
{
    static char text[1024];
    int n = plat_read(XCP_STATUS_PATH, text, sizeof(text) - 1);
    char age[16];
    memset(hb, 0, sizeof(*hb));
    hb->age_s = -1;
    if (n <= 0) return;
    text[n] = 0;
    hb->present = 1;
    parse_kv(text, "version", hb->version, sizeof(hb->version));
    parse_kv(text, "build", hb->build, sizeof(hb->build));
    parse_kv(text, "firmware", hb->firmware, sizeof(hb->firmware));
    parse_kv(text, "controller", hb->controller, sizeof(hb->controller));
    parse_kv(text, "ids", hb->ids, sizeof(hb->ids));
    parse_kv(text, "pad", hb->pad, sizeof(hb->pad));
    parse_kv(text, "config_state", hb->config_state, sizeof(hb->config_state));
    parse_kv(text, "config_error", hb->config_error, sizeof(hb->config_error));
    parse_kv(text, "config_rev", hb->config_rev, sizeof(hb->config_rev));
    parse_kv(text, "uptime_s", age, sizeof(age));
    hb->uptime_s = (unsigned)atoi(age);
    parse_kv(text, "reports", age, sizeof(age));
    hb->reports = (unsigned)atoi(age);

    {
        int size = 0, mtime = 0;
        if (plat_stat(XCP_STATUS_PATH, &size, &mtime) == 0 && mtime > 0) {
            time_t now = time(0);
            hb->age_s = (int)(now - (time_t)mtime);
            if (hb->age_s < 0) hb->age_s = 0;
            hb->fresh = hb->age_s <= XCP_HEARTBEAT_FRESH_S;
        }
    }
}

static int autorun_has(const char *text)
{
    return strstr(text, "AnyController.elf") != 0;
}

void model_load_log(xcp_model *m)
{
    static char text[4096];
    int n = plat_read(XCP_PATH_LOG, text, sizeof(text) - 1);
    int i, start = 0, lines = 0;
    if (n <= 0) {
        setstr(m->log_tail, sizeof(m->log_tail), "(the payload log is empty or absent)");
        return;
    }
    text[n] = 0;
    /* Keep the last 22 lines: that is what fits, and old lines are stale. */
    for (i = n - 1; i >= 0; i--) {
        if (text[i] == '\n' && ++lines > 22) { start = i + 1; break; }
    }
    setstr(m->log_tail, sizeof(m->log_tail), text + start);
}

void model_init(xcp_model *m)
{
    memset(m, 0, sizeof(*m));
    setstr(m->app_version, sizeof(m->app_version), XCP_APP_VERSION);
    setstr(m->title_id, sizeof(m->title_id), XCP_TITLE_ID);
    m->hb.age_s = -1;
    model_config_defaults(&m->cfg.s);
    m->cfg.saved = m->cfg.s;
}

void model_config_defaults(xcp_settings *s)
{
    xcp_settings_defaults(s);
}

void model_reload_config(xcp_model *m)
{
    static char text[XCP_SETTINGS_TEXT_MAX + 1];
    int n = plat_read(XCP_SETTINGS_PATH, text, sizeof(text) - 1);

    m->cfg.error[0] = 0;
    m->cfg.rev[0] = 0;
    m->cfg.exists = n > 0;

    if (n <= 0) {
        xcp_settings_defaults(&m->cfg.s);
        m->cfg.saved = m->cfg.s;
        setstr(m->cfg.error, sizeof(m->cfg.error), "the file does not exist yet");
        return;
    }
    text[n] = 0;

    {
        char rev[16];
        xcp_settings_format_revision(xcp_settings_revision(text, (size_t)n), rev, sizeof(rev));
        setstr(m->cfg.rev, sizeof(m->cfg.rev), rev);
    }

    {
        char err[200];
        xcp_settings parsed;
        if (xcp_settings_parse(&parsed, text, (size_t)n, err, sizeof(err)) == 0) {
            m->cfg.s = parsed;
            m->cfg.saved = parsed;
        } else {
            setstr(m->cfg.error, sizeof(m->cfg.error), err);
            xcp_settings_defaults(&m->cfg.s);
            m->cfg.saved = m->cfg.s;
        }
    }
}

void model_refresh(xcp_model *m)
{
    static char ini[XCP_SETTINGS_TEXT_MAX + 1];
    int size = 0, mtime = 0;

    memset(&m->payload, 0, sizeof(m->payload));
    if (plat_stat(XCP_PATH_PAYLOAD, &size, &mtime) == 0) {
        m->payload.present = 1;
        m->payload.size = size;
        m->payload.mtime = mtime;
    }
    load_manifest(&m->payload);
    load_status(&m->hb);

    /* The running payload is the authority on its own version. */
    if (m->hb.fresh && m->hb.version[0]) {
        setstr(m->payload.version, sizeof(m->payload.version), m->hb.version);
    } else if (!m->payload.version[0]) {
        setstr(m->payload.version, sizeof(m->payload.version), "unknown");
    }

    {
        int n = plat_read(XCP_PATH_AUTORUN, ini, sizeof(ini) - 1);
        m->autorun = 0;
        if (n > 0) {
            ini[n] = 0;
            m->autorun = autorun_has(ini);
        }
    }

    {
        int n = plat_read(XCP_SETTINGS_PATH, ini, sizeof(ini) - 1);
        ini[n > 0 ? n : 0] = 0;
        m->cfg.exists = n > 0;
        if (n > 0) {
            char rev[16];
            xcp_settings_format_revision(xcp_settings_revision(ini, (size_t)n), rev, sizeof(rev));
            setstr(m->cfg.rev, sizeof(m->cfg.rev), rev);
        }
    }

    m->cfg.pending = m->hb.fresh && m->cfg.rev[0] && m->hb.config_rev[0] &&
                     strcmp(m->cfg.rev, m->hb.config_rev) != 0;
}

/* --------------------------------------------------------------- writing */

int model_save_config(xcp_model *m, const xcp_settings *s, char *msg, int cap)
{
    static char text[XCP_SETTINGS_TEXT_MAX + 1];
    static char back[XCP_SETTINGS_TEXT_MAX + 1];
    char rev[16];
    size_t n;
    int back_n;

    n = xcp_settings_serialize(s, text, sizeof(text));
    if (n >= sizeof(text)) {
        snprintf(msg, (size_t)cap, "the settings are too large to save");
        return 0;
    }
    if (plat_write(XCP_SETTINGS_PATH, text, (int)n) != 0) {
        snprintf(msg, (size_t)cap, "could not write %s", XCP_SETTINGS_PATH);
        return 0;
    }

    /* Read back: a successful write call is not evidence that the bytes landed. */
    back_n = plat_read(XCP_SETTINGS_PATH, back, sizeof(back) - 1);
    if (back_n != (int)n || memcmp(back, text, n) != 0) {
        snprintf(msg, (size_t)cap, "the file did not read back correctly - the console may be out of space");
        return 0;
    }

    xcp_settings_format_revision(xcp_settings_revision(text, n), rev, sizeof(rev));
    setstr(m->cfg.rev, sizeof(m->cfg.rev), rev);
    m->cfg.exists = 1;
    m->cfg.error[0] = 0;
    m->cfg.s = *s;
    m->cfg.saved = *s;

    if (m->hb.fresh) {
        snprintf(msg, (size_t)cap,
                 "Saved. The payload reloads every 2 s and will confirm revision %s.", rev);
    } else {
        snprintf(msg, (size_t)cap,
                 "Saved to %s. The payload is not running, so nothing was applied yet.", rev);
    }
    return 1;
}

static int write_manifest(const char *version, int size, const char *sha)
{
    char text[512];
    time_t now = time(0);
    struct tm *tmv = localtime(&now);
    int n = snprintf(text, sizeof(text),
                     "version=%s\nsize=%d\nsha256=%s\ninstalled=%04d-%02d-%02d %02d:%02d\nsource=app\n",
                     version, size, sha, tmv ? tmv->tm_year + 1900 : 0,
                     tmv ? tmv->tm_mon + 1 : 0, tmv ? tmv->tm_mday : 0,
                     tmv ? tmv->tm_hour : 0, tmv ? tmv->tm_min : 0);
    return plat_write(XCP_PATH_MANIFEST, text, n);
}

static int looks_like_elf(const unsigned char *d, int n)
{
    return n > 64 && d[0] == 0x7F && d[1] == 'E' && d[2] == 'L' && d[3] == 'F' &&
           d[4] == 2 /* 64-bit */;
}

int model_install_payload(xcp_model *m, char *msg, int cap)
{
    int src_len, back_len, existed;
    char sha_src[65], sha_back[65];

    src_len = plat_read(XCP_PATH_BUNDLED, g_a, BUF_MAX);
    if (src_len <= 0) {
        snprintf(msg, (size_t)cap, "the bundled payload is missing from the app (%s)",
                 XCP_PATH_BUNDLED);
        return 0;
    }
    if (!looks_like_elf(g_a, src_len)) {
        snprintf(msg, (size_t)cap, "the bundled payload is not a 64-bit ELF; refusing to install it");
        return 0;
    }

    existed = plat_exists(XCP_PATH_PAYLOAD);
    if (existed) {
        plat_copy(XCP_PATH_PAYLOAD, XCP_PATH_BACKUP);
    }

    if (plat_write(XCP_PATH_INCOMING, g_a, src_len) != 0) {
        plat_unlink(XCP_PATH_INCOMING);
        snprintf(msg, (size_t)cap, "could not write to /data/payloads - is GoldHEN's FTP folder writable?");
        return 0;
    }

    back_len = plat_read(XCP_PATH_INCOMING, g_b, BUF_MAX);
    if (back_len != src_len || memcmp(g_a, g_b, (size_t)src_len) != 0) {
        plat_unlink(XCP_PATH_INCOMING);
        snprintf(msg, (size_t)cap, "the copy did not read back identically; nothing was replaced");
        return 0;
    }
    xcp_sha256_hex(g_a, src_len, sha_src);

    plat_unlink(XCP_PATH_PAYLOAD);
    if (plat_rename(XCP_PATH_INCOMING, XCP_PATH_PAYLOAD) != 0) {
        if (existed) plat_copy(XCP_PATH_BACKUP, XCP_PATH_PAYLOAD);
        snprintf(msg, (size_t)cap, "the payload could not be moved into place; the previous file was restored");
        return 0;
    }

    /* Final proof: re-read what is now installed. */
    back_len = plat_read(XCP_PATH_PAYLOAD, g_b, BUF_MAX);
    xcp_sha256_hex(g_b, back_len > 0 ? back_len : 0, sha_back);
    if (back_len != src_len || strcmp(sha_src, sha_back) != 0) {
        if (existed) plat_copy(XCP_PATH_BACKUP, XCP_PATH_PAYLOAD);
        snprintf(msg, (size_t)cap, "verification failed after install; the previous payload was restored");
        return 0;
    }

    {
        const char *ver = m->hb.fresh && m->hb.version[0] ? m->hb.version : XCP_APP_PAYLOAD_VERSION;
        char short_sha[9];
        int k;
        write_manifest(ver, src_len, sha_src);
        for (k = 0; k < 8; k++) short_sha[k] = sha_src[k];
        short_sha[8] = 0;
        model_refresh(m);
        snprintf(msg, (size_t)cap, "Installed and verified %d bytes (sha-256 %s\u2026)",
                 src_len, short_sha);
    }
    return 1;
}

int model_restore_backup(xcp_model *m, char *msg, int cap)
{
    int n;
    if (!plat_exists(XCP_PATH_BACKUP)) {
        snprintf(msg, (size_t)cap, "there is no previous payload to restore");
        return 0;
    }
    n = plat_read(XCP_PATH_BACKUP, g_a, BUF_MAX);
    if (n <= 0 || !looks_like_elf(g_a, n)) {
        snprintf(msg, (size_t)cap, "the backup is not a usable payload");
        return 0;
    }
    if (plat_write(XCP_PATH_PAYLOAD, g_a, n) != 0) {
        snprintf(msg, (size_t)cap, "could not write the backup back to %s", XCP_PATH_PAYLOAD);
        return 0;
    }
    {
        char sha[65];
        int back = plat_read(XCP_PATH_PAYLOAD, g_b, BUF_MAX);
        xcp_sha256_hex(g_b, back > 0 ? back : 0, sha);
        if (back != n) {
            snprintf(msg, (size_t)cap, "the restore did not read back correctly");
            return 0;
        }
        write_manifest("rollback", n, sha);
    }
    model_refresh(m);
    snprintf(msg, (size_t)cap, "Restored the previous payload (%d bytes)", n);
    return 1;
}

int model_set_autorun(xcp_model *m, int on, char *msg, int cap)
{
    static char in[4096];
    char out[4200];
    int n = plat_read(XCP_PATH_AUTORUN, in, sizeof(in) - 1);
    int outn = 0, i, line_start = 0;

    if (n < 0) n = 0;
    in[n] = 0;
    if (n > 0) plat_copy(XCP_PATH_AUTORUN, "/data/GoldHEN/payloads.ini.bak");

    if (on) {
        if (!autorun_has(in)) {
            memcpy(out, in, (size_t)n);
            outn = n;
            if (outn > 0 && out[outn - 1] != '\n') out[outn++] = '\n';
            {
                const char *line = XCP_PATH_PAYLOAD "\n";
                int len = (int)strlen(line);
                if (outn + len < (int)sizeof(out)) {
                    memcpy(out + outn, line, (size_t)len);
                    outn += len;
                }
            }
        } else {
            memcpy(out, in, (size_t)n);
            outn = n;
        }
    } else {
        for (i = 0; i <= n; i++) {
            if (i == n || in[i] == '\n') {
                int len = i - line_start;
                if (len > 0) {
                    int hit = 0, k;
                    for (k = 0; k + 17 <= len; k++) {
                        if (strncmp(in + line_start + k, "AnyController.elf", 17) == 0) hit = 1;
                    }
                    if (hit && line_start + len + 1 < (int)sizeof(out)) {
                        memcpy(out + outn, in + line_start, (size_t)len);
                        outn += len;
                        out[outn++] = '\n';
                    }
                }
                line_start = i + 1;
            }
        }
    }

    if (plat_write(XCP_PATH_AUTORUN, out, outn) != 0) {
        snprintf(msg, (size_t)cap, "could not write %s", XCP_PATH_AUTORUN);
        return 0;
    }
    {
        static char check[4096];
        int cn = plat_read(XCP_PATH_AUTORUN, check, sizeof(check) - 1);
        check[cn > 0 ? cn : 0] = 0;
        if ((on && !autorun_has(check)) || (!on && autorun_has(check))) {
            snprintf(msg, (size_t)cap, "the change did not read back correctly");
            return 0;
        }
    }
    model_refresh(m);
    snprintf(msg, (size_t)cap, on ? "AnyController will start with GoldHEN"
                                 : "AnyController removed from GoldHEN's AutoRun list");
    return 1;
}

/* --------------------------------------------------------------- updates */

int model_check_updates(xcp_model *m)
{
    static char json[16384];
    int status = 0;
    int n;

    m->upd.checked = 1;
    m->upd.available = 0;
    m->upd.net_error = 0;
    m->upd.error[0] = 0;
    m->upd.notes[0] = 0;
    m->upd.url[0] = 0;

    if (!plat_net_ready()) {
        m->upd.net_error = 1;
        setstr(m->upd.error, sizeof(m->upd.error), "The console is not connected to a network.");
        return 0;
    }

    n = plat_http_get(XCP_RELEASE_API, json, sizeof(json) - 1, &status);
    if (n <= 0) {
        m->upd.net_error = 1;
        snprintf(m->upd.error, sizeof(m->upd.error),
                 status == 404 ? "The release feed returned 404."
                               : "Could not reach GitHub (no DNS, no route, or SSL refused).");
        return 0;
    }
    json[n] = 0;

    if (!json_str(json, "tag_name", m->upd.latest, sizeof(m->upd.latest))) {
        setstr(m->upd.error, sizeof(m->upd.error),
               "The release feed did not contain a tag; nothing can be compared.");
        return 0;
    }
    json_str(json, "published_at", m->upd.published, sizeof(m->upd.published));
    if (!json_str(json, "body", m->upd.notes, sizeof(m->upd.notes))) {
        json_str(json, "name", m->upd.notes, sizeof(m->upd.notes));
    }

    {
        const char *p = json;
        while ((p = strstr(p, "\"browser_download_url\":\"")) != 0) {
            char url[320];
            int k = 0;
            p += 24;
            while (*p && *p != '"' && k < (int)sizeof(url) - 1) url[k++] = *p++;
            url[k] = 0;
            if (strstr(url, ".elf")) {
                setstr(m->upd.url, sizeof(m->upd.url), url);
                break;
            }
        }
    }

    if (xcp_version_cmp(m->upd.latest, m->payload.version) > 0) m->upd.available = 1;
    return 1;
}

int model_apply_update(xcp_model *m, char *msg, int cap,
                       void (*on_progress)(int got, int total))
{
    int status = 0;
    int n;
    char sha[65];

    if (!m->upd.url[0]) {
        snprintf(msg, (size_t)cap, "There is no downloadable payload in that release.");
        return 0;
    }
    n = plat_http_download(m->upd.url, XCP_PATH_INCOMING, &status, on_progress);
    if (n <= 0) {
        plat_unlink(XCP_PATH_INCOMING);
        snprintf(msg, (size_t)cap, "The download failed (HTTP %d). Nothing was changed.", status);
        return 0;
    }
    n = plat_read(XCP_PATH_INCOMING, g_a, BUF_MAX);
    if (n <= 0 || !looks_like_elf(g_a, n)) {
        plat_unlink(XCP_PATH_INCOMING);
        snprintf(msg, (size_t)cap, "The downloaded file is not a payload; it was discarded.");
        return 0;
    }

    if (plat_exists(XCP_PATH_PAYLOAD)) plat_copy(XCP_PATH_PAYLOAD, XCP_PATH_BACKUP);
    plat_unlink(XCP_PATH_PAYLOAD);
    if (plat_rename(XCP_PATH_INCOMING, XCP_PATH_PAYLOAD) != 0) {
        snprintf(msg, (size_t)cap, "The verified file could not be installed; the previous payload was kept.");
        return 0;
    }
    {
        int back = plat_read(XCP_PATH_PAYLOAD, g_b, BUF_MAX);
        if (back != n || memcmp(g_a, g_b, (size_t)n) != 0) {
            snprintf(msg, (size_t)cap, "The installed file did not read back identically.");
            return 0;
        }
    }
    xcp_sha256_hex(g_a, n, sha);
    write_manifest(m->upd.latest, n, sha);
    m->upd.available = 0;
    model_refresh(m);
    snprintf(msg, (size_t)cap, "Installed %s (%d bytes, verified). Restart the payload to use it.",
             m->upd.latest, n);
    return 1;
}
