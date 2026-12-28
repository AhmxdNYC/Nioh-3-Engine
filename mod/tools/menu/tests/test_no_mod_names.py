r"""The menu's code names no mod, no heading and no page: every such name is in a manifest.ini (mod/shared/n3manifest.h Groups=, Type=page ...).

Fails when a text in the menu's code is, or has in it, a name that one of our manifests gives a mod, a heading, a tab or a page. A new mod is
covered as soon as its manifest is there. Comments and generated files do not count; data files (other_mods.inc) are no code.
The rule for the texts: a name of one plain word ("Saves", "Menu") counts only when it is the whole text, because it is also a word of the
language; one that is written together or has several words counts anywhere in a text. What the menu's own manifest calls its pages counts
only as the whole text, written the same: its messages may say "Game HUD hidden".
Run: py -I mod/tools/menu/tests/test_no_mod_names.py   (first checks that it finds what it should)
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
CODE = [("mod/tools/menu", ("*.h", "*.cpp"))]
OWN = "mod/tools/menu/manifest.ini"
SKIP = {"tests", "build"}
# text -> why it is not the name (whole texts only; every line needs its reason)
ALLOWED = {
    "Menu": "the [Mod] Name of the menu tool itself, and the [Menu] section of its ini",
    "Mods": "the [Mods] section of Nioh3Engine.ini with everybody's switches",
    "Report": "the row that opens the report box, and an ini section",
    "  Report": "the same row",
    "Advanced": "the title any mod gives its page of rarely changed rows",
    "Input": "the name of the Input tool, not the display",
    "FPS": "the word in front of the frame rate the counter draws",
}
# The menu tool's own page and overlay parts, titled in the file that draws them, as every mod titles what it draws
OWN_PAGES = {"mod/tools/menu/hud_layout.h", "mod/tools/menu/hud_layout_calc.h"}
# Only the menu tool's own generated headers are skipped: its binary RVAs and its own Nioh3Menu.ini settings.
# Any other *_gen.h (e.g. other mods' settings or reset lists) is forbidden in mod/tools/menu/.
OWN_GEN = {"rvas_gen.h", "menu_catalog_gen.h"}


def names():
    out = {}  # name -> the manifest it is in
    for f in sorted([*ROOT.glob("mod/*/manifest.ini"), *ROOT.glob("mod/tools/*/manifest.ini")]):
        block, tool = "", False
        lines = [l.strip() for l in f.read_text(encoding="utf-8-sig", errors="replace").splitlines()]
        tool = "Tool=1" in lines
        page = False
        for line in lines:
            if line.startswith("["):
                block, page = line, False
                continue
            key, eq, value = line.partition("=")
            if not eq or key.startswith(";"):
                continue
            key, value = key.strip().lower(), value.strip()
            page = page or (key == "type" and value.lower() == "page")
            found = []
            if block == "[Mod]":
                if key == "name" and not tool or key in ("displayname", "tab", "category", "card"):
                    found = [value]
                elif key in ("groups", "textgroups"):
                    found = re.split(r"[,|]", value)
                elif key in ("oldgroups", "oldtabs"):
                    found = re.split(r"[,>]", value)
                elif key == "hudparts":
                    found = value.split(",")
                elif key == "codes":
                    found = [c.split("|")[1] for c in value.split(";") if "|" in c]
            elif block == "[Row]" and page and key in ("label", "short", "fold", "category"):
                found = [value]
            for n in found:
                if n.strip() and n.strip() != "*":
                    where = f.relative_to(ROOT).as_posix()
                    out[n.strip()] = where if out.get(n.strip(), OWN) == OWN else out[n.strip()]
    return out


def texts(code):
    """(line number, text) of every string in C++ code, without the comments."""
    token = re.compile(r'//[^\n]*|/\*.*?\*/|"((?:[^"\\\n]|\\.)*)"|\'(?:[^\'\\\n]|\\.)+\'|\n', re.S)
    line = 1
    for m in token.finditer(code):
        if m[1] is not None and not code[code.rfind("\n", 0, m.start()) + 1:m.start()].lstrip().startswith("#include"):
            yield line, m[1]
        line += m[0].count("\n")


def said(text, known):
    low = text.strip().lower()
    for n in known:
        if known[n] == OWN:
            if text.strip() == n:
                yield n
            continue
        plain = re.fullmatch(r"[A-Z]?[a-z]+|[A-Z]+", n)
        if low == n.lower() or not plain and re.search(r"(?<![a-z])" + re.escape(n.lower()) + r"(?![a-z])", low):
            yield n


def problems(code, known):
    return [(line, t, n) for line, t in texts(code) if t not in ALLOWED for n in list(said(t, known))[:1]]


def main():
    known = names()
    if len(known) < 60:
        print(f"FAIL only {len(known)} names found in the manifests: was their form changed? then update this test")
        return 1
    for bad in ('x == "BossRush"', 'f("bossrush")', 'L"Modes"', '"In Combat & Gameplay > Soul Cores"', '"Player settings"'):
        if not problems(bad, known):
            print("FAIL this test no longer finds", bad)
            return 1
    for good in ('// "BossRush"', '"Closes the menu and saves what changed"', '#include "outfits.h"', '/* "Modes" */ "x"'):
        if problems(good, known):
            print("FAIL this test finds something in", good)
            return 1
    bad = files = 0
    for folder, kinds in CODE:
        for f in sorted(p for k in kinds for p in (ROOT / folder).rglob(k)):
            if SKIP & set(f.relative_to(ROOT / folder).parts):
                continue
            if f.name.endswith("_gen.h"):
                if f.name in OWN_GEN:
                    continue
                bad += 1
                print(f'FAIL {f.relative_to(ROOT).as_posix()}: generated header not allowed in menu code (only {sorted(OWN_GEN)})')
                continue
            files += 1
            path = f.relative_to(ROOT).as_posix()
            mine = {n: w for n, w in known.items() if w != OWN} if path in OWN_PAGES else known
            for line, text, name in problems(f.read_text(encoding="utf-8-sig", errors="replace"), mine):
                bad += 1
                print(f'FAIL {path}:{line}: "{text[:90]}" names "{name}" ({known[name]}). Take it from the manifest')
    print(f"{'FAIL' if bad else 'PASS'}: {len(known)} names of mods, headings and pages, {files} files of the menu's code, {bad} found")
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
