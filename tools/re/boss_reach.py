"""boss_reach.py - human 2026-12-21 give every boss without a mission route a way in from the Boss tab.

    python3 -I tools/re/boss_reach.py --game "<Nioh 3 folder>"          # rewrite the catalogue in place
    python3 -I tools/re/boss_reach.py --game "<Nioh 3 folder>" --check  # exit 1 if the committed catalogue differs

Run it AFTER tools/rematch_catalog.py (it only touches route X rows, plus the 'reach' column it adds at the end).
Inputs: mod/Nioh3BossRematch/Nioh3BossRematch_bosses.tsv (the catalogue), mod/Nioh3Training/Nioh3Training_arenas.tsv (Training's
arena / field / roster table, generated from the game data by tools/auto_arena.py) and the game folder (chara names, mission era
bytes, the Battlefield of Carnage spawn table). No per-boss list: every rule below is read from those tables.

reach (the runtime reads it by header name, Row::reach):
  field   Training has an arena / field / start row for one of the boss's characters -> Nioh3Training_FightNowChr(chr) goes to that
          spot (same-world swap or cross-world switch) and places the boss there. story_mission = that row's mission (DLC check).
  summon  no placement Training can use, but the character is in Training's roster or the chara table -> summoned beside the player.
  depths  only in the Depths / Carnage Floor Boss pool (no mission or field placement) -> a Depths Floor Boss with that boss.
Bosses already reachable through an R / H / D row (their name in that row's boss list) get no new row. Rows with no character
anywhere stay greyed with their reason.
"""
import argparse
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, HERE)
CAT = os.path.join(ROOT, "mod", "Nioh3BossRematch", "Nioh3BossRematch_bosses.tsv")
ARENAS = os.path.join(ROOT, "mod", "Nioh3Training", "Nioh3Training_arenas.tsv")
ERA_REGION = {0: "Prologue", 2: "Sengoku", 3: "Heian", 4: "Yamatai", 5: "Edo", 6: "Bakumatsu", 7: "Edo", 8: "Keian DLC", 9: "Shimabara DLC"}
SPAWN = "/B1/571F750E"   # Battlefield of Carnage spawn table (0x1C rows: +4 chr, +0x10 key, +0x12 flags, +0x16 class)
CHARA = "/C4/E1CBAE08"   # chara params (0x39C rows: +0x64 chr, +0xA0 name text id)
# DLC2 named enemies (dlc2-discoveries-2026-12-21) whose only placements are not boss records, so auto_arena.py gives them no row
EXTRA_SUMMON = {644996: "region 0x60D8 CH09_WORLD_FOREST_KITAN_54_TADASHIGE (flags 0x20)",
                919063: "mission 0x916A CH09_MAIN02_COAST_EVENT_DENBE (flags 0x14)"}
# Roster-only characters (no placement anywhere) whose DLC is known from the chara table: rows 214 / 218 sit inside the DLC1 (Keian)
# block (rows 205-213 = Kanai Hanbei, Marubashi Chuya, Maeda Mitsutaka, Kawara Jurobei, Nakane Masamori, Kumagai Naoyoshi, Berenguela)
SUMMON_REGION = {60383: "Keian DLC", 972886: "Keian DLC"}


def base(n):
    return re.sub(r"\s*\(.*\)\s*$", "", n).strip()


def ascii_(s):
    return s.encode("ascii", "replace").decode("ascii").replace("?", "")


