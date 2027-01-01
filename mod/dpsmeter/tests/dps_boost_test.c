// dps_boost_test.c - what the meter counts for a hit, through its own two Combat users: Nioh3DpsMeter.dll's source with a player of ours and hits as the
// Combat tool hands them over. Your damage x100 (Shift + J) makes 512 into 51,200: the meter has to show that, and what only lowers a hit must not count less.
#include "../dpsmeter.c"
#undef NDEBUG
#include <assert.h>
static uint64_t T_Attacker(uint64_t hit) { return *(const uint64_t*)(uintptr_t)hit; }
static uint8_t g_me[0x1000], g_boss[0x1000], g_state[0x1000], g_tab[0x2000]; static uint64_t g_hit;
static void Hp(int raw, int dmg) { N3CbHpHit h = {sizeof h, N3CB_OBSERVE}; h.hp = (uint64_t)(uintptr_t)g_boss + 0x38; h.hit = (uint64_t)(uintptr_t)&g_hit; h.raw = raw; h.scaled = raw; h.dmg = dmg; h.pct = 100; DpsHpObs(0, &h); }
static void Ki(float raw, float amt, uint32_t flags) { N3CbKiHit h = {sizeof h, N3CB_OBSERVE}; h.K = (uint64_t)(uintptr_t)g_boss + 0x98; h.hit = (uint64_t)(uintptr_t)&g_hit; h.raw = raw; h.amt = amt; h.flags = flags; DpsKiObs(0, &h); }
int main(void) {
    const uint32_t at = 0x4745348; uint8_t* img = (uint8_t*)VirtualAlloc(0, at + 0x1000, MEM_RESERVE, PAGE_NOACCESS); assert(img && VirtualAlloc(img + (at & ~0xFFFu), 0x2000, MEM_COMMIT, PAGE_READWRITE));
    static N3CombatApi cb; static char l[DPS_LINES][48]; cb.attacker = T_Attacker; g_cb = &cb;
    InitializeCriticalSection(&g_logcs); B = (uintptr_t)img; g_gr_known = 1; g_tr_dlc2 = 1; g_dps_on = 1; g_pst_atk_ok = 1;
    const uint64_t me = (uint64_t)(uintptr_t)g_me, st = (uint64_t)(uintptr_t)g_state, tab = (uint64_t)(uintptr_t)g_tab;
    memcpy(img + at, &tab, 8); memcpy(g_tab + 0x1360, &me, 8); memcpy(g_tab + 0xCD * 0x18, &me, 8); memcpy(g_me + 0x3A0, &st, 8); g_hit = me; assert(PlayerChar() == me);
    Hp(512, 512); assert(g_dps.total == 512 && g_dps.lastHit == 512);                                     // a plain hit
    Hp(512, 512 * 100); assert(g_dps.total == 512 + 51200 && g_dps.lastHit == 51200 && g_dps.maxHit == 51200);   // Shift + J
    DpsLines(&g_dps, 0, DPS_WIN_MS, l); assert(!strcmp(l[6], "Biggest  51,200") && !strcmp(l[7], "Last hit 51,200"));
    DpsInit(&g_dps); Hp(512, 0); Hp(512, 170); assert(g_dps.total == 1024 && g_dps.hits == 2);             // kept alive, a Boss Rush boss's larger health: as before
    Hp(0, 0); Hp(-5, -5); Hp(0, 7); assert(g_dps.hits == 2);                                              // no hit, a heal
    DpsInit(&g_dps); Ki(50.f, 50.f, N3CB_HIT_KI_TAKEN); assert(g_dps.ki == 50.0);
    Ki(50.f, 50.f * 100, N3CB_HIT_KI_TAKEN); assert(g_dps.ki == 5050.0);
    Ki(50.f, 20.f, N3CB_HIT_KI_TAKEN); assert(g_dps.ki == 5100.0); Ki(50.f, 5000.f, 0); assert(g_dps.ki == 5100.0);   // a smaller one as before; no Ki taken = nothing
    DpsInit(&g_dps); g_hit = (uint64_t)(uintptr_t)g_boss; Hp(512, 51200); Ki(50.f, 5000.f, N3CB_HIT_KI_TAKEN); assert(!g_dps.hits && g_dps.ki == 0);   // somebody else's hit
    puts("dps_boost_test: ok");
    return 0;
}
