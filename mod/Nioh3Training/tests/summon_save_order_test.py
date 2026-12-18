"""Regression gate T4 (#186311, rewrite gate #186310): quick setter saves of one [Summon] key run on separate worker threads
in any order; the REAL SummonSaveThread + SummonSave (copied out of training_pipes.h at test time, not retyped) must leave the
NEWEST setter value in Nioh3Training.ini even when the older job's thread runs last. Uses the real Win32
WritePrivateProfileStringA on a temp ini. Offline; never opens or touches the game."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
src = (root / '../training/training_pipes.h').read_text(encoding='utf-8')


def block(start_marker):
    start = src.index(start_marker)
    depth, i = 0, src.index('{', start)
    while True:
        depth += {'{': 1, '}': -1}.get(src[i], 0)
        i += 1
        if depth == 0:
            return src[start:i]


# job struct + lock/sequence globals: every line from the typedef up to the thread function
head = src[src.index('typedef struct { const char* key[3]; int val[3]; int n;'):src.index('static DWORD WINAPI SummonSaveThread')]
shim = '\n'.join([head, block('static DWORD WINAPI SummonSaveThread'), block('static void SummonSave(int n,')])

driver = r'''
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
static char g_ini[MAX_PATH];
static void TrIniPath(char* out) { strcpy(out, g_ini); }
#include "summon_save_shim.h"
static SummonSaveJob* job(const char* k, int v) {   /* what SummonSave builds, without starting its thread */
    SummonSaveJob* j = (SummonSaveJob*)malloc(sizeof *j);
    *j = (SummonSaveJob){{k, 0, 0}, {v, 0, 0}, 1, InterlockedIncrement(&g_ssSeq)};
    return j;
}
static int get(const char* k) { return GetPrivateProfileIntA("Summon", k, -999, g_ini); }
int main(int argc, char** argv) {
    (void)argc; strcpy(g_ini, argv[1]);
    /* 1. two quick saves of one key: the OLDER job's thread runs last -> the newer value must stay */
    SummonSaveJob* a = job("SummonPassiveMs", 100); SummonSaveJob* b = job("SummonPassiveMs", 200);
    SummonSaveThread(b); SummonSaveThread(a);
    assert(get("SummonPassiveMs") == 200);
    /* 2. in-order runs still write each value */
    SummonSaveThread(job("SummonPassiveMs", 300)); assert(get("SummonPassiveMs") == 300);
    /* 3. a stale job for one key does not block a different key in the same job */
    SummonSaveJob* old = (SummonSaveJob*)malloc(sizeof *old);
    *old = (SummonSaveJob){{"SummonPassiveMs", "KiBreakNoFinisher", 0}, {1, 7, 0}, 2, InterlockedIncrement(&g_ssSeq)};
    SummonSaveThread(job("SummonPassiveMs", 400)); SummonSaveThread(old);
    assert(get("SummonPassiveMs") == 400 && get("KiBreakNoFinisher") == 7);
    /* 4. the real SummonSave path (own threads) under a burst: the last call's value wins */
    for (int i = 1; i <= 200; ++i) SummonSave(1, "PlayerCantDie", i, 0, 0, 0, 0);
    Sleep(1500); AcquireSRWLockExclusive(&g_ssLock); ReleaseSRWLockExclusive(&g_ssLock);
    assert(get("PlayerCantDie") == 200);
    printf("summon save order: newest call wins (reversed threads, mixed keys, 200-call burst) PASS\n");
    return 0;
}
'''

with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    (tmp / 'summon_save_shim.h').write_text(shim, encoding='utf-8')
    (tmp / 'driver.c').write_text(driver, encoding='utf-8')
    exe = tmp / 'summon_save_order_test.exe'
    # -O0 -UNDEBUG: zig -O2 defines NDEBUG and would drop every assert
    r = subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-target', 'x86_64-windows-gnu', '-O0', '-UNDEBUG', '-fms-extensions',
                        '-Wall', '-Wno-unused-function', '-I', str(tmp), str(tmp / 'driver.c'), '-o', str(exe)],
                       text=True, capture_output=True)
    if r.returncode:
        print(r.stdout, r.stderr)
        sys.exit('summon_save_order_test: build failed')
    r = subprocess.run([str(exe), str(tmp / 'Nioh3Training.ini')], text=True, capture_output=True, timeout=60)
    print(r.stdout, end='')
    if r.returncode:
        print(r.stderr)
        sys.exit('summon_save_order_test: FAILED')
print('ALL PASSED: [Summon] quick saves keep the newest value (gate T4)')
