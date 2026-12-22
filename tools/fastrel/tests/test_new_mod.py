r"""test_new_mod.py - adding a mod means adding its folder, nothing else.

    py -I tools\fastrel\tests\test_new_mod.py [--keep]

Copies the working tree into a temp folder, drops a made-up mod there (mod/zz_dropin: its own DLL, settings file, address table,
source and test), runs tools/gen_mods.py --write and checks that
  * only generated lists changed, and before that the check said they were out of date;
  * every tool that works on "all our mods" sees it: loader, installer, Mod Forge (Windows and Linux), reports, triage, the address check, the
    pattern proof, the new-game-version check, the build planner, the test matrix, the build guide;
  * Mod Forge shows it without an entry in launcher/forge-core/default_packs.ini: in no pack, so under "Other mods";
  * the guards that run on every build pass with it, without an entry in any of their lists;
  * the same mod without a log is refused, and the message says what to add.
A new hand-kept list that a tool needs for this fails here. No compiler, no game files. --keep leaves the copy for a look."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
ENV = {**os.environ, "GIT_CONFIG_NOSYSTEM": "1", "PYTHONDONTWRITEBYTECODE": "1"}
FOLDER, NAME, DLL = "zz_dropin", "DropIn", "Nioh3DropIn"
GENERATED = {"release/install_mod.py", "launcher/forge-core/ModCatalog.cs", "launcher/shrine/linux/mod_catalog.py", "docs/BUILDING.md",
             "mod/shared/our_modules_gen.h", "mod/shared/n3modlist.h"}
GUARDS = [["tools/gen_mods.py"], ["tools/fastrel/tests/test_isolation.py"], ["tools/fastrel/tests/test_links.py"],
          ["tools/fastrel/tests/test_links_unit.py"], ["tools/fastrel/tests/test_abi_lock.py"], ["tools/fastrel/tests/test_rules.py"],
          ["tools/arch/arch.py", "check", "--new", "--base", "HEAD"], ["mod/n3engine/tests/test_mod_order.py"],
          ["mod/n3engine/tests/test_mod_combos.py"], ["mod/n3engine/tests/test_mod_requires.py"],
          ["release/tests/test_gen_modules.py"], ["release/tests/test_stage_layout2.py"],
          [f"mod/{FOLDER}/tools/gen_rvas.py", "--check"]]
# (what is wrong, file, text, put in its place, what the message must say)
NO_LOG = [("a mod that writes no start line", "dropin.cpp", "    N3_START_LOG(Log, api);\n", "", "add N3_START_LOG(Log, api);"),
          ("a mod with Log=none", "manifest.ini", "ReportIni=1\n", "ReportIni=1\nLog=none\n", "a mod must have a log"),
          ("a mod without a version", "manifest.ini", "Version=1.0.0\n", "", "add Version="),
          ("a mod that gives up without a word", "dropin.cpp", "    return 7;\n", "    if (!api) return 0;\n    return 7;\n", "N3_CANNOT_WORK")]
bad = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        bad.append(what)


def run(top, *args):
    r = subprocess.run([sys.executable, "-I", "-B", *args], cwd=top, capture_output=True, text=True, encoding="utf-8", errors="replace", env=ENV)
    return r.returncode, r.stdout + r.stderr


def git(top, *args):
    r = subprocess.run(["git", "-c", "core.autocrlf=false", "-c", "core.safecrlf=false", "-c", "core.hooksPath=none", "-c", "commit.gpgsign=false",
                        "-c", "user.name=test", "-c", "user.email=test@example.com", *args], cwd=top, capture_output=True, check=True, env=ENV)
    return r.stdout.decode("utf-8")


def copy_tree(top):
    r = subprocess.run(["git", "ls-files", "-z", "-co", "--exclude-standard"], cwd=ROOT, capture_output=True, check=True)
    for rel in sorted(set(r.stdout.decode("utf-8").split("\0")) - {""}):
        if (ROOT / rel).is_file():
            (top / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / rel, top / rel)
    git(top, "init", "-q")
    git(top, "add", "-A")
    git(top, "commit", "-q", "-m", "before")


def drop(top):
    """the made-up mod, as an author would write it"""
    mod = top / "mod" / FOLDER
    entry = {k: v for k, v in json.loads((top / "mod/streaming/rvas.json").read_text(encoding="utf-8"))["rvas"][0].items() if k != "used_in"}
    table = {"_comment": "made up", "build": {"timestamp": "0x6AA7C106", "size_of_image": "0x52FB000"}, "rvas": [entry]}
    gen = (top / "mod/outfits/tools/gen_rvas.py").read_text(encoding="utf-8").replace("mod/outfits", "mod/" + FOLDER).replace('"outfits"', f'"{FOLDER}"')
    files = {
        "manifest.ini": f"[Mod]\nName={NAME}\nDisplayName=Drop In\nDescription=A made-up mod.\nVersion=1.0.0\nDll={DLL}.dll\nIni={DLL}.ini\n"
                        "Category=Combat & Gameplay\nReportArea=rush\nReportIni=1\n",
        "ship.ini": f"[Data]\n{DLL}.ini={FOLDER}/{DLL}.ini\n",
        f"{DLL}.ini": "[General]\nEnabled = 7\n[DropIn]\nSpeed = 42\n",
        "build.bat": f"@echo off\ncl /nologo /LD dropin.cpp dropin_gamerva.cpp /Febuild\\{DLL}.dll || exit /b 1\n",
        "dropin.cpp": f'#include "../shared/gamerva.h"\n#include "../shared/start_line.h"\n#include "dropin_calc.h"\nstatic void Log(const char* fmt, ...);  // {DLL}.log\n'
                      'extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {\n    N3_START_LOG(Log, api);\n    return 7;\n}\n'
                      f'void* Place() {{ return (void*)Grva(g_base + {entry["rva"]}); }}\n',
        "dropin_gamerva.cpp": '#include "rvas_gen.h"\n#include "../shared/gamerva_impl.h"\n',
        "dropin_calc.h": "#pragma once\ninline int Twice(int v) { return 2 * v; }\n",
        "tests/dropin_calc_test.cpp": '#include "../dropin_calc.h"\nint main() { return Twice(2) != 4; }\n',
        "tests/run_dropin_calc_test.py": "print('made up')\n",
        "tools/gen_rvas.py": gen,
        "rvas.json": json.dumps(table, indent=1) + "\n",
    }
    for rel, text in files.items():
        (mod / rel).parent.mkdir(parents=True, exist_ok=True)
        (mod / rel).write_text(text, encoding="utf-8", newline="\n")
    return entry["rva"]


ASK = r"""
import importlib.util, json, sys
from pathlib import Path
top = Path.cwd()
def load(rel):
    p = top / rel
    sys.path.insert(0, str(p.parent))
    spec = importlib.util.spec_from_file_location(p.stem, p)
    m = sys.modules[p.stem] = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m