def game_tables(game):
    from n3lfm import Lfm
    import auto_arena as aa
    import skill_names
    L = Lfm(game)
    en = skill_names.english(L)

    def get(pfx):
        r = [k for k in L.index if k.upper().startswith(pfx)]
        if len(r) != 1:
            raise SystemExit("table %s not found (%d matches)" % (pfx, len(r)))
        return L.get(r[0])
    ch = get(CHARA)
    names = {}
    for i in range(struct.unpack_from("<I", ch, 4)[0]):
        o = 8 + i * 0x39C
        cid, tid = struct.unpack_from("<I", ch, o + 0x64)[0], struct.unpack_from("<I", ch, o + 0xA0)[0]
        if tid in en:
            names.setdefault(cid, ascii_(en[tid]))
    t = aa.find_tables(L, lambda s: None)
    md = t["missions"]
    era = {}
    for i in range(aa._tab(md, aa.MREC)):
        r = md[8 + i * aa.MREC:8 + (i + 1) * aa.MREC]
        era[struct.unpack_from("<H", r, 0x158)[0]] = r[0x160]
    sp = get(SPAWN)
    pool = []   # (name, chr) in table order, the Depths Commander / Floor Boss filter (depths_pool.h Eligible)
    for i in range(struct.unpack_from("<I", sp, 4)[0]):
        r = sp[8 + i * 0x1C:8 + (i + 1) * 0x1C]
        if r[0x16] in (6, 7) and r[0x12] & 4:
            c = struct.unpack_from("<I", r, 4)[0]
            if c and names.get(c):
                pool.append((names[c], c))
    return names, era, pool


def read_tsv(path):
    lines = open(path, encoding="utf-8", newline="").read().split("\n")
    return lines


