"""Engine Fix runs without the menu: what it asks the menu while the game runs goes through Core's services. No game needed.

1. The objects of diag_feed.cpp and holdkeygap.cpp need no symbol of the menu, the overlay or the input ring (they link without them).
2. dllmain.cpp calls none of the menu's and the overlay's run-time functions by name.
3. menu_calls_test.cpp: the menu's services missing, too old, late and there, and found by the real menulink::Start() alone.
4. The worker in dllmain.cpp calls that Start() before the first module it starts."""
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
OUT = EF / "build" / "menucalls"
OUT.mkdir(parents=True, exist_ok=True)
FLAGS = "/nologo /MT /EHsc /std:c++17 /W4 /WX /permissive- /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS"


def run(cmd):
    r = subprocess.run('cmd /d /s /c "' + msvc_prefix() + cmd + '"', cwd=OUT, capture_output=True, text=True, errors="replace")
    if r.returncode:
        sys.exit("FAILED: " + cmd[:120] + "\n" + (r.stdout + r.stderr)[-5000:])
    return r.stdout


for src in (EF / "src" / "diag_feed.cpp", MOD / "common" / "reports_client.cpp", MOD / "perf" / "framewaits.cpp", MOD / "input" / "holdkeygap.cpp"):
    run(f'cl {FLAGS} /O2 /DNDEBUG /c "{src}" /Fo{src.stem}.obj')
    symbols = run(f"dumpbin /nologo /symbols {src.stem}.obj")
    undefined = re.findall(r"\bUNDEF\b.*?\|\s*(\S+)", symbols)
    if not undefined:
        sys.exit(f"FAILED: {src.name}: no external symbol found at all, so nothing was checked")
    bad = [s for s in undefined if re.search(r"@(menu|osd|inputlog|sonypad|updatecheck)@@", s)]
    if bad:
        sys.exit(f"FAILED: {src.name} links the menu side directly: {bad}. Ask through common/menu_link.h")
    print(f"PASS {src.name}: {len(undefined)} external symbols, none of the menu side")

code = re.sub(r"//[^\n]*", "", (EF / "src" / "dllmain.cpp").read_text(encoding="utf-8"))
bad = re.findall(r"\bmenu::(?:IsOpen|SwallowMessage|Report\w+|CoverTipAllowed|Remote\w*|GamePauseReason|GameMenuRepeatGate|LastRightStick|ConnectedPads|"
                 r"SetKeyFilter|SetInputVirtual)\b|\bosd::(?:ShowNotice|NoticeDone|InputHistCacheStats)\b|\binputlog::\w+|\b(?:vpad|tour)::\w+", code)
if bad:
    sys.exit(f"FAILED: dllmain.cpp calls the menu side directly: {sorted(set(bad))}. Ask through common/menu_link.h")
print("PASS dllmain.cpp: no run-time call into the menu side")
worker = code[re.search(r"^\w[\w:]* Worker\(\) \{", code, re.M).start():]
start, first = worker.find("menulink::Start(&Log);"), worker.find("efearly::Start(")
if first < 0 or not 0 <= start < first:
    sys.exit("FAILED: dllmain.cpp: the worker does not call menulink::Start before efearly::Start: nothing would find the menu's services")
print("PASS dllmain.cpp: the worker looks for the menu's services before it starts anything that asks them")

(OUT / "core").mkdir(exist_ok=True)
run(f'cl {FLAGS} /O2 /LD "{MOD / "tools" / "menu" / "tests" / "fake_core.cpp"}" /Fefakecore.dll')
(OUT / "core" / "Core.dll").write_bytes((OUT / "fakecore.dll").read_bytes())
run(f'cl {FLAGS} /O2 {menu_src.CL} "{T / "menu_calls_test.cpp"}" "{menu_src.DIR / "inputlog.cpp"}" /Femenu_calls_test.exe user32.lib')
r = subprocess.run([str(OUT / "menu_calls_test.exe")], capture_output=True, text=True, timeout=60, cwd=OUT)
print(r.stdout.strip(), r.stderr.strip())
sys.exit(r.returncode)
