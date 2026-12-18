"""Regression #157059 (feature 4b1802ac, human #156704): FrameMeterScale / FrameMeterX / FrameMeterY are read from
Nioh3Training.ini [Practice] by the REAL PstKey + PstLoadIni + PstIniPoll code (copied out of practice_stats_game.h at
test time, not retyped) through the real Win32 GetPrivateProfileIntA, and every out-of-range value is clamped.
Also: the shipped ini carries the three keys at the code defaults. Offline; never opens or touches the game."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
game = (root / '../practice/practice_stats_game.h').read_text(encoding='utf-8')

def func(sig):
    start = game.index(sig)
    depth, i = 0, game.index('{', start)
    while True:
        depth += {'{': 1, '}': -1}.get(game[i], 0)
        i += 1
        if depth == 0:
            return game[start:i]

poll = func('static void PstIniPoll(void) {')
# PstIniPoll's reload loop is the line that re-reads every key; keep only that loop (the rest needs the game's ini path / timers)
reload = next(l for l in poll.splitlines() if 'GetPrivateProfileIntA' in l and 'PstClamp' in l)
shim = '\n'.join([
    func('static const char* const kPstKey[PS_N] = {') + ';',  # rewrite M7: PstKey indexes this table
    func('static const char* PstKey(int what) {'),
    func('static void PstLoadIni(const char* ini) {'),
    'static void PstReloadFromIni(const char* ini) {', reload, '}',
])
driver = r'''
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <assert.h>
#include "practice_stats.h"
static PstCfg g_pst;
static int g_logs;
static void Log(const char* f, ...) { (void)f; ++g_logs; }
#include "pst_ini_shim.h"
static void put(const char* ini, const char* k, const char* v) { WritePrivateProfileStringA("Practice", k, v, ini); }
int main(int argc, char** argv) {
    const char* ini = argv[1]; (void)argc;
    assert(!strcmp(PstKey(PS_FRAME_SCALE), "FrameMeterScale") && !strcmp(PstKey(PS_FRAME_X), "FrameMeterX") && !strcmp(PstKey(PS_FRAME_Y), "FrameMeterY"));
    /* every PracticeStat key is unique (a collision would make two settings share one ini line) */
    for (int i = 0; i < PS_N; ++i) for (int j = i + 1; j < PS_N; ++j) assert(strcmp(PstKey(i), PstKey(j)));
    /* 1. keys missing -> code defaults (100 %, automatic X, automatic Y) */
    WritePrivateProfileStringA("Practice", NULL, NULL, ini); WritePrivateProfileStringA(NULL, NULL, NULL, ini);
    PstLoadIni(ini);
    assert(g_pst.v[PS_FRAME_SCALE] == 100 && g_pst.v[PS_FRAME_X] == -1 && g_pst.v[PS_FRAME_Y] == -1);
    /* 2. in-range values are read as written */
    put(ini, "FrameMeterScale", "130"); put(ini, "FrameMeterX", "25"); put(ini, "FrameMeterY", "40"); WritePrivateProfileStringA(NULL, NULL, NULL, ini);
    PstLoadIni(ini);
    assert(g_pst.v[PS_FRAME_SCALE] == 130 && g_pst.v[PS_FRAME_X] == 25 && g_pst.v[PS_FRAME_Y] == 40);
    /* 3. hand-edited values past both ends are clamped at load: scale 50..150, X -1..100, Y -1..90 */
    put(ini, "FrameMeterScale", "999"); put(ini, "FrameMeterX", "300"); put(ini, "FrameMeterY", "95"); WritePrivateProfileStringA(NULL, NULL, NULL, ini);
    PstLoadIni(ini);
    assert(g_pst.v[PS_FRAME_SCALE] == 150 && g_pst.v[PS_FRAME_X] == 100 && g_pst.v[PS_FRAME_Y] == 90);
    put(ini, "FrameMeterScale", "10"); put(ini, "FrameMeterX", "-7"); put(ini, "FrameMeterY", "-50"); WritePrivateProfileStringA(NULL, NULL, NULL, ini);
    PstLoadIni(ini);
    assert(g_pst.v[PS_FRAME_SCALE] == 50 && g_pst.v[PS_FRAME_X] == -1 && g_pst.v[PS_FRAME_Y] == -1);
    /* 4. the live reload path (ini edited on disk while the game runs) reads and clamps the same keys */
    put(ini, "FrameMeterScale", "0"); put(ini, "FrameMeterX", "101"); put(ini, "FrameMeterY", "91"); WritePrivateProfileStringA(NULL, NULL, NULL, ini);
    PstReloadFromIni(ini);
    assert(g_pst.v[PS_FRAME_SCALE] == 50 && g_pst.v[PS_FRAME_X] == 100 && g_pst.v[PS_FRAME_Y] == 90);
    put(ini, "FrameMeterScale", "75"); put(ini, "FrameMeterX", "-1"); put(ini, "FrameMeterY", "-1"); WritePrivateProfileStringA(NULL, NULL, NULL, ini);
    PstReloadFromIni(ini);
    assert(g_pst.v[PS_FRAME_SCALE] == 75 && g_pst.v[PS_FRAME_X] == -1 && g_pst.v[PS_FRAME_Y] == -1);
    printf("frame meter ini: keys unique, missing -> 100/-1/-1, read as written, load + live reload clamp 50..150 / -1..100 / -1..90 PASS\n");
    return 0;
}
'''
shipped = (root / 'Nioh3Training.ini').read_text(encoding='utf-8').replace('\r\n', '\n')
practice = shipped.split('\n[Practice]\n', 1)[1].split('\n[', 1)[0]
for key, want in (('FrameMeterScale', '100'), ('FrameMeterX', '-1'), ('FrameMeterY', '-1')):
    m = re.search(r'^' + key + r'\s*=\s*(-?\d+)\s*$', practice, re.M)
    assert m and m.group(1) == want, ('shipped [Practice] default', key, m and m.group(1))

with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    (tmp / 'pst_ini_shim.h').write_text(shim, encoding='utf-8')
    (tmp / 'driver.c').write_text(driver, encoding='utf-8')
    exe = tmp / 'frame_meter_ini_test.exe'
    # -O0 -UNDEBUG: zig -O2 defines NDEBUG and would drop every assert
    r = subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-target', 'x86_64-windows-gnu', '-O0', '-UNDEBUG', '-fms-extensions',
                        '-Wall', '-Wno-unused-function', '-I', str(root / '..' / 'practice'), '-I', str(tmp), str(tmp / 'driver.c'), '-o', str(exe)],
                       text=True, capture_output=True)
    if r.returncode:
        print(r.stdout, r.stderr)
        sys.exit('frame_meter_ini_test: build failed')
    r = subprocess.run([str(exe), str(tmp / 'Nioh3Training.ini')], text=True, capture_output=True, timeout=60)
    print(r.stdout, end='')
    if r.returncode:
        print(r.stderr)
        sys.exit('frame_meter_ini_test: FAILED')
print('ALL PASSED: frame meter scale/X/Y ini keys read and clamped (shipped defaults 100/-1/-1)')
