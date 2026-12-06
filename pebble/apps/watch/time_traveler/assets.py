#!/usr/bin/env python3
"""Make Time Traveler's world maps for 1-bit displays.

Usage: assets.py <time-traveler checkout> <output directory>

The Emery map (200x100, land 255 on sea 0, with two grey steps on the
coast) is toned as the colour app tones it, its land and sea blended, and
dithered with an 8x8 Bayer matrix into two maps: day, white land on a
mid-grey sea, and night, light grey land on a near-black sea. The app draws
the night map over the day map wherever the sun has set.
"""

import os
import sys

from PIL import Image

BAYER = (
    (0, 32, 8, 40, 2, 34, 10, 42),
    (48, 16, 56, 24, 50, 18, 58, 26),
    (12, 44, 4, 36, 14, 46, 6, 38),
    (60, 28, 52, 20, 62, 30, 54, 22),
    (3, 35, 11, 43, 1, 33, 9, 41),
    (51, 19, 59, 27, 49, 17, 57, 25),
    (15, 47, 7, 39, 13, 45, 5, 37),
    (63, 31, 55, 23, 61, 29, 53, 21),
)
# Grey (0 black, 255 white) of the sea and the land.
DAY = (112, 255)
NIGHT = (16, 160)


def dither(world, sea, land):
    out = Image.new("1", world.size, 0)
    px = world.load()
    o = out.load()
    for y in range(world.height):
        for x in range(world.width):
            grey = sea + (land - sea) * px[x, y] / 255
            o[x, y] = 1 if grey > (BAYER[y % 8][x % 8] + 0.5) * 4 else 0
    return out


def main():
    src, outdir = sys.argv[1], sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    world = Image.open(
        os.path.join(src, "resources", "images", "world_map_large.png")
    ).convert("L")
    dither(world, *DAY).save(os.path.join(outdir, "map_day.png"))
    dither(world, *NIGHT).save(os.path.join(outdir, "map_night.png"))


if __name__ == "__main__":
    main()
