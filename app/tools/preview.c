/*
 * app/tools/preview.c - render every screen on the PC, from a fixture directory.
 *
 * This is the review loop: the same drawing code, the same screens and the same
 * model, with plat_host.c standing in for the console. It writes one PPM per
 * section, which the build script converts to PNG.
 *
 *   XCP_HOST_ROOT=app/tests/fixture build/preview
 */
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <utime.h>
#include <string.h>
#include <time.h>

#include "app.h"
#include "platform.h"
#include "theme.h"

static int write_ppm(const char *path, uint32_t *px, int w, int h)
{
    FILE *f = fopen(path, "wb");
    int i, n = w * h;
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (i = 0; i < n; i++) {
        unsigned char rgb[3];
        rgb[0] = (unsigned char)((px[i] >> 16) & 0xFF);
        rgb[1] = (unsigned char)((px[i] >> 8) & 0xFF);
        rgb[2] = (unsigned char)(px[i] & 0xFF);
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    return 0;
}

static void draw_section(app *a, uint32_t *fb)
{
    gfx_target t;
    gfx_init(&t, fb, LAY_W, LAY_H);
    ui_begin(&a->ui, &t);
    gfx_clear(&t, C_BG);
    gfx_vgradient(&t, 0, 0, LAY_W, 260, RGB(0x18, 0x0C, 0x22), C_BG);
    ui_sidebar(&a->ui, a->section, k_section_names, SEC_COUNT);
    {
        char detail[64], label[40];
        snprintf(detail, sizeof(detail), "%s", a->m.hb.fresh ? "Running" : "Installed, not running");
        snprintf(label, sizeof(label), "PAYLOAD %s", a->m.payload.version);
        ui_sidebar_footer(&t, label, detail, a->m.hb.fresh ? TONE_OK : TONE_WARN);
    }
    switch (a->section) {
        case SEC_HOME: screen_home(a); break;
        case SEC_CONTROLLERS: screen_controllers(a); break;
        case SEC_SETTINGS: screen_settings(a); break;
        case SEC_PAYLOAD: screen_payload(a); break;
        case SEC_UPDATES: screen_updates(a); break;
        case SEC_DIAGNOSTICS: screen_diagnostics(a); break;
        default: screen_about(a); break;
    }
    a->ui.focus_id = -1;
    ui_end(&a->ui, 0);
}

int main(void)
{
    static app a;
    static uint32_t fb[LAY_W * LAY_H];
    static const char *names[SEC_COUNT] = {
        "home", "controllers", "settings", "payload", "updates", "diagnostics", "about",
    };
    static char path[256];
    int s;

    if (plat_init() != 0) {
        fprintf(stderr, "plat_init failed\n");
        return 1;
    }

    memset(&a, 0, sizeof(a));
    /* Touch the fixture heartbeat: the app judges "running" by file time. */
    {
        char full[512];
        const char *root = getenv("XCP_HOST_ROOT");
        time_t now = time(0);
        struct utimbuf_s { time_t actime, modtime; } times;
        (void)full;
        times.actime = now;
        times.modtime = now;
        snprintf(full, sizeof(full), "%s/data/AnyController.status", root ? root : ".");
        utime(full, (const struct utimbuf *)&times);
    }
    model_init(&a.m);
    model_refresh(&a.m);
    model_reload_config(&a.m);
    a.edit = a.m.cfg.s;
    a.m.cfg.saved = a.m.cfg.s;
    /* A pad with some life in it, so the tester screen has something to show. */
    a.pad.connected = 1;
    a.pad.buttons = PAD_L1;
    a.pad.lx = -52;
    a.pad.ly = -34;
    a.pad.rx = 61;
    a.pad.ry = 12;

    for (s = 0; s < SEC_COUNT; s++) {
        a.section = s;
        a.ui.focus_id = -1;
        draw_section(&a, fb);
        snprintf(path, sizeof(path), "build/preview-%s.ppm", names[s]);
        if (write_ppm(path, fb, LAY_W, LAY_H) != 0) {
            fprintf(stderr, "could not write %s\n", path);
            return 1;
        }
        printf("wrote %s\n", path);
    }
    return 0;
}