def build(lines, arenas, names, era, pool):
    head = [l for l in lines if l.startswith("#")]
    body = [l for l in lines if l and not l.startswith("#")]
    h = body[0].split("\t")
    if "reach" not in h:
        h.append("reach")
    rows = []
    for l in body[1:]:
        c = l.split("\t")
        c += ["-"] * (len(h) - len(c))
        rows.append(dict(zip(h, c)))
    # drop rows this tool added before (id prefix X_...), so a rerun is idempotent
    rows = [r for r in rows if not r["id"].startswith("X_")]
    reach_by = set()
    for r in rows:
        if r["route"] in ("R", "H", "D"):
            for b in r["boss"].split(";"):
                reach_by.add(b.strip().lower())
    # Training: chr -> (kind, mission, name); primary = non-summon row first, then a summon row
    tr = {}
    for l in arenas:
        c = l.rstrip("\r\n").split("\t")
        if l.startswith("#") or len(c) < 15 or not c[3].isdigit():
            continue
        chr_, kind, mis = int(c[3]), c[12], int(c[0], 16)
        cur = tr.get(chr_)
        if cur is None or (cur[0] == "summon" and kind != "summon"):
            tr[chr_] = (kind, mis, c[14])
    # boss name -> Training chrs (the plain name before any '(...)' suffix)
    by_name = {}
    for chr_, (kind, mis, nm) in tr.items():
        by_name.setdefault(base(nm).lower(), []).append((kind == "summon", "(" in nm, chr_))
    for v in by_name.values():
        v.sort()   # a placed row before a roster-only one; the plain name before '(open field)' variants

    def reach_of(name):
        lst = by_name.get(base(name).lower())
        if not lst:
            return None
        _, _, chr_ = lst[0]
        kind, mis, _ = tr[chr_]
        if kind == "summon":
            return ("summon", chr_, 0)
        return ("field", chr_, mis)

    def region_of(mis, fallback):
        e = era.get(mis) if mis else None
        return ERA_REGION.get(e, fallback) if e is not None else fallback

    def describe(kind, mis, name):
        if kind == "field":
            return "All bosses: A goes to %s's own spot (mission/region 0x%04X) through Training's arena route and places it there; " \
                   "a field boss you beat in the story is not respawned by the game, this one is the mod's" % (name, mis)
        if kind == "summon":
            return "All bosses: no placement of %s in any mission or region Training can use; A summons it beside you" % name
        return "All bosses: %s only appears as a Depths / Battlefield of Carnage Floor Boss; A loads a Depths Floor Boss fight with it " \
               "(floor 21+, needs both DLCs)" % name
    out = []
    done = set()
    for r in rows:
        r.setdefault("reach", "-")
        if r["route"] == "X":
            got = reach_of(r["boss"])
            if got and r["reason"].startswith("script leaves"):
                got = None   # RBAB8 (frozen script): its three duellists get their own rows below
            if got:
                kind, chr_, mis = got
                r["summon_chr"] = str(chr_)
                r["story_mission"] = "0x%04X" % mis if mis else "-"
                r["reach"] = kind
                r["reason"] = describe(kind, mis, r["boss"])
                done.add(base(r["boss"]).lower())
        out.append(r)
    have_ids = {r["id"] for r in out}
    x_names = {base(r["boss"]).lower() for r in out if r["route"] == "X" and r["reach"] != "-"}

    def new_row(name, kind, chr_, mis, region):
        rid = "X_" + re.sub(r"[^A-Za-z0-9]", "", name)[:14]
        k = 2
        while rid in have_ids:
            rid = "X_" + re.sub(r"[^A-Za-z0-9]", "", name)[:12] + str(k)
            k += 1
        have_ids.add(rid)
        r = {k_: "-" for k_ in h}
        r.update({"id": rid, "name": name, "mission_name": "-", "region": region, "route": "X", "replay_mission_id": "-", "hidden": "0",
                  "story_mission": "0x%04X" % mis if mis else "-", "verified": "0", "boss": name, "reason": describe(kind, mis, name),
                  "summon_chr": str(chr_), "reach": kind})
        return r
    added = []
    # 1. every boss character Training can place or summon whose boss name has no route yet
    for nm_l, lst in sorted(by_name.items()):
        if nm_l in reach_by or nm_l in x_names or nm_l in done:
            continue
        _, _, chr_ = lst[0]
        kind, mis, nm = tr[chr_]
        name = base(nm)
        if kind == "summon":
            added.append(new_row(name, "summon", chr_, 0, SUMMON_REGION.get(chr_, "Other")))
        else:
            added.append(new_row(name, "field", chr_, mis, region_of(mis, "Other")))
        done.add(nm_l)
    # 2. Depths-only Floor Bosses (in the Carnage pool, no Training row for any of their characters)
    seen = set()
    for name, chr_ in pool:
        nl = name.lower()
        if nl in seen:
            continue
        seen.add(nl)
        if nl in reach_by or nl in done or nl in x_names or any(c for c, (k, m, n) in tr.items() if base(n).lower() == nl):
            continue
        added.append(new_row(name, "depths", chr_, 0, "Depths DLC2"))
        done.add(nl)
    # 3. DLC2 named enemies with a placement that is not boss-flagged (so Training has no row): summoned beside you
    for chr_, why in EXTRA_SUMMON.items():
        nm = names.get(chr_)
        if nm and nm.lower() not in done and nm.lower() not in reach_by:
            added.append(new_row(nm, "summon", chr_, 0, "Shimabara DLC"))
            done.add(nm.lower())
    out += added
    text = head + ["\t".join(h)] + ["\t".join(r.get(k, "-") if r.get(k, "") != "" else "-" for k in h) for r in out]
    return "\n".join(text) + "\n", added


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--game", required=True)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--cat", default=CAT)
    a = ap.parse_args()
    names, era, pool = game_tables(a.game)
    lines = read_tsv(a.cat)
    arenas = open(ARENAS, encoding="utf-8").read().split("\n")
    text, added = build(lines, arenas, names, era, pool)
    cur = open(a.cat, encoding="utf-8", newline="").read()
    if a.check:
        if cur != text:
            print("boss_reach: catalogue out of date (rerun without --check)")
            return 1
        print("boss_reach: catalogue up to date")
        return 0
    open(a.cat, "w", encoding="utf-8", newline="").write(text)
    print("boss_reach: %d new rows" % len(added))
    for r in added:
        print("  %s\t%s\t%s\t%s\t%s" % (r["id"], r["name"], r["reach"], r["story_mission"], r["summon_chr"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
