#!/usr/bin/env python3
"""Makes the icon of the companion's Map tab from a dump of the game (1.9.0): the Sheikah eye of its interface
(SSIconPicture_00, Layout/Common.sblarc in Pack/Bootup.pack), in white (the app tints it) and about as big as the icons
of the other tabs. Chosen by the user over Link's arrow and the tower of the map (01/12).

It is the game's image, so it never goes into this repository: copy it to
sdmc:/switch/botw-compendium/icons/ui/tab-map.png on the SD card. Without it the tab has only its title.

Usage: python gen_tab_map_icon.py <romfs folder> <output folder of gen_icons.py>
Needs oead (not Pillow).
"""
import sys
from pathlib import Path

import oead

sys.path.insert(0, str(Path(__file__).parent))
import bntx  # noqa: E402
from gen_moon_icon import write_png  # noqa: E402

TEXTURE = "SSIconPicture_00"
SIZE = 72      # the app draws it at 30 pixels
HEIGHT = 47.0  # of the eye in the icon
SAMPLES = 4    # per pixel, in each direction


def main():
    romfs, out = Path(sys.argv[1]), Path(sys.argv[2])
    pack = oead.Sarc((romfs / "Pack/Bootup.pack").read_bytes())
    layout = oead.Sarc(oead.yaz0.decompress(bytes(pack.get_file("Layout/Common.sblarc").data)))
    found = [texture for f in layout.get_files() if f.name.endswith(".bntx")
             for texture in bntx.textures(bytes(f.data), lambda name: name.split("^")[0] == TEXTURE)]
    if not found:
        sys.exit(f"{TEXTURE} not found")
    _name, w, h, rgba = found[0]

    # The shape is the light part that is also opaque; the glow around it is darker and is left out
    level = [rgba[i * 4] * rgba[i * 4 + 3] / 255.0 / 255.0 for i in range(w * h)]
    shape = [(i % w, i // w) for i in range(w * h) if level[i] > 0.4]
    x0, y0 = min(p[0] for p in shape), min(p[1] for p in shape)
    x1, y1 = max(p[0] for p in shape) + 1, max(p[1] for p in shape) + 1
    scale = (y1 - y0) / HEIGHT

    def pixel(x, y):
        return level[y * w + x] if 0 <= x < w and 0 <= y < h else 0.0

    def light(x, y):
        x, y = x - 0.5, y - 0.5
        ix, iy = int(x // 1), int(y // 1)
        fx, fy = x - ix, y - iy
        return ((pixel(ix, iy) * (1 - fx) + pixel(ix + 1, iy) * fx) * (1 - fy) +
                (pixel(ix, iy + 1) * (1 - fx) + pixel(ix + 1, iy + 1) * fx) * fy)

    icon = bytearray(SIZE * SIZE * 4)
    for y in range(SIZE):
        for x in range(SIZE):
            total = 0.0
            for s in range(SAMPLES * SAMPLES):
                total += light((x0 + x1) / 2 + (x + (s % SAMPLES + 0.5) / SAMPLES - SIZE / 2) * scale,
                               (y0 + y1) / 2 + (y + (s // SAMPLES + 0.5) / SAMPLES - SIZE / 2) * scale)
            alpha = total / (SAMPLES * SAMPLES)
            if alpha < 0.06:
                alpha = 0.0
            icon[(y * SIZE + x) * 4:(y * SIZE + x) * 4 + 4] = bytes((255, 255, 255, int(alpha * 255 + 0.5)))

    (out / "ui").mkdir(parents=True, exist_ok=True)
    path = out / "ui" / "tab-map.png"
    write_png(path, SIZE, SIZE, icon)
    print(f"{path}: {TEXTURE} {w}x{h}, the eye at {x0},{y0}-{x1},{y1}")


if __name__ == "__main__":
    main()
