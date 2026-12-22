#!/usr/bin/env python3
"""Where each material the Reserve can ask for is found: source/MaterialPlacesData.cpp.

Usage: gen_material_places.py <botw data> <folder of the radar's answers> <output .cpp>

<botw data>: https://github.com/leoetlino/botw, the folders Map/MainField, Map/AocMainField, Actor/ShopData and
Ecosystem.
The radar's answers (https://radar.zeldamods.org), saved as they come:
  lotm.json, onehit.json   /objs/MainField?q=lotm:1 (and onehit:1)&limit=-1&withMapNames=0
  rail_<hash id>.json      /rail/<hash id> of the three dragons (DRAGONS)

What counts as a place, by hand (SOURCES): what grows or lives there as such, the deposits and the enemies whose drop
table gives the material often enough to go there for it. Left out: crates, barrels, pots, trees and loose rocks, which
give a bit of everything everywhere; the objects of the Master Mode, of the One-Hit Obliterator and of the nights of
the Lord of the Mountain, which are not always there; the other field of the DLC.

Master Mode has a table of its own for the materials whose places are others there: every enemy one type up (RANK_UP, as
uking::aoc::HardModeManager::rankUpEnemy of zeldaret/botw, but those the Expansion Pass's map marks), those only that
mode has, and the silver enemies as a source of three ores (each gives 0.3 to 0.75 of them), which Normal Mode's map
does not place.
"""
import json
import pathlib
import re
import struct
import sys
import zlib
from concurrent.futures import ProcessPoolExecutor

POINTS, ROUTE, REGION = "Points", "Route", "Region"
DRAGONS = {"Farosh": 0x4FB21727, "Dinraal": 0x54D56291, "Naydra": 0x86B9A466}

ORE = ("Ore deposits", ["Obj_Mineral_A_01", "Obj_MineralBury_A_01"])
RARE = ("Rare ore deposits", ["Obj_Mineral_B_01"])
GLOW = ("Luminous Stone deposits", ["Obj_Mineral_C_01"])


def golems(*kinds):
    return ("Taluses", ["Enemy_Golem_" + k for k in kinds])


def enemies(label, pattern):
    return (label, re.compile(pattern))


BOKOBLIN = enemies("Bokoblins", r"Enemy_Bokoblin_\w+")
BOKOBLIN_2 = enemies("Bokoblins, blue or stronger", r"Enemy_Bokoblin_(Middle|Senior|Dark|Gold|Guard_Middle)\w*")
LIZALFOS = enemies("Lizalfos", r"Enemy_Lizalfos_\w+")
LIZALFOS_2 = enemies("Lizalfos, blue or stronger", r"Enemy_Lizalfos_(Middle|Senior|Dark|Gold|Guard_Middle)\w*")
MOBLIN = enemies("Moblins", r"Enemy_Moriblin_\w+")
MOBLIN_2 = enemies("Moblins, blue or stronger", r"Enemy_Moriblin_(Middle|Senior|Dark|Gold)\w*")
LYNEL = enemies("Lynels", r"Enemy_Lynel_\w+")
HINOX = enemies("Hinoxes", r"Enemy_Giant_(Junior|Middle|Senior)")
HINOX_ALL = enemies("Hinoxes", r"Enemy_Giant_\w+")
OCTOROK = enemies("Octoroks", r"Enemy_Octarock\w*")
MOLDUGA = enemies("Moldugas", r"Enemy_Sandworm")
SILVER = enemies("Enemies, silver or stronger", r"Enemy_(Bokoblin|Moriblin|Lizalfos|Lynel)_(Dark|Gold)")
GUARDIAN = enemies("Guardians", r"Enemy_Guardian_[ABC](_\w+)?")
HUSK = ("Broken Guardians", ["FldObj_RuinGuardian_A_Dynamic", "FldObj_RuinGuardianSand_A_Dynamic"])
BURIED = ("Buried parts", ["TreasureSpot_00"])  # only those of the table RuinGuardian

RANK_UP = {"Enemy_%s_%s" % (family, low): "Enemy_%s_%s" % (family, high)
           for family in ("Bokoblin", "Moriblin", "Lizalfos", "Lynel")
           for low, high in (("Junior", "Middle"), ("Middle", "Senior"), ("Senior", "Dark"))}
