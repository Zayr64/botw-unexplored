#!/usr/bin/env python3
"""Makes source/ChestNotesData.cpp: what has to be done to get to the special chests that are not simply there.

    python3 tools/gen_chest_notes.py <romfs> <DLC content> > source/ChestNotesData.cpp

From the links between the objects of the world map (a dump of the game, 1.9.0, with the DLC's map files in place of the
base ones):
- a LinkTag with a flag of the save makes the chest ("Create"): FLAGS says what sets each flag, read in its event (the
  characters in it) or its quest. The chest is there once the flag is set. All these flags are saved. In 19 saves of the
  user (1.6.0), five of them (six chests) are off with the chests closed in 12 saves, and on with the chests open in the
  other 7; the other four (six chests) are off, with their chests closed, in all;
- a LinkTag without a flag makes it, when an enemy is defeated or a cracked wall breaks ("DeadUp", followed back
  through the other tags);
- the chest is in the ground (IsInGround); all of them are of iron, so Magnesis takes them out.

Left out: the chests made by a flag that only tells the DLC or Master Mode is there (ChestData.cpp has both), and the
one of the start of the game, made and deleted by several flags (the app tells its item is already had). Only CRC32
hashes go into the output. No dependencies: the formats are read by tools/nxfmt.py. Anything new stops it.
"""
import collections
import pathlib
import re
import sys
import zlib

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from gen_quests import map_units  # noqa: E402

FORK = pathlib.Path(__file__).resolve().parent.parent
TABLES = ("ArmorChests", "WeaponChests", "MaterialChests")
ALWAYS = {"HasAoCVer1", "AoC_HardMode_Enabled"}
# What sets each flag -> Data::ChestHow
FLAGS = {
    "CompleteDungeon_Activated": "Shrines",      # the quest that starts with the last shrine
    "AssassinBoss_TreasureBoxCreate": "Kohga",   # Demo347_1: Enemy_Assassin_Senior
    "KorinBox_Appear": "Ruta",                   # Demo344_4: Npc_Zora003, King Dorephan
    "Fire_Relic_TBox_Appear": "Rudania",         # Npc_Goron006, Bludo
    "Wind_Relic_TBox_Appear": "Medoh",           # Npc_HighMountain004, Kaneli
    "TaiyoBox_Appear": "Naboris",                # Electric_Relic: Npc_oasis003, Riju
    "CollaborationShootingStar_Xenoblade2_1_1_fallout": "Collaboration",  # the quest's three shooting stars
    "CollaborationShootingStar_Xenoblade2_1_2_fallout": "Collaboration",
    "CollaborationShootingStar_Xenoblade2_1_3_fallout": "Collaboration",
}
NEARBY = {"Enemy_Giant_Bone_AllDay": "Stalnox", "WallCrack": "Wall"}


def main():
    romfs, dlc = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    source = (FORK / "source/ChestData.cpp").read_text(encoding="utf-8")
    wanted = set()
    for table in TABLES:
        block = source[source.index(f"const Chest {table}[] = {{"):]
        wanted |= {int(h) for h in re.findall(r"\{(\d+)u,", block[: block.index("};")])}

    objects, links, chests = {}, collections.defaultdict(list), {}
    for units in map_units(romfs, dlc).values():
        for o in units:
            objects[o["HashId"]] = o
            crc = zlib.crc32(f"MainField_{o['UnitConfigName']}_{o['HashId']}".encode())
            if crc in wanted:
                chests[crc] = o
            for link in o.get("LinksToObj", []):
                links[link["DestUnitHashId"]].append((link["DefinitionName"], o["HashId"]))
    if len(chests) != len(wanted):
        sys.exit(f"{len(wanted) - len(chests)} chests are not in the map files")

    def flag_of(hash_id):
        return objects[hash_id].get("!Parameters", {}).get("SaveFlag", "")

    def deaths(hash_id, seen):
        """The objects whose end ("DeadUp") starts the links that lead to this one."""
        found = set()
        for definition, before in links[hash_id]:
            if definition == "DeadUp":
                found.add(objects[before]["UnitConfigName"])
            elif before not in seen:
                found |= deaths(before, seen | {before})
        return found

    rows = []
    for crc, chest in sorted(chests.items()):
        how, flag = "", ""
        makers = [source_id for definition, source_id in links[chest["HashId"]] if definition == "Create"]
        flags = {flag_of(m) for m in makers} - {""}
        before = [source_id for m in makers if not flag_of(m) for _, source_id in links[m]]
        if flags - ALWAYS:
            if len(makers) != 1:
                sys.exit(f"{crc}: made by more than one tag")
            flag = flags.pop()
            if flag not in FLAGS:
                sys.exit(f"{crc}: what sets {flag}?")
            how = FLAGS[flag]
        elif makers and not flags:
            if any(flag_of(b) for b in before):
                print(f"left out, made by several flags: {crc}", file=sys.stderr)
            else:
                names = set().union(*(deaths(m, {m}) for m in makers))
                if len(names) != 1 or not names <= set(NEARBY):
                    sys.exit(f"{crc}: made by {names}")
                how = NEARBY[names.pop()]
        if chest.get("!Parameters", {}).get("IsInGround", False):
            if how or not chest["UnitConfigName"].startswith("TBox_Field_Iron"):
                sys.exit(f"{crc}: in the ground and {how or chest['UnitConfigName']}")
            how = "Magnesis"
        if how:
            rows.append((crc, zlib.crc32(flag.encode()) if flag else 0, how))

    count = collections.Counter(how for _, _, how in rows)
    print("// Generated by tools/gen_chest_notes.py from the links of the world map. Do not edit.")
    print("// " + ", ".join(f"{n} {how}" for how, n in count.most_common()) + ".")
    print('#include "Chests.h"\n\nnamespace Data\n{\nconst ChestNote ChestNotes[] = {')
    for crc, flag, how in rows:
        print(f"    {{{crc}u, {flag}u, ChestHow::{how}}},")
    print("};\nconst int ChestNotesCount = sizeof(ChestNotes) / sizeof(ChestNotes[0]);\n}")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main()
