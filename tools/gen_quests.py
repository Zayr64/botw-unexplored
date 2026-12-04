#!/usr/bin/env python3
"""Makes quests.txt for BotW Unexplored: where each quest is taken, with its name and description, and its steps.

    python3 tools/gen_quests.py <romfs> <dlc romfs> --rewards <rewards.tsv> > <outside the clone>/quests.txt

The data comes from the game's own files (a dump; the files on the console are made from 1.9.0), so the output goes
to the SD card only (sdmc:/switch/botw-unexplored/quests.txt) and never into this repository. No dependencies: the
formats are read by tools/nxfmt.py. Without the Expansion Pass's folder the givers of its quests are not found;
without --rewards (a curation kept outside this repository, it names items) the quests go without their reward, and
a warning says so.

- The quests: Pack/TitleBG.pack -> Quest/QuestProduct.sbquestpack. Type Mini is a side quest, Sub a shrine quest,
  Main a main quest (the app shows a main quest only while it is in progress: the story leads to them). The flags:
  <name>_Activated when the quest is taken (the NextFlag of its first step, Ready), the NextFlag of its last step
  when it is done, and QuestDependencyFlag when something has to happen before it can be taken.
- The steps (version 2): each step's NextFlag is set when the quest reaches it, so the step a quest is at is the last
  one whose flag is set, and the quest log shows its text (QL_<name>_<MessageName>). A step's own markers lead to it,
  so the game shows them while it is the next one to reach: only 5 of the 152 quests of the log have a marker on the
  first step (the quest is taken there) and 147 have one on the last, and 40 markers go off with the flag of their own
  step. For each step but the last: that flag, whether the step already ends the quest (a "Finish" before the last
  step, as in two minigames), the markers of the step after it (IndicatorLocations and the Location of
  IndicatorActors, each with the flag that turns it off) and the text. Up to the file of 26/11 each line had the
  step's own markers, which are those of what was just done.
- Where: the giver (Orderer) as placed in the map units of the world (the static ones in Pack/TitleBG.pack, the
  dynamic ones in Map/MainField; those of the DLC replace the base ones of the same area). A giver placed more than
  once: the placement nearest the quest's location. No giver on the map: the location's marker (objects whose
  MessageID is the location); else the first marker of its steps (IndicatorLocations), or the first of the actors
  its steps point to (IndicatorActors, the Location of each; from 0.2.12).
- Names: Message/Msg_USen.product.ssarc in Pack/Bootup_USen.pack: QuestMsg/QL_<name>.msbt (<name>_Name and the
  first description) and StaticMsg/LocationMarker.msbt for the location.
- The giver (version 3): the name the game gives the Orderer, <actor>_Name in the ActorType/*.msbt of the same
  archive; empty when it has none (a sign, a statue).
- The reward (version 3): read from --rewards, a file of "<CRC32 of the start flag>\t<reward>" lines (lines starting
  with "#" skipped), made from a study of the game's event flows outside this repository; empty for the quests it
  does not list (and for all of them without the file).

Each quest line: kind (side, shrine or main), dlc (0/1), the CRC32 of the start, end and dependency flags (0 for
none), x, z, name, location, description, giver, reward; tab separated, after a first line
"# BOTW_UNEXPLORED_QUESTS 3". After it, one line per step but the last: "step", the CRC32 of its flag, 1 if it ends
the quest, where the game's markers point while the quest is at it ("x,z,<CRC32 of the flag that turns it off>"
separated by ";", or empty) and its text. The last line is "END <the number of lines before it>" (BotW Companion
0.2.12; the app reads the files without it too, and refuses one whose count does not match). A note on how each
position was found goes to stderr.
"""
import math
import pathlib
import sys
import zlib

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import nxfmt  # noqa: E402

KINDS = {"Mini": "side", "Sub": "shrine", "Main": "main"}
MAX_MARKERS = 4  # the most a step has (QuestMap::MaxMarkers in the app)
# Quests left out: "Destroy Ganon" is never marked done, not even once the game is beaten (the game goes back to the
# save from before the last battle), so it would stay on the map as in progress for good (seen by the user, 26/11).
LEFT_OUT = {"GanonQuest"}


def crc(flag):
    return zlib.crc32(flag.encode("utf-8")) if flag else 0


def clean(text):
    return " ".join(text.replace("\t", " ").split())


def map_units(romfs, dlc):
    """The objects of every area of the world map: {area: [objects]}, the DLC's units replacing the base ones."""
    title = nxfmt.sarc((romfs / "Pack/TitleBG.pack").read_bytes())
    static = {n.split("/")[2]: title[n] for n in title if n.startswith("Map/MainField/") and n.endswith("_Static.smubin")}
    dynamic = {p.parent.name: p.read_bytes() for p in (romfs / "Map/MainField").glob("*/*_Dynamic.smubin")}
    if dlc:
        for p in (dlc / "Map/MainField").glob("*/*_Dynamic.smubin"):
            dynamic[p.parent.name] = p.read_bytes()
        for p in (dlc / "Map/MainField").glob("*/*_Static.smubin"):
            static[p.parent.name] = p.read_bytes()
        pack = dlc / "Pack/AocMainField.pack"
        if pack.exists():
            aoc = nxfmt.sarc(pack.read_bytes())
            for n in aoc:
                if n.startswith("Map/MainField/") and n.endswith("_Static.smubin"):
                    static[n.split("/")[2]] = aoc[n]
    areas = {}
    for source in (static, dynamic):
        for area, data in source.items():
            areas.setdefault(area, []).extend(nxfmt.byml(data).get("Objs", []))
    return areas


