"""Human #122020: in a Practice arena session the arena world's own characters near the boss spot are AI-held (they killed the Training
dummy in the Dojo) and released when the session ends; a load drops the list without touching freed actors. Runs the production ByTick /
ByRelease source against a fake actor table."""
import sys as _sys; from pathlib import Path as _P; _sys.path.insert(0, str(_P(__file__).resolve().parent)); from training_source import training_source
from pathlib import Path
import subprocess, sys, tempfile
s = training_source()
a = s.index('enum { BY_MAX = 64 };'); b = s.index('static void BhTick(void) {', a)
prod = s[a:b]
pre = r'''
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>
typedef unsigned long DWORD;
#define Log(...) ((void)0)
static DWORD tick = 1000; static DWORD GetTickCount(void) { return tick; }
static struct { int active, arena, practice; float bp[3]; } g_tr;
static int g_watch; static uint32_t g_watch_id; static struct { int active; uint32_t id; } g_bm;
static uint8_t gs[3]; static const uint8_t* GameState(void) { return gs; }
static float act[5][8]; static int inTable[5] = {1,1,1,1,1}; static uint64_t B;
static uint64_t Grva(uint64_t r) { return r; }
static int offs, ons; static uint64_t lastOn;
static int Actors(uint64_t* o, int m) { int n = 0; for (int i = 0; i < 5 && n < m; ++i) if (inTable[i]) o[n++] = (uint64_t)act[i]; return n; }
static uint64_t PlayerChar(void) { return (uint64_t)act[0]; }
static int InSp(uint64_t a) { return a == (uint64_t)act[1]; }
#define __try if (1)
#define __except(x) else if (0)
#define EXCEPTION_EXECUTE_HANDLER 1
static int hides, shows; static int Rd64(uint64_t a, uint64_t* o) { *o = a; return 1; }
static int dels; static uint64_t lastDel; static void Del(uint64_t a) { lastDel = a; ++dels; }
static void FadeTo(uint64_t c, float t, float f) { (void)c; (void)f; if (t == 0.0f) ++hides; else ++shows; }
'''
main = r'''
static void Off(uint64_t a) { (void)a; ++offs; }
static void On(uint64_t a) { lastOn = a; ++ons; }
int main(void) {
    // positions at +0x110 = float index 0x110/4 = 68 -> use a separate layout: actor memory big enough
    return 0;
}
'''
# Build a real fake: actors are byte buffers; the AI calls go through B + Grva(rva) -> map rva to functions.
pre = pre.replace('static float act[5][8];', 'static unsigned char act[5][0x200];')
# b779a3eef: game calls go through GrFn(rva) (any-build safety); the delete is common/boss_spawn.h ActorDelete
prod2 = prod.replace('ActorDelete(a)', 'Del(a)').replace('((void (*)(uint64_t, float, float))GrFn(0x2BC5DC))', 'FadeTo').replace('((void (*)(uint64_t))GrFn(0x66982C))', 'AiOn').replace('((void (*)(uint64_t))GrFn(0x668D74))', 'AiOff')
assert 'GrFn' not in prod2 and 'Del(a)' in prod2
assert 'AiOn' in prod2 and 'AiOff' in prod2 and 'FadeTo' in prod2
main = r'''
static void SetPos(int i, float x, float z) { float p[4] = {x, 0, z, 0}; memcpy(act[i] + 0x110, p, sizeof p); }
int main(void) {
    g_cfg_by_remove = 0;  // hold mode first
    g_tr.bp[0] = 1000; g_tr.bp[2] = 1000;
    SetPos(0, 1000, 1100); SetPos(1, 1000, 1000); SetPos(2, 1500, 1000); SetPos(3, 1000, 4900); SetPos(4, 9000, 9000);  // player, our boss, near, near edge, far
    ByTick(); assert(offs == 0 && !g_by.on);  // no session
    g_tr.active = 1; g_tr.arena = 1; g_tr.practice = 0; ByTick(); assert(offs == 0);  // real Boss Match arena: untouched
    g_tr.practice = 1; ByTick(); assert(g_by.n == 2 && offs == 2 && hides == 2);  // hidden once each (#122041); only the two bystanders in range, never the player or our boss
    ByTick(); assert(offs == 2);  // re-apply once per second
    tick += 1000; ByTick(); assert(offs == 4 && g_by.n == 2);
    g_tr.active = 0; inTable[3] = 0; ByTick(); assert(ons == 1 && shows == 1 && hides == 2 && lastOn == (uint64_t)act[2] && g_by.n == 0 && !g_by.on);  // release only actors still in the table
    g_tr.active = 1; tick += 1000; ByTick(); assert(g_by.n == 1);
    gs[2] = 1; ons = 0; ByTick(); assert(ons == 0 && g_by.n == 0);  // load: list dropped, no call on freed actors
    gs[2] = 0; g_cfg_by_hide = 0; hides = 0; tick += 1000; ByTick(); assert(g_by.n == 1 && hides == 0); g_tr.active = 0; ByTick(); g_tr.active = 1; g_cfg_by_hide = 1;  // PracticeBystanderHide 0 = AI hold only
    gs[2] = 0; g_cfg_by_radius = 0; offs = 0; ByTick(); assert(offs == 0);  // radius 0 = off
    // human #122065 remove mode: each in-range bystander deleted once, never the player or our boss, nothing held
    g_cfg_by_radius = 4000; g_cfg_by_remove = 1; g_tr.active = 1; offs = 0; inTable[3] = 1; tick += 1000; ByTick(); assert(dels == 2 && g_by.n == 0 && offs == 0 && g_by_removed == 2);
    assert(lastDel != (uint64_t)act[0] && lastDel != (uint64_t)act[1]);
    tick += 1000; ByTick(); assert(dels == 2);  // still in the table a second later: not deleted twice
    gs[2] = 1; ByTick(); gs[2] = 0; tick += 1000; ByTick(); assert(dels == 4);  // after a load the list is fresh
    // our own boss before anything listed it (2026-12-23): named by the spawn being watched or by the boss mode
    *(uint32_t*)(act[2] + 4) = 0x900; *(uint32_t*)(act[3] + 4) = 0x901; g_watch = 1; g_watch_id = 0x900; g_bm.active = 1; g_bm.id = 0x901;
    gs[2] = 1; ByTick(); gs[2] = 0; dels = 0; tick += 1000; ByTick(); assert(dels == 0);
    g_watch = 0; g_bm.active = 0; tick += 1000; ByTick(); assert(dels == 2);
    puts("PASS practice-bystander: Practice arena holds nearby world actors, releases on session end, drops on load, Boss Match untouched");
    return 0;
}
'''
code = pre + 'static int ao, an; static void AiOff(uint64_t a){ (void)a; ++offs; } static void AiOn(uint64_t a){ lastOn = a; ++ons; }\n' + prod2 + main
with tempfile.TemporaryDirectory() as d:
    p = Path(d); (p / 'by.c').write_text(code)
    subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-O0', '-UNDEBUG', str(p / 'by.c'), '-o', str(p / 'by.exe')], check=True)
    subprocess.run([str(p / 'by.exe')], check=True)
