#ifndef XCP_UI_LAYOUT_H
#define XCP_UI_LAYOUT_H

#include <stdbool.h>
#include <string.h>
#include "gfx.h"
#include "ui_glyphs.h"

enum { UI_LEFT = 64, UI_WIDTH = 1152, UI_TOP = 232, UI_BOTTOM = 604 };
static const char *const ui_tabs[] = {"Diagnostics", "Controllers", "Support", "Settings", "Installation"};

static inline void ui_shell(gfx_target *t, int tab, bool landing, bool connected)
{
    gfx_text(t,F_CARD,UI_LEFT,39,C_TEXT,"AnyController Companion");
    gfx_rrect(t,992,36,224,32,8,C_SURFACE);
    unsigned state = connected ? C_OK : C_WARN;
    gfx_circle(t,1008,52,4,state);
    gfx_text_clip(t,F_SMALL,1024,44,184,state,connected ? "Controller connected" : "Controller disconnected");
    gfx_hline(t,UI_LEFT,76,UI_WIDTH,C_LINE);
    for (int i = 0; i < (int)(sizeof(ui_tabs)/sizeof(ui_tabs[0])); ++i) {
        int x = UI_LEFT + i * 232;
        if (tab == i) {
            gfx_rrect(t,x,88,224,40,8,landing ? C_SEL_2 : C_SURFACE_2);
            gfx_rect(t,x+16,124,192,2,landing ? C_ACCENT_HI : C_ACCENT);
        }
        gfx_text_center(t,F_BODY,x+112,99,tab == i ? C_TEXT : C_TEXT_DIM,ui_tabs[i]);
    }
    gfx_hline(t,UI_LEFT,628,UI_WIDTH,C_LINE);
}

static inline void ui_title(gfx_target *t, const char *title, const char *description)
{
    gfx_text(t,F_TITLE,UI_LEFT,150,C_TEXT,title);
    gfx_text(t,F_BODY,UI_LEFT,198,C_TEXT_DIM,description);
}

static inline void ui_button(gfx_target *t, int x, int y, int w, const char *label, bool focused, bool danger)
{
    unsigned border = focused ? C_ACCENT_HI : danger ? C_ERR : C_LINE_2;
    int stroke = focused ? 2 : 1;
    gfx_rrect(t,x,y,w,56,12,border);
    gfx_rrect(t,x+stroke,y+stroke,w-2*stroke,56-2*stroke,12-stroke,focused ? C_SEL_2 : C_SURFACE_3);
    gfx_blit_rgba(t,x+16,y+12,32,32,ui_glyph_cross,32,32);
    gfx_text_clip(t,F_BODYB,x+60,y+18,w-76,C_TEXT,label);
}

static inline void ui_note(gfx_target *t, const char *primary, const char *secondary)
{
    gfx_rrect(t,UI_LEFT,528,UI_WIDTH,76,12,C_SURFACE);
    gfx_text(t,F_BODYB,88,543,C_TEXT,primary);
    gfx_text(t,F_SMALL,88,571,C_TEXT_DIM,secondary);
}

static inline int ui_key(gfx_target *t, int x, const char *control)
{
    int width = gfx_text_w(F_SMALL,control) + 16;
    gfx_rrect(t,x,653,width,24,6,C_LINE);
    gfx_rrect(t,x+1,654,width-2,22,5,C_SURFACE_2);
    gfx_text(t,F_SMALL,x+8,657,C_TEXT,control);
    return width;
}

static inline void ui_help(gfx_target *t, int x, const char *control, const char *description)
{
    const uint32_t *glyph = NULL;
    if (!strcmp(control,"Cross")) glyph = ui_glyph_cross;
    else if (!strcmp(control,"Circle")) glyph = ui_glyph_circle;
    else if (!strcmp(control,"Triangle")) glyph = ui_glyph_triangle;
    else if (!strcmp(control,"Square")) glyph = ui_glyph_square;
    int width;
    if (glyph) {
        gfx_blit_rgba(t,x,649,32,32,glyph,32,32);
        width = 32;
    } else if (!strcmp(control,"L1 / R1")) {
        int first = ui_key(t,x,"L1") + 4;
        width = first + ui_key(t,x+first,"R1");
    } else {
        width = ui_key(t,x,control);
    }
    gfx_text(t,F_BODY,x+width+12,656,C_TEXT_DIM,description);
}

#endif
