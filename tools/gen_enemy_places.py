#!/usr/bin/env python3
"""Makes source/EnemyPlacesData.cpp: where the enemies that the world's level counts are, for EXP to show on the map.

    python3 -I tools/gen_enemy_places.py <botw> > source/EnemyPlacesData.cpp

  <botw>  a checkout of github.com/leoetlino/botw with Map/MainField, Map/AocMainField, Map/CDungeon and Ecosystem

Not from a dump of the game (there was none at hand, 12/2026); the map there is that of 1.6.0. How it is known:
  - each enemy has a flag, MainField_<actor>_<hash id> (CDungeon_ in a shrine), set when it is defeated and reset by the
    Blood Moon;
  - an actor counts for the SameGroupActorName of its GeneralParamList, itself when that is empty (VARIANTS);
  - those with LevelSensorMode 1 become a stronger type as the world's level rises, but only the actors that
    Ecosystem/LevelSensor lists by name (SERIES, with the level above which each gives way to the next);
  - a tag linked by "Create" or "Delete" makes or removes some of them: by its own SaveFlag, or by that of the one tag
    behind it. One made by an area is there when Link comes. The few with a rule of more than one flag are left out;
  - in one area (NOT_SCALED_AREA) the game changes no type;
  - Master Mode puts each one type up (RANK_UP), after the world's level: uking::aoc::HardModeManager::rankUpEnemy of
    zeldaret/botw. Not those the map marks (DisableRankUpForHardMode), those with a name of their own (UniqueName) nor
    those in the shrines of the Test of Strength;
  - of the Expansion Pass's map (AocMainField) come those marks, the enemies that are only in Master Mode
    (IsHardModeActor, made by AoC_HardMode_Enabled) and its two bosses (COUNTED_DLC): their flags have the same name,
    MainField_<actor>_<hash id>.
The Lynels are in LynelData.cpp; the Yiga have no place with a flag. No dependencies.
"""
import collections
import glob
import pathlib
import re
import struct
import sys
import zlib

VARIANTS = {
    "Enemy_Giant_Bone_AllDay": "Enemy_Giant_Bone",
    "Enemy_Guardian_A_Fixed_Sand": "Enemy_Guardian_A_Fixed_Moss",
    "Enemy_Guardian_A_Fixed_Snow": "Enemy_Guardian_A_Fixed_Moss",
    "Enemy_Guardian_A_Moss": "Enemy_Guardian_A",
    "Enemy_Guardian_A_Sand": "Enemy_Guardian_A",
    "Enemy_Guardian_A_Snow": "Enemy_Guardian_A",
    "Enemy_Guardian_Mini_Junior_DetachLineBeam": "Enemy_Guardian_Mini_Junior",
    "Enemy_Guardian_Mini_Middle_DetachLineBeam": "Enemy_Guardian_Mini_Middle",
    "Enemy_Lizalfos_Electric_ForestTower": "Enemy_Lizalfos_Electric",
    "Enemy_Lizalfos_Fire_Guard_Ambush": "Enemy_Lizalfos_Fire",
    "Enemy_Moriblin_Senior_Volcano": "Enemy_Moriblin_Senior",
}
SERIES = [
    [("Enemy_Bokoblin_Junior", 4), ("Enemy_Bokoblin_Middle", 16), ("Enemy_Bokoblin_Senior", 32),
     ("Enemy_Bokoblin_Dark", 48)],
    [("Enemy_Moriblin_Junior", 11), ("Enemy_Moriblin_Middle", 37), ("Enemy_Moriblin_Senior", 65),
     ("Enemy_Moriblin_Senior_Volcano", 65), ("Enemy_Moriblin_Dark", 69)],
    [("Enemy_Lizalfos_Junior", 18), ("Enemy_Lizalfos_Middle", 32), ("Enemy_Lizalfos_Senior", 52),
     ("Enemy_Lizalfos_Dark", 56)],
]
GOLD = {"Enemy_Bokoblin_Dark": "Enemy_Bokoblin_Gold", "Enemy_Moriblin_Dark": "Enemy_Moriblin_Gold",
        "Enemy_Lizalfos_Dark": "Enemy_Lizalfos_Gold"}
