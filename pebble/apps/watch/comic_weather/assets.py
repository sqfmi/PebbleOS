#!/usr/bin/env python3
"""Make Comic Weather HR's images for 1-bit 200x200 displays.

Usage: assets.py <comic_weather_hr_watchface> <output directory>

The face's own generator (tools/preview.py) draws its comic page at four times
the size; the page is squashed from 200x228 to 200x200, its ink kept black
and its colours toned to grey and dithered with a Bayer matrix. The ordered
dither reads as halftone, and leaves the crops of the page (a scene per
condition, a TOMORROW panel per forecast) seamless where they are drawn over
the base page.

The icons make one sheet, a column per condition: a row to clear their
shape with GCompOpAnd, a row of their light ink to draw with GCompOpOr, and
the same with the face's rain fill.
"""

import importlib.util
import os
import sys

from PIL import Image, ImageChops

W, H = 200, 200
BAYER = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))
# Grey from RGB: the art's reds stay apart from its purples and blues.
GREY = (0.50, 0.35, 0.15, 0)
PAPER = 232
INK = 64
INK_COVER = 102
SCENE_BOX = (84, 17, 200, 86)
TOMORROW_BOX = (128, 140, 200, 200)
SCENES = ("clear", "cloud", "rain", "snow", "storm", "fog")
THEMES = ("nice", "cloud", "rain", "snow")
ICON = 19
# Icons are drawn at the face's size, their ink thinning as they shrink.
ICON_ART = 22


def load(src):
    spec = importlib.util.spec_from_file_location("preview", os.path.join(src, "tools", "preview.py"))
    pv = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(pv)
    # Keep the art at its drawing scale: it is reduced and toned here.
    pv.art_scale = lambda im, w, h: im
    pv.pebblize = lambda im: im.convert("RGB")
    return pv


def dither(rgba, size, ink_cover=INK_COVER):
    """Ink black, paper white, the rest Bayer-dithered, at size."""
    im = Image.new("RGB", rgba.size, (255, 255, 255))
    im.paste(rgba.convert("RGB"), (0, 0), rgba if rgba.mode == "RGBA" else None)
    r, g, b = im.split()
    ink = ImageChops.lighter(r, ImageChops.lighter(g, b)).point(lambda v: 255 if v < INK else 0)
    ink = ink.resize(size, Image.Resampling.BOX).load()
    grey = im.convert("L", GREY).resize(size, Image.Resampling.BOX).load()
    out = Image.new("1", size)
    o = out.load()
    for y in range(size[1]):
        for x in range(size[0]):
            v = grey[x, y]
            if ink[x, y] >= ink_cover:
                o[x, y] = 0
            elif v >= PAPER:
                o[x, y] = 1
            else:
                o[x, y] = 1 if v > (BAYER[y % 4][x % 4] + 0.5) * 16 else 0
    return out


def page(pv, kind, theme):
    im = pv.base_layout("white", theme).convert("RGBA")
    chips = pv.chips_overlay()
    im.paste(chips, (0, 0), chips)
    scene = pv.scene(kind)
    im.paste(scene, (pv.sc(84), pv.sc(20)), scene)
    return dither(im, (W, H))


def icon_sheet(pv):
    sheet = Image.new("1", (ICON * len(SCENES), ICON * 3))
    for i, kind in enumerate(SCENES):
        art = pv.icon(kind, ICON_ART)
        shape = art.getchannel("A").resize((ICON, ICON), Image.Resampling.BOX)
        shape = shape.point(lambda v: 255 if v >= 128 else 0).convert("1")
        fills = (dither(im, (ICON, ICON), 128) for im in (art, pv.icon_blue(kind, ICON_ART)))
        rows = (ImageChops.invert(shape.convert("L")).convert("1"),) + tuple(
            ImageChops.logical_and(im, shape) for im in fills
        )
        for row, im in enumerate(rows):
            sheet.paste(im, (i * ICON, row * ICON))
    return sheet


def main():
    src, dst = sys.argv[1], sys.argv[2]
    os.makedirs(dst, exist_ok=True)
    pv = load(src)
    page(pv, "clear", "nice").save(os.path.join(dst, "base.png"))
    for kind in SCENES:
        page(pv, kind, "nice").crop(SCENE_BOX).save(os.path.join(dst, f"scene_{kind}.png"))
    for theme in THEMES:
        page(pv, "clear", theme).crop(TOMORROW_BOX).save(os.path.join(dst, f"tomorrow_{theme}.png"))
    icon_sheet(pv).save(os.path.join(dst, "icons.png"))


if __name__ == "__main__":
    main()
