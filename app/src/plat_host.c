/*
 * app/src/plat_host.c - the platform layer for the preview renderer.
 *
 * It exists so the exact UI code that ships can be rendered on a PC and looked
 * at: files come from a fixture directory (XCP_HOST_ROOT), the pad comes from
 * XCP_HOST_PAD (a small text script), and there is no network - which makes the
 * "offline" states visible instead of theoretical.
 *
 * It is never linked into eboot.bin.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sys/stat.h>
#include <time.h>

#include "platform.h"

static uint32_t g_fb[1920 * 1080];
static pad_state g_pad;
static double g_time0;
static int g_time0_set;
static char g_root[512];
static char g_log_path[600];

static const char *rooted(const char *path, char *out, size_t cap)
{
    snprintf(out, cap, "%s%s", g_root, path);
    return out;
}

int plat_init(void)
{
    const char *r = getenv("XCP_HOST_ROOT");
    const char *pad = getenv("XCP_HOST_PAD");
    snprintf(g_root, sizeof(g_root), "%s", r ? r : "build/host-root");
    snprintf(g_log_path, sizeof(g_log_path), "%s/data/AnyController.app.log", g_root);
    g_time0_set = 0;

    memset(&g_pad, 0, sizeof(g_pad));
    g_pad.connected = 1;
    if (pad) {
        FILE *f = fopen(pad, "rb");
        if (f) {
            char line[128];
            while (fgets(line, sizeof(line), f)) {
                unsigned b = 0;
                if (sscanf(line, "buttons=%x", &b) == 1) g_pad.buttons = b;
                if (sscanf(line, "lx=%d ly=%d rx=%d ry=%d", &g_pad.lx, &g_pad.ly,
                           &g_pad.rx, &g_pad.ry) == 4) { }
            }
            fclose(f);
        }
    }
    return 0;
}

void plat_shutdown(void) {}

uint32_t *plat_frame_begin(void) { return g_fb; }
void plat_frame_end(void) {}
int plat_width(void) { return 1920; }
int plat_height(void) { return 1080; }

void plat_pad(pad_state *out) { *out = g_pad; }

double plat_time(void)
{
    if (!g_time0_set) { g_time0 = 0; g_time0_set = 1; }
    return (double)clock() / (double)CLOCKS_PER_SEC;
}

void plat_sleep_ms(int ms) { (void)ms; }

int plat_read(const char *path, void *buf, int cap)
{
    char full[700];
    FILE *f = fopen(rooted(path, full, sizeof(full)), "rb");
    int n;
    if (!f) return -1;
    n = (int)fread(buf, 1, (size_t)cap, f);
    fclose(f);
    return n;
}

int plat_write(const char *path, const void *buf, int len)
{
    char full[700];
    FILE *f = fopen(rooted(path, full, sizeof(full)), "wb");
    int n;
    if (!f) return -1;
    n = (int)fwrite(buf, 1, (size_t)len, f);
    fclose(f);
    return n == len ? 0 : -1;
}

int plat_append(const char *path, const void *buf, int len)
{
    char full[700];
    FILE *f = fopen(rooted(path, full, sizeof(full)), "ab");
    int n;
    if (!f) return -1;
    n = (int)fwrite(buf, 1, (size_t)len, f);
    fclose(f);
    return n == len ? 0 : -1;
}

int plat_exists(const char *path)
{
    char full[700];
    FILE *f = fopen(rooted(path, full, sizeof(full)), "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

int plat_stat(const char *path, int *size, int *mtime)
{
    char full[700];
    struct stat st;
    if (stat(rooted(path, full, sizeof(full)), &st) != 0) return -1;
    if (size) *size = (int)st.st_size;
    if (mtime) *mtime = (int)st.st_mtime;
    return 0;
}

int plat_unlink(const char *path)
{
    char full[700];
    return remove(rooted(path, full, sizeof(full))) == 0 ? 0 : -1;
}

int plat_copy(const char *src, const char *dst)
{
    static char buf[64 * 1024];
    char fs[700], fd[700];
    FILE *in = fopen(rooted(src, fs, sizeof(fs)), "rb");
    FILE *out;
    size_t n;
    if (!in) return -1;
    out = fopen(rooted(dst, fd, sizeof(fd)), "wb");
    if (!out) { fclose(in); return -1; }
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, n, out);
    fclose(in);
    fclose(out);
    return 0;
}

int plat_rename(const char *from, const char *to)
{
    char ff[700], ft[700];
    return rename(rooted(from, ff, sizeof(ff)), rooted(to, ft, sizeof(ft))) == 0 ? 0 : -1;
}

void plat_log(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    fputs(buf, stdout);
    fputc('\n', stdout);
}

int plat_net_ready(void) { return 0; }

int plat_http_get(const char *url, char *buf, int cap, int *http_status)
{
    (void)url; (void)buf; (void)cap;
    if (http_status) *http_status = 0;
    return -1;
}

int plat_http_download(const char *url, const char *dest, int *http_status,
                       void (*on_progress)(int got, int total))
{
    (void)url; (void)dest; (void)on_progress;
    if (http_status) *http_status = 0;
    return -1;
}
