/*
 * app/host/host_backend.h - what the PC simulator needs from a window system.
 *
 * Two implementations: backend_win32.c (a real window + keyboard + XInput pad)
 * and backend_headless.c (no window; used for scripted screenshots and CI).
 */
#ifndef XCP_HOST_BACKEND_H
#define XCP_HOST_BACKEND_H

#include <stdint.h>

typedef struct {
    uint32_t buttons;               /* PAD_* bits, same layout as app/src/platform.h */
    uint8_t lx, ly, rx, ry, l2, r2; /* 0..255, 128 = centre (PS4 convention) */
    int connected;
    int quit;                       /* window closed */
} host_input;

int  host_backend_open(int w, int h, const char *title);
void host_backend_poll(host_input *in);               /* pump events, read keys/pad */
void host_backend_present(const uint32_t *argb, int w, int h);
void host_backend_close(void);
int  host_backend_is_headless(void);                  /* 1: virtual time, no sleeping */

#endif
