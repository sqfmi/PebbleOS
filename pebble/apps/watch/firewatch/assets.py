#!/usr/bin/env python3
"""Make FireWatch Dynamic's images for 1-bit 200x200 displays.

Usage: assets.py <FireWatchDynamic/resources/images> <output directory>

The scenes are drawn for 200x228 colour displays. Each is cut to its top
200 rows, the info panel sitting on the dark forest at their foot, then
dithered (Atkinson) from a grey of its own levels: the panel's rows go black
under the text, and the brightest of the sky white. A blue sky is greyed
mostly from red, which sets a yellow sun apart from it. The icons become
white on black, to be drawn with GCompOpOr.
"""

import glob
import os
import sys

from PIL import Image

SIZE = (200, 200)
# Rows of the info panel, and of the scene above it.
PANEL = (105, 200)
ART = (0, 110)
ICONS = ("steps", "heart", "temp")


def flatten(im):
    im = im.convert("RGBA")
    black = Image.new("RGBA", im.size, (0, 0, 0, 255))
    return Image.alpha_composite(black, im).convert("RGB")


def grey(rgb):
    sky = list(rgb.crop((0, 0, rgb.width, 20)).get_flattened_data())
    blue_sky = sum(b for _, _, b in sky) > sum(r for r, _, _ in sky)
    wr, wg, wb = (0.55, 0.45, 0.0) if blue_sky else (0.40, 0.48, 0.12)
    g = Image.new("L", rgb.size)
    g.putdata([int(wr * r + wg * gg + wb * b) for r, gg, b in rgb.get_flattened_data()])
    return g


def percentile(values, p):
    values = sorted(values)
    return values[min(len(values) - 1, int(p * len(values)))]


def levels(g):
    panel = list(g.crop((0, PANEL[0], g.width, PANEL[1])).get_flattened_data())
    art = list(g.crop((0, ART[0], g.width, ART[1])).get_flattened_data())
    lo = percentile(panel, 0.90) + 2
    hi = max(percentile(art, 0.995), lo + 40)
    # Night scenes are dark throughout: lift their midtones.
    gamma = 0.75 if percentile(art, 0.5) < 60 else 1.0

    def level(v):
        t = min(max((v - lo) / (hi - lo), 0.0), 1.0)
        return int(255 * t**gamma)

    return g.point(level)


def atkinson(g):
    w, h = g.size
    px = [list(map(float, g.crop((0, y, w, y + 1)).get_flattened_data())) for y in range(h)]
    out = Image.new("1", (w, h))
    o = out.load()
    for y in range(h):
        for x in range(w):
            old = px[y][x]
            new = 255.0 if old >= 128 else 0.0
            o[x, y] = 1 if new else 0
            err = (old - new) / 8.0
            for dx, dy in ((1, 0), (2, 0), (-1, 1), (0, 1), (1, 1), (0, 2)):
                if 0 <= x + dx < w and y + dy < h:
                    px[y + dy][x + dx] += err
    return out


def scene(path):
    rgb = flatten(Image.open(path)).crop((0, 0) + SIZE)
    return atkinson(levels(grey(rgb)))


def icon(path):
    im = Image.open(path).convert("RGBA")
    out = Image.new("1", im.size)
    o = out.load()
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = im.getpixel((x, y))
            o[x, y] = 1 if a >= 128 and (r + g + b) / 3 >= 128 else 0
    return out


def main():
    src, dst = sys.argv[1], sys.argv[2]
    os.makedirs(dst, exist_ok=True)
    for path in sorted(glob.glob(os.path.join(src, "scene_*.png"))):
        scene(path).save(os.path.join(dst, os.path.basename(path)))
    for name in ICONS:
        icon(os.path.join(src, name + ".png")).save(os.path.join(dst, "icon_" + name + ".png"))


if __name__ == "__main__":
    main()
