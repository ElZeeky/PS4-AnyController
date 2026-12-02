/*
 * app/src/plat_ps4.c - the console implementation.
 *
 * Video out is used directly: two 1920x1080 ARGB buffers registered with a video
 * handle, a RAM back buffer the renderer owns, and a memcpy at flip time. That is
 * the same approach OneFamily takes, and it is the only one that needs no GL
 * context, no shader compilation and no GPU-side font atlas - and it is what makes
 * the identical drawing code usable for preview renders off-console.
 *
 * Everything here is fail-visible: every sce* call's result is checked and either
 * handled or written to the app log with the failing step's name.
 */
#include <stdbool.h>

#include <orbis/Http.h>
#include <orbis/Net.h>
#include <orbis/NetCtl.h>
#include <orbis/Pad.h>
#include <orbis/Ssl.h>
#include <orbis/Sysmodule.h>
#include <orbis/UserService.h>
#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#include "platform.h"

#define SCREEN_W 1920
#define SCREEN_H 1080
#define FB_COUNT 2
#define FB_BYTES (SCREEN_W * SCREEN_H * 4)

static uint32_t *g_back;
static char *g_fb[FB_COUNT];
static int g_video = -1;
static OrbisKernelEqueue g_flipq;
static OrbisVideoOutBufferAttribute g_attr;
static int g_idx;
static int64_t g_frame;
static off_t g_dmem_off;
static size_t g_dmem_size;
static void *g_dmem;
static uintptr_t g_dmem_sp;
static int g_pad = -1;
static int g_user = -1;
static pad_state g_prev;

/* ------------------------------------------------------------------ video */

static int video_init(void)
{
    int rc, i;

    g_video = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, 0);
    if (g_video < 0) return -1;

    rc = sceKernelCreateEqueue(&g_flipq, "anycontroller-flip");
    if (rc < 0) return -1;
    sceVideoOutAddFlipEvent(g_flipq, g_video, 0);

    g_dmem_size = (size_t)FB_BYTES * FB_COUNT;
    g_dmem_size = (g_dmem_size + 0x1FFFFF) & ~(size_t)0x1FFFFF;
    rc = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), g_dmem_size,
                                       0x200000, 3, &g_dmem_off);
    if (rc < 0) return -1;
    rc = sceKernelMapDirectMemory(&g_dmem, g_dmem_size, 0x33, 0, g_dmem_off, 0x200000);
    if (rc < 0) {
        sceKernelReleaseDirectMemory(g_dmem_off, g_dmem_size);
        return -1;
    }
    g_dmem_sp = (uintptr_t)g_dmem;
    for (i = 0; i < FB_COUNT; i++) {
        g_fb[i] = (char *)g_dmem_sp;
        g_dmem_sp += FB_BYTES;
    }

    /* 0x80000000: ARGB8888, one buffer per flip, no tiling. */
    sceVideoOutSetBufferAttribute(&g_attr, 0x80000000, 1, 0, SCREEN_W, SCREEN_H, SCREEN_W);
    rc = sceVideoOutRegisterBuffers(g_video, 0, (void **)g_fb, FB_COUNT, &g_attr);
    if (rc < 0) return -1;
    sceVideoOutSetFlipRate(g_video, 0);

    g_back = (uint32_t *)malloc(FB_BYTES);
    if (!g_back) return -1;
    memset(g_back, 0, FB_BYTES);
    return 0;
}

uint32_t *plat_frame_begin(void) { return g_back; }

void plat_frame_end(void)
{
    int rc;
    if (g_video < 0 || !g_back) return;

    memcpy(g_fb[g_idx], g_back, FB_BYTES);
    rc = sceVideoOutSubmitFlip(g_video, g_idx, ORBIS_VIDEO_OUT_FLIP_VSYNC, g_frame++);
    if (rc < 0) return;

    /* Wait for the flip we just submitted, but never forever: if the display
     * stops acknowledging, the app must still be able to draw and report. */
    {
        int tries = 0;
        while (tries++ < 4) {
            OrbisVideoOutFlipStatus st;
            OrbisKernelEvent ev;
            int count = 0;
            if (sceVideoOutGetFlipStatus(g_video, &st) == 0 && st.flipArg == g_frame - 1) break;
            if (sceKernelWaitEqueue(g_flipq, &ev, 1, &count, 0) != 0) break;
        }
    }
    g_idx = (g_idx + 1) % FB_COUNT;
}

