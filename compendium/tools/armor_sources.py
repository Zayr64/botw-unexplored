"""Where each armor piece is got, and its effect, for the armor view of the Reserve (BotW Companion 0.2.2): lines of
cook-data.txt, made by gen_cook_data.py from the game's own files.

    ARMORSRC <crc32 of the piece> <kind> <count> <x z>... <text>
    ARMORFX <crc32 of the piece> <text>

The piece is the actor of its lowest level (the first by name when two share the piece's name: the Snow Boots).
Kinds: shop, oven, chest, shrine, quest, amiibo, dlc. The positions (on the world map, 0 or more) are where the
app's A goes, the one nearest Link. The text is "who · where" in English.

The rules were checked on 01/12/2026 against a dump of 1.9.0 and a save (the project's pesquisa-botwmap scripts):
- Shops: the rows of each NPC's .bshop, but not those with ItemLookGetFlg (sold only once had), nor the Great Fairies'
  upgrade lists, nor Npc_AncientAssistant003, which picks its tables by HasSpecificArmorSeries (sells again a set had).
  Pieces on a stand: the mannequins of the map with a "ForSale" link to the shopkeeper (16 of their 25 pieces are in no
  shop table), and the jewelry on display (Obj_Head_0NN). The Ancient Oven: the labs' shopkeepers (it is not placed).
- Chests: TBox_* of the map with the piece as DropActor, without the Master Mode ones (IsHardModeActor), and those inside
  the shrines (Pack/DungeonNNN.pack, the DLC's too).
- The rest, by hand: the quests whose log or event gives a piece (QUEST_PIECES; the names come from the game's text),
  the amiibo by armor series, and Sheik's Mask (no file says where; the Champions' Ballad brought it).
The game's text and positions only go to the SD card, never into this repository.
"""
import math
import zlib

import oead

from gen_quests import map_units

DOT = " · "
# What gives the pieces that no shop or chest does: a quest of the log (by its name in QuestProduct). Found in the
# game's files on 01/12: the quest's log text or its event names the piece; the four Divine Helms are the rewards of the
# Champions' Ballad's songs (the list of phatnguyen-v1/botw-progress, MIT, matched to the four quests).
QUEST_PIECES = {
    "Armor_006_Upper": "Water_Relic",            # Demo344_0
    "Armor_006_Lower": "RinelSearch",            # QL_RinelSearch_Finish
    "Armor_046_Head": "FironeMini_TerribleThunder",
    "Armor_049_Lower": "Gerudo_Ch_SnowMT",
    "Armor_140_Lower": "Gerudo_Ch_SnowMT",        # lent on taking it (Demo_DeletePorchItemInEquip at its end)
    "Armor_141_Lower": "Gerudo_Ch_SnowBoots",     # the Snow Boots that go up (GetItemByName, 04/12)
    "Armor_115_Head": "Gerudo_Ch_Helmet",
    "Armor_116_Upper": "PictureMemory",           # Npc_Kakariko001, step flag Kakariko001_GaveChampionShirt
    "Armor_181_Head": "BalladOfHeroZora",
    "Armor_182_Head": "BalladOfHeroRito",
    "Armor_183_Head": "BalladOfHeroGoron",
    "Armor_184_Head": "BalladOfHeroGerudo",
}
DLC_PIECES = {"Armor_220_Head": "The Champions' Ballad"}
AMIIBO = {"AmiiboOcarinaOfTime": "Link (Ocarina of Time)", "AmiiboWindWaker": "Toon Link (The Wind Waker)",
          "AmiiboTwilightPrincess": "Link (Twilight Princess)", "AmiiboSkywardSword": "Link (Skyward Sword)",
          "AmiiboFirstHero": "8-bit Link", "AmiiboMajorasMask": "Link (Majora's Mask)"}
EFFECTS = {"ResistCold": "Cold resistance", "ResistHot": "Heat resistance", "ResistElectric": "Shock resistance",
           "ResistBurn": "Flame guard", "SwimSpeed": "Swim speed up", "Quietness": "Stealth up",
           "ResistLightning": "Lightning proof", "ClimbSpeed": "Climb speed up", "AttackUp": "Attack up",
           "ResistAncient": "Guardian resist up", "SandMove": "Sand speed up", "SnowMove": "Snow speed up",
           "ResistFreeze": "Unfreezable", "BeamPowerUp": "Master Sword beam up", "WakeWind": "Wind"}
