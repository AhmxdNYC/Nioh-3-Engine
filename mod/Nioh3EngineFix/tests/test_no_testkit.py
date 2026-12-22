r"""test_no_testkit.py - Engine Fix keeps nothing of the test helpers that live in mod/tools/testkit, and needs none of them.

    py -I tests/test_no_testkit.py

  1. no source of Engine Fix (build.bat, src/, the feature folders it compiles) includes, names or looks up TestKit, its files or
     its settings; its ini, catalog and shipped defaults have none of its keys;
  2. the settings that stayed (KeepRunningUnfocused, SkipBootNotice, ReBarNotice) are still there with their stock values, and
     TestKit's ini tells whoever runs it hands-free to set them: Engine Fix does not guess it from TestKit's keys
     (bootnotice_harness.cpp: SkipBootNotice = -1 is off, whatever else the ini says);
  3. the write part of menustate is only reached through menu_remote_svc.h (menu_remote_svc_test.cpp proves it inert).
Must end ALL PASSED.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tests"))
import menu_src  # noqa: E402  where the menu is
REPO = ROOT.parent.parent
KIT = REPO / "mod" / "tools" / "testkit"
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)


def text(p):
    return p.read_text(encoding="utf-8", errors="replace")


def code(p):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text(p), flags=re.S)


keys = re.findall(r"^(\w+) = ", text(KIT / "Nioh3TestKit.ini"), re.M)
check(len(keys) >= 10 and {"Tour", "VirtualPad", "InputRecord"} <= set(keys), "TestKit's ini keys: %s" % keys)
KEY = re.compile(r'L"(%s)"' % "|".join(keys))  # an ini read; "Tour" is also a log tag in common/n3logtag.h

build = text(ROOT / "build.bat")
compiled = {(ROOT / m.replace("\\", "/")).resolve() for m in re.findall(r"(?<![\w\\])((?:\.\.\\|src\\)[\w\\]+\.(?:cpp|c|h))", build)}
srcs = {p for p in compiled if p.is_file()} | set((ROOT / "src").rglob("*.cpp")) | set((ROOT / "src").rglob("*.h")) | set(menu_src.DIR.glob("*.cpp")) | set(menu_src.DIR.rglob("*.h")) | set((REPO / "mod/input").glob("*.*"))
check(len(srcs) > 100, "only %d sources found" % len(srcs))
for p in sorted(srcs):
    c = code(p)
    rel = p.relative_to(REPO).as_posix()
    check(not re.search(r"testkit", c, re.I), "%s names TestKit" % rel)
    check(not re.search(r'#include\s+"[^"]*\b(vpad|vpad_core|tour|tour_core|inrec_core)\.h"', c), "%s includes a test helper" % rel)
    check(not re.search(r"\b(vpad|tour)::", c), "%s calls a test helper" % rel)
    m = KEY.search(c)
    check(not m, "%s reads %s" % (rel, m and m.group(1)))
check(not re.search(r"\b(vpad|tour)\.(cpp|obj)\b|testkit", build + text(ROOT / "CMakeLists.txt"), re.I), "Engine Fix still builds a test helper")

ini = text(ROOT / "Nioh3EngineFix.ini")
for k in keys:
    check(not re.search(r"^;?\s*%s\s*=" % k, ini, re.M), "Nioh3EngineFix.ini has %s" % k)
for k, v in (("KeepRunningUnfocused", "0"), ("SkipBootNotice", "-1"), ("ReBarNotice", "1")):
    check(re.search(r"^%s = %s\s*$" % (k, v), ini, re.M), "Nioh3EngineFix.ini: %s = %s is gone" % (k, v))
head = text(KIT / "Nioh3TestKit.ini").split("[Debug]\n", 1)[0]
for want in ("[Debug] SkipBootNotice = 1", "[General] ReBarNotice = 0", "[Debug] KeepRunningUnfocused = 1"):
    check(want in head, "Nioh3TestKit.ini no longer says what a hands-free run needs in Nioh3EngineFix.ini: %s" % want)

for p in sorted(srcs):
    if p.name in ("menu_remote_svc.h", "menu.cpp", "menu.h", "present.h", "remote.h"):
        continue
    check(not re.search(r"\b(SetKeyFilter|SetInputVirtual|RemoteHudIds)\b", code(p)), "%s writes to the menu's test part" % p.name)

for f in fails:
    print("FAIL:", f)
print("NO TESTKIT: %d FAILED" % len(fails) if fails else "NO TESTKIT: ALL PASSED (%d sources, %d keys)" % (len(srcs), len(keys)))
sys.exit(bool(fails))
