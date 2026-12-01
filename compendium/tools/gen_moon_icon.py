#!/usr/bin/env python3
"""Makes the companion's Blood Moon icon from a dump of the game (1.6.0): the full moon of its sky
(Model/Obj_Moon_A.Tex.sbfres), which the game keeps in grey, in red. The game's interface has no icon for it.

It is the game's image, so it never goes into this repository: copy it to
sdmc:/switch/botw-compendium/icons/ui/blood-moon.png on the SD card. Without it the app draws a plain red circle.

Usage: python gen_moon_icon.py <romfs folder> <output folder of gen_icons.py>
Needs oead (not Pillow).
"""
import math
import struct
import sys
import zlib
from pathlib import Path

import oead

sys.path.insert(0, str(Path(__file__).parent))
import bntx  # noqa: E402

TEXTURE = "Etc_Moon_A_Alb.1"  # the full moon; 2 to 8 are the other phases
SIZE = 72                     # the app draws it at 26 pixels; the texture gets mipmaps
DISC = 33.0                   # radius of the moon in the icon
SAMPLES = 4                   # per pixel, in each direction

# From the moon's darkest parts to its brightest
DARK, MID, LIGHT = (84, 8, 18), (214, 44, 50), (255, 150, 122)


def red(v):
    v = min(1.0, max(0.0, v)) ** 0.8
    a, b, t = (DARK, MID, v / 0.55) if v < 0.55 else (MID, LIGHT, (v - 0.55) / 0.45)
    return tuple(a[c] + (b[c] - a[c]) * t for c in range(3))


def write_png(path, w, h, rgba):
    raw = b"".join(b"\0" + bytes(rgba[y * w * 4:(y + 1) * w * 4]) for y in range(h))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) +
                     chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
    romfs, out = Path(sys.argv[1]), Path(sys.argv[2])
    blob = bytes(oead.yaz0.decompress((romfs / "Model/Obj_Moon_A.Tex.sbfres").read_bytes()))
    found = bntx.textures(blob, lambda name: name == TEXTURE)
    if not found:
        sys.exit(f"{TEXTURE} not found")
    _name, w, h, moon = found[0]

    def grey(x, y):
        x, y = min(max(x - 0.5, 0.0), w - 1.001), min(max(y - 0.5, 0.0), h - 1.001)
        x0, y0 = int(x), int(y)
        fx, fy = x - x0, y - y0
        at = [moon[(py * w + px) * 4] for py in (y0, y0 + 1) for px in (x0, x0 + 1)]
        return (at[0] * (1 - fx) + at[1] * fx) * (1 - fy) + (at[2] * (1 - fx) + at[3] * fx) * fy

    # Most of the texture is empty: the moon is the box of the pixels that show
    shown = [(i % w, i // w) for i in range(w * h) if moon[i * 4] * moon[i * 4 + 3] > 22 * 255]
    left, right = min(p[0] for p in shown), max(p[0] for p in shown) + 1
    top, bottom = min(p[1] for p in shown), max(p[1] for p in shown) + 1
    cx, cy, radius = (left + right) / 2, (top + bottom) / 2, (right - left + bottom - top) / 4
    white = sorted(moon[(y * w + x) * 4] for x, y in shown)[int(len(shown) * 0.97)]
    # A little inside the moon: its rim in the texture is dark and fades out
    k = radius * 0.965 / DISC

    icon = bytearray(SIZE * SIZE * 4)
    for y in range(SIZE):
        for x in range(SIZE):
            total, inside = [0.0, 0.0, 0.0], 0
            for s in range(SAMPLES * SAMPLES):
                px = x + (s % SAMPLES + 0.5) / SAMPLES - SIZE / 2
                py = y + (s // SAMPLES + 0.5) / SAMPLES - SIZE / 2
                if math.hypot(px, py) > DISC:
                    continue
                colour = red(0.12 + 0.88 * grey(cx + px * k, cy + py * k) / white)
                total = [total[c] + colour[c] for c in range(3)]
                inside += 1
            if inside:
                alpha = int(inside / (SAMPLES * SAMPLES) * 255 + 0.5)
                icon[(y * SIZE + x) * 4:(y * SIZE + x) * 4 + 4] = bytes(
                    [min(255, int(v / inside + 0.5)) for v in total] + [alpha])

    (out / "ui").mkdir(parents=True, exist_ok=True)
    path = out / "ui" / "blood-moon.png"
    write_png(path, SIZE, SIZE, icon)
    print(f"{path}: {TEXTURE}, centre {cx:g}, {cy:g}, radius {radius:g}, white {white}")


if __name__ == "__main__":
    main()
