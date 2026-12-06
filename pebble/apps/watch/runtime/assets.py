#!/usr/bin/env python3
"""Make Runtime's images for 1-bit 200x200 displays.

Usage: assets.py <runtime watchface directory> <output directory>

The VS Code desktop in its Mono theme is grey chrome (85), a black editor
and light ink. Ink becomes white, the chrome black, and chrome touching the
editor white, so the panes keep their edges. The page is 228 rows tall:
rows that only repeat their neighbour are cut, in the menu, tab strip,
editor, panel and status bar, to leave 200.

The weather glyphs and the status glyphs each make a sheet, white ink on
black, to draw with GCompOpOr.
"""

import os
import sys

from PIL import Image

W, H = 200, 200
CHROME = 85
INK = 110
# Dim ink on the black editor, such as the terminal's labels.
EDITOR_INK = 56
CUT = (
    [0, 1, 14]
    + list(range(17, 21))
    + list(range(35, 42))
    + list(range(137, 147))
    + [159, 160]
    + [226, 227]
)
WEATHER = (
    "clear",
    "night-clear",
    "partly-cloudy",
    "night-partly-cloudy",
    "cloudy",
    "drizzle",
    "rain",
    "snow",
    "snow-wind",
    "sleet",
    "na",
)
STATUS = ("bluetooth", "bluetooth-slash", "quiet-on")


def background(src):
    im = Image.open(src).convert("L")
    w, h = im.size
    px = im.load()
    out = Image.new("1", (w, h), 0)
    o = out.load()
    for y in range(h):
        for x in range(w):
            v = px[x, y]
            dark = any(
                px[x + dx, y + dy] == 0
                for dx in (-1, 0, 1)
                for dy in (-1, 0, 1)
                if 0 <= x + dx < w and 0 <= y + dy < h
            )
            if v >= INK or (dark and v >= EDITOR_INK and v != CHROME):
                o[x, y] = 1
            elif v == CHROME:
                near = (
                    px[x + dx, y + dy] == 0
                    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))
                    if 0 <= x + dx < w and 0 <= y + dy < h
                )
                o[x, y] = 1 if any(near) else 0
    cut = sorted(CUT)
    assert len(cut) == h - H, len(cut)
    for y in cut:
        row = [px[x, y] for x in range(w)]
        prev = [px[x, y - 1] for x in range(w)] if y else row
        nxt = [px[x, y + 1] for x in range(w)] if y + 1 < h else row
        assert row == prev or row == nxt, f"row {y} is not blank"
    keep = [y for y in range(h) if y not in cut]
    page = Image.new("1", (W, H), 0)
    for i, y in enumerate(keep):
        page.paste(out.crop((0, y, w, y + 1)), (0, i))
    return page


def sheet(icons, names):
    tiles = [Image.open(os.path.join(icons, f"{n}.png")).convert("RGBA") for n in names]
    width = sum(t.width for t in tiles)
    height = max(t.height for t in tiles)
    out = Image.new("1", (width, height), 0)
    x = 0
    for t in tiles:
        a = t.getchannel("A").point(lambda v: 1 if v >= 128 else 0, "1")
        out.paste(a, (x, 0))
        x += t.width
    return out


def main():
    src, outdir = sys.argv[1], sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    res = os.path.join(src, "resources")
    bg = background(os.path.join(res, "images", "background-mono~emery.png"))
    bg.save(os.path.join(outdir, "background.png"))
    icons = os.path.join(res, "icons")
    sheet(icons, [f"weather-now-{n}" for n in WEATHER]).save(
        os.path.join(outdir, "weather.png")
    )
    sheet(icons, STATUS).save(os.path.join(outdir, "status.png"))


if __name__ == "__main__":
    main()
