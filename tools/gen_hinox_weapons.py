#!/usr/bin/env python3
"""Makes source/HinoxWeaponsData.cpp: the weapons hanging from each Hinox of the map and what they become.

    python3 -I tools/gen_hinox_weapons.py <hinoxes.json> <LevelSensor.yml> <names.json> > source/HinoxWeaponsData.cpp

  hinoxes.json     a list of the 40 objects as the ZeldaMods object map gives them, from
                   https://radar.zeldamods.org/objs/MainField?q=actor:<actor>&limit=200&withMapNames=0
  LevelSensor.yml  Ecosystem/LevelSensor of github.com/leoetlino/botw
  names.json       https://objmap.zeldamods.org/game_files/names.json

Not from a dump of the game, as the other tables are: there was none at hand (12/2026). What the app already has from
a dump of 1.9.0 is checked against them: the flags of the 40 Hinoxes and their types (BossTypesData.cpp) and the points
of each kill (LynelData.cpp).

A Hinox's weapons (EquipItem1 to 5) are those the map places only while the world's level is low: when one is made,
the game passes it through ksys::eco::LevelSensor::scaleWeapon (zeldaret/botw), whatever the Hinox's LevelSensorMode
is (zeldamods.org/wiki/Difficulty_scaling, "For Hinox weapons"), except on the island of map area 28. The modifier the
weapon starts with (none or blue) changes when its own modifier improves but not which weapon it is (checked here), so
the table has one level per weapon: above it, the next one hangs there.
"""
import json
import pathlib
import re
import sys
import zlib

FORK = pathlib.Path(__file__).resolve().parent.parent
TYPES = {
    "Enemy_Giant_Junior": "RedHinox",
    "Enemy_Giant_Middle": "BlueHinox",
    "Enemy_Giant_Senior": "BlackHinox",
    "Enemy_Giant_Bone": "Stalnox",
    "Enemy_Giant_Bone_AllDay": "StalnoxAllDay",
}
NOT_SCALED_AREA = 28
MOST = 3


def weapon_tables(text):
    section = re.search(r"^weapon:\n(.*?)(?=^\w|\Z)", text, re.M | re.S).group(1)
    tables = []
    for block in re.split(r"^- actorType: ", section, flags=re.M)[1:]:
        actors = [(name, int(plus), float(value)) for name, plus, value in
                  re.findall(r"\{name: (\w+), plus: (-?\d+), value: ([\d.]+)\}", block)]
        tables.append((re.search(r"not_rank_up: (\w+)", block).group(1) == "true", actors))
    return tables


def scale(tables, weapon, modifier, level):
    """LevelSensor::scaleWeapon, loop by loop: the name only."""
    for not_rank_up, actors in tables:
        for j in range(len(actors) - 1):
            name, plus, value = actors[j]
            if plus == modifier and value < level and name == weapon:
                found = -1
                for k in range(j + 1, len(actors)):
                    if not not_rank_up or actors[k][0] == weapon:
                        found = k
                        if level <= actors[k][2]:
                            break
                return actors[found][0] if found >= 0 else weapon
    return weapon


def main():
    hinoxes = json.loads(pathlib.Path(sys.argv[1]).read_text(encoding="utf-8"))
    sensor = pathlib.Path(sys.argv[2]).read_text(encoding="utf-8")
    names = json.loads(pathlib.Path(sys.argv[3]).read_text(encoding="utf-8"))
    tables = weapon_tables(sensor)
    power = re.search(r"Level2WeaponPower: ([\d.]+)", sensor).group(1)

    # What the app has from the dump
    lynels = (FORK / "source/LynelData.cpp").read_text(encoding="utf-8")
    ours = [(int(h), float(p)) for h, p in re.findall(r"\{(\d+)u, ([\d.]+)f\},", lynels.split("KillPointsTable[] = {")[1])]
    section = re.search(r"^flag:\n(.*?)(?=^\w|\Z)", sensor, re.M | re.S).group(1)
    theirs = [(zlib.crc32(n.encode()), float(p)) for n, p in re.findall(r"name: (\w+),\s+point: ([\d.]+)", section)]
    if not ours or ours != theirs:
        sys.exit("the points of each kill are not those of LynelData.cpp")
    bosses = dict(re.findall(r"\{(\d+)u, BossType::(\w+)\}", (FORK / "source/BossTypesData.cpp").read_text(encoding="utf-8")))
    expected = {int(crc): kind for crc, kind in bosses.items() if kind in TYPES.values()}
    placed = {zlib.crc32(f"MainField_IsDefeat_{o['name']}_{o['hash_id']}".encode()): o for o in hinoxes}
    if {crc: TYPES[o["name"]] for crc, o in placed.items()} != expected:
        sys.exit("not the 40 Hinoxes of BossTypesData.cpp")

    # The weapon that follows each one, and the level above which it does
    after = {}
    todo = sorted({w for o in placed.values() for w in o["equip"]})
    values = sorted({v for _, actors in tables for _, _, v in actors})
    probes = [p for v in values for p in (v, v + 1e-4)] + [values[-1] + 1000.0]
    while todo:
        weapon = todo.pop()
        if weapon in after:
            continue
        after[weapon] = None
        previous = values[0]
        for level in probes:
            now = scale(tables, weapon, -1, level)
            if now != scale(tables, weapon, 0, level):
                sys.exit(f"{weapon}: the modifier changes the weapon at {level}")
            if now != weapon:
                after[weapon] = (now, previous)
                todo.append(now)
                break
            previous = level

    # Following the table one weapon at a time gives what the game's loop gives from the first one
    def follow(weapon, level):
        while after[weapon] and level > after[weapon][1]:
            weapon = after[weapon][0]
        return weapon
    for weapon in after:
        for level in probes:
            if follow(weapon, level) != scale(tables, weapon, -1, level):
                sys.exit(f"{weapon}: not a chain at {level}")

    order = sorted(after)
    index = {weapon: i for i, weapon in enumerate(order)}
    print("// Generated by tools/gen_hinox_weapons.py. Do not edit.")
    print(f"// {len(placed)} Hinoxes with {sum(len(o['equip']) for o in placed.values())} weapons; {len(order)} different "
          "ones can hang from them as the world's level rises.")
    print('#include "HinoxWeapons.h"\n\nnamespace Data\n{\nconst HinoxWeapon HinoxWeaponTable[] = {')
    for weapon in order:
        following, level = after[weapon] or (None, 0.0)
        print(f'    {{"{weapon}", "{names[weapon]}", {index[following] if following else -1}, {level!r}f}},')
    print("};\nconst int HinoxWeaponTableCount = sizeof(HinoxWeaponTable) / sizeof(HinoxWeaponTable[0]);\n")
    print("const HinoxNecklace HinoxNecklaces[] = {")
    for crc, o in sorted(placed.items()):
        if not 0 < len(o["equip"]) <= MOST:
            sys.exit(f"{len(o['equip'])} weapons")
        weapons = [index[w] for w in o["equip"]] + [-1] * (MOST - len(o["equip"]))
        scales = "false" if o["field_area"] == NOT_SCALED_AREA else "true"
        print(f"    {{{crc}u, {{{', '.join(map(str, weapons))}}}, {scales}}},")
    print("};\nconst int HinoxNecklacesCount = sizeof(HinoxNecklaces) / sizeof(HinoxNecklaces[0]);\n")
    print(f"const float WeaponLevelPerPoint = {float(power):.10f}f;\n}}")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main()
