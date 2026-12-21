"""Regression #157059 (feature 4b1802ac, human #156704): FrameMeterScale / FrameMeterX / FrameMeterY are read by the REAL Frame Meter
settings loader (the key loop of framemeter.c FmLoadOwn, copied out at test time, not retyped) through the real Win32
GetPrivateProfileIntA, and every out-of-range value is clamped.
Tools batch B: the keys live in the Frame Meter's own file (Mods\\FrameMeter\\Nioh3FrameMeter.ini [FrameMeter],
frame_meter/fm_settings_calc.h); the meter moves them once from Training's Nioh3Training.ini [Practice], so the shipped Training ini
still carries them at the code defaults (the move's source on a first start). Offline; never opens or touches the game."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
mod = root.parent
fm = (mod / 'framemeter' / 'framemeter.c').read_text(encoding='utf-8')
# FmLoadOwn's key loop: every [FrameMeter] key read through kFmsSpec and clamped by FmsClamp
loop = next(l for l in fm.splitlines() if 'GetPrivateProfileIntA("FrameMeter", kFmsSpec[i].key' in l and 'FmsClamp' in l)
shim = '\n'.join(['static void FmLoadKeys(PstCfg* out, const char* ini) {', '    PstCfg c; FmsDefaults(&c);', loop, '    *out = c;', '}'])
driver = r'''
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include "fm_settings_calc.h"
static PstCfg g_pst;
#include "fm_ini_shim.h"
static void put(const char* ini, const char* k, const char* v) { WritePrivateProfileStringA("FrameMeter", k, v, ini); WritePrivateProfileStringA(NULL, NULL, NULL, ini); }
int main(int argc, char** argv) {
    const char* ini = argv[1]; (void)argc;
    assert(!strcmp(FmsSpecOf(PS_FRAME_SCALE)->key, "FrameMeterScale") && !strcmp(FmsSpecOf(PS_FRAME_X)->key, "FrameMeterX") && !strcmp(FmsSpecOf(PS_FRAME_Y)->key, "FrameMeterY"));
    /* every Frame Meter key is unique (a collision would make two settings share one ini line) */
    for (int i = 0; i < FMS_KEYS; ++i) for (int j = i + 1; j < FMS_KEYS; ++j) assert(strcmp(kFmsSpec[i].key, kFmsSpec[j].key));
    /* the one-time move carries the three keys from Training's [Practice] to the same names in [FrameMeter] */
    for (int k = 0; k < 3; ++k) {
        const char* want = k == 0 ? "FrameMeterScale" : k == 1 ? "FrameMeterX" : "FrameMeterY"; int found = 0;
        for (int i = 0; i < FMS_MOVES; ++i) found |= !strcmp(kFmsMove[i].oldSec, "Practice") && !strcmp(kFmsMove[i].oldKey, want) && !strcmp(kFmsMove[i].newSec, "FrameMeter") && !strcmp(kFmsMove[i].newKey, want);
        assert(found);
    }
    /* 1. keys missing -> code defaults (100 %, automatic X, automatic Y) */
    WritePrivateProfileStringA("FrameMeter", NULL, NULL, ini); WritePrivateProfileStringA(NULL, NULL, NULL, ini);
    FmLoadKeys(&g_pst, ini);
    assert(g_pst.v[PS_FRAME_SCALE] == 100 && g_pst.v[PS_FRAME_X] == -1 && g_pst.v[PS_FRAME_Y] == -1);
    /* 2. in-range values are read as written */
    put(ini, "FrameMeterScale", "130"); put(ini, "FrameMeterX", "25"); put(ini, "FrameMeterY", "40");
    FmLoadKeys(&g_pst, ini);
    assert(g_pst.v[PS_FRAME_SCALE] == 130 && g_pst.v[PS_FRAME_X] == 25 && g_pst.v[PS_FRAME_Y] == 40);
    /* 3. hand-edited values past both ends are clamped at load (the live poll re-runs the same load): scale 50..150, X -1..100, Y -1..90 */
    put(ini, "FrameMeterScale", "999"); put(ini, "FrameMeterX", "300"); put(ini, "FrameMeterY", "95");
    FmLoadKeys(&g_pst, ini);
    assert(g_pst.v[PS_FRAME_SCALE] == 150 && g_pst.v[PS_FRAME_X] == 100 && g_pst.v[PS_FRAME_Y] == 90);
    put(ini, "FrameMeterScale", "10"); put(ini, "FrameMeterX", "-7"); put(ini, "FrameMeterY", "-50");
    FmLoadKeys(&g_pst, ini);
    assert(g_pst.v[PS_FRAME_SCALE] == 50 && g_pst.v[PS_FRAME_X] == -1 && g_pst.v[PS_FRAME_Y] == -1);
    put(ini, "FrameMeterScale", "75"); put(ini, "FrameMeterX", "-1"); put(ini, "FrameMeterY", "-1");
    FmLoadKeys(&g_pst, ini);
    assert(g_pst.v[PS_FRAME_SCALE] == 75 && g_pst.v[PS_FRAME_X] == -1 && g_pst.v[PS_FRAME_Y] == -1);
    printf("frame meter ini: keys unique, moved from [Practice], missing -> 100/-1/-1, read as written, load clamp 50..150 / -1..100 / -1..90 PASS\n");
    return 0;
}
'''
# the poll re-reads through the same loader (FmIniPoll -> FmLoadOwn)
assert 'FmLoadOwn(g_fm_ini, 0);' in fm, 'FmIniPoll re-reads through FmLoadOwn'
# tools batch B: the shipped Training ini no longer carries the Frame Meter's keys (its own Nioh3FrameMeter.ini has them; the move
# takes a player's old [Practice] values once and removes them there)
# (rule 12: this test lives in the Frame Meter's folder and reads no other mod's files; Training's own tests check its shipped ini)
assert 'WritePrivateProfileStringA("Practice", kFmsMove[i].oldKey, 0, old)' in fm, 'the move removes the [Practice] keys from Training\'s ini'

with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    (tmp / 'fm_ini_shim.h').write_text(shim, encoding='utf-8')
    (tmp / 'driver.c').write_text(driver, encoding='utf-8')
    exe = tmp / 'frame_meter_ini_test.exe'
    # -O0 -UNDEBUG: zig -O2 defines NDEBUG and would drop every assert
    r = subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-target', 'x86_64-windows-gnu', '-O0', '-UNDEBUG', '-fms-extensions',
                        '-Wall', '-Wno-unused-function', '-I', str(mod / 'frame_meter'), '-I', str(tmp), str(tmp / 'driver.c'), '-o', str(exe)],
                       text=True, capture_output=True)
    if r.returncode:
        print(r.stdout, r.stderr)
        sys.exit('frame_meter_ini_test: build failed')
    r = subprocess.run([str(exe), str(tmp / 'Nioh3FrameMeter.ini')], text=True, capture_output=True, timeout=60)
    print(r.stdout, end='')
    if r.returncode:
        print(r.stderr)
        sys.exit('frame_meter_ini_test: FAILED')
print('ALL PASSED: frame meter scale/X/Y ini keys read and clamped (shipped defaults 100/-1/-1)')
