#!/usr/bin/env python3
"""Makes source/HiddenShrineData.cpp: the shrines that are not simply there, and what brings them out.

    python3 -I tools/gen_hidden_shrines.py <botw> > source/HiddenShrineData.cpp

  <botw>  a checkout of github.com/leoetlino/botw with Map/MainField, Map/AocMainField and Quest

Not from a dump of the game (there was none at hand, 12/2026); the map there is that of 1.6.0. How it is known:
  - the parts of a shrine's entrance are the DgnObj_*DungeonEntrance*, *Shutter, *Elevator, *Terminal and *WarpPoint
    actors within 40 m of it. A LinkTag with a SaveFlag that "Create"s them is what they wait for; the flag every
    shrine waits for (MapTower_07_Demo, the end of the Great Plateau's first tower) does not count. An IceWall linked to
    them is a shrine frozen in ice;
  - the flag makes the entrance itself too, so there is nothing to see before it (checked here);
  - the flag belongs to the quest it is named after (<quest>_...), or to the one whose file waits for it. Two are named
    after neither (QUESTS); the three with no quest at all are told by what sets their flag (WITHOUT_QUEST).
The names of the quests are not here: the app reads them from quests.txt, by the hash of <quest>_Activated.
"""
import collections
import glob
import pathlib
import re
import sys
import zlib

FORK = pathlib.Path(__file__).resolve().parent.parent
ENTRANCES = ("DgnObj_DungeonEntrance", "DgnObj_DLC_ChampionsDungeonEntrance")
PARTS = (*ENTRANCES, "DgnObj_EntranceShutter", "DgnObj_EntranceElevator", "DgnObj_EntranceTerminal", "DgnObj_WarpPoint")
EVERY_SHRINE = "MapTower_07_Demo"
# Named after no quest: the shrine quest given right in front of each (31 and 20 m away)
QUESTS = {"Dungeon109_Appear": "MacuseIseki", "giant_dungeon": "Threebros_giant"}
WITHOUT_QUEST = {
    "CastleHarbor_DungeonAppear": "Torches",  # <- TwnObj_HyruleCastleObject_BigTorch_A_01
    "SandwormDef_Dungeon": "Torches",         # <- four SwitchCandlestick
    "NightStoneDungeonAppear": "LuminousStone",  # <- ActorObserverTag {ActorName: Item_Ore_G, Count: 1}
}


def crc(text):
    return zlib.crc32(text.encode())


def objects(root, folder):
    for path in sorted(glob.glob(f"{root}/Map/{folder}/*/*.yml")):
        text = pathlib.Path(path).read_text(encoding="utf-8")
        text = text[text.index("Objs:"):]
        rails = text.find("\nRails:")
        for block in re.split(r"\n(?=- )", text[:rails] if rails > 0 else text)[1:]:
            name = re.search(r"UnitConfigName: *['\"]?(\w+)", block)
            ident = re.search(r"\bHashId: *(?:!u )?(0x[0-9a-fA-F]+|\d+)", block)
            if name and ident:
                yield int(ident.group(1), 0), name.group(1), block


def position(block):
    m = re.search(r"Translate: *\[([^\]]+)\]", block)
    x, _, z = (float(v) for v in m.group(1).split(","))
    return x, z


def main():
    root = sys.argv[1]
    objs = {}
    for folder in ("MainField", "AocMainField"):  # the DLC's copy of a section last, so it wins
        for ident, name, block in objects(root, folder):
            objs[ident] = (name, block)
    parts = {i: (n, position(b)) for i, (n, b) in objs.items() if n.startswith(PARTS)}
    into = collections.defaultdict(list)
    for name, block in objs.values():
        if "LinksToObj" not in block or not name.startswith(("LinkTag", "IceWall")):
            continue
        flag = re.search(r"\bSaveFlag: *(?:!\w+ )?['\"]?([A-Za-z]\w+)", block)
        for link, dest in re.findall(r"DefinitionName: *['\"]?(\w+)['\"]?[\s\S]*?DestUnitHashId: *(?:!u )?(0x[0-9a-fA-F]+|\d+)",
                                     block[block.index("LinksToObj"):]):
            if int(dest, 0) in parts:
                into[int(dest, 0)].append((name, link, flag.group(1) if flag else ""))

    quests, waits = set(), collections.defaultdict(set)
    for path in glob.glob(f"{root}/Quest/*.yml"):
        quest = pathlib.Path(path).name[: -len(".quest.yml")]
        quests.add(quest)
        for flag in re.findall(r"(?:DependencyFlag|OffFlag): *['\"]?([A-Za-z]\w+)", pathlib.Path(path).read_text(encoding="utf-8")):
            waits[flag].add(quest)

    def quest_of(flag):
        if flag in QUESTS:
            return QUESTS[flag]
        words = flag.split("_")
        for n in range(len(words) - 1, 0, -1):
            if "_".join(words[:n]) in quests:
                return "_".join(words[:n])
        found = waits.get(flag, set())
        assert len(found) <= 1, (flag, found)
        return next(iter(found), None)

    # The app's own shrines: the hash of Location_Dungeon<NNN> and where it is, map up being -z
    source = (FORK / "source/Data.cpp").read_text(encoding="utf-8")
    shrines = [(int(h), float(x), float(z)) for h, x, z in
               re.findall(r"Data::(?:DLC)?Shrine\((\d+), (?:\"[^\"]*\", )?(-?[\d.]+)f?, (-?[\d.]+)f?\)", source)]
    assert len(shrines) == 136, len(shrines)
    number = {crc(f"Location_Dungeon{n:03d}"): n for n in range(136)}

    rows = []
    for ident, x, z in shrines:
        near = [i for i, (_, at) in parts.items() if abs(at[0] - x) < 40 and abs(at[1] - z) < 40]
        assert len(near) >= 4, (number[ident], len(near))
        links = [(parts[i][0], *link) for i in near for link in into[i]]
        flags = collections.Counter(f for _, n, link, f in links if n.startswith("LinkTag") and link == "Create" and f and
                                    f != EVERY_SHRINE and not f.startswith(("Enter_", "Open_", "Clear_", "Location_")))
        assert len(flags) <= 1, (number[ident], flags)
        if any(n.startswith("IceWall") for _, n, _, _ in links):
            assert not flags
            rows.append((ident, "Ice", "", ""))
        elif flags:
            flag = next(iter(flags))
            assert any(p.startswith(ENTRANCES) and link == "Create" and f == flag for p, _, link, f in links), number[ident]
            quest = quest_of(flag)
            assert quest or flag in WITHOUT_QUEST, (number[ident], flag)
            rows.append((ident, WITHOUT_QUEST.get(flag, "Quest"), flag, quest or ""))
        else:
            assert not any("SP" in parts[i][0] for i in near), number[ident]

    print("// Generated by tools/gen_hidden_shrines.py; do not edit.")
    print('#include "HiddenShrines.h"\n')
    print("const Data::HiddenShrine Data::HiddenShrines[] = {")
    for ident, how, flag, quest in sorted(rows):
        print(f"    {{{ident}u, HiddenHow::{how}, {crc(flag) if flag else 0}u, "
              f"{crc(quest + '_Activated') if quest else 0}u}}, // Dungeon{number[ident]:03d} {flag} {quest}".rstrip())
    print("};")
    print("const int Data::HiddenShrinesCount = sizeof(HiddenShrines) / sizeof(HiddenShrines[0]);")
    print(collections.Counter(r[1] for r in rows), len(rows), file=sys.stderr)


main()
