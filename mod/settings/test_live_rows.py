r"""test_live_rows.py - every setting reaches the mod that owns it, now and at the next launch. No build, no game.

    py -I mod/settings/test_live_rows.py     must end ALL PASSED

The rows are catalog.json's; "owner" says whose ini has the key (test_catalog.py compares the inis). Here, per row:
  1. the owner's own sources name the key, so a saved value is read by the mod whose ini it is in;
  2. no other mod reads it with an ini call: a second reader would look into its own ini and get the default for ever;
  3. "TuningLive": one function takes the value while the game runs, it is compiled into the owner, and the owner's row calls it.
"""
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "mod" / "settings"))
import generate_catalog  # noqa: E402  owner -> folder

ROWS = json.loads((ROOT / "mod/settings/catalog.json").read_text(encoding="utf-8"))["Nioh3EngineFix"]["settings"]
INC = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)
SRC = re.compile(r"(?<![\w\\.])((?:\.\.\\|\w+\\)*\w+\.(?:cpp|c))\b")
TABLES = re.compile(r"catalog_gen\.h$|^menu_shipped_defaults\.h$|^menu_places_gen\.h$|^n3logtag\.h$")  # lists of names, not readers
FNPTR = re.compile(r"&(\w+(?:::\w+)*)")
_text = {}
fails = []


def check(ok, msg):
    if not ok:
        fails.append(msg)


def code(p):
    if p not in _text:
        t = p.read_text(encoding="utf-8", errors="replace")
        t = re.sub(r"//[^\n]*|/\*.*?\*/", "", t, flags=re.S)
        _text[p] = re.sub(r"\bPSkip_\w+\([^;]*;", ";", t)  # names the key in a report line
    return _text[p]


def compiled(folder):
    """what the mod's build.bat compiles, tests aside, with every header it includes"""
    todo, seen = [], set()
    for line in (folder / "build.bat").read_text(encoding="utf-8", errors="replace").replace("%~dp0", "").splitlines():
        if "tests\\" not in line and not line.lower().startswith(("rem ", "::")):
            todo += [q for m in SRC.findall(line) if (q := (folder / m.replace("\\", "/")).resolve()).is_file()]
    while todo:
        p = todo.pop()
        if p in seen or TABLES.search(p.name):
            continue
        seen.add(p)
        todo += [q for i in INC.findall(p.read_text(encoding="utf-8", errors="replace")) if (q := (p.parent / i).resolve()).is_file()]
    return seen


def owner_of(row):
    return row.get("owner") or "EngineFix"


def folder_of(owner):
    return ROOT / "mod/tools/menu" if owner == "Menu" else generate_catalog.owner_folder(owner)


def setter(p, live):
    """the function of p that compares its key with this name, as (file, name with its namespace, what it calls)"""
    m = re.search(r'_stricmp\(key, "%s"\)' % re.escape(live), code(p), re.I)
    if not m:
        return None
    fn = [f for f in re.finditer(r"^bool (\w+)\(const char\* key, const char\* val", code(p), re.M) if f.start() < m.start()]
    ns = re.findall(r"^namespace (\w+(?:::\w+)*) \{", code(p)[: m.start()], re.M)
    if not fn:
        return None
    body = code(p)[fn[-1].start() : code(p).index("\n}", fn[-1].start())]
    return p, (ns[-1] + "::" if ns else "") + fn[-1].group(1), tuple(re.findall(r"\b\w+::\w+(?=\()", body))


SETS = {o: compiled(folder_of(o)) for o in sorted({owner_of(r) for r in ROWS})}
READ = {}  # mod -> {(section, key)} it asks an ini for; (None, key) = a [Patches] helper, which names no section
for o, files in SETS.items():
    READ[o] = set()
    for p in files:
        READ[o] |= set(re.findall(r'(?:GetPrivateProfile(?:Int|String)[AW]?|\bI|\.num|\.str)\(\s*L?"(\w+)",\s*L?"(\w+)"', code(p)))
        READ[o] |= {("Patches", k) for k in re.findall(r'PatchIniInt\(L"(\w+)"', code(p))}
check(all(len(s) > 5 for s in SETS.values()), "sources not found: %s" % {o: len(s) for o, s in SETS.items()})

live = 0
for r in ROWS:
    o, name = owner_of(r), "[%s] %s" % (r["section"], r["key"])
    lit = re.compile('"%s"' % re.escape(r["key"]))
    check(any(lit.search(code(p)) for p in SETS[o]), "%s: %s owns it, but nothing in %s names it" % (name, o, o))
    if r["key"] != "Enabled":  # every ini has its own [General] / [Menu] Enabled
        for other in SETS:
            check(other == o or (r["section"], r["key"]) not in READ[other], "%s: %s owns it, but %s reads it too" % (name, o, other))
    if r["mode"] != "TuningLive":
        continue
    live += 1
    found = {s for files in SETS.values() for p in files if (s := setter(p, r["live"]))}
    if len(found) != 1:
        check(False, "%s: %d functions take it while the game runs: %s" % (name, len(found), sorted(f[1] for f in found)))
        continue
    path, fn, calls = found.pop()
    check(path in SETS[o], "%s: %s owns it, but %s is not compiled into it" % (name, o, path.name))
    if o == "EngineFix":  # its rows go through eflive::Tuning (ef_live.cpp), a fix's own setter through its ef::Feature
        routed = FNPTR.findall(code(ROOT / "mod/Nioh3EngineFix/src/ef_live.cpp"))
        short = fn.split("::")[-1]
        used = fn in routed or re.search(r"^\s*(?:extern )?const ef::Feature \w+ ?=? ?\{[^;]*\b%s\b" % short, code(path), re.M)
        check(used, "%s: no list in ef_live.cpp or ef::Feature leads to %s" % (name, fn))
    else:
        apply = [b for p in SETS[o] if p.parent == folder_of(o).resolve() for b in re.findall(r"^void Apply\w*Row\(.*?^\}", code(p), re.M | re.S)]
        call = r"\b(?:%s)\(" % "|".join(map(re.escape, {fn, *calls}))
        check(any(re.search(call, b) for b in apply), "%s: no Apply..Row of %s calls %s, or what that calls" % (name, o, fn))

check(live >= 14, "only %d live rows in the catalog" % live)
for f in fails:
    print("FAIL:", f)
print("LIVE ROWS: %d FAILED" % len(fails) if fails else "LIVE ROWS: ALL PASSED (%d rows of %d mods, %d live)" % (len(ROWS), len(SETS), live))
sys.exit(bool(fails))
