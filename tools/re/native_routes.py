"""native_routes.py - human 2026-12-23 which Boss tab rows reach the game's OWN boss encounter, and why the rest fall back.

    python3 -I tools/re/native_routes.py            # writes notes/native-boss-routes.tsv
    python3 -I tools/re/native_routes.py --check    # exit 1 if the file differs from a rebuild, or a field row has no game placement

Inputs: mod/Nioh3BossRematch/Nioh3BossRematch_bosses.tsv (routes, reach) and mod/Nioh3Training/Nioh3Training_arenas.tsv (field rows:
the boss's own open-field placement + character). One output line per catalogue row: id, name, route, native (yes / fallback / no),
how (mission + start point + replay mode, or open-field region + placement), and the reason a row is not native.
"""
import csv
import io
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
BOSSES = ROOT / "mod" / "Nioh3BossRematch" / "Nioh3BossRematch_bosses.tsv"
ARENAS = ROOT / "mod" / "Nioh3Training" / "Nioh3Training_arenas.tsv"
OUT = ROOT / "notes" / "native-boss-routes.tsv"
GAUNTLET = {"R4A21": "gauntlet mission: its script creates Rodrigo & Cerberus only after its own story events (Beatrice, Nue, Onryoki, "
                     "Ryomen Sukuna first); the Fight now load lands at the last shrine, so the mod's fallback spawn runs (logs 12-21/12-22)"}


def rows(path):
    out = [r for r in csv.reader(path.read_text(encoding="utf-8", errors="replace").splitlines(), delimiter="\t") if r and not r[0].startswith("#")]
    return out[0], out[1:]


def build():
    bh, br = rows(BOSSES)
    ah, ar = rows(ARENAS) if ARENAS.exists() else ([], [])
    col = {n: i for i, n in enumerate(bh)}
    field = {}
    for a in ar:  # mission, start, world, chr, placement, px py pz yaw, bx by bz, kind, id, name
        if len(a) > 14 and a[12] == "field":
            field.setdefault(a[3], (a[0], a[4], a[2]))
    lines, bad = [], []
    by_mission = {}
    for r in br:
        if len(r) > col["route"] and r[col["route"]] in ("R", "H", "D") and r[col["replay_mission_id"]] not in ("", "-"):
            by_mission.setdefault(r[col["replay_mission_id"]].lower(), r[col["id"]])
    for r in br:
        g = lambda n: r[col[n]] if n in col and col[n] < len(r) else ""
        rid, name, route, reach = g("id"), g("name"), g("route"), g("reach")
        mission, start, conf = g("replay_mission_id"), g("stage_mission"), g("fight_conf")
        if rid in GAUNTLET:
            native, how, why = "fallback", f"mission {mission} start point {start} (Fight now)", GAUNTLET[rid]
        elif route in ("R", "H"):
            native, how, why = "yes", f"mission {mission} start point {start}, the game's replay (Battle Scroll R-a/R-b){' + reverted un-hide' if route == 'H' else ''}", \
                "unbeaten: same load, the game's clear call vetoed (no progress written)"
        elif route == "D":
            native, how, why = "yes", f"mission {mission} start point {start}, direct start of the unlisted record", "unbeaten: clear call vetoed (no progress written)"
        elif route == "E0":
            native, how, why = "yes", "Picture Scroll mission 0xCC96 record (the game's own scroll waves)", "-"
        elif route == "X" and reach == "field":
            f = field.get(g("summon_chr"))
            if not f or f[1] in ("", "0"):
                m = by_mission.get(g("story_mission").lower())
                if m:
                    native, how, why = "via-mission", f"mission {g('story_mission')}: the Boss tab row {m} loads it natively (its own script makes this boss)", \
                        "a side boss inside a mission, not in the open field: this row's own trip stays the mod's arena spawn"
                elif g("story_mission").lower() == "0xbab8":
                    native, how, why = "no", "-", "Keian Noble Bouts duellist: the mission's own script freezes two of the three (RBAB8), so only the mod's arena spawn works"
                else:
                    native, how, why = "no", "-", "no open-field placement and no mission row for its mission"
                    bad.append(rid)
            else:
                native, how, why = "yes", f"open-field region {f[0]} world {f[2]} placement {f[1]} (NativeBossRoutes)", \
                    "falls back to the mod's arena spawn if the game has no live boss there (beaten on this save / not made by its script)"
        elif route == "X" and reach == "depths":
            native, how, why = "yes", "the game's own Carnage Floor Boss request (CarnageRequest mode 3) with that pool boss", "-"
        elif route == "X" and reach == "summon":
            native, how, why = "no", "summon beside you", "no placement of this boss in any mission or field the game data marks as a boss"
        else:
            native, how, why = "no", "-", g("reason") or "no route"
        lines.append([rid, name, route, reach or "-", native, how, why, conf or "-"])
    buf = io.StringIO()
    w = csv.writer(buf, delimiter="\t", lineterminator="\n")
    w.writerow(["# native-boss-routes.tsv - tools/re/native_routes.py (human 2026-12-23). native: yes = the game's own boss encounter; "
                "fallback = native load but the mod spawns; no = mod spawn / greyed"])
    w.writerow(["id", "name", "route", "reach", "native", "how", "note", "fight_conf"])
    w.writerows(lines)
    return buf.getvalue(), lines, bad


def main():
    text, lines, bad = build()
    from collections import Counter
    c = Counter((l[2] if l[2] != "X" else "X-" + l[3], l[4]) for l in lines)
    if "--check" in sys.argv:
        ok = OUT.exists() and OUT.read_text(encoding="utf-8") == text and not bad
        print("native routes:", dict(c), "bad:", bad, "->", "OK" if ok else "OUT OF DATE / BAD")
        return 0 if ok else 1
    OUT.write_text(text, encoding="utf-8")
    print("wrote", OUT, dict(c), "bad:", bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
