"""boss_reach.py - the bosses no mission of the catalogue belongs to (route X): how the player gets to them. First made by Zack7214 (public v2.0.29,
tools/re/boss_reach.py). Called by tools/rematch_catalog.py after it has built its rows; nothing to run here.

Columns filled (read by header name, mod/common/boss_catalog.h Row::reach):
  reach        field         he has a place of his own in the arena table (mod/Nioh3Training/Nioh3Training_arenas.tsv, tools/auto_arena.py)
               arena 0x15FF  the game places him nowhere: he is fought in this mission's arena
               carnage 6     he only stands in the Battlefield of Carnage: he is the Floor Boss of this floor
  summon_chr   his character
  story_mission the mission whose DLC he belongs to; no DLC = "-"
Bosses that already are part of a mission row (R / H / D) get no row. Row ids are kept in players' lists: never change how one is formed.
"""
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parent.parent
ARENAS = ROOT / "mod" / "Nioh3Training" / "Nioh3Training_arenas.tsv"
ERA_REGION = {0: "Prologue", 2: "Sengoku", 3: "Heian", 4: "Yamatai", 5: "Edo post", 6: "Bakumatsu", 7: "Edo post", 8: "Keian DLC", 9: "Shimabara DLC"}
SPARE_ARENA = "arena 0x15FF"  # Takeda Shingen's: the base game's, 36 x 32 m, flat, no steps or water
# the game never places these as bosses: character -> (region, the mission whose DLC they belong to). 0x4431: the Keian open world; the chara table has them
# between the other Keian enemies. 644996 / 919063 stand as common enemies in the mission named here, and have no name in the arena table.
UNPLACED = {60383: ("Keian DLC", 0x4431), 972886: ("Keian DLC", 0x4431), 644996: ("Shimabara DLC", 0x60D8), 919063: ("Shimabara DLC", 0x916A)}
FLOOR_BOSS = {767905: 1, 1668: 3, 953107: 6, 747770: 12}  # the first Carnage floor each is the Floor Boss of (mod/carnage/carnage_game.h kCwNames)

# a row of several bosses whose own mission can not be won: (who is fought, the mission his place belongs to, what the player reads)
TOGETHER = {"RBAB8": (38227, 0xBAB8, "In their mission two of the three may stand still, so Anazawa Morihide fights alone here. The others have rows of their own.")}
# names of online lists that are no boss of the game (docs/engineer/FEATURES-BOSS-TRAINING.md): no row
NO_BOSS = ("Crucible Wraith", "Okiku")


def base(n):
    return re.sub(r"\s*\(.*\)\s*$", "", n).strip()


def why(reach):
    if reach == "field":
        return "You travel to his own place in the world."
    if reach.startswith("arena"):
        return "The game never places this boss, so the fight is in Takeda Shingen's arena."
    return "This is a real Carnage floor. A win counts and is saved. You start on floor %s, at its Floor Boss." % reach.split()[1]


def apply(rows, blank, names, era):
    """rows: the catalogue's; names: character -> English name; era: mission -> its record's era byte."""
    rows = [r for r in rows if not r["id"].startswith("X_")]
    playable = {b.strip().lower() for r in rows if r["route"] in ("R", "H", "D") for b in r["boss"].split(";")}
    place = {}   # character -> (0 placed / 1 not, mission, name)
    for l in ARENAS.read_text(encoding="utf-8").splitlines():
        c = l.split("\t")
        if l.startswith("#") or len(c) < 15 or not c[3].isdigit():
            continue
        new = (int(c[12] == "summon"), int(c[0], 16), c[14])
        if int(c[3]) not in place or new[0] < place[int(c[3])][0]:
            place[int(c[3])] = new
    by_name = {}
    for ch, (no, _, nm) in place.items():
        by_name.setdefault(base(nm).lower(), []).append((no, "(" in nm, ch))

    def fill(r, ch):
        no, mis, _ = place.get(ch, (1, 0, ""))
        region, dlc = UNPLACED.get(ch, ("", 0))
        reach = "carnage %d" % FLOOR_BOSS[ch] if ch in FLOOR_BOSS else SPARE_ARENA if no else "field"
        if reach == "field":
            region, dlc = ERA_REGION[era[mis]], mis
        elif ch in FLOOR_BOSS:
            region = "Shimabara DLC"
        elif not region:
            region = "Sengoku" if re.match(r"(1572 )?Warring States", r["region"]) else r["region"] if r["region"] != "-" else "Sengoku"
        r.update(reach=reach, summon_chr=str(ch), story_mission="0x%04X" % dlc if dlc else "-", region=region, reason=why(reach))
        return r

    done, ids = set(), {r["id"] for r in rows}
    for r in rows:
        r["reach"] = "-"
        if r["id"] in TOGETHER:
            ch, mis, text = TOGETHER[r["id"]]
            r.update(reach="field", summon_chr=str(ch), story_mission="0x%04X" % mis, reason=text)
            continue
        key = base(r["boss"]).lower()
        if r["route"] == "X" and key in by_name:
            fill(r, min(by_name[key])[2])
            done.add(key)
    new = [(base(place[min(v)[2]][2]), min(v)[2]) for _, v in sorted(by_name.items())]
    new += [(names[ch], ch) for ch in FLOOR_BOSS] + [(names[ch], ch) for ch in UNPLACED if ch not in place]
    for name, ch in new:
        key = name.lower()
        if key in done or key in playable:
            continue
        done.add(key)
        stem = re.sub(r"[^A-Za-z0-9]", "", name)
        rid, k = "X_" + stem[:14], 2
        while rid in ids:
            rid, k = "X_%s%d" % (stem[:12], k), k + 1
        ids.add(rid)
        r = blank()
        r.update(id=rid, name=name, region="-", route="X", hidden="0", verified="0", boss=name, lesson="0")
        rows.append(fill(r, ch))
    return rows


def keep(rows, old):
    """A rebuild without the game's files (notes only): the ways found last time stay. Run rematch_catalog.py --game afterwards."""
    had = {r["id"]: r for r in old if r.get("reach", "-") != "-"}
    for r in rows:
        if r["route"] == "X" and r["id"] in had:
            r.update({k: had[r["id"]][k] for k in ("reach", "summon_chr", "story_mission", "region", "reason")})
    return rows + [r for i, r in had.items() if i.startswith("X_")]
