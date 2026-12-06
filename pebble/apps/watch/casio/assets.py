#!/usr/bin/env python3
"""Make Casio AE-20W's images for 1-bit 200x200 displays.

Usage: assets.py <Pebble-Casio-AE-20W checkout> <output directory>

The 144x168 face is scaled by 25/21 to 171x200, drawn 8 times larger and
averaged back down so its lines and curves keep an even weight, and is
centred on black. Its sprites (battery levels, DST, A, P and bluetooth) are
scaled by the same factor without smoothing, to keep their tiny letters,
and packed into one sheet:

  y 0..131    battery levels 0 to 10, 24x12 each, as the face orders them
  y 132..137  DST 14x6 at x 0, A 4x6 at x 15, P 4x6 at x 20
  y 138..148  bluetooth 6x11 at x 0
"""

import os
import sys

from PIL import Image

W, H = 200, 200
ART_W = 171
SUPER = 8
SPRITES = (
    [((0, 10 * n, 20, 10 * n + 10), (0, 12 * n), (24, 12)) for n in range(11)]
    + [
        ((0, 110, 12, 115), (0, 132), (14, 6)),
        ((13, 110, 16, 115), (15, 132), (4, 6)),
        ((17, 110, 20, 115), (20, 132), (4, 6)),
        ((0, 115, 5, 124), (0, 138), (6, 11)),
    ]
)


def threshold(im):
    return im.point(lambda v: 255 if v >= 128 else 0).convert("1")


def background(src):
    art = Image.open(src).convert("L")
    big = art.resize((art.width * SUPER, art.height * SUPER), Image.NEAREST)
    art = threshold(big.resize((ART_W, H), Image.BOX))
    page = Image.new("1", (W, H), 0)
    page.paste(art, ((W - ART_W) // 2, 0))
    return page


def sprites(src):
    sheet = Image.open(src).convert("L")
    out = Image.new("1", (24, 149), 0)
    for box, at, size in SPRITES:
        out.paste(threshold(sheet.crop(box).resize(size, Image.NEAREST)), at)
    return out


def main():
    src, outdir = sys.argv[1], sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    images = os.path.join(src, "resources", "images")
    background(os.path.join(images, "Background.png")).save(
        os.path.join(outdir, "background.png")
    )
    sprites(os.path.join(images, "Battery.png")).save(
        os.path.join(outdir, "sprites.png")
    )


if __name__ == "__main__":
    main()
