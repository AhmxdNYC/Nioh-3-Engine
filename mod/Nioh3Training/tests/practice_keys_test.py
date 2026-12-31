"""Training's shortcuts (production FzKeys and BhkKeys) with a stand-in Input tool: F9 / F6 in Practice, F6 held, the boss keys, the menu open."""
import sys as _sys; from pathlib import Path as _P; _sys.path.insert(0, str(_P(__file__).resolve().parent)); from training_source import training_source
import pathlib, subprocess, sys, tempfile
mod = pathlib.Path(__file__).resolve().parents[2]
s = training_source() + ''.join((mod / f).read_text(encoding='utf-8') for f in ('practice/practice_freeze_game.h', 'training/boss_ai/boss_hotkeys_game.h'))


def cut(a, b):
    i = s.index(a)
    return s[i:s.index(b, i)]


code = cut('static void FzKeys(void) {', '// Our stop request, thread-safe') + cut('enum { BHK_REPEAT = 0', '#define BHK_ANYWHERE') + cut('#define BHK_ANYWHERE', 'static LONG g_bhk_req;') + 'static LONG g_bhk_req;\n' \
    + cut('static void BhkKeys(void) {', 'static int BhkFirstSlot(void)')
pump = cut('uint64_t h_pump(', 'return o_pump(')
assert pump.index('FzTick();') > 0 and pump.index('BhkKeys();') < pump.index('PstTick();'), 'both are asked for in every pump tick'
assert cut('static void FzTick(void) {', '}').count('FzKeys();') == 1 and 'GetAsyncKeyState' not in s, 'the Input tool is the only reader'
stubs = r'''
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef int32_t LONG; typedef uint32_t DWORD;
#define N3IN_KEY_DOWN 1u
typedef struct { const char* key; } N3Key;
static const char* g_hit; static uint32_t g_hits = 1; static int g_down, g_asked;
static uint32_t N3KeyPressed(N3Key* k, const char* mod, const char* sec, const char* key) {
    assert(!strcmp(mod, "Training") && !strcmp(sec, !strcmp(key, "FreezeKey") ? "Debug" : "Practice"));
    k->key = key; ++g_asked;
    return g_hit && !strcmp(g_hit, key) ? g_hits : 0;
}
static uint32_t N3KeyState(const N3Key* k) { assert(!strcmp(k->key, "StepKey")); return g_down ? N3IN_KEY_DOWN : 0; }
static DWORD now = 1000; static DWORD GetTickCount(void) { return now; }
static LONG InterlockedExchange(volatile LONG* p, LONG v) { const LONG o = *p; *p = v; return o; }
static LONG InterlockedExchangeAdd(volatile LONG* p, LONG v) { const LONG o = *p; *p += v; return o; }
static LONG InterlockedIncrement(volatile LONG* p) { return ++*p; }
static void FzLog(const char* f, ...) { (void)f; }
static const char* g_why; static int g_said;
static const char* N3InputWhy(void) { const char* w = g_why; g_why = 0; return w; }
static void Log(const char* f, const char* w) { assert(!strcmp(f, "KEYS: %s") && !strcmp(w, "no Input tool")); ++g_said; }
static struct { int queued, open; } g_fz;
static volatile LONG g_fz_hold, g_fz_rq_op, g_fz_rq_steps, g_fz_off, g_pst_live;
static N3Key g_fz_kFreeze, g_fz_kStep;
static int g_menu, g_cfg_cd_all, g_cfg_mlk, g_mlk_open;
static int MlkOurs(void) { return g_mlk_open; }
static int GateMenuOpen(void) { return g_menu; }
'''
checks = r'''
static int Tick(const char* hit) { g_hit = hit; FzKeys(); g_hit = 0; const int n = g_fz_rq_steps; g_fz_rq_steps = 0; now += 16; return n; }
static LONG Boss(const char* hit) { g_hit = hit; g_asked = 0; BhkKeys(); g_hit = 0; const LONG r = g_bhk_req; g_bhk_req = 0; return r; }
int main(void) {
    Tick("FreezeKey"); assert(!g_fz_rq_op && !Tick("StepKey"));                    // not in Practice: gone, not kept
    g_pst_live = 1; assert(!Tick(0) && !g_fz_rq_op);
    Tick("FreezeKey"); assert(g_fz_rq_op == 3); g_fz_rq_op = 0;
    g_fz_hold = 1; Tick("FreezeKey"); assert(g_fz_rq_op == 3); g_fz_rq_op = 0;      // frozen: the same key lets it run again
    assert(Tick("StepKey") == 1); g_hits = 3; assert(Tick("StepKey") == 3); g_hits = 1;  // three quick taps in a slow frame: three frames
    g_down = 1; assert(Tick("StepKey") == 1);
    int n = 0; for (int i = 0; i < 21; ++i) n += Tick(0);
    assert(n == 0);                                                                // 336 ms held: still the one press
    for (int i = 0; i < 50; ++i) n += Tick(0);
    assert(n == 10);                                                               // then every 80 ms
    g_fz.open = 1; for (n = 0; now % 5000 > 100; ) n += Tick(0); assert(n == 0); g_fz.open = 0;  // a step is running
    g_down = 0; Tick(0); g_down = 1; for (n = 0; n == 0 && now % 5000 < 1000; ) n += Tick(0); assert(n == 0);  // down again without a press: nothing
    g_fz_off = 1; Tick("FreezeKey"); assert(!g_fz_rq_op && !Tick("StepKey")); g_fz_off = 0;

    g_pst_live = 0; g_why = "no Input tool"; Tick(0); Tick(0); assert(g_said == 1); g_pst_live = 1;  // outside Practice too, and once

    assert(!Boss("KeyMoveList") && g_asked == BHK_N - 1); g_cfg_mlk = 1;           // off until its switch is on
    for (int k = 0; k < BHK_N; ++k) assert(Boss(kBhkIni[k]) == 1 << k);
    assert(g_asked == BHK_N);
    g_menu = 1; for (int k = 0; k < BHK_N; ++k) assert(!Boss(kBhkIni[k])); assert(!Boss(0));  // typed in the menu
    g_mlk_open = 1; for (int k = 0; k < BHK_N; ++k) assert(Boss(kBhkIni[k]) == (k == BHK_MOVES ? 1 << k : 0)); g_menu = g_mlk_open = 0;  // its own menu: it closes it
    g_pst_live = 0; assert(Boss("KeyMoveList") == 1 << BHK_MOVES); g_cfg_mlk = 0;   // also in the game's own fights
    g_pst_live = 0; for (int k = 0; k < BHK_N; ++k) assert(Boss(kBhkIni[k]) == (k == BHK_NUMBERS || k == BHK_DMGX || k == BHK_FBRESET || k == BHK_STILL ? 1 << k : 0) && g_asked == 4);  // these four with no session too
    g_cfg_cd_all = 1; assert(Boss("PlayerKeyCantDie") == 1 << BHK_CANTDIE && g_asked == 5);
    puts("PASS: practice keys");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    p = pathlib.Path(tmp); src = p / 'test.c'; exe = p / 'test.exe'; src.write_text(stubs + code + checks)
    subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-UNDEBUG', str(src), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