def read_rewards(path):
    """{CRC32 of the start flag: reward} from a file of "<crc>\t<reward>" lines."""
    rewards = {}
    for line in pathlib.Path(path).read_text(encoding="utf-8").splitlines():
        if line and not line.startswith("#"):
            start, reward = line.split("\t", 1)
            rewards[int(start)] = clean(reward)
    return rewards


def main():
    args = sys.argv[1:]
    rewards = {}
    if "--rewards" in args:
        at = args.index("--rewards")
        rewards = read_rewards(args[at + 1])
        del args[at:at + 2]
    else:
        print("warning: no --rewards <rewards.tsv>: the quests are written without their reward", file=sys.stderr)
    romfs = pathlib.Path(args[0])
    dlc = pathlib.Path(args[1]) if len(args) > 1 else None
    title = nxfmt.sarc((romfs / "Pack/TitleBG.pack").read_bytes())
    quests = nxfmt.byml(title["Quest/QuestProduct.sbquestpack"])
    boot = nxfmt.sarc((romfs / "Pack/Bootup_USen.pack").read_bytes())
    msg = nxfmt.sarc(boot["Message/Msg_USen.product.ssarc"])
    places = nxfmt.msbt_texts(msg["StaticMsg/LocationMarker.msbt"])
    actor_names = {}
    for key in msg:
        if key.startswith("ActorType/") and key.endswith(".msbt"):
            actor_names.update(nxfmt.msbt_texts(msg[key]))

    placed = {}   # actor -> [(x, z)]
    markers = {}  # location key -> [(x, z)]
    for objs in map_units(romfs, dlc).values():
        for o in objs:
            x, _, z = o.get("Translate", [0.0, 0.0, 0.0])
            placed.setdefault(o.get("UnitConfigName", ""), []).append((x, z))
            message = (o.get("!Parameters") or {}).get("MessageID")
            if message:
                markers.setdefault(message, []).append((x, z))

    out = ["# BOTW_UNEXPLORED_QUESTS 3"]
    step_count = marked = with_giver = with_reward = 0
    how = {"giver": 0, "giver nearest the location": 0, "location": 0, "step marker": 0, "step actor marker": 0,
           "none": 0}
    for q in quests:
        kind = KINDS.get(q.get("Type"))
        steps = q.get("Steps") or []
        if not kind or not steps or not (q.get("Orderer") or q.get("Location")) or q.get("Name") in LEFT_OUT:
            continue
        name = q["Name"]
        start = steps[0].get("NextFlag", "")
        finish = steps[-1].get("NextFlag", "")
        requires = q.get("QuestDependencyFlag") or ""
        location = q.get("Location") or ""
        spots = markers.get(location, [])
        givers = placed.get(q.get("Orderer") or "", [])
        if len(givers) == 1:
            where, way = givers[0], "giver"
        elif givers:
            ref = spots[0] if spots else givers[0]
            where = min(givers, key=lambda p: math.hypot(p[0] - ref[0], p[1] - ref[1]))
            way = "giver nearest the location"
        elif spots:
            where, way = spots[0], "location"
        else:
            where, way = None, "none"
            # The first marker of its steps: a place (IndicatorLocations), else an actor's (IndicatorActors, whose
            # Location is where it stands; two quests have only these, and were left out until 0.2.12)
            for field, label in (("IndicatorLocations", "step marker"), ("IndicatorActors", "step actor marker")):
                for step in steps:
                    spot = next((m["Location"] for m in step.get(field) or [] if m.get("Location")), None)
                    if spot:
                        where, way = (spot["X"], spot["Z"]), label
                        break
                if where:
                    break
        how[way] += 1
        if where is None:
            print("no position:", name, file=sys.stderr)
            continue
        key = "QuestMsg/QL_%s.msbt" % name
        texts = nxfmt.msbt_texts(msg[key]) if key in msg else {}
        title_text = texts.get("QL_%s_Name" % name, name)
        desc = texts.get("QL_%s_Desc" % name) or next((v for k, v in texts.items() if not k.endswith("_Name")), "")
        giver = clean(actor_names.get("%s_Name" % (q.get("Orderer") or ""), ""))
        reward = rewards.get(crc(start), "")
        with_giver += bool(giver)
        with_reward += bool(reward)
        out.append("\t".join([kind, "1" if q.get("AocVersion") else "0", str(crc(start)), str(crc(finish)),
                              str(crc(requires)), "%.2f" % where[0], "%.2f" % where[1], clean(title_text),
                              clean(places.get(location, "")), clean(desc), giver, reward]))
        for i, (step, following) in enumerate(zip(steps, steps[1:])):
            points = []
            for marker in (following.get("IndicatorLocations") or []) + (following.get("IndicatorActors") or []):
                spot = marker.get("Location")
                if spot:
                    points.append("%.2f,%.2f,%d" % (spot["X"], spot["Z"], crc(marker.get("OffFlag") or "")))
            points = points[:MAX_MARKERS]
            ends = i > 0 and step.get("Name") in ("Finish", "Finished")
            text = texts.get("QL_%s_%s" % (name, step.get("MessageName") or ""), "")
            out.append("\t".join(["step", str(crc(step.get("NextFlag", ""))), "1" if ends else "0", ";".join(points),
                                  clean(text)]))
            step_count += 1
            marked += bool(points)
    out.append("END %d" % len(out))  # the lines before it: the app refuses a file cut on its way (0.2.12)
    sys.stdout.buffer.write(("\n".join(out) + "\n").encode("utf-8"))  # UTF-8 whatever the console uses
    print("positions:", how, file=sys.stderr)
    print("steps:", step_count, "with the game's marker:", marked, file=sys.stderr)
    print("with a giver's name:", with_giver, "with a reward:", with_reward, "of", len(rewards), "rewards read",
          file=sys.stderr)


if __name__ == "__main__":
    main()