F, N, D = sys.argv[1:4]
out = {}
im = load("release/install_mod.py")
out["the installer installs it"] = (N, f"Mods/{N}/{D}.dll") in im.MODULES
out["the installer brings its settings file"] = D + ".ini" in im.MODULE_DATA.get(N, ())
out["Mod Forge on Linux lists it"] = any(m.name == N for m in load("launcher/shrine/linux/mod_catalog.py").SHIPPED)
out["Mod Forge on Windows lists it"] = f'Name = "{N}"' in (top / "launcher/forge-core/ModCatalog.cs").read_text(encoding="utf-8")
sys.path.insert(0, str(top / "launcher/shrine/linux"))
import shrine_lib
game = top / "zz_game"
for f, b in {"Nioh3.exe": b"MZ", "Nioh3Engine.asi": b"MZ", f"Mods/{N}/{D}.dll": b"MZ", f"Mods/{N}/manifest.ini": (top / "mod" / F / "manifest.ini").read_bytes()}.items():
    (game / f).parent.mkdir(parents=True, exist_ok=True)
    (game / f).write_bytes(b)
cards = [m for m in shrine_lib.Library(str(game)).read() if m.module_key == N]
out["no pack names it and it still has its card"] = len(cards) == 1 and (cards[0].display_name, cards[0].pack_id, cards[0].sub_pack_id) == ("Drop In", "", "subpack:combat")
out["it is shown under Other mods"] = [c.name for c in shrine_lib.Library(str(game)).read_categories()[0] if f"Mods/{N}" in c.mods] == ["Uncategorized"]  # its name on screen: Other mods
out["the loader names it when its folder is gone"] = f'{{L"{N}", L"Mods\\\\{N}\\\\{D}.dll"}}' in (top / "mod/shared/n3modlist.h").read_text(encoding="utf-8")
out["reports know its DLL"] = f'L"{D}"' in (top / "mod/shared/our_modules_gen.h").read_text(encoding="utf-8")
out["the build guide lists it"] = f"| {N} |" in (top / "docs/BUILDING.md").read_text(encoding="utf-8")
tx = load("tools/triage/triage_extra.py")
out["triage knows its settings"] = tx.shipped_defaults(str(top)).get("DropIn.Speed") == "42"
out["triage reads its own General.Enabled"] = tx.shipped_default(str(top), "General.Enabled", f"Mods/{N}/{D}.ini") == "7"
cf = load("tools/check_fixed_rvas.py")
out["the address check reads its sources"] = any(u["file"].startswith(f"mod/{F}/") for u in cf.scan()[0])
out["the address check uses its own table"] = cf.owner(f"mod/{F}/dropin.cpp") == F
out["the new-game-version check reads its table"] = F in load("tools/dlc2check/dlc2check.py").MODS
at = load("tools/anybuild_tables.py")
out["its patterns are proved without a test of its own"] = F in at.modlist.rva_tables() and not at.proves_itself(F)
fr = load("tools/fastrel/fastrel.py")
out["the build planner builds it"] = F in fr.modules()
out["the test matrix runs its tests"] = any(m == F for m, _ in load("tools/testmatrix/regsuite.py").tests_of(str(top), None))
print("ASK" + json.dumps(out))
"""


def main(argv):
    top = Path(tempfile.mkdtemp(prefix="newmod_"))
    try:
        copy_tree(top)
        code, out = run(top, "tools/gen_mods.py")
        check(code == 0, "the lists are up to date without it" + ("" if code == 0 else "\n" + out))
        drop(top)
        code, out = run(top, f"mod/{FOLDER}/tools/gen_rvas.py")
        check(code == 0, "its address table is generated" + ("" if code == 0 else "\n" + out[-1500:]))
        check(run(top, "tools/gen_mods.py")[0] == 1, "the check says the lists are out of date")
        code, out = run(top, "tools/gen_mods.py", "--write")
        check(code == 0, "gen_mods.py --write" + ("" if code == 0 else "\n" + out[-1500:]))
        git(top, "add", "-A")
        changed = {f for f in git(top, "diff", "--cached", "--name-only").split("\n") if f and not f.startswith(f"mod/{FOLDER}/")}
        check(changed == GENERATED, "only the generated lists changed" + ("" if changed == GENERATED else f": {sorted(changed ^ GENERATED)}"))
        code, out = run(top, "-c", ASK, FOLDER, NAME, DLL)
        m = re.search(r"^ASK(.*)$", out, re.M)
        check(bool(m), "the tools can be asked" + ("" if m else "\n" + out[-2500:]))
        for what, ok in (json.loads(m[1]) if m else {}).items():
            check(ok, what)
        for g in GUARDS:
            t = time.time()
            code, out = run(top, *g)
            check(code == 0, f"guard {' '.join(g)} ({time.time() - t:.0f} s)" + ("" if code == 0 else "\n" + out[-2500:]))
        for what, rel, old, new, says in NO_LOG:
            p = top / "mod" / FOLDER / rel
            good = p.read_text(encoding="utf-8")
            check(old in good, f"the made-up mod still has {old.strip()!r}")
            p.write_text(good.replace(old, new), encoding="utf-8", newline="\n")
            code, out = run(top, "tools/fastrel/tests/test_rules.py", "--staged", "log")
            hit = [ln for ln in out.split("\n") if ln.startswith(f"FAIL log: mod/{FOLDER}: ")]
            check(code == 1 and len(hit) == 1 and says in hit[0], f"refused: {what}" + ("" if code == 1 and hit else "\n" + out[-1500:]))
            p.write_text(good, encoding="utf-8", newline="\n")
    finally:
        if "--keep" in argv:
            print("copy:", top)
        else:
            def writable(f, p, _):  # git's object files are read-only on Windows
                os.chmod(p, 0o700)
                f(p)
            shutil.rmtree(top, onerror=writable)
    print("test_new_mod: OK" if not bad else f"test_new_mod: {len(bad)} failure(s)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
