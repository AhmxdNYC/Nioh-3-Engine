"""gen_sq_header.py - squad_rules_data_gen.h for the Training mod's [SquadRules] (DESIGN 10.4 rules, TODO 3.x).

    py -I mod/enemyai/tools/gen_sq_header.py <Nioh3-Modding-Local> <repo>/mod/enemyai/ai

Reads ai_pools/enemy_safe_pools.json (GUARD_BREAKER, RANGED, HEAVY buckets, roles, groups), ai_pools/enemy_move_buckets_research.json
(DELAY bucket) and the file order of ai/reactions_data_gen.h (kRxFileKey), so every table here is indexed by the same file index
as the reactions link data. Writes ai/squad_rules_data_gen.h. Stdlib only.
"""
import json, os, re, sys

FLAGS = [  # name, bit, test(file entry)
    ("SQF_HUMAN", 1, lambda v: v["group"].startswith("Humanoid") or v["group"].startswith("Named human")),
    ("SQF_YOKAI", 2, lambda v: v["group"].startswith("Yokai")),
    ("SQF_SHARED", 4, lambda v: bool(v.get("shared_with_player"))),
    ("SQF_BIG", 8, lambda v: v["group"].startswith("Yokai") and "Anchor" in v.get("roles", "")),
    ("SQF_BEAST", 16, lambda v: any(s in v["character"] for s in ("WILDDOG", "YAMAINU", "GAKI_00", "WAIRA"))),
    ("SQF_MERMAID", 32, lambda v: "NINGYO" in v["character"]),
    ("SQF_RANGEDROLE", 64, lambda v: v.get("roles", "").startswith("Ranged") or v.get("roles", "") in ("Setup/Ranged", "Disruptor/Ranged")),   # shoots first: the one the others cover
    ("SQF_NOCAP", 128, lambda v: "Ranged" in v.get("roles", "")),   # never held back by the attacker cap (group_ai.h)
]
# 2026-12-22: human bosses and the common human file were "ranged" only because their files also hold every bow and gun: they keep the freedom from the cap (leaders), but they are no archers
BOSS_HUMAN = {"98F9DCE2", "748E8B76", "EC38D185", "B1F2FCDD"}; COMMON_HUMAN = {"95A50CA1"}
# user 2026-12-06: Flying Bolt, Kappa and Karakasa are never held back by the cap either (the first two never had it)
NOCAP_FORCE = {"BB272FEB", "69442B3E", "03CAA46C", "46A235C8", "23B996B9"}
# user 2026-12-08 12:55 ("Human includes mages and ninjas"): AI files found by spawning every Onmyo Mage / Ninja type (runbook TMN1, log 12:52, actor pointer -> spawn order)
# are forced to HUMAN (and no longer YOKAI): Onmyo Mage A2356ED4 A2975C9B; Ninja 46B51A4C 5CF0AF7E BA51B11B 5BFA6B6E 5D68E0A7 F7B7E2E0 (the last five were classed Yokai / creature CE_NINJA_00).
HUMAN_FORCE = {"A2356ED4", "A2975C9B", "46B51A4C", "5CF0AF7E", "BA51B11B", "5BFA6B6E", "5D68E0A7", "F7B7E2E0"}
# 2026-12-21 (user OK): the DLC human soldier files (group "Unknown" in the pools) are HUMAN too: 180 % attack rate, Ki regen, human caps, human adds
HUMAN_FORCE |= {"37F8A93F", "19C1FE61", "6857325B", "F18404FB", "45D2ACC0"}
# 2026-12-22 (user: "human enemies have a distinction between samurai weapons and ninja weapons ... cover any gaps"): the game's weapon table (archive_03 file 0x4DD2, 5FFA7D6BB015, 19 rows)
# names the move file of every PLAYER weapon. 6 of the 16 had no name in the pools, so they were neither human nor shared, but "ranged" (= archers, free of the attack cap):
# ninja weapons 3684288C, C0FC7705, 238B2A24, B6BEDC40, C6DA99EB and the samurai weapon 70D20493. 39387B8B = the same kind of weapon set, not in that table.
WEAPON_FORCE = {"3684288C", "C0FC7705", "238B2A24", "B6BEDC40", "C6DA99EB", "70D20493", "39387B8B"}   # human + shared with the player, not ranged
# soldier files without a name: 4CFC2E99 (Outlaw 210329, seen live), 89C69D86 (built like the ninja files 5D68E0A7 / 46B51A4C), C823DA5B (soldier stance set)
HUMAN_FORCE |= {"4CFC2E99", "89C69D86", "C823DA5B"}
# 2026-12-22: regular yokai files without a name (chara table +21C): Jailer Oni FCEE1395 (156 placements) and A3412C7B (49), Gamatsuki 591BC770 (DLC 1, 38), Tesso 2C7F6F72 (31), Mujina 50F32F26 (9).
# Without the flag a group of only them counted as "unidentified" = human adds instead of yokai adds; FCEE1395 also ran as an archer. Not here: Biwa Boku-boku D7A5E1C4 (harmless singer).
YOKAI_FORCE = {"FCEE1395", "A3412C7B", "591BC770", "2C7F6F72", "50F32F26"}
# 2026-12-23 (DLC audit): the pools listed 0x12 (motion 52, the landing of a hop) as a grab of the two toads: a forced "grab" on a guarding player would only have played a landing.
GRAB_DROP = {("591BC770", 0x12), ("98A39544", 0x12)}
# ... and left out the throw of both Garappa (their Kappa cousins have theirs): (move, first hit, last active); the start is in grab_init_gen.h
GRAB_ADD = {"9EC60595": [(0x1700, 95, 120)], "FD292269": [(0x1702, 95, 120)]}
BUCKETS = [("GRAB", "GUARD_BREAKER"), ("RANGED", "RANGED"), ("HEAVY", "HEAVY")]