# HardModeManager::rankUpEnemy, of the actors that are here
RANK_UP = {
    "Enemy_Bokoblin_Junior": "Enemy_Bokoblin_Middle", "Enemy_Bokoblin_Middle": "Enemy_Bokoblin_Senior",
    "Enemy_Bokoblin_Senior": "Enemy_Bokoblin_Dark", "Enemy_Moriblin_Junior": "Enemy_Moriblin_Middle",
    "Enemy_Moriblin_Middle": "Enemy_Moriblin_Senior", "Enemy_Moriblin_Senior": "Enemy_Moriblin_Dark",
    "Enemy_Lizalfos_Junior": "Enemy_Lizalfos_Middle", "Enemy_Lizalfos_Middle": "Enemy_Lizalfos_Senior",
    "Enemy_Lizalfos_Senior": "Enemy_Lizalfos_Dark", "Enemy_Giant_Junior": "Enemy_Giant_Middle",
    "Enemy_Giant_Middle": "Enemy_Giant_Senior", "Enemy_Golem_Junior": "Enemy_Golem_Middle",
    "Enemy_Golem_Middle": "Enemy_Golem_Senior", "Enemy_Guardian_Mini_Junior": "Enemy_Guardian_Mini_Middle",
    "Enemy_Guardian_Mini_Middle": "Enemy_Guardian_Mini_Senior",
    "Enemy_Guardian_Mini_Junior_DetachLineBeam": "Enemy_Guardian_Mini_Middle",
    "Enemy_Wizzrobe_Electric": "Enemy_Wizzrobe_Electric_Senior", "Enemy_Wizzrobe_Fire": "Enemy_Wizzrobe_Fire_Senior",
    "Enemy_Wizzrobe_Ice": "Enemy_Wizzrobe_Ice_Senior", **GOLD,
}
NOT_SCALED_AREA = 28
# What EXP counts and the map has, but for the Lynels, the bosses and the end of the game
COUNTED = {
    "Enemy_Wizzrobe_Electric", "Enemy_Wizzrobe_Fire", "Enemy_Wizzrobe_Ice", "Enemy_Wizzrobe_Electric_Senior",
    "Enemy_Wizzrobe_Fire_Senior", "Enemy_Wizzrobe_Ice_Senior", "Enemy_Guardian_A_Fixed_Moss", "Enemy_Guardian_A",
    "Enemy_Guardian_B", "Enemy_Guardian_C", "Enemy_Guardian_Mini_Middle", "Enemy_Guardian_Mini_Senior",
    "Enemy_Golem_Junior", "Enemy_Golem_Middle", "Enemy_Golem_Senior", "Enemy_Golem_Fire", "Enemy_Golem_Ice",
    "Enemy_Giant_Junior", "Enemy_Giant_Middle", "Enemy_Giant_Senior", "Enemy_Giant_Bone", "Enemy_Sandworm",
    "Enemy_Bokoblin_Senior", "Enemy_Bokoblin_Dark", "Enemy_Moriblin_Senior",
    "Enemy_Moriblin_Dark", "Enemy_Lizalfos_Senior", "Enemy_Lizalfos_Dark", "Enemy_Lizalfos_Electric",
    "Enemy_Lizalfos_Ice", "Enemy_Lizalfos_Fire", "RemainsFire_Drone_A_01",
}
# Only in the map of the Expansion Pass, each made by the flag of a quest of it
COUNTED_DLC = {"Enemy_Golem_Fire_R", "Enemy_SandwormR"}


class Unknown(Exception):
    pass


def crc(text):
    return zlib.crc32(text.encode())


Unit = collections.namedtuple("Unit", "actor id x z scales master flag links dungeon keeps")