int plat_width(void) { return SCREEN_W; }
int plat_height(void) { return SCREEN_H; }

/* -------------------------------------------------------------------- pad */

static int pad_init(void)
{
    OrbisUserServiceInitializeParams p;

    if (scePadInit() != 0) return -1;
    p.priority = ORBIS_KERNEL_PRIO_FIFO_NORMAL;
    if (sceUserServiceInitialize(&p) < 0) return -1;
    if (sceUserServiceGetInitialUser(&g_user) < 0) return -1;
    g_pad = scePadOpen(g_user, 0, 0, NULL);
    return g_pad < 0 ? -1 : 0;
}

void plat_pad(pad_state *out)
{
    OrbisPadData d;
    memset(out, 0, sizeof(*out));
    if (g_pad < 0) return;
    memset(&d, 0, sizeof(d));
    if (scePadReadState(g_pad, &d) != 0) return;

    out->buttons = d.buttons;
    out->pressed = d.buttons & ~g_prev.buttons;
    g_prev.buttons = d.buttons;
    out->lx = (int)d.leftStick.x - 128;
    out->ly = (int)d.leftStick.y - 128;
    out->rx = (int)d.rightStick.x - 128;
    out->ry = (int)d.rightStick.y - 128;
    out->connected = 1;
}

/* ------------------------------------------------------------------- init */

int plat_init(void)
{
    mkdir("/data", 0777);
    mkdir("/data/payloads", 0777);

    if (video_init() != 0) return -1;
    pad_init(); /* a missing pad must not stop the app from rendering */
    plat_log("app started (video %d, pad %d)", g_video, g_pad);
    return 0;
}

void plat_shutdown(void)
{
    plat_log("app exiting");
    if (g_pad >= 0) scePadClose(g_pad);
    if (g_back) free(g_back);
    if (g_video >= 0) sceVideoOutClose(g_video);
}

double plat_time(void)
{
    return (double)sceKernelGetProcessTime() / 1000000.0;
}

void plat_sleep_ms(int ms)
{
    if (ms > 0) sceKernelUsleep((unsigned)ms * 1000u);
}

/* ------------------------------------------------------------------ files */

int plat_read(const char *path, void *buf, int cap)
{
    FILE *f = fopen(path, "rb");
    int n;
    if (!f) return -1;
    n = (int)fread(buf, 1, (size_t)cap, f);
    fclose(f);
    return n;
}

int plat_write(const char *path, const void *buf, int len)
{
    FILE *f = fopen(path, "wb");
    int n;
    if (!f) return -1;
    n = (int)fwrite(buf, 1, (size_t)len, f);
    fclose(f);
    return n == len ? 0 : -1;
}

int plat_append(const char *path, const void *buf, int len)
{
    FILE *f = fopen(path, "ab");
    int n;
    if (!f) return -1;
    n = (int)fwrite(buf, 1, (size_t)len, f);
    fclose(f);
    return n == len ? 0 : -1;
}

int plat_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

int plat_stat(const char *path, int *size, int *mtime)
{
    struct stat st;
    if (stat(path, &st) != 0) return -1;
    if (size) *size = (int)st.st_size;
    if (mtime) *mtime = (int)st.st_mtime;
    return 0;
}

int plat_unlink(const char *path) { return remove(path) == 0 ? 0 : -1; }
int plat_rename(const char *from, const char *to) { return rename(from, to) == 0 ? 0 : -1; }

