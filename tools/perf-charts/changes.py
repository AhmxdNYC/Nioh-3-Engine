"""Writes docs/PERFORMANCE_CHANGES.md from docs/perf-data/changes-*.txt, and checks that no switch is missing.

    py -I tools/perf-charts/changes.py          write the page
    py -I tools/perf-charts/changes.py --check  fail when the page is old or a key of a settings file has no entry

A change starts with
    == KEYS | name | on, auto, off, removed or rejected | measured: yes, part, no | short result
and may have K (more keys), G (what the game does), C (what the mod changes), R (result), S (side effects), W (why off or gone),
F (sources) and P (charts). docs/perf-data/no-performance.txt holds the keys that are no performance change, with a reason;
docs/perf-data/keys-gone.txt the keys that were in a settings file once.
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DATA = os.path.join(ROOT, "docs", "perf-data")
PAGE = os.path.join(ROOT, "docs", "PERFORMANCE_CHANGES.md")
INIS = ("mod/Nioh3EngineFix/Nioh3EngineFix.ini", "mod/streaming/Nioh3Streaming.ini", "mod/framepacing/Nioh3FramePacing.ini",
        "mod/fpsshader/Nioh3FpsShaders.ini", "mod/skiploadprompt/Nioh3SkipLoadPrompt.ini")
STATE = {"on": "On", "auto": "On for some PCs", "off": "Off", "removed": "Removed", "rejected": "Rejected"}
MEASURED = {"yes": "yes", "part": "partly", "no": "no"}
TEXT = (("G", "The game"), ("C", "The change"), ("R", "Result"), ("S", "Side effects"))
WHY = {"on": "Note", "auto": "Note", "off": "Why off", "removed": "Why gone", "rejected": "Why not"}


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def load():
    groups = []
    for p in sorted(glob.glob(os.path.join(DATA, "changes-*.txt"))):
        for n, line in enumerate(read(p).split("\n"), 1):
            if line.startswith("# "):
                groups.append({"title": line[2:], "intro": [], "items": []})
            elif line.startswith("== "):
                part = [x.strip() for x in line[3:].split(" | ")]
                if len(part) != 5 or part[2] not in STATE or part[3] not in MEASURED:
                    sys.exit(f"{p}:{n}: bad entry: {line}")
                groups[-1]["items"].append(dict(keys=part[0].split(), name=part[1], state=part[2], measured=part[3], short=part[4]))
            elif re.match(r"[KGCRSWFP]: ", line) and groups[-1]["items"]:
                groups[-1]["items"][-1][line[0]] = line[3:]
            elif line:
                if groups[-1]["items"]:
                    sys.exit(f"{p}:{n}: not understood: {line}")
                groups[-1]["intro"].append(line)
    for g in groups:
        for i in g["items"]:
            if "F" not in i:
                sys.exit(f"{i['name']}: no source")
    return groups


def link(text):
    """docs/x.md becomes a link, `x.ini` stays as it is."""
    return re.sub(r"`?docs/([\w./-]+\.md)`?", lambda m: f"[{m[1]}]({m[1]})", text)


def page(groups):
    items = [i for g in groups for i in g["items"]]
    count = {s: sum(i["state"] == s for i in items) for s in STATE}
    some = {m: sum(i["measured"] == m for i in items) for m in MEASURED}
    head = read(os.path.join(DATA, "changes-head.md"))
    for k, v in dict(TOTAL=len(items), ON=count["on"] + count["auto"], AUTO=count["auto"], OFF=count["off"], REMOVED=count["removed"],
                     REJECTED=count["rejected"], YES=some["yes"], PART=some["part"], NO=some["no"]).items():
        head = head.replace("{" + k + "}", str(v))
    out = [head.rstrip(), "", "## Overview", ""]
    for g in groups:
        out += [f"**{g['title']}**", "", "| Change | Key | State | Measured | Result |", "|---|---|---|---|---|"]
        for i in g["items"]:
            more = " ..." if len(i["keys"]) > 2 else ""
            out.append(f"| [{i['name']}](#{i['keys'][0].lower().replace('.', '-')}) | {', '.join('`' + k + '`' for k in i['keys'][:2])}{more} "
                       f"| {STATE[i['state']]} | {MEASURED[i['measured']]} | {i['short']} |")
        out.append("")
    for g in groups:
        out += [f"## {g['title']}", ""] + sum(([x, ""] for x in g["intro"]), [])
        for i in g["items"]:
            keys = ", ".join(f"`{k}`" for k in i["keys"])
            out += [f'<a id="{i["keys"][0].lower().replace(".", "-")}"></a>', "", f"### {i['name']}", "", f"{keys}. **{STATE[i['state']]}.** {i['short']}{'' if i['short'].endswith('.') else '.'}", ""]
            out += [f"- {t}: {i[c]}" for c, t in TEXT if c in i]
            if "W" in i:
                out.append(f"- {WHY[i['state']]}: {i['W']}")
            out += [f"- Source: {link(i['F'])}", ""]
            for c in i.get("P", "").split():
                out += [f"![{c.replace('-', ' ')}](perf-charts/{c}.svg)", ""]
    out.append(read(os.path.join(DATA, "changes-tail.md")).rstrip())
    return "\n".join(out) + "\n"


def missing(groups):
    known = set()
    for g in groups:
        for i in g["items"]:
            known.update(k.split(".")[-1] for k in i["keys"] + i.get("K", "").split())
    other = set()
    for line in read(os.path.join(DATA, "no-performance.txt")).split("\n"):
        if line and line[0] != "#":
            other.update(line.split(":", 1)[1].split())
    keys = set(read(os.path.join(DATA, "keys-gone.txt")).split())
    for f in INIS:
        keys.update(re.findall(r"^(\w+)[ \t]*=", read(os.path.join(ROOT, f)), re.M))
    return sorted(keys - known - other), sorted(known & other), len(keys)


def main():
    groups = load()
    text = page(groups)
    lost, twice, n = missing(groups)
    if lost:
        print("no entry for: " + " ".join(lost))
    if twice:
        print("in both lists: " + " ".join(twice))
    seen = [i["keys"][0].lower() for g in groups for i in g["items"]]
    if len(seen) != len(set(seen)):
        sys.exit("one key has two entries")
    if "--check" in sys.argv:
        if read(PAGE) != text:
            sys.exit("docs/PERFORMANCE_CHANGES.md is old: py -I tools/perf-charts/changes.py")
    else:
        with open(PAGE, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    if lost or twice:
        sys.exit(1)
    print(f"{len(seen)} changes, {n} keys checked, none missing")


main()
