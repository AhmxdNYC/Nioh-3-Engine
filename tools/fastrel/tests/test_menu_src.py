r"""test_menu_src.py - the in-game menu's folder is written in one place, mod/Nioh3EngineFix/tests/menu_src.ini. Builds nothing.

    py -I tools\fastrel\tests\test_menu_src.py

place    the ini's folders hold the files it says they hold.
literal  no test, runner or guard spells the menu's path out itself: it would break, or go blind, when the menu moves.
planner  every suite whose script uses menu_src has "menu": true in suites.json, and a change in the menu's folder runs those
         suites, also when that folder is outside Engine Fix.
"""
import importlib.util
import json
import re
import subprocess
import sys
from pathlib import Path

FR_DIR = Path(__file__).resolve().parents[1]
ROOT = FR_DIR.parents[1]
sys.path.insert(0, str(ROOT / "mod" / "Nioh3EngineFix" / "tests"))
import menu_src  # noqa: E402

SPELLED = re.compile(r"""src[/\\"', ]+(?:menu(?:\.cpp|\.h|["'/\\])|(?:updatecheck|menu_mode|overlayprompt_calc|btnstyle_migrate|help_wrap|controller_features_ini)\.)""")
# reads the menu of a release where it had this folder
PINNED = {"mod/settings/test_catalog.py"}


def code(rel, text):
    """text without comments and docstrings (they may name a path)"""
    if rel.endswith(".py"):
        return re.sub(r"#[^\n]*", "", re.sub(r'^\s*[rf]*"""[\s\S]*?"""', "", text, flags=re.M))
    return re.sub(r"//[^\n]*", "", text)


def place():
    want = [menu_src.DIR / f for f in ("menu.cpp", "menu.h", "updatecheck.cpp", "menu/items.h")]
    want += [menu_src.SHARED / f for f in ("save_diff_calc.h", "shrine_live.h")]
    return [f"menu_src.ini: no {p.relative_to(ROOT).as_posix()}" for p in want if not p.is_file()]


def literal():
    assert SPELLED.search('#include "../src/menu/items.h"') and SPELLED.search('MOD / "src" / "menu.cpp"') and SPELLED.search("'src/menu.h'")
    assert not SPELLED.search('"../src/menu_shipped_defaults.h"') and not SPELLED.search('#include "menu/items.h"')
    files = subprocess.run(["git", "ls-files", "-co", "--exclude-standard", "mod", "release", "tools"], cwd=ROOT, capture_output=True, text=True,
                           check=True).stdout.split("\n")
    out = []
    for f in files:
        if not re.search(r"\.(py|c|cpp|h)$", f) or not re.search(r"/(tests|tools)/|^release/|^tools/|^mod/settings/", f):
            continue
        if f in PINNED or f.startswith("tools/arch/tests/") or f.endswith("test_menu_src.py") or not (ROOT / f).is_file():
            continue
        for m in SPELLED.finditer(code(f, (ROOT / f).read_text(encoding="utf-8", errors="replace"))):
            out.append(f"{f} spells out the menu's folder ({m.group(0)}...): use tests/menu_src.py")
    return out


def planner():
    spec = importlib.util.spec_from_file_location("fastrel", FR_DIR / "fastrel.py")
    fr = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(fr)
    suites = json.loads((FR_DIR / "suites.json").read_text(encoding="utf-8"))
    flagged = {s["id"] for s in suites["suites"] if s.get("menu")}
    out = []
    for s in suites["suites"]:
        for a in s["cmd"]:
            p = ROOT / s.get("cwd", ".") / (a if a.endswith(".py") else a + ".py")
            if s["id"] not in flagged and not s.get("always") and p.is_file() and "import menu_src" in p.read_text(encoding="utf-8") and p != Path(__file__).resolve():
                out.append(f'suites.json: {s["id"]} reads the menu: give it "menu": true')
    mods = fr.modules()
    for folder in (menu_src.FOLDERS["menu"], "mod/elsewhere"):
        fr.menu_folders = lambda: [folder]
        for affected, changed in ((set(), [folder + "/menu/items.h"]), ({"Nioh3EngineFix"}, [])):
            ran = {j.id for j in fr.build_jobs(mods, affected, suites, changed, False, False)}
            missing = flagged - ran if changed else {i for i in flagged - ran if i.startswith("EngineFix:run_")}
            out += [f"planner: {i} does not run after a change in {changed or sorted(affected)}" for i in sorted(missing)]
    return out


def main():
    bad = place() + literal() + planner()
    for b in bad:
        print("FAIL", b)
    print("test_menu_src: " + (f"{len(bad)} FAILED" if bad else "ALL PASSED"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