TOWN_ICONS = ("Village", "Hatago", "Labo", "CheckPoint")


def unpacked(data):
    data = bytes(data)
    return oead.yaz0.decompress(data) if data[:4] == b"Yaz0" else data


def crc(s):
    return zlib.crc32(s.encode("utf-8"))


def armor_source_lines(romfs, dlc, info, names, texts, lines):
    """Appends the ARMORSRC and ARMORFX lines. `info`: ActorInfo's actors by name; `names`: the English name of each
    actor; `texts(path)`: the labels and texts of a game message file (path in the message archive, without .msbt)."""
    armor = {n: a for n, a in info.items() if str(a.get("profile", "")) in ("ArmorHead", "ArmorUpper", "ArmorLower")}
    upgraded = {str(a.get("armorNextRankName", "")) for a in armor.values()}
    # A piece is named by the first lowest level of its English name. Two lowest levels can share it: the Snow Boots
    # are Armor_140_Lower (no upgrades, lent during a quest) and Armor_141_Lower (four levels): one piece, as in the
    # app's PlanArmor, so what gives either is a source of the piece (until 0.2.12 the second was left out).
    pieces, piece_of, bases = [], {}, {}
    for name in sorted(armor):
        label = names.get(name)
        if name in upgraded or not label or name.endswith("_B"):
            continue
        if label not in piece_of:
            piece_of[label] = name
            pieces.append(name)
        bases[name] = piece_of[label]
    root = {}
    for base, p in bases.items():
        x = base
        while x in armor and x not in root:
            root[x] = p
            x = str(armor[x].get("armorNextRankName", ""))

    places, dungeons = texts("StaticMsg/LocationMarker"), texts("StaticMsg/Dungeon")
    static_path = dlc / "Map/MainField/Static.smubin" if dlc else None
    if static_path and static_path.exists():
        static = oead.byml.from_binary(unpacked(static_path.read_bytes()))
    else:
        boot = oead.Sarc((romfs / "Pack/Bootup.pack").read_bytes())
        static = oead.byml.from_binary(unpacked(boot.get_file("Map/MainField/Static.smubin").data))
    markers, marker_at, shrine_at = [], {}, {}
    for m in list(static.get("LocationMarker", [])) + list(static.get("LocationPointer", [])):
        mid, t = str(m.get("MessageID", "")), m.get("Translate")
        if not mid or t is None:
            continue
        x, z = float(t["X"]), float(t["Z"])
        if str(m.get("Icon", "")) == "Dungeon":
            shrine_at.setdefault(mid, (x, z))
        elif places.get(mid):
            markers.append((places[mid], x, z, str(m.get("Icon", "")) in TOWN_ICONS))
            marker_at.setdefault(mid, (x, z))

    def place(x, z):
        d = lambda m: (m[1] - x) ** 2 + (m[2] - z) ** 2
        towns = [m for m in markers if m[3] and d(m) < 350 ** 2]
        return min(towns or markers, key=d)[0]

    units = [o for objs in map_units(romfs, dlc).values() for o in objs]
    by_hash = {o.get("HashId"): o for o in units}
    spots = {}
    for o in units:
        t = o.get("Translate", [0.0, 0.0, 0.0])
        spots.setdefault(str(o.get("UnitConfigName", "")).lower(), []).append((float(t[0]), float(t[2])))
    found = {p: [] for p in pieces}

    def add(piece, kind, points, text):
        if piece in found and all((k, s) != (kind, text) for k, _, s in found[piece]):
            found[piece].append((kind, points, text))

    def who(actor):
        return names.get(actor) or names.get(actor.rsplit("_", 1)[0]) or ""

    def sold(keeper, item, kind="shop"):
        points = spots.get(keeper.lower(), [])
        name = who(keeper)
        if item not in bases or not points or not name:
            return
        where = place(*points[0]) if len(points) == 1 else "moves around"
        add(bases[item], kind, points, ("Ancient Oven" if kind == "oven" else name) + DOT + where)

    for pack in sorted((romfs / "Actor/Pack").glob("*.sbactorpack")):
        actor = pack.stem
        if not actor.lower().startswith(("npc_", "twnobj_")) or actor.startswith(("Npc_DressFairy", "Npc_AncientAssistant003")):
            continue
        for f in oead.Sarc(unpacked(pack.read_bytes())).get_files():
            if not f.name.endswith(".bshop"):
                continue
            for obj in oead.aamp.ParameterIO.from_binary(bytes(f.data)).objects.values():
                if "ColumnNum" not in obj.params:
                    continue
                for i in range(1, int(obj.params["ColumnNum"].v) + 1):
                    item = obj.params.get("ItemName%03d" % i)
                    again = obj.params.get("ItemLookGetFlg%03d" % i)
                    if item is None or not str(item.v).startswith("Armor_") or (again is not None and again.v):
                        continue
                    if actor.startswith(("Npc_AncientDoctor", "TwnObj_AncientOven")):
                        for lab in ("Npc_AncientDoctor", "Npc_AncientDoctor_Hateno"):
                            sold(lab, str(item.v), "oven")
                    else:
                        sold(actor, str(item.v))
    for o in units:
        unit, params = str(o.get("UnitConfigName", "")), o.get("!Parameters") or {}
        keeper = next((by_hash.get(link.get("DestUnitHashId")) for link in o.get("LinksToObj") or []
                       if link.get("DefinitionName") == "ForSale"), None)
        if keeper and unit.startswith("Mannequin_"):
            sold(str(keeper["UnitConfigName"]), str(params.get("EquipArmorName1", "")))
        elif keeper and unit.startswith("Obj_Head_"):
            sold(str(keeper["UnitConfigName"]), "Armor_%s_Head" % unit[-3:])
        drop = str(params.get("DropActor") or "")
        if unit.startswith("TBox_") and drop in root and not params.get("IsHardModeActor"):
            t = o["Translate"]
            add(root[drop], "chest", [(float(t[0]), float(t[2]))], "Chest" + DOT + place(float(t[0]), float(t[2])))
    for folder in [romfs / "Pack"] + ([dlc / "Pack"] if dlc else []):
        for pack in sorted(folder.glob("Dungeon*.pack")):
            for f in oead.Sarc(unpacked(pack.read_bytes())).get_files():
                if not f.name.endswith(("_Static.smubin", "_Dynamic.smubin")):
                    continue
                for o in oead.byml.from_binary(unpacked(f.data)).get("Objs", []):
                    drop = str((o.get("!Parameters") or {}).get("DropActor") or "")
                    if drop in root and pack.stem in shrine_at:
                        add(root[drop], "shrine", [shrine_at[pack.stem]],
                            "Shrine chest" + DOT + (dungeons.get(pack.stem) or pack.stem).strip())

    title = oead.Sarc((romfs / "Pack/TitleBG.pack").read_bytes())
    quests = {str(q["Name"]): q for q in oead.byml.from_binary(
        unpacked(title.get_file("Quest/QuestProduct.sbquestpack").data))}
    for actor, quest in QUEST_PIECES.items():
        q, piece = quests.get(quest), bases.get(actor)
        if q is None or piece not in found:
            continue
        name = texts("QuestMsg/QL_" + quest).get("QL_%s_Name" % quest, quest).strip()
        givers = spots.get(str(q.get("Orderer", "")).lower(), [])
        location = marker_at.get(str(q.get("Location", "")))
        points = givers if len(givers) == 1 else [location] if location else []
        add(piece, "quest", points, "Quest" + DOT + name)
    for piece, text in DLC_PIECES.items():
        add(piece, "dlc", [], text)

    count = 0
    for p in pieces:
        series = str(armor[p].get("seriesArmorSeriesType", ""))
        if not found[p] and series in AMIIBO:
            add(p, "amiibo", [], "amiibo" + DOT + AMIIBO[series])
        for kind, points, text in found[p]:
            lines.append("ARMORSRC %08x %s %d%s %s" % (crc(p), kind, len(points),
                                                       "".join(" %.1f %.1f" % pt for pt in points), text))
            count += 1
        effect = str(armor[p].get("armorEffectEffectType", "") or "")
        label = " / ".join(EFFECTS.get(e, e) for e in effect.split("And") if e and e != "None")
        if label:
            lines.append("ARMORFX %08x %s" % (crc(p), label))
    missing = [p for p in pieces if not found[p]]
    print(f"armor: {len(pieces)} pieces, {count} sources, no source for {len(missing)}: {' '.join(missing)}")
