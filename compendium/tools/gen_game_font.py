#!/usr/bin/env python3
"""Makes the fonts of the BotW Companion from a dump of the game: text.bin, the font of its texts, and title.bin, the
one of its titles (Normal_00 and Special_00 of Font/Font_US.sbfarc, from a dump of 1.9.0). Chosen by the user over the
console's font and over the texts' alone (01/12).

They are the game's, so they never go into this repository or the app: copy them to sdmc:/switch/botw-companion/fonts/
on the SD card. Without them, or with a bad one, the console's font stays.

In the game they are BFFNT: the letters are pictures, on sheets that the Switch keeps upside down. A file made here
(read by source/PictureFont) starts with "BFNT" and, in 16 bits each, the height of a capital letter, the height of a
line (not used by the app) and the number of letters. Each letter has its character (32 bits), and in a byte each its
width, height, left (from the pen, signed), top (above the baseline, signed), advance and a spare one; then
width x height bytes of coverage, from the top. Only the characters of Latin text.

Usage: python gen_game_font.py <romfs folder> <output folder>
No dependencies: the formats are read by tools/nxfmt.py and bntx.py.
"""
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import bntx  # noqa: E402
import nxfmt  # noqa: E402

ARCHIVE = "Font/Font_US.sbfarc"
FONTS = {"text.bin": "Normal_00.bffnt", "title.bin": "Special_00.bffnt"}


def wanted(code):
    return 0x20 <= code < 0x250 or 0x2010 <= code <= 0x2044 or code in (0x20AC, 0x2212)


def sheets(blob, count):
    """(width, height, coverage) of each sheet of a font: the layers of its one texture, turned the right way up."""
    data = blob[blob.index(b"BNTX\0\0\0\0"):]
    info = data.index(b"BRTI")
    kind = struct.unpack_from("<I", data, info + 0x1C)[0] >> 8
    width, height = struct.unpack_from("<ii", data, info + 0x24)
    block_height = 1 << struct.unpack_from("<i", data, info + 0x34)[0]
    size = struct.unpack_from("<I", data, info + 0x50)[0] // count
    start = struct.unpack_from("<Q", data, struct.unpack_from("<Q", data, info + 0x70)[0])[0]
    for n in range(count):
        raw = data[start + n * size:start + (n + 1) * size]
        if kind == bntx.FORMAT_BC4:
            linear = bntx._deswizzle(raw, math.ceil(width / 4), math.ceil(height / 4), 8, block_height)
            pixels = bntx._decode_bc(linear, width, height, False)[::4]
        elif kind == bntx.FORMAT_R8:
            pixels = bntx._deswizzle(raw, width, height, 1, block_height)
        else:
            sys.exit(f"a sheet of format {kind:#x}")
        yield width, height, b"".join(pixels[y * width:(y + 1) * width] for y in range(height - 1, -1, -1))


def parse(data):
    """The blocks of a BFFNT (version 4): the cells of the sheets, the widths of each letter and the letter of each
    character."""
    if data[:4] != b"FFNT" or struct.unpack_from("<I", data, 8)[0] >> 24 != 4:
        sys.exit("not a BFFNT of version 4")
    font = {"widths": {}, "letters": {}}
    pos = struct.unpack_from("<H", data, 6)[0]
    for _ in range(struct.unpack_from("<H", data, 16)[0]):
        tag, length = struct.unpack_from("<4sI", data, pos)
        if tag == b"FINF":
            font["line"] = struct.unpack_from("<H", data, pos + 12)[0]
        elif tag == b"TGLP":
            font["cell"] = struct.unpack_from("<BB", data, pos + 8)
            font["sheets"] = data[pos + 10]
            font["baseline"], _format, font["columns"], font["rows"] = struct.unpack_from("<4H", data, pos + 16)
            font["start"] = struct.unpack_from("<I", data, pos + 28)[0]
        elif tag == b"CWDH":
            first, last = struct.unpack_from("<HH", data, pos + 8)
            for k in range(first, last + 1):
                font["widths"][k] = struct.unpack_from("<bBB", data, pos + 16 + 3 * (k - first)) # left, picture, advance
        elif tag == b"CMAP":
            first, last, method = struct.unpack_from("<IIH", data, pos + 8)
            at = pos + 24
            if method == 0: # one after the other
                offset = struct.unpack_from("<H", data, at)[0]
                pairs = [(code, offset + code - first) for code in range(first, last + 1)]
            elif method == 1: # a table
                pairs = [(code, struct.unpack_from("<H", data, at + 2 * (code - first))[0]) for code in range(first, last + 1)]
            else: # a list
                pairs = [struct.unpack_from("<IH", data, at + 4 + 8 * k) for k in range(struct.unpack_from("<H", data, at)[0])]
            font["letters"].update((code, letter) for code, letter in pairs if letter != 0xFFFF)
        pos += length
    return font


def convert(data):
    font = parse(data)
    cell_width, cell_height = font["cell"]
    pages = list(sheets(data[font["start"]:], font["sheets"]))
    cells = font["columns"] * font["rows"]
    letters = {}
    for code, letter in font["letters"].items():
        if not wanted(code) or letter not in font["widths"]:
            continue
        page_width, _height, page = pages[letter // cells]
        cell = letter % cells
        x = 1 + (cell % font["columns"]) * (cell_width + 1)
        y = 1 + (cell // font["columns"]) * (cell_height + 1)
        left, width, advance = font["widths"][letter]
        width = min(width, cell_width)
        rows = [page[(y + row) * page_width + x:(y + row) * page_width + x + width] for row in range(cell_height)]
        # Without the empty rows above and under it
        full = [row for row in range(cell_height) if any(value > 8 for value in rows[row])]
        first, last = (full[0], full[-1] + 1) if full else (0, 0)
        letters[code] = (left, font["baseline"] - first, width if full else 0, rows[first:last], advance)
    capital = letters[ord("H")][1]
    out = [b"BFNT", struct.pack("<3H", capital, font["line"], len(letters))]
    for code, (left, top, width, rows, advance) in sorted(letters.items()):
        out.append(struct.pack("<IBBbbBB", code, width, len(rows), left, top, advance, 0))
        out.extend(row[:width] for row in rows)
    return capital, len(letters), b"".join(out)


def main():
    romfs, out = Path(sys.argv[1]), Path(sys.argv[2])
    archive = nxfmt.sarc(nxfmt.yaz0((romfs / ARCHIVE).read_bytes()))
    out.mkdir(parents=True, exist_ok=True)
    for name, source in FONTS.items():
        capital, count, data = convert(bytes(archive[source]))
        (out / name).write_bytes(data)
        print(f"{name}: {count} letters of {source}, capitals of {capital} pixels, {len(data)} bytes")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main()
