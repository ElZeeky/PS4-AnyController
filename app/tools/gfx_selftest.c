/*
 * app/tools/gfx_selftest.c - render the design system to a PPM and look at it.
 *
 * This is the cheapest way to catch a broken glyph advance or a wrong corner
 * radius before any screen exists: it exercises every primitive the app uses,
 * with the shipped code paths.
 */
#include <stdio.h>
#include <string.h>

#include "gfx.h"
#include "theme.h"

static uint32_t fb[1920 * 1080];

static void write_ppm(const char *path, uint32_t *px, int w, int h)
{
    FILE *f = fopen(path, "wb");
    int i, n = w * h;
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (i = 0; i < n; i++) {
        unsigned char rgb[3];
        rgb[0] = (unsigned char)((px[i] >> 16) & 0xFF);
        rgb[1] = (unsigned char)((px[i] >> 8) & 0xFF);
        rgb[2] = (unsigned char)(px[i] & 0xFF);
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

int main(void)
{
    gfx_target t;
    gfx_init(&t, fb, LAY_W, LAY_H);
    gfx_clear(&t, C_BG);

    gfx_vgradient(&t, 0, 0, LAY_W, 420, RGB(0x12, 0x16, 0x20), C_BG);

    /* Card */
    gfx_rrect(&t, 120, 120, 700, 260, R_LG, C_SURFACE);
    gfx_rrect_outline(&t, 120, 120, 700, 260, R_LG, 1, C_LINE);

    gfx_text(&t, F_MICRO, 156, 148, C_TEXT_FAINT, "SYSTEM STATUS");
    gfx_text(&t, F_TITLE, 154, 172, C_TEXT, "Payload running");
    gfx_text(&t, F_BODY, 156, 226, C_TEXT_DIM,
             "The payload is writing a heartbeat every two seconds.");
    gfx_text(&t, F_HERO, 154, 272, C_OK, "v1.2.0");

    gfx_rrect(&t, 156, 344, 120, 26, 13, C_OK_SOFT);
    gfx_circle(&t, 172, 357, 4, C_OK);
    gfx_text(&t, F_MICRO, 184, 349, C_OK, "RUNNING");

    /* Buttons */
    gfx_rrect(&t, 880, 120, 320, 64, R_MD, C_ACCENT);
    gfx_text_center(&t, F_BODYB, 880 + 160, 120 + 22, C_TEXT_INK, "Install payload");

    gfx_rrect(&t, 1220, 120, 260, 64, R_MD, C_SURFACE_2);
    gfx_rrect_outline(&t, 1220, 120, 260, 64, R_MD, 1, C_LINE_2);
    gfx_text_center(&t, F_BODY, 1220 + 130, 122 + 22, C_TEXT, "Verify");

    gfx_rrect(&t, 1500, 120, 300, 64, R_MD, C_SEL_2);
    gfx_rrect_outline(&t, 1500, 120, 300, 64, R_MD, 2, C_ACCENT);
    gfx_text_center(&t, F_BODY, 1500 + 150, 122 + 22, C_TEXT, "Focused state");

    gfx_rrect(&t, 1500, 200, 300, 64, R_MD, C_SURFACE);
    gfx_text_center(&t, F_BODY, 1500 + 150, 202 + 22, C_TEXT_FAINT, "Disabled");

    /* List rows */
    {
        int i;
        for (i = 0; i < 4; i++) {
            int y = 430 + i * 72;
            gfx_rrect(&t, 120, y, 900, 64, R_MD, i == 1 ? C_SEL : C_SURFACE);
            if (i == 1) gfx_rrect(&t, 120, y, 3, 64, 2, C_ACCENT);
            gfx_text(&t, F_BODY, 148, y + 12, C_TEXT, "Row label");
            gfx_text_right(&t, F_SMALL, 990, y + 15, C_TEXT_DIM, "value");
        }
    }

    /* Toggle + slider */
    gfx_rrect(&t, 1100, 430, 60, 34, 17, C_ACCENT);
    gfx_circle(&t, 1143, 447, 14, 0xFFFFFF);
    gfx_rrect(&t, 1100, 500, 420, 8, 4, C_SURFACE_4);
    gfx_rrect(&t, 1100, 500, 260, 8, 4, C_ACCENT);
    gfx_circle(&t, 1360, 504, 13, RGB(0xF2, 0xF5, 0xFF));

    /* Ring + arc-ish */
    gfx_circle_outline(&t, 1300, 660, 58, 8, C_SURFACE_4);
    gfx_circle_outline(&t, 1300, 660, 58, 8, C_ACCENT);

    /* Text sizes */
    gfx_text(&t, F_MICRO, 120, 660, C_TEXT_FAINT, "MICRO 12 TRACKED LABEL");
    gfx_text(&t, F_SMALL, 120, 690, C_TEXT_DIM, "small 15 secondary value text");
    gfx_text(&t, F_BODY, 120, 722, C_TEXT, "body 18 the default reading size");
    gfx_text(&t, F_BODYB, 120, 756, C_TEXT, "body bold 18 for emphasis");
    gfx_text(&t, F_CARD, 120, 790, C_TEXT, "card title 23");
    gfx_text(&t, F_TITLE, 120, 848, C_TEXT, "Screen title 31");

    gfx_text_wrap(&t, F_SMALL, 120, 920, 620, 3, C_TEXT_DIM,
                  "Wrapped paragraph: this line is long enough that it has to break "
                  "across several lines, and it must not run past the column width.");

    write_ppm("build/gfx_selftest.ppm", fb, LAY_W, LAY_H);
    printf("wrote build/gfx_selftest.ppm\n");
    return 0;
}
