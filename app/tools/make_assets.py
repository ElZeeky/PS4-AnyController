#!/usr/bin/env python3
"""
app/tools/make_assets.py - the XMB images (icon0, pic0).

Generated rather than shipped as binaries so the palette and the mark stay in one
place: the same accent, the same typeface the app draws with. Both are written at
build time into app/sce_sys/.
"""
from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
SYS = ROOT / "app" / "sce_sys"
FONT = ROOT / "app" / "assets" / "Inter.ttf"
LOGO = ROOT / "logotipo.png"
LOGO_HEADER = ROOT / "app" / "src" / "brand_logo.h"

BG = (8, 7, 12)
SURFACE = (25, 16, 36)
ACCENT = (142, 53, 200)
ACCENT_HI = (192, 45, 200)
ACCENT_SOFT = (43, 23, 69)
TEXT = (234, 237, 244)
FAINT = (107, 116, 135)


def font(size: int, weight: int) -> ImageFont.FreeTypeFont:
    f = ImageFont.truetype(str(FONT), size)
    f.set_variation_by_axes([min(size, 32), weight])
    return f


def vertical_gradient(img: Image.Image, top: tuple[int, int, int], bottom: tuple[int, int, int]) -> None:
    d = ImageDraw.Draw(img)
    w, h = img.size
    for y in range(h):
        k = y / max(1, h - 1)
        d.line([(0, y), (w, y)], fill=tuple(round(top[i] + (bottom[i] - top[i]) * k) for i in range(3)))


def brand_logo(size: int) -> Image.Image:
    """Crop transparent padding while keeping the original gradient and antialiasing."""
    if not LOGO.is_file():
        raise FileNotFoundError(f"Brand logo not found: {LOGO}")
    source = Image.open(LOGO).convert("RGBA")
    bounds = source.getchannel("A").getbbox()
    if not bounds:
        raise ValueError("Brand logo contains no visible pixels")
    mark = source.crop(bounds)
    mark.thumbnail((size, size), Image.Resampling.LANCZOS)
    out = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    out.alpha_composite(mark, ((size - mark.width) // 2, (size - mark.height) // 2))
    return out


def write_logo_header() -> None:
    size = 128
    pixels = list(brand_logo(size).getdata())
    lines = [
        "/* Generated from logotipo.png by app/tools/make_assets.py. */",
        "#ifndef XCP_BRAND_LOGO_DATA_H",
        "#define XCP_BRAND_LOGO_DATA_H",
        "#include <stdint.h>",
        f"#define XCP_BRAND_LOGO_W {size}",
        f"#define XCP_BRAND_LOGO_HEIGHT {size}",
        "static const uint32_t xcp_brand_logo[XCP_BRAND_LOGO_W * XCP_BRAND_LOGO_HEIGHT] = {",
    ]
    for start in range(0, len(pixels), 8):
        packed = []
        for r, g, b, a in pixels[start:start + 8]:
            packed.append(f"0x{a:02X}{r:02X}{g:02X}{b:02X}u")
        lines.append("    " + ", ".join(packed) + ",")
    lines.extend(["};", "#endif", ""])
    LOGO_HEADER.write_text("\n".join(lines), encoding="utf-8")


def icon0() -> Image.Image:
    size = 512
    img = Image.new("RGB", (size, size), BG)
    d = ImageDraw.Draw(img)
    vertical_gradient(img, (25, 10, 36), BG)
    d.rounded_rectangle([32, 24, size - 32, size - 24], radius=72, fill=SURFACE,
                        outline=(72, 35, 91), width=2)
    mark = brand_logo(282)
    img.paste(mark, ((size - mark.width) // 2, 32), mark)
    d = ImageDraw.Draw(img)
    f = font(46, 700)
    text = "AnyController"
    tw = d.textlength(text, font=f)
    d.text((size / 2 - tw / 2, 328), text, font=f, fill=TEXT)
    f2 = font(20, 600)
    label = "COMPANION"
    tw2 = d.textlength(label, font=f2)
    d.text((size / 2 - tw2 / 2, 392), label, font=f2, fill=ACCENT_HI)
    return img


def pic0() -> Image.Image:
    w, h = 1920, 1080
    img = Image.new("RGB", (w, h), BG)
    d = ImageDraw.Draw(img)
    vertical_gradient(img, (20, 9, 29), (6, 7, 10))
    # Subtle violet grid; the logo remains the brightest visual element.
    for x in range(0, w, 64):
        d.line([(x, 0), (x, h)], fill=(17, 11, 23))
    for y in range(0, h, 64):
        d.line([(0, y), (w, y)], fill=(17, 11, 23))
    d.rounded_rectangle([144, 250, 1480, 830], radius=32, fill=(14, 11, 20),
                        outline=(59, 31, 75), width=2)
    mark = brand_logo(390)
    img.paste(mark, (218, 322), mark)
    d = ImageDraw.Draw(img)
    f = font(76, 700)
    d.text((658, 378), "AnyController", font=f, fill=TEXT)
    f2 = font(32, 500)
    d.text((664, 494), "Install, configure and verify the payload", font=f2, fill=(183, 173, 194))
    d.text((664, 544), "from the console itself.", font=f2, fill=(183, 173, 194))
    d.rounded_rectangle([664, 642, 1084, 650], radius=4, fill=ACCENT)
    d.rounded_rectangle([1080, 642, 1234, 650], radius=4, fill=ACCENT_HI)
    f3 = font(20, 600)
    d.text((664, 682), "COMPANION  /  GOLDHEN PAYLOAD", font=f3, fill=ACCENT_HI)
    return img


def main() -> None:
    SYS.mkdir(parents=True, exist_ok=True)
    write_logo_header()
    icon0().save(SYS / "icon0.png")
    pic0().save(SYS / "pic0.png")
    print("  icon0.png (512x512), pic0.png (1920x1080)")


if __name__ == "__main__":
    main()
