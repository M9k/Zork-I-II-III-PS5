#!/usr/bin/env python3
# zork-I-II-III-ps5 - Draw all the app's artwork: the icon and the game
# picker's three cards.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Usage: make-art.py <font8x8 checkout> <repository root>     (or: make art)
#
#   app/sce_sys/icon0.png   512x512: "ZORK" over "I-II-III"
#   app/art/zork1.png ...   520x560 cards: "ZORK", the game's numeral, its year
#
# Everything is drawn in the public-domain 8x8 font the app's terminal uses,
# amber on the terminal's dark background, with drop shadows, an inset frame
# and faint scanlines. Our own artwork, so the whole app can be
# redistributed under this repository's license: no official logo or box
# art. Standard library only; app/art/*.png must stay 8-bit RGB, not
# interlaced (scripts/gen-sources.py reads them).

import os
import re
import struct
import sys
import zlib

BACKGROUND = (8, 10, 18)    # the terminal's background (src/term.c)
AMBER = (255, 196, 92)      # the terminal's input/heading color
SHADOW = (92, 52, 12)
FRAME = (58, 44, 22)
MUTED = (150, 110, 52)

CARD_W, CARD_H = 520, 560   # CARD_ART_W x CARD_ART_H in scripts/gen-sources.py
YEARS = ("1980", "1981", "1982")


def load_font(path):
    src = open(os.path.join(path, "font8x8_basic.h"), encoding="utf-8").read()
    rows = re.findall(r"\{((?:\s*0x[0-9A-Fa-f]{2}\s*,?){8})\}", src)
    if len(rows) < 128:
        raise SystemExit("unexpected font8x8_basic.h")
    return [[int(b, 16) for b in re.findall(r"0x([0-9A-Fa-f]{2})", r)] for r in rows[:128]]


def text_mask(font, text):
    """1-bit rows of `text` (8 px per character, bit 0 = leftmost), trimmed
    to the ink so it can be centred exactly."""
    width = 8 * len(text)
    mask = [[0] * width for _ in range(8)]
    for i, ch in enumerate(text):
        for y, bits in enumerate(font[ord(ch)]):
            for x in range(8):
                if bits >> x & 1:
                    mask[y][8 * i + x] = 1
    cols = [x for x in range(width) if any(mask[y][x] for y in range(8))]
    rows = [y for y in range(8) if any(mask[y])]
    return [r[cols[0]:cols[-1] + 1] for r in mask[rows[0]:rows[-1] + 1]]


class Canvas:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.px = [[BACKGROUND] * w for _ in range(h)]

    def stamp(self, mask, scale, cx, top, color, dx=0, dy=0):
        x0 = cx - len(mask[0]) * scale // 2 + dx
        for my, row in enumerate(mask):
            for mx, on in enumerate(row):
                if not on:
                    continue
                for y in range(top + dy + my * scale, top + dy + (my + 1) * scale):
                    for x in range(x0 + mx * scale, x0 + (mx + 1) * scale):
                        if 0 <= x < self.w and 0 <= y < self.h:
                            self.px[y][x] = color

    def text(self, mask, scale, top, color=AMBER, shadow=SHADOW):
        """Centred text with a drop shadow; returns its height."""
        cx = self.w // 2
        if shadow:
            self.stamp(mask, scale, cx, top, shadow, dx=scale // 2 + 2, dy=scale // 2 + 2)
        self.stamp(mask, scale, cx, top, color)
        return len(mask) * scale

    def frame(self, outer=28, inner=34):
        """A thin inset frame, like the game picker's highlight."""
        for y in range(self.h):
            for x in range(self.w):
                in_outer = outer <= x < self.w - outer and outer <= y < self.h - outer
                in_inner = inner <= x < self.w - inner and inner <= y < self.h - inner
                if in_outer and not in_inner:
                    self.px[y][x] = FRAME

    def scanlines(self, inset=36):
        for y in range(inset, self.h - inset, 4):
            row = self.px[y]
            for x in range(inset, self.w - inset):
                row[x] = tuple(c * 7 // 8 for c in row[x])

    def save(self, path):
        raw = b"".join(b"\x00" + bytes(c for px in row for c in px) for row in self.px)

        def chunk(kind, data):
            body = kind + data
            return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

        png = (b"\x89PNG\r\n\x1a\n"
               + chunk(b"IHDR", struct.pack(">IIBBBBB", self.w, self.h, 8, 2, 0, 0, 0))
               + chunk(b"IDAT", zlib.compress(raw, 9))
               + chunk(b"IEND", b""))
        with open(path, "wb") as f:
            f.write(png)
        print(f"wrote {path} ({self.w}x{self.h})")


def icon(font, path):
    c = Canvas(512, 512)
    c.frame()
    zork = text_mask(font, "ZORK")
    numerals = text_mask(font, "I-II-III")
    big, small = 12, 6   # pixels per font pixel: both lines 372 px wide
    gap = 7 * small
    top = (c.h - (len(zork) * big + gap + len(numerals) * small)) // 2
    top += c.text(zork, big, top) + gap
    c.text(numerals, small, top)
    c.scanlines()
    c.save(path)


def card(font, game, path):
    c = Canvas(CARD_W, CARD_H)
    c.frame()
    zork = text_mask(font, "ZORK")
    numeral = text_mask(font, "I" * (game + 1))
    year = text_mask(font, YEARS[game])
    big, num, small = 12, 18, 4   # "ZORK" 372 px wide, "III" 360 px
    gap1, gap2 = 48, 64
    height = len(zork) * big + gap1 + len(numeral) * num + gap2 + len(year) * small
    top = (c.h - height) // 2
    top += c.text(zork, big, top) + gap1
    top += c.text(numeral, num, top) + gap2
    c.text(year, small, top, color=MUTED, shadow=None)
    c.scanlines()
    c.save(path)


def main():
    font = load_font(sys.argv[1])
    root = sys.argv[2]
    icon(font, os.path.join(root, "app", "sce_sys", "icon0.png"))
    for game in range(3):
        card(font, game, os.path.join(root, "app", "art", "zork%d.png" % (game + 1)))


if __name__ == "__main__":
    main()
