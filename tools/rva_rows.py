r"""rva_rows.py - which rows of a mod's rvas.json does its code really use? Used by every tools/gen_rvas.py --check; no game needed.

    py -I tools/rva_rows.py            # every mod with a table: rows without a user, exit 1 if there is one

A row belongs to the modules that compile the table (Training's is shared by the small C mods). A row is used when a source file or header that is
compiled into one of them names its address in code: a comment, a test or a mod with another table does not count.
A row without a user is left over from moved or deleted code: the mod that has the code now changes the place, and this one reports it missing.
"""
import functools
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import modlist  # noqa: E402
from check_fixed_rvas import strip  # noqa: E402

SOURCE = re.compile(r"[\w.\\/%~-]+\.(?:c|cpp)\b", re.I)
LOOP = re.compile(r"for\s+%%(\w)\s+in\s*\(([^)]*)\)", re.I)
INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]+"([^"]+)"', re.M)
NUMBER = re.compile(r"\b(?:0[xX]([0-9A-Fa-f]{3,8})|(\d{4,9}))[uUlL]*\b")


@functools.cache
def text(f):
    return f.read_text("utf-8", "replace")


@functools.cache
def numbers(f):
    return frozenset(int(m[1], 16) if m[1] else int(m[2]) for m in NUMBER.finditer(strip(text(f))))


def roots(bat):
    """the sources a build.bat compiles, without its tests"""
    body = "\n".join(l for l in text(bat).splitlines() if not re.match(r"\s*(rem\b|::)", l, re.I))
    loops = [(m[1], m[2].split()) for m in LOOP.finditer(body)]
    out = set()
    for tok in SOURCE.findall(body):
        tok = tok.replace("\\", "/").replace("%~dp0", "./")
        names = [tok]
        for var, words in loops:
            names = [n.replace("%%" + var, w) for n in names for w in (words if "%%" + var in n else [""])]
        for n in names:
            for base in (bat.parent, ROOT):
                f = (base / n).resolve()
                if f.is_file() and "tests" not in f.relative_to(ROOT).parts:
                    out.add(f)
                    break
    return out


@functools.cache
def included(bat, source):
    """a source of the module and every file of ours it includes"""
    todo, seen = [source], set()
    dirs = [bat.parent, bat.parent / "src", ROOT / "mod", ROOT / "mod" / "shared", ROOT / "mod" / "common"]
    while todo:
        f = todo.pop()
        if f in seen:
            continue
        seen.add(f)
        for name in INCLUDE.findall(text(f)):
            for d in (f.parent, *dirs):
                h = (d / name).resolve()
                if h.is_file():
                    todo.append(h)
                    break
    return seen


def table_header(folder):
    """the generated table of mod/<folder>/rvas.json"""
    d = ROOT / "mod" / folder
    own = {"Nioh3Training": "common/rvas_gen.h", "Nioh3BossRematch": "boss_rematch/common/rvas_gen.h", "Nioh3CamKiProbe": "camki/rvas_gen.h"}
    if folder in own:
        return ROOT / "mod" / own[folder]
    return next((f for f in (*sorted(d.glob("*rvas_gen.h")), d / "src" / "rvas_gen.h") if f.is_file()), None)  # None: a new mod, not generated yet


def users(folder):
    """({address: files that name it}, [modules that compile the table])"""
    hdr = table_header(folder).resolve()
    c_grva, cpp_grva = ROOT / "mod/common/gamerva.h", ROOT / "mod/shared/gamerva.h"
    other = cpp_grva if hdr == (ROOT / "mod/common/rvas_gen.h") else c_grva  # soulcores has both: a C source looks up in Training's table, a C++ one in its own
    out, mods = {}, []
    for bat in sorted((ROOT / "mod").rglob("build.bat")):
        if {"tests", "build"} & set(bat.relative_to(ROOT).parts):
            continue
        parts = [included(bat, f) for f in roots(bat)]
        if not any(hdr in p for p in parts):
            continue
        files = set().union(*(p for p in parts if other not in p))
        mods.append(bat.parent.relative_to(ROOT / "mod").as_posix())
        for f in files:
            if not re.search(r"(rvas|patches|sites)_gen\.h$", f.name):
                for n in numbers(f):
                    out.setdefault(n, set()).add(f)
    return out, mods


def unused(folder, rows):
    if not table_header(folder):  # nothing can be left over yet; gen_rvas.py --check says that the table is missing
        return [], []
    named, mods = users(folder)
    if not mods:
        raise SystemExit("rva_rows: no build.bat compiles the table of mod/%s" % folder)
    return sorted(set(rows) - set(named)), mods


def report(folder, rows):
    """for gen_rvas.py --check: 1 (and says it) when a row has no user"""
    left, mods = unused(folder, rows)
    if left:  # a row left behind when its code moved to another mod: that mod changes the bytes, this one then reports them missing
        print("no source of %s uses these rows (run its tools/gen_rvas.py, it removes them): %s" % (", ".join(mods), " ".join("%X" % r for r in left)))
    return int(bool(left))


def main():
    bad = 0
    for folder in modlist.rva_tables():
        rows = [int(e["rva"], 16) for e in json.loads((ROOT / "mod" / folder / "rvas.json").read_text("utf-8"))["rvas"]]
        left, mods = unused(folder, rows)
        bad += bool(left)
        print("%s %s: %d rows, compiled into %s, %d without a user%s" % ("FAIL" if left else "OK  ", folder, len(rows), ", ".join(mods), len(left),
                                                                         ": " + " ".join("%X" % r for r in left) if left else ""))
    print("ROWS WITHOUT A USER: FAILED" if bad else "ROWS WITHOUT A USER: NONE")
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
