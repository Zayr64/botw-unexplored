#!/usr/bin/env python3
"""Makes shrines.txt for the BotW Companion: the name and the trial of every shrine, those of the Champions' Ballad too.

    python3 tools/gen_shrine_texts.py <romfs> > shrines.txt

The texts are the game's own (Pack/Bootup_USen.pack -> Message/Msg_USen.product.ssarc -> StaticMsg/Dungeon.msbt:
Dungeon<NNN> is a shrine's name, Dungeon<NNN>_sub its trial), so the output goes to the SD card only
(sdmc:/switch/botw-companion/shrines.txt) and never into this repository. No dependencies: tools/nxfmt.py reads the
formats. A shrine is known to the app by the CRC32 of Location_Dungeon<NNN>, the flag of its discovery: 120 in the
base game (000 to 119) and 16 in the Champions' Ballad (120 to 135), whose names the base game's text has too.

After a first line "# BOTW_COMPANION_SHRINES 1", one line per shrine, tab separated: that CRC32, the name, the trial;
the last line is "END <the number of lines before it>" (0.2.12; the app refuses a file whose count does not match).
"""
import pathlib
import re
import sys
import zlib

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import nxfmt  # noqa: E402


def clean(text):
    return re.sub(r"[\x00-\x1f]+", " ", text).strip()


def main():
    romfs = pathlib.Path(sys.argv[1])
    pack = nxfmt.sarc((romfs / "Pack/Bootup_USen.pack").read_bytes())
    raw = bytes(pack[next(n for n in pack if n.endswith(".ssarc"))])
    messages = nxfmt.sarc(nxfmt.yaz0(raw) if raw[:4] == b"Yaz0" else raw)
    texts = nxfmt.msbt_texts(bytes(messages[next(n for n in messages if n.endswith("StaticMsg/Dungeon.msbt"))]))
    lines = ["# BOTW_COMPANION_SHRINES 1"]
    for index in range(136):
        key = "Dungeon%03d" % index
        name, trial = clean(texts.get(key, "")), clean(texts.get(key + "_sub", ""))
        if not name:
            sys.exit("no name for " + key)
        lines.append("%d\t%s\t%s" % (zlib.crc32(("Location_" + key).encode()), name, trial))
    print("shrines: %d, with a trial: %d" % (len(lines) - 1, sum(1 for l in lines[1:] if l.split("\t")[2])),
          file=sys.stderr)
    lines.append("END %d" % len(lines))
    sys.stdout.buffer.write(("\n".join(lines) + "\n").encode("utf-8"))


if __name__ == "__main__":
    main()