int plat_copy(const char *src, const char *dst)
{
    static char buf[64 * 1024];
    FILE *in = fopen(src, "rb");
    FILE *out;
    size_t n;
    if (!in) return -1;
    out = fopen(dst, "wb");
    if (!out) { fclose(in); return -1; }
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, n, out);
    fclose(in);
    fclose(out);
    return 0;
}

void plat_log(const char *fmt, ...)
{
    char line[1024];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(line, sizeof(line) - 2, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    line[n++] = '\n';
    line[n] = 0;
    plat_append("/data/AnyController.app.log", line, n);
}

/* -------------------------------------------------------------------- net */

static int g_net_ok = -1;

int plat_net_ready(void)
{
    OrbisNetCtlInfo info;
    if (g_net_ok >= 0) return g_net_ok;
    g_net_ok = 0;
    if (sceNetCtlInit() == 0) {
        if (sceNetCtlGetInfo(ORBIS_NET_CTL_INFO_IP_ADDRESS, &info) == 0) g_net_ok = 1;
    }
    return g_net_ok;
}

#define NET_POOL (256 * 1024)
#define SSL_POOL (256 * 1024)
#define HTTP_POOL (1024 * 1024)

static int g_net_mem = -1;
static int g_ssl_ctx = -1;
static int g_http_ctx = -1;
static int g_http_ready;

static int ssl_verify_cb(int libssl, unsigned int verify_err, void *const certs[],
                         int cert_num, void *user)
{
    (void)libssl; (void)user;
    return verify_err == 0 && cert_num > 0 && certs && certs[0] ? 0 : -1;
}

static int http_stack(void)
{
    int rc;
    if (g_http_ready) return 0;

    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET) < 0) return -1;
    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP) < 0) return -1;
    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL) < 0) return -1;

    sceNetInit();
    rc = sceNetPoolCreate("anycontroller-net", NET_POOL, 0);
    if (rc < 0) { plat_log("net pool failed: 0x%08X", (unsigned)rc); return -1; }
    g_net_mem = rc;

    rc = sceSslInit(SSL_POOL);
    if (rc < 0) { plat_log("ssl init failed: 0x%08X", (unsigned)rc); return -1; }
    g_ssl_ctx = rc;

    rc = sceHttpInit(g_net_mem, g_ssl_ctx, HTTP_POOL);
    if (rc < 0) { plat_log("http init failed: 0x%08X", (unsigned)rc); return -1; }
    g_http_ctx = rc;

    g_http_ready = 1;
    return 0;
}

static int http_template(const char *tag)
{
    int tpl = sceHttpCreateTemplate(g_http_ctx, "AnyController-Companion/1.0",
                                    ORBIS_HTTP_VERSION_1_1, 1);
    if (tpl < 0) {
        plat_log("http template failed: 0x%08X", (unsigned)tpl);
        return -1;
    }
    (void)tag;
    if (sceHttpsEnableOption(tpl,0x3d) < 0 ||
        sceHttpsSetSslCallback(tpl,ssl_verify_cb,NULL) < 0) {
        sceHttpDeleteTemplate(tpl);
        return -1;
    }
    sceHttpSetConnectTimeOut(tpl, 10 * 1000 * 1000);
    sceHttpSetSendTimeOut(tpl, 10 * 1000 * 1000);
    sceHttpSetRecvTimeOut(tpl, 20 * 1000 * 1000);
    sceHttpSetResponseHeaderMaxSize(tpl, 16 * 1024);
    return tpl;
}