RANK_UP.update({"Enemy_%s_%s" % (family, low): "Enemy_%s_%s" % (family, high) for family in ("Giant", "Golem")
                for low, high in (("Junior", "Middle"), ("Middle", "Senior"))})
RANK_UP.update({"Enemy_%s_Guard_Junior%s" % (family, end): "Enemy_%s_Guard_Middle%s" % (family, end)
                for family, end in (("Bokoblin", ""), ("Bokoblin", "_Ambush"), ("Bokoblin", "_TreeHouseTop"),
                                    ("Lizalfos", ""), ("Lizalfos", "_LongVisibility"))})
RANK_UP["Enemy_Lizalfos_Junior_Guard_Ambush"] = "Enemy_Lizalfos_Middle_Guard_Ambush"


def wild(*actors):
    return ("In the wild", list(actors))


MASTER_MODE_TOO = {"Item_Ore_B": SILVER, "Item_Ore_C": SILVER, "Item_Ore_D": SILVER}
SOURCES = {
    "Item_Ore_A": [RARE, golems("Senior")],
    "Item_Ore_B": [RARE, golems("Junior", "Fire", "Senior")],
    "Item_Ore_C": [RARE, golems("Ice", "Senior")],
    "Item_Ore_D": [RARE, golems("Senior")],
    "Item_Ore_E": [ORE, golems("Junior", "Middle", "Senior", "Fire", "Ice")],
    "Item_Ore_F": [ORE, RARE, golems("Junior", "Middle", "Senior")],
    "Item_Ore_G": [GLOW, golems("Middle")],
    "Item_Ore_I": [ORE, golems("Fire", "Ice")],
    "Item_Enemy_00": [BOKOBLIN], "Item_Enemy_01": [BOKOBLIN], "Item_Enemy_02": [BOKOBLIN_2],
    "Item_Enemy_03": [LIZALFOS], "Item_Enemy_04": [LIZALFOS], "Item_Enemy_05": [LIZALFOS_2],
    "Item_Enemy_06": [MOBLIN], "Item_Enemy_07": [MOBLIN], "Item_Enemy_08": [MOBLIN_2],
    "Item_Enemy_12": [LYNEL], "Item_Enemy_13": [LYNEL], "Item_Enemy_14": [LYNEL],
    "Item_Enemy_15": [enemies("Fire Chuchus", r"Enemy_Chuchu_Fire_\w+")],
    "Item_Enemy_16": [enemies("Electric Chuchus", r"Enemy_Chuchu_Electric_\w+")],
    "Item_Enemy_17": [enemies("Ice Chuchus", r"Enemy_Chuchu_Ice_\w+")],
    "Item_Enemy_40": [enemies("Chuchus", r"Enemy_Chuchu_(Junior|Middle|Senior)")],
    "Item_Enemy_18": [enemies("Keese", r"Enemy_Keese(_AllDay)?")],
    "Item_Enemy_19": [enemies("Keese", r"Enemy_Keese\w*")],
    "Item_Enemy_44": [enemies("Fire Keese", r"Enemy_Keese_Fire\w*")],
    "Item_Enemy_45": [enemies("Electric Keese", r"Enemy_Keese_Electric\w*")],
    "Item_Enemy_46": [enemies("Ice Keese", r"Enemy_Keese_Ice\w*")],
    "Item_Enemy_20": [OCTOROK], "Item_Enemy_21": [OCTOROK], "Item_Enemy_57": [OCTOROK],
    "Item_Enemy_24": [MOLDUGA], "Item_Enemy_25": [MOLDUGA],
    "Item_Enemy_26": [GUARDIAN, HUSK, BURIED], "Item_Enemy_27": [GUARDIAN, HUSK, BURIED],
    "Item_Enemy_28": [GUARDIAN, HUSK, BURIED], "Item_Enemy_29": [GUARDIAN, HUSK, BURIED],
    "Item_Enemy_30": [GUARDIAN, HUSK], "Item_Enemy_31": [GUARDIAN],
    "Item_Enemy_32": [HINOX], "Item_Enemy_33": [HINOX_ALL], "Item_Enemy_34": [HINOX],
    "Item_Enemy_41": [enemies("Fire-Breath Lizalfos", r"Enemy_Lizalfos_Fire\w*")],
    "Item_Enemy_42": [enemies("Ice-Breath Lizalfos", r"Enemy_Lizalfos_Ice\w*")],
    "Item_Enemy_43": [enemies("Electric Lizalfos", r"Enemy_Lizalfos_Electric\w*")],
    "BeeHome": [("Beehives", ["BeeHome"])],
    "Item_Meat_01": [("Animals", ["Animal_WildGoat_A", "Animal_Boar_A", "Animal_Boar_C", "Animal_Fox_A"])],
    "Item_Meat_11": [("Animals", ["Animal_Elk_A", "Animal_Rhino_A", "Animal_Wolf_C"])],
    # Sold only
    "Item_Material_02": [], "Item_Material_06": [],
}
for part, dragon in ((38, "Dinraal"), (39, "Dinraal"), (47, "Dinraal"), (48, "Dinraal"), (49, "Naydra"), (50, "Naydra"),
                     (51, "Naydra"), (52, "Naydra"), (53, "Farosh"), (54, "Farosh"), (55, "Farosh"), (56, "Farosh")):
    SOURCES["Item_Enemy_%d" % part] = [dragon]