def area_at(beco, x, z):
    """The number of the area of the map there, from Ecosystem/FieldMapArea."""
    magic, rows, divisor, _ = struct.unpack_from("<4I", beco)
    assert magic == 0x00112233
    offsets = [16 + rows * 4 + o * 2 for o in struct.unpack_from("<%dI" % rows, beco, 16)] + [len(beco)]
    row = min(rows - 1, max(0, int(z + 4000 + divisor / 2) // divisor))
    end = -5000
    for at in range(offsets[row], offsets[row + 1], 4):
        number, length = struct.unpack_from("<2H", beco, at)
        end += length * (10 if divisor == 10 else 1)
        if x < end:
            return number
    return -1


def units(root, folder):
    for path in sorted(glob.glob(f"{root}/Map/{folder}/**/*.muunt.yml", recursive=True)):
        text = pathlib.Path(path).read_text(encoding="utf-8")
        text = text[text.index("Objs:"):]
        rails = text.find("\nRails:")
        for block in re.split(r"\n(?=- )", text[:rails] if rails > 0 else text)[1:]:
            def find(pattern, default=None):
                m = re.search(pattern, block, re.M)
                return m.group(1).strip("'\"") if m else default
            number = r"(?:!u )?(0x[0-9a-fA-F]+|\d+)"
            place = find(r"^\s*(?:- )?Translate: *\[([^\]]+)\]", "0,0,0")
            x, _, z = (float(v) for v in place.split(","))
            links = [(d, int(h, 0)) for d, h in
                     re.findall(r"DefinitionName: *(\w+)\s*,?\s*DestUnitHashId: *" + number, block)]
            yield Unit(find(r"UnitConfigName: *(\S+)"), int(find(r"^\s*(?:- )?HashId: *" + number), 0), x, z,
                       int(find(r"\bLevelSensorMode: *(\d+)", "0")) >= 1,
                       find(r"\bIsHardModeActor: *(\w+)", "false") == "true", find(r"\bSaveFlag: *([^,}\n]+)", ""),
                       links, pathlib.Path(path).parent.name,
                       find(r"\bDisableRankUpForHardMode: *(\w+)", "false") == "true" or
                       bool(find(r"\bUniqueName: *([^,}\n]+)")))


def main():
    root = pathlib.Path(sys.argv[1])
    field = list(units(root, "MainField"))
    dlc = list(units(root, "AocMainField"))
    into = collections.defaultdict(list)
    for unit in field:
        for definition, ident in unit.links:
            into[ident].append((definition, unit))
    more = [unit for unit in dlc if unit.actor in COUNTED_DLC or unit.master]
    wanted = {unit.id for unit in more}
    for unit in dlc:  # the tags of the expansion's map, for what is taken from it alone
        for definition, ident in unit.links:
            if ident in wanted:
                into[ident].append((definition, unit))
    keeps = {unit.id for unit in dlc if unit.keeps}
    beco = (root / "Ecosystem/FieldMapArea.beco").read_bytes()

    def flag_behind(tag, depth=0):
        """The flag that sets this tag off, or None when nothing but Link coming does."""
        if tag.flag:
            if tag.actor in ("LinkTagAnd", "LinkTagOr"):
                return tag.flag
            raise Unknown
        if depth > 4 or tag.actor not in ("LinkTagAnd", "LinkTagOr", "Area"):
            raise Unknown
        if tag.actor == "Area" and any(d == "Delete" for d, _ in into[tag.id]):
            raise Unknown
        behind = {flag_behind(source, depth + 1) for _, source in into[tag.id]} - {None}
        if len(behind) > 1 or (tag.actor != "Area" and not into[tag.id]):
            raise Unknown
        return behind.pop() if behind else None

    def flag_of(unit, definition):
        found = {flag_behind(source) for d, source in into[unit.id] if d == definition} - {None}
        if len(found) > 1:
            raise Unknown
        return found.pop() if found else None

    kinds, index = [], {}  # (counter, next, until), and the actor of each
    for series in SERIES:
        for i, (actor, until) in enumerate(series):
            index[actor] = len(kinds)
            last = i + 1 == len(series)
            kinds.append((VARIANTS.get(actor, actor), -1 if last else len(kinds) + 1, 0 if last else until))
    series_actors = set(index)
    # The Guardian Scout II counts for nothing itself, but Master Mode makes it a III
    for actor in sorted(COUNTED | COUNTED_DLC | set(GOLD.values()) | {"Enemy_Guardian_Mini_Junior"}):
        if actor not in index:
            index[actor] = len(kinds)
            kinds.append((actor, -1, 0))

    def counts(kind, ranks_up):
        """Whether EXP counts this kind, or the one Master Mode makes of it."""
        counter = kinds[kind][0]
        return counter in counted or (ranks_up and RANK_UP.get(counter) in counted)

    counted = COUNTED | COUNTED_DLC | set(GOLD.values())
    rows, unknown = [], collections.Counter()
    for unit in field + more:
        scales = unit.scales and unit.actor in series_actors
        if scales and area_at(beco, unit.x, unit.z) == NOT_SCALED_AREA:
            scales = False
        ranks_up = unit.actor in RANK_UP and unit.id not in keeps
        counter = VARIANTS.get(unit.actor, unit.actor)
        kind = index.get(unit.actor if unit.actor in series_actors else counter)
        if kind is None or not (scales or counts(kind, ranks_up)):
            continue
        made = removed = None
        # The Stalnox come out at night: no flag to wait for
        if counter != "Enemy_Giant_Bone":
            try:
                made, removed = flag_of(unit, "Create"), flag_of(unit, "Delete")
            except Unknown:
                unknown[counter] += 1
                continue
        if unit.master:  # its flag is the mode's own, which the app knows by other means
            if made != "AoC_HardMode_Enabled" or removed:
                sys.exit(f"{unit.actor} {unit.id}: only in Master Mode, by {made} and {removed}")
            made = None
        rows.append((crc(f"MainField_{unit.actor}_{unit.id}"), unit.x, unit.z, kind, scales, crc(made) if made else 0,
                     crc(removed) if removed else 0, 0, ranks_up, unit.master, counter))
    for unit in units(root, "CDungeon"):
        counter = VARIANTS.get(unit.actor, unit.actor)
        strength = re.fullmatch(r"Dungeon(0[78]\d|135)", unit.dungeon)
        ranks_up = unit.actor in RANK_UP and not unit.keeps and not strength
        if counter in index and counts(index[counter], ranks_up):
            rows.append((crc(f"CDungeon_{unit.actor}_{unit.id}"), 0.0, 0.0, index[counter], False, 0, 0,
                         crc(f"Location_{unit.dungeon}"), ranks_up, False, counter))

    rows.sort()
    if len({row[0] for row in rows}) != len(rows):
        sys.exit("two enemies with the same flag")
    for counter, n in sorted(unknown.items()):
        print(f"left out, by a rule of more than one flag: {counter} {n}", file=sys.stderr)
    for counter, n in sorted(collections.Counter((row[10], "+" if row[4] else "", "up" if row[8] else "",
                                                  "master" if row[9] else "") for row in rows).items()):
        print(*counter, n, file=sys.stderr)

    print("// Generated by tools/gen_enemy_places.py. Do not edit.")
    print(f"// {len(rows)} enemies, {sum(row[4] for row in rows)} of them of a type that rises with the world's level and "
          f"{sum(row[7] != 0 for row in rows)} in shrines;")
    print(f"// Master Mode puts {sum(row[8] for row in rows)} one type up and has {sum(row[9] for row in rows)} of its own.")
    print('#include "EnemyPlaces.h"\n\nnamespace Data\n{\nconst EnemyKind EnemyKinds[] = {')
    for counter, following, until in kinds:
        above = index[RANK_UP[counter]] if counter in RANK_UP else -1
        print(f'    {{"{counter}", {following}, {until}.0f, {above}}},')
    print("};\nconst int EnemyKindsCount = sizeof(EnemyKinds) / sizeof(EnemyKinds[0]);\n\nconst EnemyPlace EnemyPlaces[] = {")
    for h, x, z, kind, scales, made, removed, shrine, ranks_up, master, _ in rows:
        print(f"    {{{h}u, {x:.1f}f, {z:.1f}f, {kind}, {str(scales).lower()}, {made}u, {removed}u, {shrine}u, "
              f"{str(ranks_up).lower()}, {str(master).lower()}}},")
    print("};\nconst int EnemyPlacesCount = sizeof(EnemyPlaces) / sizeof(EnemyPlaces[0]);\n}")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main()