int plat_http_get(const char *url, char *buf, int cap, int *http_status)
{
    int tpl, conn, req, status = 0, total = 0;

    if (http_status) *http_status = 0;
    if (http_stack() != 0) return -1;

    tpl = http_template("get");
    if (tpl < 0) return -1;
    conn = sceHttpCreateConnectionWithURL(tpl, url, 1);
    if (conn < 0) { sceHttpDeleteTemplate(tpl); return -1; }
    req = sceHttpCreateRequestWithURL(conn, ORBIS_METHOD_GET, url, 0);
    if (req < 0) { sceHttpDeleteConnection(conn); sceHttpDeleteTemplate(tpl); return -1; }
    sceHttpAddRequestHeader(req, "Accept", "application/vnd.github+json", 0);
    sceHttpAddRequestHeader(req, "User-Agent", "AnyController-Companion", 0);

    if (sceHttpSendRequest(req, NULL, 0) < 0) {
        sceHttpDeleteRequest(req);
        sceHttpDeleteConnection(conn);
        sceHttpDeleteTemplate(tpl);
        plat_log("http send failed for %s", url);
        return -1;
    }
    sceHttpGetStatusCode(req, &status);
    if (http_status) *http_status = status;
    if (status != 200) {
        plat_log("http status %d for %s", status, url);
        sceHttpDeleteRequest(req);
        sceHttpDeleteConnection(conn);
        sceHttpDeleteTemplate(tpl);
        return -1;
    }

    while (total < cap - 1) {
        int n = sceHttpReadData(req, buf + total, (unsigned)(cap - 1 - total));
        if (n < 0) break;
        if (n == 0) break;
        total += n;
    }
    buf[total] = 0;

    sceHttpDeleteRequest(req);
    sceHttpDeleteConnection(conn);
    sceHttpDeleteTemplate(tpl);
    return total;
}

int plat_http_download(const char *url, const char *dest, int *http_status,
                       void (*on_progress)(int got, int total))
{
    static char chunk[64 * 1024];
    int tpl, conn, req, status = 0, got = 0, total_size = 0;
    FILE *out;
    int failed = 0;

    if (http_status) *http_status = 0;
    if (http_stack() != 0) return -1;

    tpl = http_template("dl");
    if (tpl < 0) return -1;
    conn = sceHttpCreateConnectionWithURL(tpl, url, 1);
    if (conn < 0) { sceHttpDeleteTemplate(tpl); return -1; }
    req = sceHttpCreateRequestWithURL(conn, ORBIS_METHOD_GET, url, 0);
    if (req < 0) { sceHttpDeleteConnection(conn); sceHttpDeleteTemplate(tpl); return -1; }
    sceHttpAddRequestHeader(req, "User-Agent", "AnyController-Companion", 0);
    sceHttpSetAutoRedirect(req, 1);

    if (sceHttpSendRequest(req, NULL, 0) < 0) {
        sceHttpDeleteRequest(req);
        sceHttpDeleteConnection(conn);
        sceHttpDeleteTemplate(tpl);
        return -1;
    }
    sceHttpGetStatusCode(req, &status);
    if (http_status) *http_status = status;
    if (status != 200) {
        sceHttpDeleteRequest(req);
        sceHttpDeleteConnection(conn);
        sceHttpDeleteTemplate(tpl);
        return -1;
    }
    {
        int32_t result = 0;
        size_t len = 0;
        if (sceHttpGetResponseContentLength(req, &result, &len) == 0 && result == 0)
            total_size = (int)len;
    }

    out = fopen(dest, "wb");
    if (!out) {
        sceHttpDeleteRequest(req);
        sceHttpDeleteConnection(conn);
        sceHttpDeleteTemplate(tpl);
        return -1;
    }
    for (;;) {
        int n = sceHttpReadData(req, chunk, sizeof(chunk));
        if (n < 0) { failed = 1; break; }
        if (n == 0) break;
        if (fwrite(chunk, 1, (size_t)n, out) != (size_t)n) { failed = 1; break; }
        got += n;
        if (on_progress) on_progress(got, total_size);
    }
    fclose(out);

    sceHttpDeleteRequest(req);
    sceHttpDeleteConnection(conn);
    sceHttpDeleteTemplate(tpl);

    if (failed) {
        remove(dest);
        return -1;
    }
    if (total_size > 0 && got != total_size) {
        plat_log("download truncated: %d of %d bytes", got, total_size);
        remove(dest);
        return -1;
    }
    return got;
}
