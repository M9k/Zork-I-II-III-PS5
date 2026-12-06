#!/usr/bin/env python3
# zork-I-II-III-ps5 - Convert a raw 1920x1080 RGBA dump into a PNG (stdlib only).
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Usage: make_png.py <in.rgba> <out.png> [scale-down factor]

import struct
import sys
import zlib

W, H = 1920, 1080


def main():
    raw = open(sys.argv[1], "rb").read()
    assert len(raw) == W * H * 4, "unexpected dump size"
    step = int(sys.argv[3]) if len(sys.argv) > 3 else 1
    rows = []
    for y in range(0, H, step):
        line = raw[y * W * 4:(y + 1) * W * 4]
        px = bytearray()
        for x in range(0, W, step):
            px += line[x * 4:x * 4 + 3]
        rows.append(b"\x00" + bytes(px))

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    w, h = (W + step - 1) // step, (H + step - 1) // step
    png = (b"\x89PNG\r\n\x1a\n" +
           chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
           chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b""))
    open(sys.argv[2], "wb").write(png)
    print(f"wrote {sys.argv[2]} ({w}x{h})")


if __name__ == "__main__":
    main()
