/*
 * app/src/theme.h - the visual language, in one place.
 *
 * The palette is deliberately narrow: near-black surfaces separated by hairlines
 * instead of shadows (a software rasteriser has no cheap blur), one accent, and
 * colour reserved for meaning. Every screen reads from here, so a change lands
 * everywhere at once.
 */
#ifndef XCP_THEME_H
#define XCP_THEME_H

#define RGB(r, g, b) ((unsigned int)(((r) & 0xFF) << 16 | ((g) & 0xFF) << 8 | ((b) & 0xFF)))

/* Surfaces: each step is a surface you can stack something on. */
#define C_BG          RGB(0x08, 0x07, 0x0C)
#define C_BG_DEEP     RGB(0x06, 0x05, 0x09)
#define C_SIDEBAR     RGB(0x0A, 0x08, 0x0F)
#define C_SURFACE     RGB(0x12, 0x0F, 0x18)
#define C_SURFACE_2   RGB(0x18, 0x14, 0x20)
#define C_SURFACE_3   RGB(0x1F, 0x19, 0x2A)
#define C_SURFACE_4   RGB(0x28, 0x21, 0x34)

/* Lines. Hairlines carry the structure, so they are visible but quiet. */
#define C_LINE        RGB(0x2A, 0x23, 0x36)
#define C_LINE_2      RGB(0x36, 0x2D, 0x44)
#define C_LINE_3      RGB(0x44, 0x3A, 0x52)

/* Text. */
#define C_TEXT        RGB(0xEA, 0xED, 0xF4)
#define C_TEXT_DIM    RGB(0x9B, 0xA4, 0xB6)
#define C_TEXT_FAINT  RGB(0x6B, 0x74, 0x87)
#define C_TEXT_INK    RGB(0x07, 0x0A, 0x12)

/* Brand accent sampled from the new violet-to-magenta controller mark. */
#define C_ACCENT      RGB(0x8E, 0x35, 0xC8)
#define C_ACCENT_HI   RGB(0xC0, 0x2D, 0xC8)
#define C_ACCENT_SOFT RGB(0x2B, 0x17, 0x45)
#define C_ACCENT_DEEP RGB(0x51, 0x22, 0x73)
#define C_SEL         RGB(0x1C, 0x16, 0x27)
#define C_SEL_2       RGB(0x26, 0x19, 0x35)

/* Status tones. Nothing else in the UI uses these colours. */
#define C_OK          RGB(0x35, 0xC9, 0x8B)
#define C_OK_SOFT     RGB(0x12, 0x2C, 0x24)
#define C_WARN        RGB(0xE4, 0xAE, 0x4E)
#define C_WARN_SOFT   RGB(0x2E, 0x25, 0x12)
#define C_ERR         RGB(0xF0, 0x6A, 0x76)
#define C_ERR_SOFT    RGB(0x30, 0x16, 0x1B)
#define C_INFO        RGB(0xB2, 0x8A, 0xDF)
#define C_INFO_SOFT   RGB(0x21, 0x18, 0x31)

/* Type scale. Names describe role, not size, so the scale can move. */
typedef enum {
    F_MICRO = 0,   /* 12 - uppercase labels, tracking applied at draw time */
    F_SMALL,       /* 15 - secondary text, table values */
    F_BODY,        /* 18 - default reading size */
    F_BODYB,       /* 18 - emphasised body */
    F_CARD,        /* 23 - card headings */
    F_TITLE,       /* 31 - screen titles */
    F_HERO,        /* 54 - the one big number on Home */
    F_COUNT
} gfx_font;

/* Spacing scale: 4 8 12 16 20 24 32 40 56 72 */
#define S1 4
#define S2 8
#define S3 12
#define S4 16
#define S5 20
#define S6 24
#define S8 32
#define S10 40
#define S14 56
#define S18 72

#define R_SM 8
#define R_MD 12
#define R_LG 16
#define R_XL 22

/* Layout: fixed 1920x1080 canvas, sidebar + content. */
#define LAY_W 1920
#define LAY_H 1080
#define SIDEBAR_W 300
#define CONTENT_X (SIDEBAR_W + 56)
#define CONTENT_W (LAY_W - CONTENT_X - 56)

#endif