def hexid(s):
    return int(s, 16) if isinstance(s, str) else int(s)


def main(modlocal, srcdir):
    rx = open(os.path.join(srcdir, "reactions_data_gen.h"), encoding="ascii").read()
    keys = re.findall(r"0x([0-9A-F]{8})", rx.split("kRxFileKey[RX_NFILES] = {", 1)[1].split("};", 1)[0])
    files = json.load(open(os.path.join(modlocal, "ai_pools", "enemy_safe_pools.json")))["files"]
    research = json.load(open(os.path.join(modlocal, "ai_pools", "enemy_move_buckets_research.json")))["files"]
    out = ["// squad_rules_data_gen.h - GENERATED by mod/enemyai/tools/gen_sq_header.py from ai_pools/enemy_safe_pools.json,",
           "// ai_pools/enemy_move_buckets_research.json and the file order of reactions_data_gen.h. Do not edit.",
           "// Per AI file (index = reactions file index): type flags and move lists (id, first hit frame, last active frame; 0 = unknown).",
           "#pragma once", "#include <stdint.h>", '#include "reactions_data_gen.h"',
           "enum { " + ", ".join(f"{n} = {b}" for n, b, _ in FLAGS) + " };",
           "typedef struct { uint16_t id, first, last; } SqMove;"]
    flags = []
    lists = {b: [] for b, _ in BUCKETS + [("DELAY", None)]}
    for k in keys:
        v = files.get(k)
        f = 0
        if v:
            for _, bit, test in FLAGS:
                if test(v):
                    f |= bit
        if k in HUMAN_FORCE: f = (f | 1) & ~2
        if k in YOKAI_FORCE: f = (f | 2) & ~(1 | 4 | 64)
        if k in WEAPON_FORCE: f = (f | 5) & ~(2 | 64)
        if k in WEAPON_FORCE or k in YOKAI_FORCE or k in COMMON_HUMAN: f &= ~128
        if k in BOSS_HUMAN: f = (f | 1 | 128) & ~(2 | 64)
        if k in COMMON_HUMAN: f &= ~64
        if k in NOCAP_FORCE: f |= 128
        flags.append(f)
        for name, src in BUCKETS:
            mv = []
            if v:
                for m in v.get("buckets", {}).get(src, []):
                    last = m.get("last_active") or 0
                    mv.append((hexid(m["id"]), m.get("first_hit") or 0, last if last < 32768 else 0))   # 65535 / 655xx = open end -> unknown
            if name == "GRAB": mv = [m for m in mv if (k, m[0]) not in GRAB_DROP] + GRAB_ADD.get(k, [])
            lists[name].append(sorted(set(mv)))
        r = research.get(k, {}).get("buckets", {}).get("DELAY", [])
        lists["DELAY"].append(sorted({(hexid(m["id"]), m.get("first_hit") or 0, 0) for m in r if m.get("opener", 1)}))
    out.append("static const uint8_t kSqFlags[RX_NFILES] = {")
    for i in range(0, len(flags), 32):
        out.append("    " + ",".join(str(x) for x in flags[i:i + 32]) + ",")
    out.append("};")
    for name in lists:
        offs, flat = [0], []
        for mv in lists[name]:
            flat.extend(mv)
            offs.append(len(flat))
        out.append(f"enum {{ SQ_N{name} = {len(flat)} }};")
        out.append(f"static const uint16_t kSq{name}Off[RX_NFILES + 1] = {{")
        for i in range(0, len(offs), 24):
            out.append("    " + ",".join(str(x) for x in offs[i:i + 24]) + ",")
        out.append("};")
        out.append(f"static const SqMove kSq{name}[SQ_N{name} + 1] = {{")
        for i in range(0, len(flat), 8):
            out.append("    " + ",".join(f"{{0x{a:X},{b},{c}}}" for a, b, c in flat[i:i + 8]) + ",")
        out.append("    {0, 0, 0}};")
    path = os.path.join(srcdir, "squad_rules_data_gen.h")
    open(path, "w", encoding="ascii", newline="\n").write("\n".join(out) + "\n")
    print(f"{path}: {len(keys)} files, " + ", ".join(f"{n} {sum(len(x) for x in l)}" for n, l in lists.items()) +
          ", flags " + ", ".join(f"{n} {sum(1 for x in flags if x & b)}" for n, b, _ in FLAGS))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