for actor in ("Item_Fruit_A Item_Fruit_B Item_Fruit_C Item_Fruit_D Item_Fruit_J Item_Fruit_K Item_Mushroom_C "
              "Item_Mushroom_H Item_Mushroom_J Animal_Insect_A Animal_Insect_AA Animal_Insect_C Animal_Insect_E "
              "Animal_Insect_H Animal_Insect_S Animal_Insect_T Animal_Insect_X").split():
    SOURCES[actor] = [wild(actor)]
for actor in "PlantGet_F PlantGet_I PlantGet_J PlantGet_M PlantGet_O MushroomGet_D".split():
    SOURCES["Item_" + actor] = [wild("Item_" + actor, "Item_" + actor.replace("Get", ""))]
for letter in "ABDKM":
    SOURCES["Item_FishGet_" + letter] = [wild("Item_FishGet_" + letter, "Animal_Fish_" + letter)]
# Placed nowhere, or in under ten places: the game makes them around the player in these regions
REGIONS = {"Item_FishGet_X": "Animal_Fish_X", "Item_FishGet_D": "Animal_Fish_D", "Animal_Insect_AA": "Animal_Insect_AA",
           "Animal_Insect_AB": "Animal_Insect_AB", "Animal_Insect_I": "Animal_Insect_I"}


def parse(path):
    text = path.read_text(encoding="utf-8").split("Objs:", 1)[1].split("\nRails:")[0]
    out = []
    for block in re.split(r"^- ", text, flags=re.M)[1:]:
        name = re.search(r"UnitConfigName: (\S+)", block)
        place = re.search(r"^\s*Translate: \[([^\]]+)\]", block, re.M)
        hash_id = re.search(r"^\s*HashId: (?:!u )?(0x[0-9a-f]+|\d+)", block, re.M)
        if name and place and hash_id:
            x, _, z = (float(v) for v in place.group(1).split(","))
            table = re.search(r"DropTable: (\w+)", block)
            out.append((name.group(1), int(hash_id.group(1), 0), round(x), round(z), "ForSale" in block,
                        table.group(1) if table else "", "IsHardModeActor: true" in block,
                        "DisableRankUpForHardMode: true" in block or "UniqueName: " in block))
    return out


def route(rails):
    """The segments of the rails, their curves in steps of about 120 m."""
    out = []
    for rail in rails:
        points = rail["RailPoints"]
        pairs = list(zip(points, points[1:])) + ([(points[-1], points[0])] if rail["IsClosed"] else [])
        for a, b in pairs:
            p0, p3 = a["Translate"], b["Translate"]
            c1 = [p + c for p, c in zip(p0, a["ControlPoints"][1])] if "ControlPoints" in a else p0
            c2 = [p + c for p, c in zip(p3, b["ControlPoints"][0])] if "ControlPoints" in b else p3
            steps = max(1, round(a.get("NextDistance", 120) / 120))
            line = []
            for i in range(steps + 1):
                t = i / steps
                w = ((1 - t) ** 3, 3 * t * (1 - t) ** 2, 3 * t * t * (1 - t), t ** 3)
                line.append(tuple(round(sum(k * p[axis] for k, p in zip(w, (p0, c1, c2, p3)))) for axis in (0, 2)))
            out += [q for pair in zip(line, line[1:]) if pair[0] != pair[1] for q in pair]
    return out


