"""GH #184/#186/#180 crash (BR strnlen inside snprintf, read 0x3a657669 = 'ive:'): PstLabel() sent every id >= PS_KEY_STARTUP
to the 9-entry key table, so PS_SOUL_DMG (36) read k[12] and the Player stats page crashed while drawing its rows.
This compiles the real PstLabel() from training/menu/practice_stats_menu.h with the real PS_ enum from Nioh3Training/src/practice/practice_stats.h
and checks every id 0..PS_N-1: the label is readable (SEH guarded), ends in ':', is unique, and the key ids still get their
key labels. Also checks PstChange() routes only real key ids to the generic '<label> <value>. Saved.' message. No game.
Needs MSVC (tools/msvc/setup_x64.bat or a VS install)."""
from pathlib import Path
import os
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
repo = root.parents[1]
menu = (root / ".." / "training" / "menu" / "practice_stats_menu.h").read_text(encoding="utf-8", errors="replace")  # F-tr: Training's tab owns these rows now
enum_h = repo / "mod" / "Nioh3Training" / ".." / "practice" / "practice_stats.h"

i = menu.index("const char* PstLabel(int what) {")
j, depth = menu.index("{", i), 0
for k in range(j, len(menu)):
    depth += menu[k] == "{"
    depth -= menu[k] == "}"
    if depth == 0:
        fn = menu[i:k + 1]
        break

harness = r'''
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "%s"
%s
static int Readable(const char* s, size_t* len) {
    __try { *len = strlen(s); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
int main() {
    int fails = 0; const char* seen[PS_N] = {};
    for (int id = 0; id < PS_N; ++id) {
        const char* s = PstLabel(id); size_t n = 0;
        if (!s || !Readable(s, &n) || n < 2 || n > 64 || s[n - 1] != ':') { printf("FAIL id %%d: bad label pointer %%p\n", id, (const void*)s); ++fails; continue; }
        const bool noRow = id == PS_FRAME_LEGEND || id == PS_FRAME_READOUT || id == PS_FRAME_KI || id == PS_KI_WINDOW;  // no menu row of their own
        if (!noRow) for (int o = 0; o < id; ++o) if (seen[o] && !strcmp(seen[o], s)) { printf("FAIL id %%d: label '%%s' also used by id %%d\n", id, s, o); ++fails; }
        seen[id] = noRow ? nullptr : s;
    }
    if (seen[PS_SOUL_DMG] && strcmp(seen[PS_SOUL_DMG], "Soul core damage:")) { printf("FAIL soul core damage label '%%s'\n", seen[PS_SOUL_DMG]); ++fails; }
    if (seen[PS_KEY_STARTUP] && strcmp(seen[PS_KEY_STARTUP], "Key: Startup:")) { printf("FAIL key startup label\n"); ++fails; }
    if (seen[PS_KEY_IFR] && strcmp(seen[PS_KEY_IFR], "Key: I-frames:")) { printf("FAIL key i-frames label\n"); ++fails; }
    printf("%%s: %%d ids, %%d fails\n", fails ? "FAIL" : "PASS", PS_N, fails);
    return fails ? 1 : 0;
}
''' % (str(enum_h).replace("\\", "/"), fn)

fails = []
# PstChange: the generic message must not catch ids past the key table (it hid the Soul core damage message).
m = re.search(r"else if \(([^\n]*?)\) snprintf\(g_msg, sizeof g_msg, \"%s %s\. Saved\.\", PstLabel\(what\), t\);", menu)
if not m:
    fails.append("PstChange generic '<label> <value>. Saved.' branch not found")
elif re.search(r"what >= PS_KEY_STARTUP(?! && what <= PS_KEY_IFR)", m.group(1)):
    fails.append("PstChange routes every id >= PS_KEY_STARTUP to the generic message (unbounded): %s" % m.group(1))

msvc = repo / "tools" / "msvc" / "setup_x64.bat"
if not msvc.exists():
    msvc = Path(r"tools\msvc\setup_x64.bat")
with tempfile.TemporaryDirectory() as d:
    c = Path(d) / "pst_label.cpp"
    c.write_text(harness, encoding="utf-8")
    setup = 'call "%s" >nul && ' % msvc if msvc.exists() else ""
    cmd = '%scl /nologo /EHa /Od /std:c++17 /Fe:"%s" "%s"' % (setup, Path(d) / "pst_label.exe", c)
    bat = Path(d) / "b.cmd"
    bat.write_text("@echo off" + chr(10) + cmd + chr(10), encoding="utf-8")
    r = subprocess.run(["cmd", "/c", str(bat)], cwd=d, capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-2000:], r.stderr[-2000:])
        print("FAIL: harness did not compile")
        sys.exit(2)
    r = subprocess.run([str(Path(d) / "pst_label.exe")], capture_output=True, text=True)
    print(r.stdout.strip())
    if r.returncode:
        fails.append("PstLabel harness failed")

for f in fails:
    print("FAIL:", f)
print("pst_label_offline:", "FAIL" if fails else "PASS")
sys.exit(1 if fails else 0)
