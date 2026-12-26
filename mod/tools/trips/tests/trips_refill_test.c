// trips_refill_test.c - what the player gets back when a fight starts again (trips_refill.h, common/player_refill_calc.h): the whole tool on a made-up game
// whose script functions stand where the real ones do. Here the elixirs and ammo part is not found (as on an unknown game version): every item must stay byte
// for byte. With it, and Fight again itself: trips_again_test.c, which uses this game (REFILL_FAKE_GAME_ONLY). Exit 0 = PASS.
#include <windows.h>
static DWORD g_skip; static DWORD TestTicks(void) { return 0x10000000u + g_skip; }  // only the test moves it: a slow PC changes nothing
#define GetTickCount TestTicks
#include "../trips.c"
static int g_n, g_f;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_f; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint8_t g_pl[0x1000], g_st[0x5000], g_tab[0x2000], g_gm[0x800], g_pm[0x40], g_inv[0x4000], g_invWas[sizeof g_inv]; static uint64_t g_ctx[1];
static uint8_t g_mode[0x20]; static uint64_t g_modeP[1];
static int g_recovers, g_cores, g_stocks, g_amritas, g_withItems, g_order;
#define ST_F(o) (*(float*)(g_st + (o)))
#define ST_Q(o) (*(uint64_t*)(g_st + (o)))
enum { NIN = 0x3688, ARTS = 0x3748, AMR = 0x148, CORES = 0x100, STOCK = 0x800 };  // offsets of 2.02
static void FakeRecover(uint64_t mgr, uint8_t items, uint64_t actor) { CHECK(mgr == 0x5151 && !actor); ++g_recovers; g_withItems += items; ST_Q(0x58) = ST_Q(0x50) - ST_Q(0x60); ST_F(0xAC) = ST_F(0xB0); g_order = g_order * 10 + 1; }
static uint16_t FakeMode(uint64_t m) { return *(uint16_t*)(*(uint64_t*)m + 0x10); }
static void FakeCores(uint64_t c) { CHECK(c == (uint64_t)(uintptr_t)g_ctx); ++g_cores; *(uint32_t*)(g_inv + CORES + 4) = 3; g_order = g_order * 10 + 2; }
static void FakeStock(uint64_t c) { (void)c; ++g_stocks; }
static uint64_t FakeNinAt(uint64_t o, uint8_t k) { return o + k * 0x30u; }
static void FakeAmrita(uint64_t g, uint32_t v) { CHECK(g == (uint64_t)(uintptr_t)(g_st + AMR)); ++g_amritas; *(float*)(g + 0x14) = (float)v; }

