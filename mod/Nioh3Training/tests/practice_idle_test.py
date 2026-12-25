"""A Practice boss is ours from its first frame and stays idle until the player says otherwise (2026-12-23, 'Train in arena: Minamoto no Yoritomo', three
times): Practice removes a character near the arena, that one leaves only in the next frame, and the game builds the boss at the very same address. The
production snapshot / WatchTick, the boss mode's give-up and the infinite health rule run here on fake actors, for every way a boss gets there."""
import sys as _sys; from pathlib import Path as _P; _sys.path.insert(0, str(_P(__file__).resolve().parent)); from training_source import training_source
from pathlib import Path
import subprocess, sys, tempfile
mod = Path(__file__).resolve().parents[2]
s = training_source()
def cut(a, b):
    i = s.index(a); return s[i:s.index(b, i)]
def body(sig):
    a = s.index(sig + ' {'); i = s.index('{', a) + 1; d = 1
    while d: d += (s[i] == '{') - (s[i] == '}'); i += 1
    return s[a:i] + '\n'
snap = cut('typedef struct { uint64_t a; uint32_t h0, h1; } SnapActor;', 'static int InSp(uint64_t a)')
watch = body('static int WatchNew(uint64_t a)') + body('static __attribute__((noinline)) void WatchTick(void)').replace('GrFn(0x1C272F0)', 'Side').replace('GrFn(0x669510)', 'Side')
bm = cut('    if (g_bm.v0 < 0) { if (v >= 0)', '    {   // #6185 [Summon] DeathBlowRequired')
slot = body('static void BvKeepChoice(int slot, int on)') + body('static void SlotNew(int s)')
idle = body('static int SlotIdleDefault(void)')
pre = r'''
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "BV"
#include "SLOT_HOLD"
#define N3T_SLOTS 4
#define MAXSP 8
static DWORD tick = 1000;
#define GetTickCount() tick
static char last[8][300]; static int nlast;
static void Log(const char* f, ...) { va_list a; va_start(a, f); vsnprintf(last[nlast++ & 7], 300, f, a); va_end(a); }
static _Alignas(16) unsigned char act[4][0xAC00]; static int inTable[4];
static int Actors(uint64_t* o, int m) { int n = 0; for (int i = 0; i < 4 && n < m; ++i) if (inTable[i]) o[n++] = (uint64_t)act[i]; return n; }
static uint64_t PlayerChar(void) { return (uint64_t)act[0]; }
static uint64_t ActorByHandle(uint32_t h) { for (int i = 0; i < 4; ++i) if (inTable[i] && *(uint32_t*)(act[i] + 4) == h) return (uint64_t)act[i]; return 0; }
static int ActorInTable(uint64_t a) { for (int i = 0; i < 4; ++i) if (inTable[i] && a == (uint64_t)act[i]) return 1; return 0; }
static int Rd64(uint64_t a, uint64_t* o) { *o = *(uint64_t*)a; return *o != 0; }
#undef __try
#undef __except
#define __try if (1)
#define __except(x) else if (0)
static struct { int active, practice; } g_tr; static int match;
static int TrMatchHeld(void) { return match; } static int TrActive(void) { return g_tr.active; }
static struct { int active, await, v0; uint32_t id; uint64_t actor; DWORD t0; } g_bm;
static uint64_t g_sp_actor[MAXSP], g_newActor, g_slot_act[N3T_SLOTS]; static uint32_t g_sp_handle[MAXSP], g_sp_chr[MAXSP], g_slot_chr[N3T_SLOTS], g_slot_native[N3T_SLOTS], g_newH, g_newSeq, g_watch_chr, g_dump_owner;
static int g_nsp, g_watch_slot = -1, g_watch_session, g_slot_ih[N3T_SLOTS], g_slot_sp_ok[N3T_SLOTS], g_cfg_sum_passive = 3000, g_cfg_start_idle = 1, g_cfg_sidefix = 1, g_cfg_aware, g_cfg_aware_ms, g_dump_pending;
static float g_slot_sp[N3T_SLOTS][4]; static volatile LONG g_slot_fight[N3T_SLOTS], g_slot_rehold[N3T_SLOTS], g_slot_aggro[N3T_SLOTS];
static struct { uint64_t a; DWORD t0, tRe; int ms, phase, nOff, sess, chase; } g_sph[N3T_SLOTS];
static struct { uint64_t a; DWORD t0, last; float minD; } g_mon; static struct { uint64_t a; DWORD t; int n; } g_aw;
static BvCfg g_bv[N3T_SLOTS]; static struct { int live; } g_bv_live[N3T_SLOTS];
static int g_cfg_dummy_inf = 1, g_cfg_boss_inf = 1, saved = -1;
#define SUMMON_SAVE1(k, v) (assert(!strcmp(k, "BossInfiniteHealth")), saved = (v))
static int InSp(uint64_t a) { for (int i = 0; i < g_nsp; ++i) if (g_sp_actor[i] == a) return 1; return 0; }
static int SpCompact(void) { return g_nsp; } static int SlotAlive(int s) { return s >= 0 && s < N3T_SLOTS && ActorInTable(g_slot_act[s]); }
static int SlotFree(void) { for (int s = 0; s < N3T_SLOTS; ++s) if (!SlotAlive(s)) return s; return -1; }
static void HgNew(int s) { (void)s; } static int EaCfgAggro(void) { return 0; } static void BvInit(void) { }
static void FallbackTracked(uint32_t h, uint32_t c) { (void)h; (void)c; } static void MvRepFresh(uint32_t c) { (void)c; }
static int TrIsDlc2(void) { return 0; } static int ActorTeam(uint64_t a) { (void)a; return 1; } static void DumpWords(const char* t, uint64_t a, uint32_t o, int n) { (void)t; (void)a; (void)o; (void)n; }
static void Side(uint64_t a, ...) { (void)a; }
'''.replace('BV', (mod / 'boss_vitals/boss_vitals.h').as_posix()).replace('SLOT_HOLD', (mod / 'training/slot_hold.h').as_posix())
main = r'''
static void BmGiveUp(int v) { const DWORD now = tick; ''' + bm.replace('} return; }', '} return; }', 1) + r'''}
static void Put(int i, uint32_t chr, uint32_t h) { *(uint32_t*)act[i] = chr << 4 | 1; *(uint32_t*)(act[i] + 4) = h; inTable[i] = 1; }
static void Fresh(int active, int practice, int m) {
    memset(act, 0, sizeof act); memset(inTable, 0, sizeof inTable); memset(g_slot_act, 0, sizeof g_slot_act); memset(g_sph, 0, sizeof g_sph); memset(g_bv, 0, sizeof g_bv);
    memset(g_slot_ih, 0, sizeof g_slot_ih); g_nsp = g_watch = 0; g_watch_slot = -1; saved = -1; g_cfg_boss_inf = g_cfg_start_idle = 1;
    for (int i = 0; i < N3T_SLOTS; ++i) g_slot_native[i] = 0, g_slot_fight[i] = 0;
    g_tr.active = active; g_tr.practice = practice; match = m; Put(0, 1, 0x100);
}
static void Spawn(uint32_t chr, uint32_t h, int slot, int session) { g_watch = 1; g_watch_id = h; g_watch_chr = chr; g_watch_slot = slot; g_watch_session = session; g_watch_t0 = tick; }
int main(void) {
    // the log: a character at the boss's spot is still in the table when the snapshot is taken, then it leaves and the boss gets its address
    for (int round = 0; round < 3; ++round) {
        Fresh(1, 1, 0); Put(2, 4711, 0x55); SnapTake(); Spawn(16102, 0x900 + round, -1, 1);
        inTable[2] = 0; tick += 16; WatchTick(); assert(g_watch && !g_nsp);
        Put(2, 16102, 0x900 + round); tick += 16; WatchTick();
        assert(!g_watch && g_nsp == 1 && g_newActor == (uint64_t)act[2]);          // recognised: bar and boss mode take g_newActor
        assert(g_slot_act[0] == (uint64_t)act[2] && g_slot_chr[0] == 16102 && g_slot_ih[0] == 1);  // its card, with the Idle hold's controls
        assert(g_bv[0].infHp && g_bv[0].infKi);
    }
    // the old one still there under the same handle (a round reset that did not remove it): not at once, but before anybody gives up
    Fresh(1, 1, 0); Put(2, 16102, 0x900); SnapTake(); Spawn(16102, 0x900, -1, 1);
    tick += 500; WatchTick(); assert(!g_nsp); tick += 600; WatchTick(); assert(g_nsp == 1 && g_slot_act[0] == (uint64_t)act[2]);
    // another character under that handle, or the player: never
    Fresh(1, 1, 0); Put(2, 4711, 0x900); SnapTake(); Spawn(16102, 0x900, -1, 1); tick += 1500; WatchTick(); assert(!g_nsp); tick += 2000; WatchTick(); assert(!g_nsp && !g_watch);
    Fresh(1, 1, 0); SnapTake(); Spawn(1, 0x100, -1, 1); tick += 1500; WatchTick(); assert(!g_nsp);
    // boss mode's 8 s: a boss that stands there keeps its fight, a missing one does not
    Fresh(1, 1, 0); Put(2, 16102, 0x900); g_bm.active = g_bm.await = 1; g_bm.v0 = -1; g_bm.id = 0x900; g_bm.t0 = tick; tick += 8001;
    BmGiveUp(-1); assert(g_bm.active && !g_bm.await && g_bm.actor == (uint64_t)act[2]);
    g_bm.await = 1; inTable[2] = 0; BmGiveUp(-1); assert(!g_bm.active);
    // every way a boss gets there: idle, infinite health; not in a Boss Match (its own mission or Fight now) and not in a Boss Rush
    const struct { int active, practice, match, slot, session, dummy; } way[] = {
        {1, 1, 0, -1, 1, 1},   // Train in a boss arena, Train here, and each round after a death
        {1, 1, 0, 0, 0, 1},    // Boss A / Boss B during a session
        {0, 0, 0, 0, 0, 1},    // Summon a boss here / a regular enemy without a session, also the pick that waited
        {1, 0, 0, 0, 0, 0},    // Fight now
        {0, 0, 1, 0, 0, 0}};   // Boss Match, Boss Rush as their own mission
    for (int i = 0; i < (int)(sizeof way / sizeof *way); ++i) for (int off = 0; off < 2; ++off) {
        Fresh(way[i].active, way[i].practice, way[i].match); g_cfg_boss_inf = !off; SnapTake(); Spawn(77, 0x900, way[i].slot, way[i].session); Put(2, 77, 0x900); WatchTick();
        assert(g_nsp == 1 && g_slot_act[0] == (uint64_t)act[2] && g_bv[0].infHp == (way[i].dummy && !off) && g_bv[0].infKi == (way[i].dummy && way[i].active));
        if (way[i].slot >= 0) assert(way[i].dummy ? g_sph[0].phase == 1 && g_sph[0].ms == SPH_TRAINING && !g_slot_fight[0] : !g_sph[0].phase && g_slot_fight[0] == 1);
    }
    // SummonStartsIdle 0: the slider's time instead
    Fresh(0, 0, 0); g_cfg_start_idle = 0; SnapTake(); Spawn(77, 0x900, 0, 0); Put(2, 77, 0x900); WatchTick();
    assert(g_sph[0].phase == 1 && g_sph[0].ms == 3000 && !SphReleaseWhy(g_sph[0].ms, 2999, 0, 0, 0) && SphReleaseWhy(g_sph[0].ms, 3000, 0, 0, 0));
    // the player's choice is saved for the next bosses; in a match, on the game's own boss or in an empty slot it is that fight's only
    BvKeepChoice(0, 0); assert(saved == 0 && !g_cfg_boss_inf); BvKeepChoice(0, 1); assert(saved == 1 && g_cfg_boss_inf);
    saved = -1; match = 1; BvKeepChoice(0, 0); match = 0; g_slot_native[0] = 9; BvKeepChoice(0, 0); g_slot_native[0] = 0; BvKeepChoice(1, 0); assert(saved == -1 && g_cfg_boss_inf);
    puts("PASS practice idle: the boss at a removed character's address is ours, a give-up keeps a living boss, idle + infinite health on every way in, not in Boss Match / Boss Rush");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    p = Path(d); (p / 'pi.c').write_text(pre + snap + idle + slot + watch + main, encoding='utf-8')
    subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-target', 'x86_64-windows-gnu', '-O0', '-fno-sanitize=all', '-w', str(p / 'pi.c'), '-o', str(p / 'pi.exe')], check=True)
    subprocess.run([str(p / 'pi.exe')], check=True)
