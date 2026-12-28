"""Training switched off on the Mods page: Infinite health / Can't die and the bosses' health and Ki stop at once, and go on when it is on again.
Runs the production TrModOn, PhMode and InfHpTick bodies and the real boss_vitals_game.h against made-up health."""
import sys as _sys; from pathlib import Path as _P; _sys.path.insert(0, str(_P(__file__).resolve().parent)); from training_source import training_source
from pathlib import Path
import re, subprocess, sys, tempfile
root = Path(__file__).resolve().parents[1]
mod = root.parent
s = training_source()


def body(text, sig):
    a = text.index(sig + ' {'); i = text.index('{', a) + 1; d = 1
    while d:
        d += (text[i] == '{') - (text[i] == '}'); i += 1
    return text[a:i]


code = r'''
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "PLAYER_HP"
static void Log(const char* f, ...) { (void)f; }
static DWORD g_clock = 1000;
#define GetTickCount() (g_clock)
static volatile long g_flag = 1; static int g_noCore; static volatile long* TcbGate(void) { return g_noCore ? 0 : &g_flag; }
static int g_reads, g_session, g_refills, g_recover, g_online; static uint64_t g_hp = 1000;
static int g_cfg_cantdie = PH_REFILL; static volatile LONG g_cd_online; static uint64_t g_ph_native_death_actor;
static uint64_t PlayerChar(void) { return 0x9000; }
static int PhSession(void) { return g_session; }
static int CdOnlineRead(void) { return g_online; }
static void PlayerHazardRecoverTick(void) { ++g_recover; }
static int PhDamageEntryInstall(void) { return 1; }
static int g_judge; static void PhJudgeWant(void) { ++g_judge; }
static volatile LONG g_hpdmg_hooked; static int HpDmgHookInstall(const char* w) { (void)w; return g_hpdmg_hooked = 1; }
static int PlayerHp(uint64_t* c, uint64_t* m) { ++g_reads; *c = g_hp; *m = 1000; return 1; }
static void PlayerRefill(uint64_t c, uint64_t m) { (void)c; ++g_refills; g_hp = m; }
#define PH_NODEATH_PROTECT() 0
// one boss, letter A
#define N3T_SLOTS 26
#define NF_N 2
static uint64_t g_slot_act[N3T_SLOTS]; static uint32_t g_slot_chr[N3T_SLOTS]; static int SlotAlive(int i) { return g_slot_act[i] != 0; }
static int ActorInTable(uint64_t a) { return a != 0; }
static struct { uint64_t a; int win; } g_nf[NF_N]; static volatile int64_t g_nf_off[NF_N];
static uint8_t g_act[0x400], g_st[0x200], g_gs[4]; static const uint8_t* GameState(void) { return g_gs; }
static int Rd64(uint64_t a, uint64_t* o) { *o = *(uint64_t*)a; return 1; }
static int KbState(uint64_t ai, int k) { (void)ai; (void)k; return 0; }
#define BHP (*(uint64_t*)(g_st + 0x58))
#define BKI (*(float*)(g_st + 0xAC))
static void NativeHp(uint64_t h, uint64_t v) { *(uint64_t*)(h + 0x20) = v; }
static void NativeKi(uint64_t k, float v) { *(float*)(k + 0x14) = v; }
static uint8_t Exhausted(uint64_t k) { (void)k; return 0; }
static void* GrFn(uint32_t r) { return r == 0x66C188 ? (void*)NativeHp : r == 0x2F88D0 ? (void*)NativeKi : (void*)Exhausted; }
static volatile uint64_t g_kill_act;
'''.replace('PLAYER_HP', (mod / 'training/player/player_hp.h').as_posix())
combat = (mod / 'training/combat_access.h').read_text(encoding='utf-8')
vitals = (mod / 'boss_vitals/boss_vitals_game.h').read_text(encoding='utf-8')
code += '\n'.join([body(combat, 'static int TrModOn(void)'), body(s, 'static int PhMode(void)'), body(s, 'static void InfHpTick(void)')])
code += '\n#define __declspec(x)\n#define N3T_API static\n' + vitals.replace('#include "boss_vitals.h"', f'#include "{(mod / "boss_vitals/boss_vitals.h").as_posix()}"')
# a Practice / fight round heals the player on its own way (TrainTick): the production line that decides it
decide = re.search(r'const int ph = [^;]*PhDecide[^;]*;', body(s, 'static void TrainTick(void)')).group(0)
code += '\nstatic struct { int beaten, lost; } g_tr; static int TrNoDeath(void) { return 1; }\n'
code += 'static int RoundDecides(void) { uint64_t c = 0, m = 0; ' + decide + ' return ph; }\n'
code += r'''
static void PstKiHookInstall(void) {}

static void Bv(int n) { while (n--) { g_clock += 50; BvTick(); } }
int main(void) {
    // the player: refilled while on, nothing read or written while off, the damage hooks see "no mode"; the saved choice stays
    g_session = 1; g_hp = 400; InfHpTick(); assert(g_refills == 1 && g_hp == 1000 && PhMode() == PH_REFILL);
    g_flag = 0; g_hp = 400; g_reads = 0; for (int i = 0; i < 100; ++i) InfHpTick();
    assert(g_refills == 1 && g_hp == 400 && !g_reads && !PhMode() && g_cfg_cantdie == PH_REFILL && g_recover == 101);  // the recovery sees mode 0 itself
    g_cfg_cantdie = PH_CANTDIE; g_hp = 10; InfHpTick(); assert(g_hp == 10 && !PhMode());
    g_flag = 1; InfHpTick(); assert(g_hp == 1000 && PhMode() == PH_CANTDIE);
    // the same inside a Practice round: no refill while off, the round only ends at the floor
    g_cfg_cantdie = PH_REFILL; g_hp = 400; assert(RoundDecides() == PH_REFILL);
    g_flag = 0; assert(RoundDecides() == PH_NONE); g_hp = 1; assert(RoundDecides() == PH_BEATEN);
    g_flag = 1; assert(RoundDecides() == PH_REFILL); g_hp = 1000;
    // a boss with infinite health and Ki
    *(uint64_t*)(g_act + 0x3A0) = (uint64_t)g_st; *(uint64_t*)(g_act + 0x3B0) = (uint64_t)g_act;
    *(uint64_t*)(g_st + 0x50) = 1000; BHP = 1000; BKI = 100.f; *(float*)(g_st + 0xB0) = 100.f; g_slot_act[0] = (uint64_t)g_act;
    Bv(2); g_bv[0].infHp = g_bv[0].infKi = 1; assert(g_bv_live[0].live);
    BHP = 300; BKI = 30.f; Bv(60); assert(BHP == 1000 && BKI == 100.f);
    BHP = 300; BKI = 30.f; Bv(2); g_flag = 0; Bv(200); assert(BHP == 300 && BKI == 30.f && !g_bv_live[0].live);
    InterlockedOr(&g_bv_req[0], BV_REQ_HP1); Bv(2); assert(BHP == 300 && !g_bv_req[0]);  // asked while off: dropped, not kept for later
    assert(g_bv[0].infHp && g_bv[0].infKi);
    g_flag = 1; Bv(60); assert(BHP == 1000 && BKI == 100.f && g_bv_live[0].live);
    // the boss of a run with infinite health (g_bv_run): never under half when the game looks at a hit, filled up again after it, his Ki his own; off = he dies
    g_bv[0].infHp = g_bv[0].infKi = 0; g_bv_run = 1; BKI = 0.f; Bv(1); assert(g_judge && BHP == 1000);
    const uint64_t hp = (uint64_t)g_st + 0x38;
    for (int i = 0; i < 500; ++i) { const int raw = 90 + i * 7, d = BvRunJudge(hp, raw); assert(d > 0 && d <= raw && (uint64_t)d < BHP); BHP -= BvHpDmgFloor(hp, d); assert(BHP >= 500); if (i % 3 == 0) Bv(1); }
    BHP = 600; Bv(60); assert(BHP == 1000 && BKI == 0.f);          // a Ki break or a grapple stays as it is
    assert(BvHpDmgFloor(hp, 5000) == 950);                          // "Your damage" on top of a big hit: he keeps some
    assert(BvRunJudge(hp + 8, 77) == 77);                           // somebody else
    BHP = 1; Bv(60); assert(BHP == 1 && BvRunJudge(hp, 90) == 90 && BvHpDmgFloor(hp, 90) == 90);  // he waits for his final blow already: it kills him
    BHP = 400; g_bv_run = 0; Bv(60); assert(BHP == 400 && BvRunJudge(hp, 900) == 900 && BvHpDmgFloor(hp, 900) == 900);
    puts("PASS: Training off stops infinite health, for the player and for bosses");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    c, exe = Path(d) / 'training_off_test.c', Path(d) / 'training_off_test.exe'
    c.write_text(code, encoding='utf-8')
    subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-target', 'x86_64-windows-gnu', '-mcx16', '-O0', '-UNDEBUG', '-fms-extensions', '-Xclang',
                    '-fasync-exceptions', '-w', str(c), '-o', str(exe)], check=True)
    raise SystemExit(subprocess.run([str(exe)], timeout=60).returncode)
