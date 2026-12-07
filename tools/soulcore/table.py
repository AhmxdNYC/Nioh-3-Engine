# Turn a survey's cores.jsonl into one markdown table of universal soul-core timings (human #134924).
# Usage: py -I table.py OUT_DIR\cores.jsonl [> table.md]
# Groups: good, flagged (form ends before its last hit, #134324), no hit, never threw.
import json, os, re, sys

NAME_RE = re.compile(r"SOULCORE name: core ([0-9A-F]+) spawn ([0-9A-F]+) name id \d+ -> (.+)")


def names(jsonl):
    # Human #144442: in-game names from the game's own character name table, as the Training mod logged them
    # (Nioh3Training_SoulCoreName, TASK #137305) in this run's logsnap. Item id -> name, spawn id -> name.
    by = {}
    log = os.path.join(os.path.dirname(os.path.abspath(jsonl)), "logsnap", "Nioh3Training.log")
    if os.path.exists(log):
        for line in open(log, encoding="utf-8", errors="replace"):
            m = NAME_RE.search(line)
            if m and m.group(3).strip() != "(none)":
                by[m.group(1)] = by[m.group(2)] = m.group(3).strip()
    return by


def load(path):
    rows = {}
    for line in open(path, encoding="utf-8"):
        line = line.strip()
        if not line:
            continue
        try:
            r = json.loads(line)
        except ValueError:
            continue
        if "idx" not in r:
            continue
        key = (r["idx"], r.get("item"))  # F2 mode logs idx -1 for every core: key by item too
        old = rows.get(key)
        if old is None or (r.get("use2") and not old.get("use2")):
            rows[key] = r  # a kept second use wins over an earlier miss
    return list(rows.values())


def f(v):
    return "-" if v is None else "%.2f" % v


def group(r):
    if not r.get("use2") or r.get("end_s") is None:
        return "never threw"
    if r.get("early"):
        return "flagged"
    if not r.get("bursts"):
        return "no hit"
    return "good"


def main():
    if len(sys.argv) < 2:
        raise SystemExit("usage: table.py cores.jsonl")
    rows = load(sys.argv[1])
    nm = names(sys.argv[1])
    order = ["flagged", "good", "no hit", "never threw"]
    by = {g: [] for g in order}
    for r in rows:
        by[group(r)].append(r)
    print("%d rows: %s" % (len(rows), ", ".join("%d %s" % (len(by[g]), g) for g in order)))
    for g in order:
        if not by[g]:
            continue
        print("\n## %s (%d)\n" % (g, len(by[g])))
        print("| Name | Yokai | Item | Idx | End s | Why | Bursts | First hit | Last hit | After close | Note |")
        print("|---|---|---|---|---|---|---|---|---|---|---|")
        for r in sorted(by[g], key=lambda r: (r.get("end_s") is None, r.get("end_s") or 0)):
            note = r.get("press", "") if g == "never threw" else ("post-exit burst" if r.get("post_exit") else "")
            yk = r.get("yokai") or r.get("y2") or "?"
            print("| %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |" % (
                r.get("name") or nm.get(str(r.get("item", "")).upper()) or nm.get(str(yk).upper()) or "?", yk, r.get("item", "?"), r["idx"], f(r.get("end_s")),
                r.get("end_why") or "-", r.get("bursts", 0), f(r.get("first_hit_s")), f(r.get("last_hit_s")),
                f(r.get("after_s")), note))


if __name__ == "__main__":
    main()
