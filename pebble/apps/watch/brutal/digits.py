#!/usr/bin/env python3
"""Scale BRUTAL's digits (a PDC image of pixel paths) for a shorter display.

Usage: digits.py <brutal/resources/digits~200w.pdc> <output.pdc>

Its 84x98 digits fill the 228-row Emery display; 6/7 of them, 72x84, fill
the 200-row one the same way. Every coordinate is scaled and rounded.
"""

import struct
import sys

NUM, DEN = 6, 7
PATH, CIRCLE, PRECISE = 1, 2, 3


def scale(v):
    return (v * NUM * 2 + DEN) // (DEN * 2)


def main():
    src = open(sys.argv[1], "rb").read()
    if src[:4] != b"PDCI":
        sys.exit("not a PDC image")
    ver, res, w, h = struct.unpack_from("<BBhh", src, 8)
    (n,) = struct.unpack_from("<H", src, 14)
    out = bytearray(src[:8]) + struct.pack("<BBhhH", ver, res, scale(w), scale(h), n)
    o = 16
    for _ in range(n):
        kind, flags, stroke, width, fill, extra, npts = struct.unpack_from("<BBBBBHH", src, o)
        o += 9
        if kind == CIRCLE:
            extra = scale(extra)
        elif kind not in (PATH, PRECISE):
            sys.exit(f"unknown command {kind}")
        pts = struct.unpack_from(f"<{2 * npts}h", src, o)
        o += 4 * npts
        out += struct.pack("<BBBBBHH", kind, flags, stroke, width, fill, extra, npts)
        out += struct.pack(f"<{2 * npts}h", *(scale(v) for v in pts))
    if o != len(src):
        sys.exit("trailing data")
    open(sys.argv[2], "wb").write(out)


if __name__ == "__main__":
    main()
