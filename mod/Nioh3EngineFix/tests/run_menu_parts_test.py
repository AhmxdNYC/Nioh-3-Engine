r"""run_menu_parts_test.py - the menu's small parts work in a DLL that is not Engine Fix. No game, no network.

    py -I tests/run_menu_parts_test.py

1. updatecheck.cpp, sonypad.cpp and inputlog.cpp are linked with a small host and nothing else of ours (menu_parts_test.cpp), and run.
2. The compiler's own list of the headers they open: none is Engine Fix's, except the update check's own two.
3. The input ring's rules (inputlog_test.cpp).
"""
import pathlib
import re
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import menu_src  # noqa: E402  where the menu is
from _harness import msvc_prefix  # noqa: E402

T = pathlib.Path(__file__).resolve().parent
EF = T.parent
MOD = EF.parent
OUT = EF / "build" / "menuparts"
OUT.mkdir(parents=True, exist_ok=True)
PARTS = [menu_src.DIR / "updatecheck.cpp", menu_src.DIR / "sonypad.cpp", menu_src.DIR / "inputlog.cpp"]
OWN = {"updatecheck.h", "updatecheck_core.h"}
FLAGS = "/nologo /MT /EHsc /std:c++17 /W4 /WX /permissive- /DUNICODE /D_UNICODE"


def cl(args):
    r = subprocess.run('cmd /d /s /c "' + msvc_prefix() + f"cl {FLAGS} {args}" + '"', cwd=OUT, capture_output=True, text=True, errors="replace")
    if r.returncode:
        sys.exit("FAILED: compile\n" + (r.stdout + r.stderr)[-4000:])
    return r.stdout


for src in PARTS:
    opened = [pathlib.Path(p.strip()) for p in re.findall(r"^Note: including file:\s*(.+)$", cl(f'/c /O2 /DNDEBUG /showIncludes "{src}"'), re.M)]
    ours = [p.resolve() for p in opened if MOD in p.resolve().parents]
    if not ours:
        sys.exit(f"FAILED: {src.name}: the compiler named none of our headers, so nothing was checked")
    bad = [p for p in ours if EF in p.parents and p.name not in OWN]
    if bad:
        sys.exit(f"FAILED: {src.name} opens Engine Fix headers: {[p.name for p in bad]}")
    print(f"PASS {src.name}: {len(ours)} of our headers, none of them Engine Fix's")
objs = " ".join(p.stem + ".obj" for p in PARTS)
cl(f'/O2 {menu_src.CL} "{T / "menu_parts_test.cpp"}" {objs} /Femenu_parts_test.exe')
cl(f'/O2 {menu_src.CL} "{T / "inputlog_test.cpp"}" inputlog.obj /Feinputlog_test.exe')
for cmd, want in (([OUT / "menu_parts_test.exe", OUT / "skipped.txt", OUT / "none.ini"], "ALL OK"), ([OUT / "inputlog_test.exe"], "inputlog_test ok")):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, timeout=60)
    if r.returncode or want not in r.stdout:
        sys.exit(f"FAILED: {cmd[0].name}\n" + (r.stdout + r.stderr)[-3000:])
    print(f"PASS {cmd[0].name}")
print("ALL PASSED")
