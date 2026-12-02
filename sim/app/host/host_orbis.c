/*
 * app/host/host_orbis.c - the simulated console: pad, video, memory, clock.
 *
 * Input is the real keyboard/pad (via the backend) OR'd with an optional script
 * (XCP_SIM_SCRIPT), so a screen can be reached automatically after every rebuild.
 *
 * Script, one command per line ('#' starts a comment):
 *   tap BUTTON         press for 3 frames, release for 3 (BUTTON may be a chord: OPTIONS+CIRCLE)
 *   hold BUTTON N      keep BUTTON down for N frames
 *   wait N             do nothing for N frames
 *   stick lx ly rx ry  set the sticks (0..255, 128 = centre) until changed
 *   trigger l2 r2      set the analogue triggers (0..255)
 *   shot FILE.ppm      save the last frame shown
 *   quit               leave
 * BUTTON: UP DOWN LEFT RIGHT CROSS CIRCLE SQUARE TRIANGLE L1 R1 L2 R2 L3 R3 OPTIONS
 */
#include "host_orbis.h"
#include "host_backend.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#define W 1280
#define H 720

static host_input g_in;
static const uint32_t *g_shown;      /* last presented buffer */
static void *const *g_buffers;
static int g_buffer_count;
static uint64_t g_virtual_us;
static int g_started;
static int g_quit;

/* ---------------------------------------------------------------- script */

typedef struct { const char *name; uint32_t bit; } name_bit;
static const name_bit k_names[] = {
    {"L3", 0x2}, {"R3", 0x4}, {"OPTIONS", 0x8}, {"UP", 0x10}, {"RIGHT", 0x20},
    {"DOWN", 0x40}, {"LEFT", 0x80}, {"L2", 0x100}, {"R2", 0x200}, {"L1", 0x400},
    {"R1", 0x800}, {"TRIANGLE", 0x1000}, {"CIRCLE", 0x2000}, {"CROSS", 0x4000},
    {"SQUARE", 0x8000},
};

static char (*g_lines)[200];
static int g_nlines, g_pc;
static int g_wait;             /* frames left on the current command */
static int g_release_wait;
static uint32_t g_script_buttons;
static uint8_t g_s_lx = 128, g_s_ly = 128, g_s_rx = 128, g_s_ry = 128, g_s_l2, g_s_r2;
static int g_script_sticks;

static uint32_t one_bit(const char *s)
{
    for (size_t i = 0; i < sizeof(k_names) / sizeof(k_names[0]); ++i)
        if (!strcmp(k_names[i].name, s)) return k_names[i].bit;
    fprintf(stderr, "sim script: unknown button '%s'\n", s);
    return 0;
}

/* "CROSS" or a chord such as "OPTIONS+CIRCLE". */
static uint32_t name_to_bit(const char *s)
{
    char buf[96], *tok;
    uint32_t bits = 0;
    snprintf(buf, sizeof(buf), "%s", s);
    for (tok = strtok(buf, "+"); tok; tok = strtok(NULL, "+")) bits |= one_bit(tok);
    return bits;
}

static void save_ppm(const char *path)
{
    FILE *f;
    if (!g_shown) return;
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "sim: cannot write %s\n", path); return; }
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; ++i) {
        unsigned char rgb[3] = { (unsigned char)(g_shown[i] >> 16), (unsigned char)(g_shown[i] >> 8),
                                 (unsigned char)g_shown[i] };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    printf("sim: wrote %s\n", path);
}

static void script_load(void)
{
    const char *path = getenv("XCP_SIM_SCRIPT");
    FILE *f;
    if (!path || !*path) return;
    f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "sim: cannot open script %s\n", path); return; }
    g_lines = calloc(512, sizeof(*g_lines));
    while (g_nlines < 512 && fgets(g_lines[g_nlines], sizeof(g_lines[0]), f)) {
        char *p = g_lines[g_nlines];
        p[strcspn(p, "#\r\n")] = 0;
        while (*p == ' ' || *p == '\t') ++p;
        if (*p) { memmove(g_lines[g_nlines], p, strlen(p) + 1); ++g_nlines; }
    }
    fclose(f);
}