def region(beco, numbers, step=40):
    """The regions as rectangles (two corners each), on a grid of `step` metres."""
    magic, rows, divisor, _ = struct.unpack_from("<4I", beco)
    assert magic == 0x00112233
    offsets = [16 + rows * 4 + o * 2 for o in struct.unpack_from("<%dI" % rows, beco, 16)] + [len(beco)]
    grid = []
    for z in range(-4000, 4000, step):
        row = min(rows - 1, (z + 4000 + step // 2) // divisor)
        runs, x = [], -5000
        for at in range(offsets[row], offsets[row + 1], 4):
            data, length = struct.unpack_from("<2H", beco, at)
            end = x + length * (10 if divisor == 10 else 1)
            if data in numbers:
                a, b = (round(v / step) * step for v in (x, end))
                if runs and runs[-1][1] >= a:
                    runs[-1][1] = b
                elif b > a:
                    runs.append([a, b])
            x = end
        grid.append((z, [tuple(r) for r in runs]))
    out, open_runs = [], {}
    for z, runs in grid + [(4000, [])]:
        for run in [r for r in open_runs if r not in runs]:
            out += [(run[0], open_runs.pop(run)), (run[1], z)]
        for run in runs:
            open_runs.setdefault(run, z)
    return out


def main():
    data, radar, output = (pathlib.Path(a) for a in sys.argv[1:4])
    fields = []
    with ProcessPoolExecutor(8) as pool:
        for folder in ("Map/MainField", "Map/AocMainField"):
            files = sorted((data / folder).rglob("*.muunt.yml"))
            fields.append([o for part in pool.map(parse, files) for o in part])
    objects, dlc = fields
    if any(o[6] for o in objects):
        sys.exit("the map without the Expansion Pass has something only of Master Mode")
    skip = {o["hash_id"] for name in ("lotm", "onehit")
            for o in json.loads((radar / (name + ".json")).read_text(encoding="utf-8"))}
    objects = [o for o in objects if o[1] not in skip]
    by_actor, master = {}, {}
    for o in objects:
        by_actor.setdefault(o[0], []).append(o)
    keeps = {o[1] for o in dlc if o[7]}
    for o in objects + [o for o in dlc if o[6] and o[0].startswith("Enemy_")]:
        master.setdefault(o[0] if o[1] in keeps else RANK_UP.get(o[0], o[0]), []).append(o)

    sellers = {}
    for path in (data / "Actor/ShopData").glob("Npc_*.yml"):
        for item in set(re.findall(r"ItemName\d+: (?:!str64 )?(\S+)", path.read_text(encoding="utf-8"))):
            sellers.setdefault(item, []).append(path.name.split(".")[0])

    groups, group_of, sources, master_sources = [], {}, [], []

    def group(label, kind, points):
        key = (label, kind, tuple(points))
        if key not in group_of:
            group_of[key] = len(groups)
            groups.append(key)
        return group_of[key]

    def points_of(source, units):
        """The places of a source among these units, and its group's label."""
        label, actors = source
        names = sorted(n for n in units if actors.fullmatch(n)) if hasattr(actors, "fullmatch") else actors
        points = sorted({(o[2], o[3]) for n in names for o in units.get(n, ())
                         if not o[4] and (n != "TreasureSpot_00" or o[5] == "RuinGuardian")})
        if label == "Lynels":  # two of them share a place: a flag of the story swaps one for the other
            points = [p for i, p in enumerate(points)
                      if all((p[0] - q[0]) ** 2 + (p[1] - q[1]) ** 2 > 900 for q in points[:i])]
        return label, points

    areas = re.split(r"^- ", (data / "Ecosystem/AreaData.yml").read_text(encoding="utf-8"), flags=re.M)[1:]
    beco = (data / "Ecosystem/FieldMapArea.beco").read_bytes()
    for actor in sorted(set(SOURCES) | set(REGIONS)):
        found, others = [], []
        for source in SOURCES.get(actor, []):
            if isinstance(source, str):
                rails = json.loads((radar / ("rail_%d.json" % DRAGONS[source])).read_text(encoding="utf-8"))
                found.append(group("Route of " + source, ROUTE, route(rails)))
                continue
            label, points = points_of(source, by_actor)
            if points:  # the pumpkins are all on a stand
                found.append(group(label, POINTS, points))
            others.append(points_of(source, master))
        if actor in MASTER_MODE_TOO:
            others.append(points_of(MASTER_MODE_TOO[actor], master))
        in_master = [group(label, POINTS, points) for label, points in others if points]
        differs = bool(in_master) and in_master != found
        if actor in REGIONS:
            numbers = {int(re.search(r"AreaNumber: (\d+)", a).group(1)) for a in areas
                       if re.search(r"name: %s\b" % REGIONS[actor], a)}
            found.append(group("Appears by region", REGION, region(beco, numbers)))
        # Shops: the item on a stand, or a merchant who sells it; one point each 20 m
        shops = []
        stands = {actor, actor.replace("Item_FishGet_", "Animal_Fish_"), actor.replace("Get_", "_")}
        for o in [o for n in stands for o in by_actor.get(n, ()) if o[4]] + \
                 [o for n in sellers.get(actor, ()) for o in by_actor.get(n, ())]:
            if all((o[2] - x) ** 2 + (o[3] - z) ** 2 > 400 for x, z in shops):
                shops.append((o[2], o[3]))
        if shops:
            found.append(group("Shops", POINTS, sorted(shops)))
        assert found, actor
        sources += [(zlib.crc32(actor.encode()), g, actor) for g in found]
        if differs:  # every source again: the tables are never mixed
            in_master += [g for g in found if groups[g][0] == "Shops" or groups[g][1] != POINTS]
            master_sources += [(zlib.crc32(actor.encode()), g, actor) for g in in_master]
            print("  Master Mode      %s" % ", ".join("%s %d" % (groups[g][0], len(groups[g][2])) for g in in_master))
        print("%-18s %s" % (actor, ", ".join("%s %d" % (groups[g][0], len(groups[g][2])) for g in found)))
    for table in (sources, master_sources):
        table.sort(key=lambda s: s[0])  # by material, the sources of each in the order above

    lines = ["// Generated by tools/gen_material_places.py: do not edit.", '#include "MaterialPlaces.h"', "",
             "namespace Data", "{", "const PlacePoint PlacePoints[] = {"]
    first, starts = 0, []
    for label, kind, points in groups:
        starts.append(first)
        first += len(points)
        lines.append("    // %s" % label)
        for i in range(0, len(points), 10):
            lines.append("    " + " ".join("{%d, %d}," % p for p in points[i:i + 10]))
    lines += ["};", "const int PlacePointsCount = %d;" % first, "", "const PlaceGroup PlaceGroups[] = {"]
    lines += ['    {"%s", PlaceKind::%s, %d, %d},' % (g[0], g[1], s, len(g[2])) for g, s in zip(groups, starts)]
    lines += ["};", "const int PlaceGroupsCount = %d;" % len(groups), "", "const MaterialSource MaterialSources[] = {"]
    lines += ["    {0x%08x, %d}, // %s" % (h, g, a) for h, g, a in sources]
    lines += ["};", "const int MaterialSourcesCount = %d;" % len(sources), "",
              "const MaterialSource MasterModeSources[] = {"]
    lines += ["    {0x%08x, %d}, // %s" % (h, g, a) for h, g, a in master_sources]
    lines += ["};", "const int MasterModeSourcesCount = %d;" % len(master_sources), "}", ""]
    output.write_bytes("\n".join(lines).encode())
    print(len(set(s[0] for s in sources)), "materials,", len(groups), "groups,", first, "points")


if __name__ == "__main__":
    main()