static uint8_t* At(uint32_t rva) { return (uint8_t*)(B + rva); }
static uint32_t g_code = 0x100000;
static uint32_t Jump(void* fn) { uint8_t* p = At(g_code); p[0] = 0x48; p[1] = 0xB8; memcpy(p + 2, &fn, 8); p[10] = 0xFF; p[11] = 0xE0; g_code += 0x40; return g_code - 0x40; }
static void Bytes(uint32_t rva, const char* pat) { uint8_t* p = At(rva); for (; *pat; pat += pat[2] ? 3 : 2, ++p) *p = pat[0] == '?' ? 0 : (uint8_t)(N3PsNib(pat[0]) << 4 | N3PsNib(pat[1])); }
static void U32(uint32_t rva, uint32_t v) { memcpy(At(rva), &v, 4); }
static void Rel(uint32_t rva, uint32_t to) { U32(rva, to - (rva + 4)); }
enum { DATA = 0x200000, F_RECALL = 0x110000, F_NIN = 0x111000, F_STYLE = 0x112000, F_ARTS = 0x113000, F_AMR = 0x114000, F_REC = 0x115000, F_HEAL = 0x116000, G_MGR = 0x201000, G_MODE = 0x201008, G_INV = 0x201010 };
static uint32_t g_strAt, g_tabAt;
static void Name(const char* n, uint32_t fn) {
    strcpy((char*)At(g_strAt), n);
    const uint64_t a = B + g_strAt, f = B + fn; memcpy(At(g_tabAt), &a, 8); memcpy(At(g_tabAt + 8), &f, 8);
    g_strAt += (uint32_t)strlen(n) + 1; g_tabAt += 16;
}
static void Image(void) {  // the game's code as the finder meets it
    memset(At(DATA), 0, 0x4000); memset(At(F_RECALL), 0, 0x10000); g_strAt = DATA + 0x11; g_tabAt = DATA + 0x800; g_code = 0x100000;
    IMAGE_DOS_HEADER* d = (IMAGE_DOS_HEADER*)At(0); d->e_magic = IMAGE_DOS_SIGNATURE; d->e_lfanew = 0x80;
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)At(0x80); nt->Signature = IMAGE_NT_SIGNATURE; nt->FileHeader.NumberOfSections = 1; nt->FileHeader.SizeOfOptionalHeader = sizeof nt->OptionalHeader; nt->OptionalHeader.SizeOfImage = 0x4800000;
    IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt); s->VirtualAddress = DATA; s->Misc.VirtualSize = 0x4000; s->Characteristics = IMAGE_SCN_MEM_READ;
    Name("Player::RecoverFullAndItem", F_RECALL); Name("Player::FullNinjutsuGauge", F_NIN); Name("Player::IsStyleSamurai", F_STYLE); Name("Player::IsSamuraiReinforceGaugeFull", F_ARTS); Name("Player::FillAmritaGauge", F_AMR);
    Bytes(F_STYLE + 0x40, kN3PsFn[N3PS_IS].pat); U32(F_STYLE + 0x43, 0x3A0); *At(F_STYLE + 0x40 + 14) = 0x2C;
    Bytes(F_NIN + 0x40, kN3PsFn[N3PS_NINJUTSU].pat); U32(F_NIN + 0x43, NIN); Rel(F_NIN + 0x40 + 14, Jump(FakeNinAt)); *At(F_NIN + 0x40 + 23) = 0x18; *At(F_NIN + 0x40 + 26) = 0x14; *At(F_NIN + 0x40 + 30) = 3;
    Bytes(F_RECALL + 0x34, kN3RfFn[N3RF_RECOVER].pat); Rel(F_RECALL + 0x37, G_MGR); Rel(F_RECALL + 0x34 + 13, F_REC);
    { const uint32_t j = Jump(FakeRecover); memcpy(At(F_REC), At(j), 12); }
    Bytes(F_REC + 0x300, kN3RfItems); Rel(F_REC + 0x303, G_MODE); Rel(F_REC + 0x308, Jump(FakeMode)); Rel(F_REC + 0x314, G_INV); Rel(F_REC + 0x319, Jump(FakeCores)); Rel(F_REC + 0x320, G_INV); Rel(F_REC + 0x325, Jump(FakeStock));
    Bytes(F_REC + 0x40, kN3RfHeal); *At(F_REC + 0x43) = 0x38; Rel(F_REC + 0x45, F_HEAL); Bytes(F_HEAL + 4, kN3RfSet); *At(F_HEAL + 7) = 0x18; Rel(F_HEAL + 4 + 10, F_HEAL + 0x40); *At(F_HEAL + 0x40 + 0x2A) = 0xE8; Rel(F_HEAL + 0x40 + 0x2B, F_HEAL + 0x200); Bytes(F_HEAL + 0x200, kN3RfRoom); *At(F_HEAL + 0x203) = 0x18; *At(F_HEAL + 0x218) = 0x28;
    Bytes(F_ARTS + 0x46, kN3RfFn[N3RF_ARTS].pat); U32(F_ARTS + 0x4A, ARTS); U32(F_ARTS + 0x51, ARTS + 4);
    Bytes(F_AMR + 0x40, kN3RfFn[N3RF_AMRITA].pat); U32(F_AMR + 0x42, AMR + 0x18); U32(F_AMR + 0x49, AMR); Rel(F_AMR + 0x4E, Jump(FakeAmrita));
    *(uint64_t*)At(G_MGR) = 0x5151; *(uint64_t*)At(G_MODE) = (uint64_t)(uintptr_t)g_modeP; g_modeP[0] = (uint64_t)(uintptr_t)g_mode; *(uint64_t*)At(G_INV) = (uint64_t)(uintptr_t)g_ctx; g_ctx[0] = (uint64_t)(uintptr_t)g_inv;
}
static void Find(void) { g_rf_can = -1; g_n3ps_can = -1; RefillFind(); }
static void Player(int there) { *(uint64_t*)(g_tab + 0x1338) = *(uint64_t*)(g_tab + 0x1360) = there ? (uint64_t)(uintptr_t)g_pl : 0; }
static void Loading(int on) { g_gm[0x58A] = g_gm[0x592] = (uint8_t)on; }
static void Used(void) {  // after a fight: hurt, tired, everything used up
    ST_Q(0x50) = 2658; ST_Q(0x58) = 31; ST_F(0xB0) = 300; ST_F(0xAC) = 12; *(int*)(g_st + 0x48) = 0;
    for (int i = 0; i < 3; ++i) { ST_F(NIN + i * 0x30 + 0x18) = 100; ST_F(NIN + i * 0x30 + 0x14) = (float)i; }
    ST_F(ARTS + 4) = 1000; ST_F(ARTS) = 20; *(int*)(g_st + AMR + 0x18) = 100; ST_F(AMR + 0x14) = 10;
    *(uint32_t*)(g_inv + CORES) = 0x00330033; *(uint32_t*)(g_inv + CORES + 4) = 0;
    *(uint32_t*)(g_inv + STOCK) = 0x5E7; *(uint32_t*)(g_inv + STOCK + 4) = 2;  // two elixirs left
    memcpy(g_invWas, g_inv, sizeof g_inv);
    g_recovers = g_cores = g_stocks = g_amritas = g_withItems = g_order = 0;
}
static int Saved(void) {  // everything but the soul core uses is as it was
    memcpy(g_invWas + CORES + 4, g_inv + CORES + 4, 4); return !memcmp(g_inv, g_invWas, sizeof g_inv) && !g_stocks && !g_withItems;
}
static int NinFull(void) { return ST_F(NIN + 0x14) == 100 && ST_F(NIN + 0x44) == 100 && ST_F(NIN + 0x74) == 100; }
static const N3TripsApi* T(void) { return &g_tp_api; }
#define TICK() RefillTick()

