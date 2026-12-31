// grudge.h - [Spawns] CrucibleGrudges: the Grudge Spirits of the eight greater Crucibles, about one in six stays (user 2026-12-29 17:16: "reduce the spawns of grudge spirit to about 15% of their original", 17:20: "Make sure the
// grudge spirit absence is filled out"). 0 (default) = 21 of the game's 119 are left, always the same ones; at 30 places somebody of the cast of that Crucible stands instead (one real enemy for two or three ghosts), the rest does not come;
// 1 = all of them, as in the game. Who stands instead: the game's own way of the Jailer Oni (jailer.h JoSwap).
// How: a man of the list of placements (jailer.h) has a byte "he died since the last rest" (+11A). The game asks it before it builds him, and where it asks "is this group dead?" (3.1.1: 1FA044) one who has it counts as dead, so no
// gate and no wave waits for him. It is cleared at every rest and load; here it is set again, every frame, while nobody stands there. One who is built already (a wave builds at once) goes by the function the game itself uses for
// somebody who has died before (3.1.1: AC24CC: no HP, dead, over): no fight, no drops. The kill record of the save is not touched. Tests: tests/ai/grudge_test.c
#pragma once
// A script that asks for one by his number (Character::IsAlive, Function::Wait_CharacterDead) reads another byte (+11B, 3.1.1: 7390A8) and would wait for ever: whoever a script names, or an enemy base counts, stays the game's own.
// Until 2026-12-31 three of A Fiery Invasion were not (90105, 94677: one of its three rescues; 99005: its hot spring). Held by tests/ai/script_guard_test.c.
#define GR_ALL 119
#define GR_N 98
#define GR_WAS 491486u   // the Grudge Spirit
typedef struct { uint32_t pid, now; uint16_t act; } GrRow;   // now: who stands there instead, 0 = nobody; act: his start action
static const GrRow kGrudge[GR_N] = {   // sorted
    {71950,242572,0}, {71970,0,0}, {73818,0,0}, {74262,0,0}, {75708,0,0}, {75992,242572,0}, {76819,242572,0}, {77035,536709,0},
    {77253,536709,0}, {78279,0,0}, {78661,0,0}, {79295,0,0}, {79780,0,0}, {90945,0,0}, {94386,0,0},
    {97617,0,0}, {97853,714984,0}, {99263,460253,0}, {370042,83158,0}, {370783,863061,0}, {371184,0,0},
    {371551,0,0}, {371856,0,0}, {372600,0,0}, {372706,83158,0}, {373620,410613,0}, {373983,863061,0}, {374698,863061,0}, {376261,0,0},
    {376292,83158,0}, {376396,0,0}, {377589,0,0}, {379050,0,0}, {379428,0,0}, {379716,0,0}, {571706,0,0}, {572999,0,0},
    {573512,328716,588}, {573721,0,0}, {574274,0,0}, {574830,0,0}, {575231,0,0}, {575831,328716,588}, {576093,0,0}, {576753,0,0},
    {576905,328716,588}, {577277,0,0}, {577376,0,0}, {577415,0,0}, {577540,0,0}, {577576,328716,588}, {577688,0,0}, {578308,0,0},
    {578528,328716,0}, {578602,0,0}, {578740,0,0}, {578784,0,0}, {578999,0,0}, {579488,0,0}, {579508,0,0}, {579707,0,0},
    {579770,0,0}, {579798,328716,588}, {4081043,0,0}, {4081828,445093,0}, {4082731,0,0}, {4083063,536709,0}, {4084887,0,0}, {4087071,445093,0},
    {4087645,0,0}, {4087752,0,0}, {4089089,0,0}, {4089242,0,0}, {4090198,0,0}, {4090229,3842,0}, {4091264,0,0}, {4093992,0,0},
    {4094221,0,0}, {4094263,0,0}, {4094388,0,0}, {4094895,629808,0}, {4095013,0,0}, {4095601,3842,0}, {4095618,3842,0}, {4095627,3842,0},
    {4096189,0,0}, {4096665,0,0}, {4098039,0,0}, {4098782,0,0}, {4099159,0,0}, {4099828,0,0}, {4099834,0,0}, {8060912,0,0},
    {8061836,714984,0}, {8064288,0,0}, {8065235,0,0}, {8069382,0,0}, {8069410,356127,0},
};
static int GrFind(uint32_t pid) { int a = 0, b = GR_N - 1; while (a <= b) { const int m = (a + b) / 2; if (kGrudge[m].pid == pid) return m; if (kGrudge[m].pid < pid) a = m + 1; else b = m - 1; } return -1; }
#ifndef RX_PURE_ONLY
static int g_gr_stock, g_gr_bad, g_gr_n; static uint64_t g_gr_w[GR_N]; static uint32_t g_gr_act[GR_N]; static void (*g_gr_dead)(uint64_t);   // [Spawns] CrucibleGrudges; faults; who of them is in the list now
static void GrInstall(void) { static AiPat P[1] = {{"48 83 EC 28 48 85 C9 74 3E 48 8B 81 B0 03 00 00 48 85 C0 74 32 C6 80 40 06 00 00 01 48 8B 81 A0 03 00 00 48 85 C0 74 0C 48 83 60 58 00 C7 40 48 01 00 00 00"}}; AiFind(P, 1);
    if (P[0].hits == 1) g_gr_dead = (void (*)(uint64_t))P[0].at; else Log("GRUDGE SPIRITS: the function for somebody who is dead already was found %d times (need 1): those of a wave stay", P[0].hits); }
