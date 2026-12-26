"""The bosses no mission belongs to (catalogue column reach, tools/boss_reach.py) can really be reached: every way named in the shipped catalogue exists.

This list was parked until December 2026 (human #92460; open_world_parked_offline.py checked that nothing started one). The parking was lifted for the port of
public v2.0.29: they are ordinary rows of One boss, started through the Trips tool (bossrush/one/rm_reach.cpp), and never part of a Boss Rush (route X)."""
import pathlib
import re
import sys

MOD = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from rematch_src import FILES  # noqa: E402


def table(path):
    return [l.split("\t") for l in path.read_text(encoding="utf-8").splitlines() if l and not l.startswith("#")]


head, *body = table(MOD / "bossrush/Nioh3BossRematch_bosses.tsv")
rows = [dict(zip(head, r)) for r in body]
places, arenas = {}, set()
for c in table(MOD / "Nioh3Training/Nioh3Training_arenas.tsv"):
    if len(c) > 14 and c[3].isdigit() and c[12] != "summon":
        places.setdefault(int(c[3]), int(c[0], 16))
        if c[12] == "arena" and not c[13].startswith("S"):
            arenas.add(int(c[0], 16))
names = (MOD / "carnage/carnage_game.h").read_text(encoding="utf-8")
floors = [re.findall(r'"([^"]+)"', l)[5] for l in re.search(r"kCwNames\[20\]\[6\] = \{(.*?)\n\};", names, re.S).group(1).strip().splitlines()]
bad = []


def check(ok, what):
    if not ok:
        bad.append(what)


ways = {}
playable = {b.strip().lower() for r in rows if r["route"] in "RHD" for b in r["boss"].split(";")}
check(len({r["id"] for r in rows}) == len(rows), "two rows with one id")
for r in rows:
    way, _, at = r["reach"].partition(" ")
    if way == "-":
        check(r["summon_chr"] == "-", r["id"] + ": a character and no way to him")
        continue
    ways[way] = ways.get(way, 0) + 1
    ch = int(r["summon_chr"])
    check(r["route"] == "X" and r["replay_mission_id"] == "-", r["id"] + ": a boss with a mission needs no other way")
    check(r["boss"].lower() not in playable, r["id"] + ": stands in the list already")
    check(len(r["id"]) < 24 and len(r["name"]) < 64 and 0 < len(r["reason"]) < 200, r["id"] + ": a text is cut off (boss_catalog.h Row)")
    if way == "field":
        check(places.get(ch) == int(r["story_mission"], 16), r["id"] + ": his place is not that of the arena table")
    elif way == "arena":
        check(ch not in places and int(at, 16) in arenas, r["id"] + ": has a place, or the arena is not in the table")
    elif way == "carnage":
        check(floors[int(at) - 1] == r["name"], r["id"] + ": floor %s belongs to %s" % (at, floors[int(at) - 1]))
        check("A win counts and is saved" in r["reason"], r["id"] + ": does not say that a win counts")
    else:
        check(False, r["id"] + ": unknown way " + way)
check(ways.get("field", 0) >= 60 and ways.get("arena") == 9 and ways.get("carnage") == 4, "ways: %s" % ways)
# the engine goes to them through the Trips tool only
reach = FILES["rm_reach.cpp"]
check("BrTripsBossTrip(" in reach and "BrTripsCarnage(" in reach and "CallRequestById" not in reach, "rm_reach.cpp starts one without the Trips tool")
check("else if (ReachRow(row))" in FILES["rematch.cpp"], "a queued start of such a row does not go to rm_reach.cpp")
print("\n".join("FAIL " + b for b in bad) or "PASS bosses_without_mission: %d rows, %s" % (sum(ways.values()), ways))
sys.exit(bool(bad))