static void Values(void) {
    CHECK(N3_SVC_HAS(T(), N3TripsApi, refill) && N3_SVC_HAS(T(), N3TripsApi, refill_now) && T()->hdr.version >= 13);
    Used(); CHECK(g_rf_can == 15 && T()->refill_now("Training") == 1);
    CHECK(ST_Q(0x58) == 2658 && ST_F(0xAC) == 300 && NinFull() && g_recovers == 1 && g_cores == 1 && g_order == 12 && *(uint32_t*)(g_inv + CORES + 4) == 3 && Saved());
    CHECK(ST_F(ARTS) == 20 && ST_F(AMR + 0x14) == 10 && !g_amritas);  // no fight's beginning is known yet: left alone, and this is one now
    // the next one: the Amrita gauge as when that fight began, never less than now. Arts Proficiency is never touched (the user, 12-24)
    ST_F(ARTS) = 5; ST_F(AMR + 0x14) = 3; CHECK(T()->refill_now("Training")); CHECK(ST_F(ARTS) == 5 && ST_F(AMR + 0x14) == 10 && g_amritas == 1);
    ST_F(ARTS) = 700; ST_F(AMR + 0x14) = 60; CHECK(T()->refill_now("Training")); CHECK(ST_F(ARTS) == 700 && ST_F(AMR + 0x14) == 60 && g_amritas == 1);
    ST_F(ARTS) = 1; ST_F(ARTS + 4) = 500; CHECK(T()->refill_now("Training")); CHECK(ST_F(ARTS) == 1); ST_F(ARTS + 4) = 1000;
    // full already: nothing goes up or down
    CHECK(T()->refill_now("Training") && ST_Q(0x58) == 2658 && NinFull());
    // another character: the marks are not his
    static uint8_t other[sizeof g_pl]; memcpy(other, g_pl, sizeof other); *(uint64_t*)(g_tab + 0x1338) = *(uint64_t*)(g_tab + 0x1360) = (uint64_t)(uintptr_t)other;
    ST_F(ARTS) = 2; CHECK(T()->refill_now("Training") && ST_F(ARTS) == 2); Player(1);
    // the game's own condition (a mode of its own): no soul core uses there
    Used(); *(uint16_t*)(g_mode + 0x10) = 7; CHECK(T()->refill_now("Training") && g_cores == 0 && NinFull() && Saved()); *(uint16_t*)(g_mode + 0x10) = 0;
}
static void NotNow(void) {
    for (int k = 0; k < 4; ++k) {  // a load, no player, dead, online: nothing is touched; asked for, it comes once that is over
        Used(); static uint8_t was[sizeof g_st];
        if (k == 0) Loading(1); else if (k == 1) Player(0); else if (k == 2) { ST_Q(0x58) = 0; *(int*)(g_st + 0x48) = 1; } else *(int*)(g_pm + 0x34) = 1 + (g_n & 1);
        memcpy(was, g_st, sizeof was);
        CHECK(!T()->refill_now("Training") && !g_recovers && !memcmp(was, g_st, sizeof was) && Saved());
        CHECK(T()->refill("Training", 1) == 1); for (int i = 0; i < 5; ++i) TICK(); CHECK(!g_recovers);
        Loading(0); Player(1); *(int*)(g_pm + 0x34) = 0; if (k == 2) { ST_Q(0x58) = 1; *(int*)(g_st + 0x48) = 0; }
        TICK(); CHECK(g_recovers == 1 && g_cores == 1 && NinFull() && Saved()); TICK(); CHECK(g_recovers == 1);
    }
    // a player who never comes: forgotten, not given to a much later fight
    Used(); Loading(1); T()->refill("Training", 1); TICK(); g_skip += N3RF_WAIT_MS + 1000; TICK(); Loading(0); TICK(); CHECK(!g_recovers && !g_rf_ask.on);
}
static void Rush(void) {
    Used(); CHECK(T()->refill("BossRush", 1) == 1 && T()->refill("BossRush", 1) == 1);  // pressed twice
    TICK(); TICK(); CHECK(g_recovers == 1 && NinFull());
    Used(); for (int i = 0; i < 50; ++i) TICK(); CHECK(!g_recovers && !g_cores && ST_Q(0x58) == 31 && !NinFull());  // between its bosses nobody asks
    // the next boss is placed in the run's arena: still nothing. The same placing for a Boss Match gives it back
    static ArenaRow r; r.mission = 0x34; r.chr = 5; r.world = 0xB1; snprintf(r.id, sizeof r.id, "R0034"); snprintf(r.kind, sizeof r.kind, "arena");
    g_tp_rush_place = 1; FightNowPlace(&r); g_tp_rush_place = 0; CHECK(!g_recovers && ST_Q(0x58) == 31);
    FightNowPlace(&r); CHECK(g_recovers == 1 && NinFull() && Saved());
    // the run ended before he could take it; a stranger cannot take it back
    Used(); Loading(1); T()->refill("BossRush", 1); TICK(); CHECK(!T()->refill("Training", 0) && g_rf_ask.on); CHECK(T()->refill("BossRush", 0) == 1); Loading(0); TICK(); CHECK(!g_recovers);
    CHECK(!T()->refill(0, 1) && !T()->refill("", 1));
}
static void Missing(void) {  // a game version without some of it: the rest works, nothing crashes
    Used(); *At(F_NIN + 0x40) = 0x90; Find(); CHECK(g_rf_can == 15 && T()->refill_now("x") && !NinFull() && g_cores == 1 && ST_Q(0x58) == 2658); Image();
    Used(); *At(F_REC + 0x300) = 0x90; Find(); CHECK(g_rf_can == 13 && T()->refill_now("x") && NinFull() && !g_cores && Saved()); Image();
    Used(); Rel(F_REC + 0x320, G_MGR); Find(); CHECK(g_rf_can == 13 && T()->refill_now("x") && !g_cores); Image();  // the two calls are not about the same items
    Used(); memcpy(At(F_REC + 0x200), At(F_REC + 0x300), 41); Find(); CHECK(g_rf_can == 13); Image();                 // two places: not trusted
    Used(); U32(F_ARTS + 0x51, ARTS + 8); U32(F_AMR + 0x42, AMR + 0x1C); Find(); CHECK(g_rf_can == 3 && T()->refill_now("x") && ST_F(ARTS) == 20); Image();
    Used(); *At(F_STYLE + 0x40) = 0x90; Find(); CHECK(g_rf_can == 3 && T()->refill_now("x") && ST_Q(0x58) == 2658); Image();
    Used(); *At(F_RECALL + 0x34) = 0x90; Find(); CHECK(!(g_rf_can & 3) && !T()->refill_now("x") && !g_recovers); Image();
    Used(); memset(At(DATA), 0, 0x800); Find(); CHECK(g_rf_can == 0 && !T()->refill_now("x") && !T()->refill("x", 1) && !g_recovers); g_rf_ask.on = 0; Image();
    g_rf_can = -1; CHECK(!T()->refill_now("x"));  // asked before the search is done
    Find(); CHECK(g_rf_can == 15);
}
static void Faults(void) {  // a pointer that is wrong after all: that part is off, the game lives
    Used(); *(uint64_t*)At(G_MODE) = 0x10; CHECK(T()->refill_now("x") && NinFull() && !(g_rf_can & 2)); Image(); Find();
    Used(); g_rf_at.recover = (const uint8_t*)0x10; CHECK(!T()->refill_now("x") && g_rf_can == 0 && !T()->refill_now("x")); Find();
    // a part of the bar that the Crucible took: it comes back too, for every caller; where the game's code looks different it is left alone
    CHECK(g_rf_at.lost == 0x60); Used(); ST_Q(0x60) = 905; CHECK(T()->refill_parts("Roguelike", N3REFILL_BODY) == 1 && !ST_Q(0x60) && ST_Q(0x58) == 2658);
    Used(); ST_Q(0x60) = 905; CHECK(T()->refill_parts("Roguelike", N3REFILL_NINJUTSU) == 1 && ST_Q(0x60) == 905);
    Used(); *At(F_HEAL + 0x200) = 0x90; Find(); ST_Q(0x60) = 905; CHECK(!g_rf_at.lost && g_rf_can == 15 && T()->refill_parts("Roguelike", N3REFILL_BODY) == 1 && ST_Q(0x60) == 905); ST_Q(0x60) = 0; Image(); Find(); Used();
    for (int i = 0; i < 6; ++i) { static const float bad[] = {-1, 1e30f, 0, 5, -0.5f, 2e5f}; CHECK(N3RfBack(bad[i], 50, 100) == (bad[i] >= 0 && bad[i] <= 100 ? 50 : bad[i])); }
    CHECK(N3RfBack(5, 50, 0) == 5 && N3RfBack(5, -1, 100) == 5 && N3RfBack(5, 500, 100) == 100); { const float x = N3RfBack(5, NAN, 100); CHECK(x == 5); }
}
static int Setup(void) {
    setvbuf(stdout, 0, _IONBF, 0);
    B = (uintptr_t)VirtualAlloc(0, 0x4800000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); if (!B) return 2;
    InitializeCriticalSection(&g_logcs);
    *(uint64_t*)At(0x4745348) = (uint64_t)(uintptr_t)g_tab; *(uint64_t*)At(0x4759910) = (uint64_t)(uintptr_t)g_gm; *(uint64_t*)(g_pl + 0x3A0) = (uint64_t)(uintptr_t)g_st;
    { static const uint32_t none[] = {0x20A914, 0x681E9C, 0x3F9E58, 0x1C0C5E0, 0xD3B9C, 0x133440, 0x134314}; for (int i = 0; i < 7; ++i) memcpy(At(none[i]), "\x31\xC0\xC3", 3); }  // the warp and the boss: "nothing there"
    static const uint8_t online[] = {0x48, 0x8B, 0x05, 0, 0, 0, 0, 0x48, 0x85, 0xC0, 0x74, 0x08, 0x83, 0x78, 0x34, 0x01, 0x0F, 0x94, 0xC0, 0xC3};
    memcpy(At(0x85930), online, sizeof online); Rel(0x85933, 0x202000);
    Image(); *(uint64_t*)At(0x202000) = (uint64_t)(uintptr_t)g_pm; Player(1); Find(); return 0;
}
#ifndef REFILL_FAKE_GAME_ONLY
int main(void) {
    if (Setup()) return 2;
    CHECK(g_it_can == 0);
    CHECK(g_rf_can == 15); if (g_rf_can != 15) { printf("can %ld\n", g_rf_can); return 1; }
    Values();
#define PM() (*(uint64_t*)At(0x202000) = (uint64_t)(uintptr_t)g_pm)
    PM(); NotNow(); Rush(); Missing(); PM(); Faults();
    printf("%s trips_refill_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    return g_f != 0;
}
#endif