/* Runs once per frame; decides the scripted input for the next frame. */
static void script_step(void)
{
    if (g_wait > 0 && --g_wait > 0) return;
    g_script_buttons = 0;
    if (g_release_wait) {
        g_wait = g_release_wait;
        g_release_wait = 0;
        return;
    }
    while (g_pc < g_nlines) {
        char cmd[32] = "", arg[160] = "";
        int a, b, c, d;
        const char *line = g_lines[g_pc++];
        sscanf(line, "%31s %159[^\n]", cmd, arg);
        if (!strcmp(cmd, "tap")) {
            g_script_buttons = name_to_bit(arg);
            g_wait = 3;
            g_release_wait = 3;
            return;
        }
        if (!strcmp(cmd, "hold")) {
            char b1[32]; int n = 1;
            sscanf(arg, "%31s %d", b1, &n);
            g_script_buttons = name_to_bit(b1);
            g_wait = n > 0 ? n : 1;
            g_release_wait = 1;
            return;
        }
        if (!strcmp(cmd, "wait")) { g_wait = atoi(arg); if (g_wait > 0) return; }
        else if (!strcmp(cmd, "stick") && sscanf(arg, "%d %d %d %d", &a, &b, &c, &d) == 4) {
            g_s_lx = (uint8_t)a; g_s_ly = (uint8_t)b; g_s_rx = (uint8_t)c; g_s_ry = (uint8_t)d;
            g_script_sticks = 1;
        } else if (!strcmp(cmd, "trigger") && sscanf(arg, "%d %d", &a, &b) == 2) {
            g_s_l2 = (uint8_t)a; g_s_r2 = (uint8_t)b; g_script_sticks = 1;
        } else if (!strcmp(cmd, "shot")) save_ppm(arg);
        else if (!strcmp(cmd, "quit")) { g_quit = 1; return; }
    }
    if (g_lines && host_backend_is_headless()) g_quit = 1;
}

/* ----------------------------------------------------------------- video */

int sceVideoOutOpen(int u, int t, int i, const void *p)
{
    (void)u; (void)t; (void)i; (void)p;
    if (!g_started) {
        if (host_backend_open(W, H, "AnyController Companion - PC simulator") != 0) return -1;
        script_load();
        g_started = 1;
    }
    return 1;
}
int sceVideoOutClose(int h) { (void)h; if (g_started) host_backend_close(); g_started = 0; return 0; }
void sceVideoOutSetBufferAttribute(OrbisVideoOutBufferAttribute *a, unsigned pf, unsigned tm,
                                   unsigned asp, unsigned w, unsigned h, unsigned pitch)
{ (void)a; (void)pf; (void)tm; (void)asp; (void)w; (void)h; (void)pitch; }
int sceVideoOutRegisterBuffers(int h, int s, void *const *addr, int n, const OrbisVideoOutBufferAttribute *a)
{ (void)h; (void)s; (void)a; g_buffers = addr; g_buffer_count = n; return 0; }
int sceVideoOutIsFlipPending(int h) { (void)h; return g_quit || g_in.quit ? -1 : 0; }
int sceVideoOutSubmitFlip(int h, int index, unsigned mode, int64_t arg)
{
    (void)h; (void)mode; (void)arg;
    if (index < 0 || index >= g_buffer_count) return -1;
    g_shown = (const uint32_t *)g_buffers[index];
    host_backend_present(g_shown, W, H);
    return 0;
}

/* ------------------------------------------------------------------ time */

uint64_t sceKernelGetProcessTime(void)
{
    if (host_backend_is_headless()) return g_virtual_us;
#ifdef _WIN32
    { static LARGE_INTEGER f; LARGE_INTEGER c;
      if (!f.QuadPart) QueryPerformanceFrequency(&f);
      QueryPerformanceCounter(&c);
      return (uint64_t)(c.QuadPart * 1000000ull / (uint64_t)f.QuadPart); }
#else
    { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
      return (uint64_t)ts.tv_sec * 1000000ull + (uint64_t)ts.tv_nsec / 1000; }
#endif
}

