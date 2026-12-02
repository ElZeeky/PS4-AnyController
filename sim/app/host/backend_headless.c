/* app/host/backend_headless.c - no window: virtual time, scripted input, PPM shots. */
#include <string.h>
#include "host_backend.h"

int host_backend_open(int w, int h, const char *title) { (void)w; (void)h; (void)title; return 0; }
void host_backend_poll(host_input *in)
{
    memset(in, 0, sizeof(*in));
    in->lx = in->ly = in->rx = in->ry = 128;
}
void host_backend_present(const uint32_t *argb, int w, int h) { (void)argb; (void)w; (void)h; }
void host_backend_close(void) {}
int host_backend_is_headless(void) { return 1; }
