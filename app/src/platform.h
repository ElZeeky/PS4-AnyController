/*
 * app/src/platform.h - the one seam between the app and the machine it runs on.
 *
 * Everything above this header is portable C: the renderer, the focus model, the
 * screens, the payload manager, the configuration logic. Two implementations
 * exist - the PS4 one (video out, ScePad, kernel file I/O, SceHttp) and a host
 * one used by the preview renderer, which serves files from a directory and a
 * scripted pad. That is what makes it possible to look at every screen of this
 * app without a console, and it is why the UI code contains no sce* calls.
 */
#ifndef XCP_PLATFORM_H
#define XCP_PLATFORM_H

#include <stdint.h>

/* Button bits, mirroring the PS4 pad layout. */
#define PAD_L3      0x000002
#define PAD_R3      0x000004
#define PAD_OPTIONS 0x000008
#define PAD_UP      0x000010
#define PAD_RIGHT   0x000020
#define PAD_DOWN    0x000040
#define PAD_LEFT    0x000080
#define PAD_L2      0x000100
#define PAD_R2      0x000200
#define PAD_L1      0x000400
#define PAD_R1      0x000800
#define PAD_TRIANGLE 0x001000
#define PAD_CIRCLE  0x002000
#define PAD_CROSS   0x004000
#define PAD_SQUARE  0x008000

typedef struct {
    uint32_t buttons;
    uint32_t pressed;   /* edge: down this frame */
    int lx, ly, rx, ry; /* -128..127, PS4 convention (ly up = negative) */
    int connected;
} pad_state;

int  plat_init(void);
void plat_shutdown(void);

/* Frame: returns a 1920x1080 0xAARRGGBB buffer, then flips it. */
uint32_t *plat_frame_begin(void);
void      plat_frame_end(void);
int       plat_width(void);
int       plat_height(void);

void   plat_pad(pad_state *out);
double plat_time(void);
void   plat_sleep_ms(int ms);

/* Files. Paths are the console's absolute paths ("/data/...", "/app0/..."). */
int plat_read(const char *path, void *buf, int cap);
int plat_write(const char *path, const void *buf, int len);
int plat_append(const char *path, const void *buf, int len);
int plat_exists(const char *path);
int plat_stat(const char *path, int *size, int *mtime);
int plat_unlink(const char *path);
int plat_copy(const char *src, const char *dst);
int plat_rename(const char *from, const char *to);

/* Diagnostics. Always appended to /data/AnyController.app.log. */
void plat_log(const char *fmt, ...);

/* Network. All of these report failure honestly: -1 and an error string. */
int plat_net_ready(void);
int plat_http_get(const char *url, char *buf, int cap, int *http_status);
/* Streams to `dest`; calls on_progress (may be NULL) as bytes arrive. */
int plat_http_download(const char *url, const char *dest, int *http_status,
                       void (*on_progress)(int got, int total));

#endif