// 1 = he will not come, 2 = he stood there and is gone, 3 = somebody else is written there, 0 = nothing to do, -1 = he stands before your eyes: with the next rest
static __attribute__((noinline)) int GrOne(uint64_t w, const float* pp, int loading, int on) {
    __try { const uint32_t pid = *(volatile uint32_t*)(w + 0x20); const uint64_t row = *(volatile uint64_t*)(w + 0x18); const int i = GrFind(pid); if (i < 0 || !row || *(volatile uint32_t*)row != pid) return 0; const GrRow* g = &kGrudge[i];
        if (g->now) return JoSwap(w, pid, GR_WAS, g->now, g->act, &g_gr_act[i], on) == 1 ? 3 : 0; if (!on) return 0; const uint64_t man = *(volatile uint64_t*)w; if (*(volatile uint32_t*)(w + 0x28) != GR_WAS) return 0;
        if (!man) { if (*(volatile uint8_t*)(w + 0x11A)) return 0; *(volatile uint8_t*)(w + 0x11A) = 1; return 1; }
        uint64_t hp = 0, mx = 0; const uint64_t st = *(volatile uint64_t*)(man + 0x3A0); if (!g_gr_dead || !st || *(volatile uint32_t*)(st + 0x48) == 1 || !ActorHp(man, &hp, &mx) || !hp || hp < mx) return 0;   // dead, or you are fighting him
        const float dx = *(volatile float*)(man + 0x110) - pp[0], dz = *(volatile float*)(man + 0x118) - pp[2]; if (!loading && !*(volatile uint16_t*)(row + 0x1A) && dx * dx + dz * dz < 3500.0f * 3500.0f) return -1;
        *(volatile uint8_t*)(w + 0x11A) = 1; g_gr_dead(man); return 2;
    } __except (EXCEPTION_EXECUTE_HANDLER) { ++g_gr_bad; return 0; } }
static __attribute__((noinline)) void GgTick(void) {   // every frame; the list is walked when it changes, at a load and once a second
    static uint64_t a1, c1; static ULONGLONG t; static int n[4]; const ULONGLONG now = GetTickCount64(); const int on = !g_gr_stock && g_am_state && !AiSession(); if (g_gr_bad > 3) return;
    uint64_t l0 = 0, arr = 0, cnt = 0; const uint64_t c0 = HcMgr(), reg = c0 && Rd64(c0 + 0x48, &l0) ? l0 : 0; if (!reg || !Rd64(reg, &arr) || !Rd64(reg + 8, &cnt) || !arr || cnt > 20000) { g_gr_n = 0; a1 = 0; return; }
    const int ld = AiLoading(); if (arr != a1 || cnt != c1 || now - t >= (ld ? 50u : 1000u)) { a1 = arr; c1 = cnt; t = now; g_gr_n = 0; for (uint64_t k = 0; k < cnt && g_gr_n < GR_N; ++k) { uint32_t id = 0; uint64_t w = 0; if (!RxRd32(arr + k * 16, &id)) { g_gr_n = 0; return; } if (id && GrFind(id) >= 0 && Rd64(arr + k * 16 + 8, &w) && w) g_gr_w[g_gr_n++] = w; } }
    if (!g_gr_n) return; float pp[4] = {0, 0, 0, 0}; if (!PlayerChar() || !PlayerPos(pp)) pp[0] = 1e9f; int d[4] = {0, 0, 0, 0}; for (int i = 0; i < g_gr_n; ++i) { const int r = GrOne(g_gr_w[i], pp, ld, on); if (r) ++d[r < 0 ? 0 : r]; }
    if (d[1] + d[2] + d[3]) { for (int i = 1; i < 4; ++i) n[i] += d[i]; static int said; if (said++ < 200) Log("GRUDGE SPIRITS: %d in this list; %d do not come, %d stood there and are gone, %d %s (since the start %d, %d, %d)", g_gr_n, d[1], d[2], d[3], on ? "are somebody else now" : "are ghosts again", n[1], n[2], n[3]); }
    if (g_gr_bad > 3) Log("GRUDGE SPIRITS: the list of placements is not as known: left alone"); }
#endif
