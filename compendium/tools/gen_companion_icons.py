#!/usr/bin/env python3
"""The BotW Companion's pictures that gen_icons.py does not make (0.2.3), from a dump of the game, with no dependency but
oead (no Pillow):
- items/<actor>.png for the item of each chest of the map (source/ChestActorData.cpp), the picture of the game's pouch
  (UI/StockItem/<actor>.sbitemico, or that of its itemUseIconActorName), at most 72 px, for the chest's card;
- ui/tab-armor.png, the shirt of the pause menu's armor category (Nt_PauseIconL_03 in Layout/Common.sblarc), white
  (the app tints it), for the Armor tab.

They are the game's images, so they never go into this repository: copy the output folder's contents to
sdmc:/switch/botw-compendium/icons/ (items/ and ui/). The pictures already in <icons folder> are not made again.

Usage: python gen_companion_icons.py <romfs folder> <output folder> [<icons folder already on the SD>]
"""
import re
import sys
from pathlib import Path

import oead

sys.path.insert(0, str(Path(__file__).parent))
import bntx  # noqa: E402
from gen_moon_icon import write_png  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
ITEM_SIZE = 72


def smaller(rgba, w, h, size):
    """The picture at most `size` pixels on its longest side: the average of the source pixels each covers."""
    if max(w, h) <= size:
        return rgba, w, h
    nw, nh = max(1, round(w * size / max(w, h))), max(1, round(h * size / max(w, h)))
    out = bytearray(nw * nh * 4)
    for y in range(nh):
        y0, y1 = y * h // nh, max(y * h // nh + 1, (y + 1) * h // nh)
        for x in range(nw):
            x0, x1 = x * w // nw, max(x * w // nw + 1, (x + 1) * w // nw)
            acc = [0, 0, 0, 0]
            for sy in range(y0, y1):
                for sx in range(x0, x1):
                    i = (sy * w + sx) * 4
                    a = rgba[i + 3]
                    acc[0] += rgba[i] * a
                    acc[1] += rgba[i + 1] * a
                    acc[2] += rgba[i + 2] * a
                    acc[3] += a
            n = (y1 - y0) * (x1 - x0)
            o = (y * nw + x) * 4
            if acc[3]:
                out[o:o + 3] = bytes(round(c / acc[3]) for c in acc[:3])
            out[o + 3] = round(acc[3] / n)
    return bytes(out), nw, nh


def main():
    romfs, out = Path(sys.argv[1]), Path(sys.argv[2])
    have = {p.stem for p in Path(sys.argv[3]).joinpath("items").glob("*.png")} if len(sys.argv) > 3 else set()
    (out / "items").mkdir(parents=True, exist_ok=True)
    (out / "ui").mkdir(parents=True, exist_ok=True)
    actors = re.findall(r'^    "([^"]+)",$', (ROOT / "source/ChestActorData.cpp").read_text(encoding="utf-8"), re.M)
    info = {str(a["name"]): a for a in oead.byml.from_binary(
        oead.yaz0.decompress((romfs / "Actor/ActorInfo.product.sbyml").read_bytes()))["Actors"]}
    made, skipped, missing = 0, 0, []
    for actor in sorted(set(actors)):
        if actor in have:
            skipped += 1
            continue
        alias = str(info.get(actor, {}).get("itemUseIconActorName", "") or "")
        path = next((romfs / "UI/StockItem" / (n + ".sbitemico") for n in (actor, alias)
                     if n and (romfs / "UI/StockItem" / (n + ".sbitemico")).exists()), None)
        textures = bntx.textures(bytes(oead.yaz0.decompress(path.read_bytes()))) if path else []
        if not textures:
            missing.append(actor)
            continue
        _, w, h, rgba = textures[0]
        rgba, w, h = smaller(rgba, w, h, ITEM_SIZE)
        write_png(out / "items" / (actor + ".png"), w, h, rgba)
        made += 1

    pack = oead.Sarc((romfs / "Pack/Bootup.pack").read_bytes())
    layout = oead.Sarc(oead.yaz0.decompress(bytes(pack.get_file("Layout/Common.sblarc").data)))
    tab = None
    for f in layout.get_files():
        if f.name.endswith(".bntx"):
            for name, w, h, rgba in bntx.textures(bytes(f.data), lambda n: n.split("^")[0] == "Nt_PauseIconL_03"):
                tab = (w, h, bytes(b for i in range(w * h) for b in (255, 255, 255, rgba[i * 4 + 3])))
    if tab:
        write_png(out / "ui" / "tab-armor.png", *tab)
    print(f"items: {made} made, {skipped} already there, no picture for {len(missing)} {missing}; tab-armor: {'yes' if tab else 'NOT FOUND'}")


if __name__ == "__main__":
    main()