/* The end of every frame: sleep, advance the script, read the keys. */
int sceKernelUsleep(unsigned usec)
{
    if (host_backend_is_headless()) g_virtual_us += usec;
    else {
#ifdef _WIN32
        Sleep(usec / 1000);
#else
        usleep(usec);
#endif
    }
    script_step();
    host_backend_poll(&g_in);
    if (g_in.quit) g_quit = 1;
    return 0;
}

/* ---------------------------------------------------------------- memory */

size_t sceKernelGetDirectMemorySize(void) { return (size_t)1 << 30; }
int sceKernelAllocateDirectMemory(off_t s, off_t e, size_t len, size_t al, int t, off_t *out)
{ (void)s; (void)e; (void)len; (void)al; (void)t; *out = 0; return 0; }
int sceKernelMapDirectMemory(void **addr, size_t len, int prot, int flags, off_t start, size_t al)
{ (void)prot; (void)flags; (void)start; (void)al; *addr = calloc(1, len); return *addr ? 0 : -1; }
int sceKernelReleaseDirectMemory(off_t s, size_t l) { (void)s; (void)l; return 0; }
int sceKernelMunmap(void *a, size_t l) { (void)l; free(a); return 0; }

/* ------------------------------------------------------------------- pad */

int scePadInit(void) { return 0; }
int scePadOpen(int user, int type, int index, void *p)
{ (void)type; (void)index; (void)p; return user == 1 ? 1 : (user == 2 ? 2 : -1); }
int scePadGetHandle(int user, int type, int index)
{ (void)type; (void)index; return user == 1 ? 1 : -1; }
int scePadClose(int h) { (void)h; return 0; }

int scePadReadState(int handle, OrbisPadData *d)
{
    uint8_t lx = g_in.lx, ly = g_in.ly, rx = g_in.rx, ry = g_in.ry;
    memset(d, 0, sizeof(*d));
    if (handle < 0) return handle;
    if (handle != 1) return 0;            /* a second login slot with no pad */
    d->connected = g_in.connected || g_script_buttons || g_script_sticks || g_nlines;
    d->buttons = g_in.buttons | g_script_buttons;
    if (g_script_sticks) { lx = g_s_lx; ly = g_s_ly; rx = g_s_rx; ry = g_s_ry; }
    d->leftStick.x = lx;  d->leftStick.y = ly;
    d->rightStick.x = rx; d->rightStick.y = ry;
    d->analogButtons.l2 = g_s_l2 ? g_s_l2 : g_in.l2;
    d->analogButtons.r2 = g_s_r2 ? g_s_r2 : g_in.r2;
    return 0;
}
int scePadSetVibration(int h, const OrbisPadVibeParam *p)
{ (void)h; fprintf(stderr, "sim: rumble %u/%u\n", p->largeMotor, p->smallMotor); return 0; }
int scePadSetLightBar(int h, const OrbisPadColor *c)
{ (void)h; fprintf(stderr, "sim: light bar %u,%u,%u\n", c->r, c->g, c->b); return 0; }
int scePadResetLightBar(int h) { (void)h; fprintf(stderr, "sim: light bar reset\n"); return 0; }

/* ----------------------------------------------------------- user service */

int sceUserServiceInitialize(const OrbisUserServiceInitializeParams *p) { (void)p; return 0; }
int sceUserServiceGetInitialUser(int *u) { *u = 1; return 0; }
int sceUserServiceGetLoginUserIdList(OrbisUserServiceLoginUserIdList *l)
{
    const char *players = getenv("XCP_SIM_PLAYERS");
    int n = players ? atoi(players) : 1;
    for (int i = 0; i < ORBIS_USER_SERVICE_MAX_LOGIN_USERS; ++i)
        l->userId[i] = i < n ? i + 1 : ORBIS_USER_SERVICE_USER_ID_INVALID;
    return 0;
}

int sceSystemServiceLoadExec(const char *path, char *const argv[])
{ (void)path; (void)argv; g_quit = 1; return 0; }
