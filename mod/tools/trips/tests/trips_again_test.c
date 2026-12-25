// trips_again_test.c - Fight again as one service (trips_again.h) with everything that comes back, elixirs and ammo too (trips_items.h): the whole tool on the
// made-up game of trips_refill_test.c, with a bag, a storehouse and the game's own "put into the bag". No real save, no real game. Exit 0 = PASS.
#define REFILL_FAKE_GAME_ONLY
#include "trips_refill_test.c"
enum { LIST = 0x927D8, LINE = 0xE8, LINES = 1500, SAVE = 0x250000, HOUSE = 0x200000, OTHER = 0x246284, F_STOCK = 0x116000, F_ADD = 0x117000, F_COUNT = 0x119000, F_MAKE = 0x11A000, G_DATA = 0x201018 };
enum { ELIXIR = 0x5E7, ARROW = 0x100, SHELL = 0x101, FIRE = 0x102, DART = 0x200, POWDER = 0x201 };
static uint8_t *g_save, *g_was; static uint64_t g_data[0x100]; static uint64_t g_tabP[1]; static uint8_t g_itab[0x200]; static uint8_t g_mast[6][0x1A0];
static int g_adds, g_addBad, g_noAdd, g_base = 8;
static const struct { uint16_t id; uint32_t kind; int base, limit; } kIt[6] = {
    {ELIXIR, 400000000u, 3, 12}, {ARROW, N3IT_AMMO, 13, 40}, {SHELL, N3IT_AMMO, 3, 10}, {FIRE, N3IT_AMMO, 0, 20}, {DART, 400000000u, 5, 20}, {POWDER, 400000000u, 5, 20}};
static uint8_t* Line(int i) { return g_save + LIST + i * LINE; }
static int Slot(uint16_t id) { for (int i = 0; i < LINES; ++i) if (*(uint16_t*)Line(i) == id) return i; return -1; }
static int Have(uint16_t id) { const int i = Slot(id); return i < 0 ? 0 : *(uint16_t*)(Line(i) + 4); }
static void Put(int i, uint16_t id, int n) { memset(Line(i), 0, LINE); *(uint16_t*)Line(i) = *(uint16_t*)(Line(i) + 2) = id; *(uint16_t*)(Line(i) + 4) = (uint16_t)n; }
static void Take(uint16_t id, int n) { const int i = Slot(id); CHECK(i >= 0); if (i < 0) return; const int c = Have(id) - n; if (c <= 0) memset(Line(i), 0, LINE); else *(uint16_t*)(Line(i) + 4) = (uint16_t)c; }  // the last one: the line goes
static uint8_t FKnown(uint64_t save, uint16_t id) { CHECK(save == (uint64_t)(uintptr_t)g_save); return id != POWDER; }
static int FOne(const uint8_t* l) { return *(const uint32_t*)(l + 0x18) & 0x800000 ? 1 : *(const uint16_t*)(l + 4); }
static const uint8_t* FLook(uint64_t master, uint16_t id) { CHECK(master == 0x7777); for (int i = 0; i < 6; ++i) if (kIt[i].id == id) return g_mast[i]; return 0; }
static int FBase(void) { return g_base; }
static int FLimit(const uint8_t* r) { for (int i = 0; i < 6; ++i) if (r == g_mast[i]) return *(const int*)(r + 0x100); CHECK(0); return 0; }
static void* FMake(uint8_t* d, uint16_t id, uint32_t n) { CHECK(!((uintptr_t)d & 15)); memset(d, 0, LINE); *(uint16_t*)d = *(uint16_t*)(d + 2) = id; *(uint16_t*)(d + 4) = (uint16_t)n; ++*(uint64_t*)(g_save + 8); return d; }
static void* FAdd(uint64_t ctx, uint8_t* out, const uint8_t* d, void* r9, uint8_t tell) {
    CHECK(ctx == (uint64_t)(uintptr_t)g_ctx && !r9 && !tell && !((uintptr_t)out & 15)); ++g_adds;
    const uint16_t id = *(const uint16_t*)d; int i = Slot(id);
    if (id == DART || id == POWDER) ++g_addBad;
    if (g_noAdd) return out;
    if (i < 0) { for (i = 0; *(uint16_t*)Line(i); ++i) {} Put(i, id, 0); }
    int n = Have(id) + *(const uint16_t*)(d + 4); const int m = FLimit(FLook(0x7777, id)); if (n > m) n = m;
    *(uint16_t*)(Line(i) + 4) = (uint16_t)n; return out;
}
static void PatAt(uint32_t rva, const char* p) { Bytes(rva, p); }
static void Items(int other) {  // the shrine's code as the finder meets it; other = 3.00's extra byte
    memset(At(F_STOCK), 0, 0x5000); memset(At(0x100800), 0, 0x800); g_code = 0x100800;
    PatAt(F_STOCK + 0x2B, kN3ItStock[N3IT_TABLE]); Rel(F_STOCK + 0x2E, G_DATA); U32(F_STOCK + 0x2B + 16, 0x3D8);
    PatAt(F_STOCK + 0x68, kN3ItStock[N3IT_ELIXIR]); *At(F_STOCK + 0x69) = 0xBC; *(uint16_t*)At(F_STOCK + 0x6A) = ELIXIR;
    PatAt(F_STOCK + 0x77, kN3ItStock[N3IT_KNOWN]); Rel(F_STOCK + 0x78, Jump(FKnown));
    PatAt(F_STOCK + 0x87, kN3ItOwnBase); Rel(F_STOCK + 0x8D, F_STOCK + 0x16D); *At(F_STOCK + 0x16D) = 0xE8; Rel(F_STOCK + 0x16E, Jump(FBase));
    PatAt(F_STOCK + 0x91, kN3ItStock[N3IT_COUNT]); Rel(F_STOCK + 0x98, F_COUNT);
    PatAt(F_STOCK + 0xAF, kN3ItStock[N3IT_MAKE]); Rel(F_STOCK + 0xB4, F_MAKE);
    PatAt(F_STOCK + 0xD3, kN3ItStock[N3IT_ADD]); Rel(F_STOCK + 0xD4, F_ADD);
    PatAt(F_STOCK + 0xE4, kN3ItStock[N3IT_LOOKUP]); Rel(F_STOCK + 0xE7, G_DATA); *At(F_STOCK + 0xE4 + 13) = 0x68; Rel(F_STOCK + 0xE4 + 15, Jump(FLook));
    if (other) { PatAt(F_STOCK + 0x188, kN3ItOther); U32(F_STOCK + 0x18B, OTHER); }
    { const uint32_t j = Jump(FAdd); memcpy(At(F_ADD), At(j), 12); } { const uint32_t j = Jump(FMake); memcpy(At(F_MAKE), At(j), 12); }
    PatAt(F_ADD + 0xBF4, kN3ItList); U32(F_ADD + 0xBF7, LIST); U32(F_ADD + 0xBF4 + 28, LINE); U32(F_ADD + 0xBF4 + 37, LINES);
    PatAt(F_ADD + 0xCB9, kN3ItLimit); *At(F_ADD + 0xCB9 + 9) = 0xE8; Rel(F_ADD + 0xCB9 + 17, Jump(FLimit));
    PatAt(F_COUNT + 0x4B, kN3ItOne); U32(F_COUNT + 0x4E, LINE); Rel(F_COUNT + 0x5A, Jump(FOne));
    PatAt(F_MAKE + 0xB0, kN3ItSerial); *At(F_MAKE + 0xB6) = *At(F_MAKE + 0xBE) = 8;
    Rel(F_REC + 0x325, F_STOCK);
    *(uint64_t*)At(G_DATA) = (uint64_t)(uintptr_t)g_data; g_data[0x3D8 / 8] = (uint64_t)(uintptr_t)g_tabP; g_data[0x68 / 8] = 0x7777; g_tabP[0] = (uint64_t)(uintptr_t)g_itab;
    *(uint32_t*)(g_itab + 4) = 6;
    for (int i = 0; i < 6; ++i) {
        *(uint16_t*)(g_itab + 8 + i * 12) = kIt[i].id; *(uint32_t*)(g_itab + 12 + i * 12) = (uint32_t)kIt[i].base;
        memset(g_mast[i], 0, sizeof g_mast[i]); *(uint16_t*)(g_mast[i] + 0x152) = kIt[i].id; *(uint32_t*)(g_mast[i] + 0x64) = kIt[i].kind; *(int*)(g_mast[i] + 0x100) = kIt[i].limit;
    }
    g_ctx[0] = (uint64_t)(uintptr_t)g_save;
}
static void FindAll(void) { g_it_can = 0; g_it.on = 0; Find(); }
static void Bag(int elixirs, int arrows, int shells, int fire) {
    memset(g_save, 0, SAVE); *(uint64_t*)(g_save + 8) = 5000; memset(g_save + HOUSE, 0xAB, 0x1000);
    Put(3, 0x999, 77); Put(4, DART, 1); Put(10, ELIXIR, elixirs); if (arrows) Put(11, ARROW, arrows); if (shells) Put(12, SHELL, shells); if (fire) Put(20, FIRE, fire);
    g_adds = g_addBad = g_noAdd = 0; g_base = 8; g_it.on = 0; g_rf_ask.on = 0; memset(&g_tf, 0, sizeof g_tf); g_rf_first = 0;
}
static void Mark(void) { memcpy(g_was, g_save, SAVE); }
static int Clean(void) {  // only the lines of the elixir and the ammo, and the count of items ever made, may differ
    memcpy(g_was + 8, g_save + 8, 8);
    for (int i = 0; i < LINES; ++i) {
        const uint16_t a = *(uint16_t*)Line(i), b = *(uint16_t*)(g_was + LIST + i * LINE);
#define OURS(x) ((x) == 0 || (x) == ELIXIR || (x) == ARROW || (x) == SHELL || (x) == FIRE)
        if (OURS(a) && OURS(b)) memcpy(g_was + LIST + i * LINE, Line(i), LINE);
    }
    return !memcmp(g_was, g_save, SAVE) && !g_addBad;
}
#define IS(e, a, s, f) (Have(ELIXIR) == (e) && Have(ARROW) == (a) && Have(SHELL) == (s) && Have(FIRE) == (f))
static void Ticks(int n) { while (n--) { AgainTick(); RefillTick(); } }
static void Fight(int e, int a, int s, int f) { for (int k = 0; k < 40; ++k) { if (k < e) Take(ELIXIR, 1); if (k < a) Take(ARROW, 1); if (k < s) Take(SHELL, 1); if (k < f) Take(FIRE, 1); Ticks(1); } Ticks(40); }

// ---- Training as the host
static int g_sess, g_rush, g_close, g_start, g_seq;
static int HSess(int w) { return w == N3TRIPS_SESSION_ACTIVE ? g_sess : w == N3TRIPS_SESSION_RUSH ? g_rush : 0; }
static void HClose(const char* w) { (void)w; ++g_close; g_seq = g_seq * 10 + 1; CHECK(!g_recovers); }
static void HStart(const char* w) { (void)w; ++g_start; g_seq = g_seq * 10 + 3; }
static void Host(int on) { static N3TripsHost h; memset(&h, 0, sizeof h); h.size = sizeof h; h.version = N3_TRIPS_HOST_VERSION; h.Session = HSess; h.AgainClose = HClose; h.AgainStart = HStart; TpAttach(on ? &h : 0); g_sess = on; g_rush = 0; g_close = g_start = g_seq = 0; }
static void Clear(void) { g_close = g_start = g_seq = 0; g_recovers = 0; g_skip += 2000; }

static void Rules(void) {
    int why; N3ItLedger l; N3ItBegin(&l, 1, 100); N3ItAdd(&l, 7, 2, 10, 12); N3ItAdd(&l, 7, 9, 1, 1); N3ItAdd(&l, 8, 3, 5, 0); N3ItAdd(&l, 9, 4, 9, 8); CHECK(l.n == 3);
    CHECK(N3ItGive(&l.r[0], 10, 8, 12, &why) == 0 && N3ItGive(&l.r[0], 4, 8, 12, &why) == 6 && N3ItGive(&l.r[0], 4, 12, 12, &why) == 8 && N3ItGive(&l.r[0], 0, 99, 12, &why) == 12 && !why);
    CHECK(N3ItGive(&l.r[0], 4, 8, 11, &why) == 0 && why == N3IT_LIMIT && N3ItGive(&l.r[1], 1, 8, 9, &why) == 0 && why == N3IT_NOLIMIT && N3ItGive(&l.r[2], 1, 8, 8, &why) == 0 && why == N3IT_BROKEN);
    CHECK(N3ItGive(0, 2, 8, 12, &why) == 6 && N3ItGive(0, 9, 8, 12, &why) == 0 && N3ItGive(0, 13, 8, 12, &why) == 0 && why && N3ItGive(0, 2, -1, 12, &why) == 0 && why && N3ItGive(0, -1, 8, 12, &why) == 0 && why && N3ItGive(0, 0, 8, 0, &why) == 0 && why);
    CHECK(N3ItSame(&l, 1, 105) && !N3ItSame(&l, 1, 104) && !N3ItSame(&l, 2, 106) && !N3ItSame(&l, 1, 105 + N3IT_SERIALS + 1));
    N3ItRow r = {7, 0, 2, 10, 10, 12};
    CHECK(!N3ItSee(&r, 2, 7) && !N3ItSee(&r, 2, 11) && N3ItSee(&r, 5, 11) == N3IT_MOVED && !N3ItSee(&r, 5, 11));  // told once
    r = (N3ItRow){7, 0, 2, 3, 3, 12}; CHECK(!N3ItSee(&r, -1, 0) && !N3ItSee(&r, 6, 2) && r.slot == 6);                                // used up, picked one up: another line is fine
    r = (N3ItRow){7, 0, 2, 9, 9, 12}; CHECK(N3ItSee(&r, -1, 0) == N3IT_TAKEN);
    for (int i = 0; i < 40; ++i) N3ItAdd(&l, (uint16_t)(100 + i), i, 1, 2); CHECK(l.n == N3IT_ROWS);
}
static void Training(void) {
    Host(1);
    // nothing used
    Bag(9, 20, 5, 4); Used(); T()->fight_first("Training"); Ticks(1); CHECK(g_it.on && g_it.n == 4); Mark();
    CHECK(T()->fight_again("Training", "x") == 1); CHECK(!g_close); Ticks(1); CHECK(g_seq == 13 && g_recovers == 1 && NinFull() && g_cores == 1 && !g_adds && IS(9, 20, 5, 4) && Clean());
    // ten tries: each ends with what the first one began with
    for (int k = 0; k < 10; ++k) { Clear(); Used(); Fight(9, 17, 5, k % 5); CHECK(!Have(ELIXIR) && T()->fight_again("Training", "x")); Ticks(1); CHECK(g_seq == 13 && IS(9, 20, 5, 4) && Clean() && NinFull() && ST_Q(0x58) == 2658); }
    // fewer than the game's free number at the start: the free number; more: what he had. The fire arrows have no free number
    Clear(); Bag(2, 30, 1, 1); T()->fight_first("Training"); Ticks(1); Mark(); Fight(2, 25, 1, 1); CHECK(IS(0, 5, 0, 0)); T()->fight_again("Training", "x"); Ticks(1); CHECK(IS(8, 30, 3, 1) && Clean());
    // the carry limit
    Clear(); Bag(12, 40, 10, 0); T()->fight_first("Training"); Ticks(1); Mark(); g_base = 50; Fight(1, 1, 1, 0); T()->fight_again("Training", "x"); Ticks(1); CHECK(IS(12, 40, 10, 0) && Clean());
    // pressed twice, and once more right after: one new round
    Clear(); CHECK(T()->fight_again("Training", "x") && T()->fight_again("Training", "x") && T()->fight_again(0, "x")); Ticks(1); CHECK(T()->fight_again("Training", "x")); Ticks(3); CHECK(g_seq == 13 && g_recovers == 1);
    // pressed while loading: after it. A load without an end: never
    Clear(); Loading(1); CHECK(T()->fight_again("Training", "x")); Ticks(5); CHECK(!g_seq && !g_recovers); Loading(0); Ticks(1); CHECK(g_seq == 13 && g_recovers == 1);
    Clear(); Loading(1); T()->fight_again("Training", "x"); Ticks(1); g_skip += TF_LOAD_MS; Ticks(1); Loading(0); Ticks(2); CHECK(!g_seq && !g_recovers);
    // beaten in a session: his health stands at 0
    Clear(); Used(); ST_Q(0x58) = 0; Fight(2, 0, 0, 0); T()->fight_again("Training", "player beaten"); Ticks(1); CHECK(g_seq == 13 && ST_Q(0x58) == 2658 && NinFull() && IS(12, 40, 10, 0)); Ticks(3); CHECK(g_recovers == 1);
    // nobody to take it now: the round starts all the same, the rest comes as soon as he is there
    Clear(); Used(); Player(0); T()->fight_again("Training", "x"); Ticks(1); CHECK(g_seq == 13 && !g_recovers); Player(1); Ticks(1); CHECK(g_recovers == 1 && NinFull()); Ticks(3); CHECK(g_recovers == 1);
    // the page asks for whoever is there; no session, no host: nobody
    Clear(); CHECK(T()->again_ask()); Ticks(1); CHECK(g_seq == 13); g_sess = 0; Clear(); CHECK(!T()->fight_again("Training", "x") && !T()->again_ask()); Ticks(1); CHECK(!g_seq); g_sess = 1; g_rush = 1; CHECK(!T()->again_ask()); Host(0); CHECK(!T()->fight_again("Training", "x"));
    // online: nothing at all
    Host(1); Clear(); Used(); Bag(9, 20, 5, 4); T()->fight_first("Training"); Ticks(1); Fight(3, 0, 0, 0); Mark(); *(int*)(g_pm + 0x34) = 1; T()->fight_again("Training", "x"); Ticks(3); CHECK(!g_recovers && !g_adds && Have(ELIXIR) == 6 && Clean()); *(int*)(g_pm + 0x34) = 0; g_rf_ask.on = 0;
    Host(0);
}
static void NotOurs(void) {  // sold, stored, swapped, another limit, another save, another mode: left alone, the rest still comes back
    Host(1);
#define NEW(e, a, s, f) (Clear(), Used(), Bag(e, a, s, f), T()->fight_first("Training"), Ticks(1), Mark())
#define AGAIN() (T()->fight_again("Training", "x"), Ticks(1))
    NEW(9, 20, 5, 4); memset(Line(11), 0, LINE); Ticks(1); Fight(2, 0, 2, 0); Mark(); AGAIN(); CHECK(IS(9, 0, 5, 4) && Clean());                     // the arrows are gone from the bag
    NEW(9, 20, 5, 4); *(uint16_t*)(Line(11) + 4) = 9; Fight(1, 0, 0, 0); AGAIN(); CHECK(IS(9, 9, 5, 4)); AGAIN(); Clear(); AGAIN(); CHECK(Have(ARROW) == 9);  // eleven sold at once
    T()->fight_first("Training"); Ticks(1); Fight(0, 3, 0, 0); Clear(); AGAIN(); CHECK(Have(ARROW) == 13);                                              // the next fight begins anew: back to the free number
    NEW(9, 20, 5, 4); memcpy(Line(40), Line(11), LINE); memset(Line(11), 0, LINE); Ticks(2); Take(ARROW, 2); AGAIN(); CHECK(Have(ARROW) == 18);          // another line
    NEW(9, 20, 5, 4); Put(11, 0x998, 6); Mark(); Ticks(2); AGAIN(); CHECK(Have(ARROW) == 0 && Have(0x998) == 6 && Clean());                             // another item stands there now
    NEW(9, 20, 5, 4); Fight(3, 3, 0, 0); *(int*)(g_mast[0] + 0x100) = 14; AGAIN(); CHECK(IS(6, 20, 5, 4)); *(int*)(g_mast[0] + 0x100) = 12;               // the limit changed
    NEW(9, 20, 5, 4); Fight(3, 12, 0, 0); *(uint64_t*)(g_save + 8) = 90; AGAIN(); CHECK(IS(8, 13, 5, 4));                                             // another save: only the free number
    NEW(9, 20, 5, 4); *(int*)(g_mast[1] + 0x100) = 0; Fight(0, 9, 0, 0); AGAIN(); CHECK(Have(ARROW) == 11); *(int*)(g_mast[1] + 0x100) = 40;              // no limit known
    // crash between the fight and the refill: the tool knows nothing any more
    NEW(9, 20, 5, 4); Fight(9, 15, 5, 4); memset(&g_it, 0, sizeof g_it); g_it_can = 0; g_rf_can = -1; Find(); Mark(); AGAIN(); CHECK(IS(8, 13, 3, 0) && Clean());
    // the game's add does nothing, or faults: told, and never again
    NEW(9, 20, 5, 4); Fight(1, 0, 0, 0); g_noAdd = 1; AGAIN(); CHECK(g_it_can == 0 && Have(ELIXIR) == 8 && g_adds == 1); Clear(); AGAIN(); CHECK(g_adds == 1 && g_seq == 13 && NinFull()); FindAll();
    NEW(9, 20, 5, 4); Fight(1, 0, 0, 0); g_it_at.add = (const uint8_t*)0x10; AGAIN(); CHECK(g_it_can == 0 && g_seq == 13); FindAll();
    NEW(9, 20, 5, 4); g_ctx[0] = 0x10; Ticks(3); AGAIN(); CHECK(g_seq == 13); g_ctx[0] = (uint64_t)(uintptr_t)g_save; FindAll();
    NEW(9, 20, 5, 4); g_tabP[0] = 0x10; AGAIN(); CHECK(g_it_can == 0 && g_seq == 13); g_tabP[0] = (uint64_t)(uintptr_t)g_itab; FindAll();
    Host(0);
}
static void RushRuns(void) {
    static ArenaRow r; r.mission = 0x34; r.chr = 5; r.world = 0xB1; snprintf(r.id, sizeof r.id, "R0034"); snprintf(r.kind, sizeof r.kind, "arena");
    Clear(); Used(); Bag(10, 20, 2, 0); Mark(); CHECK(T()->refill("BossRush", 1)); Ticks(1); CHECK(IS(10, 20, 3, 0) && g_recovers == 1 && NinFull() && Clean());  // a new run begins full
    // between its bosses nothing comes back
    Used(); Fight(4, 8, 3, 0); g_adds = 0; g_tp_rush_place = 1; FightNowPlace(&r); g_tp_rush_place = 0; Ticks(50); CHECK(!g_recovers && !NinFull() && !g_adds && IS(6, 12, 0, 0));
    // the end of the run, and Fight again there: by its own page, by the older question, by another mod's page
    for (int k = 0; k < 3; ++k) {
        Clear(); Used(); T()->again_offer("BossRush", 1);
        CHECK(!T()->again_take("BossRush")); CHECK(k == 0 ? T()->fight_again("BossRush", "Return page") : k == 1 ? T()->again_ask() : T()->fight_again(0, "Return page"));
        CHECK(T()->fight_again("BossRush", "Return page")); CHECK(!T()->again_take("BossRush")); Ticks(1); CHECK(!T()->again_take("Training") && T()->again_take("BossRush") && !T()->again_take("BossRush"));
        CHECK(!g_recovers); T()->again_offer("BossRush", 0); T()->refill("BossRush", 1); Ticks(2); CHECK(g_recovers == 1 && NinFull() && IS(10, 20, 3, 0) && Clean()); Fight(1, 9, 0, 0);
    }
    // the run asked again cannot start: nothing is given, and the next press works
    Clear(); T()->fight_again("BossRush", "x"); Ticks(1); CHECK(T()->again_take("BossRush")); Ticks(20); CHECK(!g_recovers); g_skip += 1500; CHECK(T()->fight_again("BossRush", "x")); Ticks(1); CHECK(T()->again_take("BossRush")); T()->refill("BossRush", 1); Ticks(1); CHECK(g_recovers == 1);
    // a new run from the menu instead: it begins with what he has now
    Clear(); Fight(1, 2, 0, 0); g_skip += 1500; T()->refill("BossRush", 1); Ticks(1); CHECK(IS(9, 18, 3, 0)); Fight(3, 8, 0, 0); Clear(); T()->fight_again("BossRush", "x"); Ticks(1); T()->again_take("BossRush"); T()->refill("BossRush", 1); Ticks(1); CHECK(IS(9, 18, 3, 0));
    // a run that ended at once takes its wish back
    Clear(); Loading(1); T()->refill("BossRush", 1); Ticks(1); T()->refill("BossRush", 0); Loading(0); Ticks(2); CHECK(!g_recovers);
    // nobody answers
    Clear(); T()->fight_again("BossRush", "x"); Ticks(1); g_skip += TF_TAKE_MS; Ticks(1); CHECK(!T()->again_take("BossRush") && !g_recovers);
}
static void Matches(void) {  // a fight that loads its mission: the game's own refill comes first, ours after it
    N3TripReq q; memset(&q, 0, sizeof q); q.size = sizeof q; q.boss_mission = 0x1CBC; q.arena_mission = 0x1CBC; snprintf(q.owner, sizeof q.owner, "BossMatches");
#define LOAD(e) do { Ticks(3); Loading(1); Ticks(3); Loading(0); if (Have(ELIXIR) < (e)) { if (Slot(ELIXIR) < 0) Put(10, ELIXIR, 0); *(uint16_t*)(Line(10) + 4) = (e); } Ticks(3); } while (0)
    Clear(); Used(); Bag(3, 20, 5, 4); T()->trip_began(&q); Ticks(10); CHECK(!g_it.on);  // still at home
    LOAD(8); CHECK(!g_it.on); g_skip += N3RF_STAND_MS; Ticks(1); CHECK(g_it.on && !g_recovers && IS(8, 20, 5, 4));  // the first try: remembered, nothing given
    for (int k = 0; k < 3; ++k) {
        Clear(); Used(); Fight(6, 16, 0, 2); Mark(); CHECK(T()->fight_again("BossMatches", "x")); Ticks(1); CHECK(T()->again_take("BossMatches")); T()->trip_began(&q); LOAD(8); CHECK(!g_recovers && Have(ARROW) == 4);
        g_skip += N3RF_STAND_MS; Ticks(1); CHECK(g_recovers == 1 && NinFull() && IS(8, 20, 5, 4) && Clean()); Ticks(5); CHECK(g_recovers == 1);
    }
    Clear(); Fight(0, 6, 0, 0); T()->trip_began(&q); LOAD(8); g_skip += N3RF_STAND_MS; Ticks(1); CHECK(!g_recovers && IS(8, 14, 5, 4) && N3ItFind(&g_it, ARROW)->start == 14);  // a new Fight now from the list
    // in place, inside an arena session
    static ArenaRow r; r.mission = 0x35; r.chr = 5; r.world = 0xB1; snprintf(r.id, sizeof r.id, "R0035"); snprintf(r.kind, sizeof r.kind, "arena");
    Clear(); Used(); Take(ELIXIR, 3); FightNowPlace(&r); CHECK(g_recovers == 1 && NinFull() && Have(ELIXIR) == 8 && g_it.on);
}
// A mode asks for the parts it wants, and gets nothing else
static void Parts(void) {
    Host(1); CHECK(T()->hdr.version >= 16 && N3_SVC_HAS(T(), N3TripsApi, refill_parts));
    for (uint32_t p = 0; p <= N3REFILL_ALL; ++p) {
        Clear(); Bag(10, 20, 5, 4); ST_F(ARTS) = 300; ST_F(AMR + 0x14) = 30; T()->fight_again("Training", "x"); Ticks(1); T()->fight_first("Training"); Ticks(1);  // the fight begins
        Used(); ST_F(ARTS) = 100; ST_F(AMR + 0x14) = 10; Fight(1, 5, 0, 0); const uint32_t core = *(uint32_t*)(g_inv + CORES + 4); const int nin = NinFull(); g_recovers = 0;
        CHECK(!nin && core != 3); CHECK(T()->refill_parts("Training", p) == (p != 0));
        CHECK(g_recovers == !!(p & N3REFILL_BODY)); CHECK(NinFull() == !!(p & N3REFILL_NINJUTSU)); CHECK((*(uint32_t*)(g_inv + CORES + 4) == 3) == !!(p & N3REFILL_CORES));
        CHECK((ST_F(AMR + 0x14) == 30) == !!(p & N3REFILL_GAUGES) && ST_F(ARTS) == 100); CHECK(IS(10, 20, 5, 4) == !!(p & N3REFILL_ITEMS));
    }
    CHECK(T()->refill_parts(0, ~31u) == 0);
}
static void Trials(void) {  // the same few seconds over and over: every try begins the same
#define TRY(name) T()->try_again(name)
#define FULL (ST_Q(0x58) == 2658 && ST_F(0xAC) == 300 && NinFull())
    Host(1); CHECK(T()->hdr.version >= 15 && N3_SVC_HAS(T(), N3TripsApi, try_end));
    CHECK(TRY("ComboTrials") == 0 && TRY("") == 0 && TRY(0) == 0 && T()->try_begin("") == 0 && T()->try_begin(0) == 0);
    // half, full and empty gauges at the start; each try ends with more or with less
    static const float g[3][2] = {{500, 50}, {1000, 100}, {0, 0}};
    for (int k = 0; k < 3; ++k) {
        Clear(); Used(); Bag(5, 20, 5, 4); ST_F(ARTS) = g[k][0]; ST_F(AMR + 0x14) = g[k][1]; CHECK(T()->try_begin("ComboTrials") == 1 && !g_recovers); Mark();
        for (int i = 0; i < 10; ++i) {
            Used(); ST_F(ARTS) = (float)(i * 100); ST_F(AMR + 0x14) = (float)(i * 10); Fight(i % 5, i, i % 3, i % 4); g_recovers = 0;
            CHECK(TRY("ComboTrials") == 1); CHECK(g_recovers == 1 && FULL && *(uint32_t*)(g_inv + CORES + 4) == 3 && ST_F(ARTS) == (float)(i * 100) && ST_F(AMR + 0x14) == g[k][1]);
            CHECK(IS(8, 20, 5, 4) && Clean());  // the game's free number of elixirs is more than he had
        }
    }
    // his most is lower now, or a number is broken
#define AMOST (*(int*)(g_st + AMR + 0x18))
    ST_F(ARTS) = 700; ST_F(AMR + 0x14) = 70; T()->try_begin("ComboTrials"); ST_F(AMR + 0x14) = 1; AMOST = 60; TRY("ComboTrials"); CHECK(ST_F(AMR + 0x14) == 60); AMOST = 100; TRY("ComboTrials"); CHECK(ST_F(AMR + 0x14) == 70);
    ST_F(AMR + 0x14) = -5; TRY("ComboTrials"); CHECK(ST_F(AMR + 0x14) == -5 && ST_F(ARTS) == 700); ST_F(ARTS) = 20; ST_F(AMR + 0x14) = 10;
    // the fight that runs beside it keeps its own numbers
    Clear(); Used(); Bag(10, 20, 5, 4); ST_F(ARTS) = 300; ST_F(AMR + 0x14) = 30; T()->fight_again("Training", "x"); Ticks(1); T()->fight_first("Training"); Ticks(1);
    Fight(1, 5, 0, 0); ST_F(ARTS) = 100; ST_F(AMR + 0x14) = 12; T()->try_begin("ComboTrials"); Mark(); Fight(1, 5, 0, 0); ST_F(ARTS) = 900; ST_F(AMR + 0x14) = 90; TRY("ComboTrials"); CHECK(IS(9, 15, 5, 4) && ST_F(ARTS) == 900 && ST_F(AMR + 0x14) == 12 && Clean());
    Clear(); T()->fight_again("Training", "x"); Ticks(1); CHECK(IS(10, 20, 5, 4) && ST_F(AMR + 0x14) == 30 && ST_F(ARTS) == 900); TRY("ComboTrials"); CHECK(ST_F(ARTS) == 900 && ST_F(AMR + 0x14) == 12 && IS(10, 20, 5, 4));
    // sold in between, another save, a crash: as at Fight again
    T()->try_begin("ComboTrials"); *(uint16_t*)(Line(11) + 4) = 5; Ticks(1); TRY("ComboTrials"); CHECK(Have(ARROW) == 5);
    Bag(9, 20, 5, 4); T()->try_begin("ComboTrials"); Fight(3, 12, 0, 0); { const uint64_t was = *(uint64_t*)(g_save + 8); *(uint64_t*)(g_save + 8) = 90; TRY("ComboTrials"); CHECK(IS(8, 13, 5, 4)); *(uint64_t*)(g_save + 8) = was; }
    // the last arrow and the last fire arrow: they come back though their line is gone
    Bag(9, 14, 5, 1); T()->try_begin("ComboTrials"); Ticks(20); Fight(0, 14, 0, 1); CHECK(Slot(ARROW) < 0 && Slot(FIRE) < 0); TRY("ComboTrials"); CHECK(IS(9, 14, 5, 1));
    // not his, over, no player, online, inside a Boss Rush
    Used(); Bag(9, 20, 5, 4); T()->try_begin("ComboTrials"); g_recovers = 0; CHECK(!TRY("Training")); T()->try_end("Training"); CHECK(TRY("ComboTrials") == 1);
    g_recovers = 0; g_rush = 1; Fight(2, 2, 0, 0); CHECK(TRY("ComboTrials") == -1 && T()->try_begin("ComboTrials") == -1 && !g_recovers && IS(7, 18, 5, 4)); g_rush = 0;
    Player(0); CHECK(T()->try_begin("ComboTrials") == -1 && !TRY("ComboTrials")); Player(1);
    *(int*)(g_pm + 0x34) = 1; CHECK(T()->try_begin("ComboTrials") == -1 && !TRY("ComboTrials") && !g_recovers && IS(7, 18, 5, 4)); *(int*)(g_pm + 0x34) = 0;
    Loading(1); CHECK(!TRY("ComboTrials")); Loading(0); CHECK(TRY("ComboTrials") == 1 && IS(9, 20, 5, 4)); T()->try_end("ComboTrials"); CHECK(!TRY("ComboTrials"));
    { const LONG can = g_rf_can; g_rf_can = 0; CHECK(T()->try_begin("ComboTrials") == 0); g_rf_can = can; }  // not on this game version: the mod's own
    Host(0);
}
static void Versions(void) {
    Host(1);
    for (int other = 0; other < 2; ++other) {  // 0 = as 2.02, 1 = as 3.00
        Items(other); FindAll(); CHECK(g_it_can == 1 && g_it_at.elixir == ELIXIR && g_it_at.other == (other ? OTHER : 0)); NEW(9, 20, 5, 4); Fight(5, 5, 5, 4); AGAIN(); CHECK(IS(9, 20, 5, 4) && Clean());
    }
    NEW(9, 20, 5, 4); Fight(5, 0, 0, 0); g_save[OTHER] = 1; AGAIN(); CHECK(Have(ELIXIR) == 4 && !g_adds && g_seq == 13 && NinFull()); g_save[OTHER] = 0;  // a mode with its own elixir
    static const uint32_t gone[] = {F_STOCK + 0x2B, F_STOCK + 0x68, F_STOCK + 0x77, F_STOCK + 0x91, F_STOCK + 0xAF, F_STOCK + 0xD3, F_STOCK + 0xE4, F_STOCK + 0x16D, F_ADD + 0xBF4, F_ADD + 0xCB9, F_COUNT + 0x4B, F_MAKE + 0xB0, F_REC + 0x300};
    for (int i = 0; i < 13; ++i) {  // each place on its own not found: no item is touched, the fight starts and the rest comes back
        const uint8_t was = *At(gone[i]); *At(gone[i]) = 0x90; FindAll(); CHECK(g_it_can == 0 && g_rf_can > 0);
        NEW(9, 20, 5, 4); Fight(5, 5, 0, 0); Mark(); AGAIN(); CHECK(!g_adds && IS(4, 15, 5, 4) && Clean() && g_seq == 13 && NinFull() && ST_Q(0x58) == 2658); *At(gone[i]) = was;
    }
    memcpy(At(F_STOCK + 0x1A0), At(F_STOCK + 0xD3), 16); FindAll(); CHECK(g_it_can == 0); memset(At(F_STOCK + 0x1A0), 0, 16);  // two places: not trusted
    U32(F_COUNT + 0x4E, LINE + 8); FindAll(); CHECK(g_it_can == 0); U32(F_COUNT + 0x4E, LINE); FindAll(); CHECK(g_it_can == 1);
    // the whole recovery is not found: Fight again still starts the round
    *At(F_RECALL + 0x34) = 0x90; memset(At(DATA + 0x11), 0, 26); FindAll(); NEW(9, 20, 5, 4); Fight(5, 0, 0, 0); AGAIN(); CHECK(g_seq == 13 && !g_recovers && !g_adds);
    Host(0);
}
int main(void) {
    if (Setup()) return 2;
    g_save = (uint8_t*)calloc(1, SAVE); g_was = (uint8_t*)calloc(1, SAVE); if (!g_save || !g_was) return 2;
    Items(0); FindAll(); CHECK(g_rf_can == 15 && g_it_can == 1); if (g_it_can != 1) { printf("FAIL: items not found\n"); return 1; }
    CHECK(T()->hdr.version >= 14 && N3_SVC_HAS(T(), N3TripsApi, fight_again) && N3_SVC_HAS(T(), N3TripsApi, fight_first));
    Rules(); Training(); NotOurs(); RushRuns(); Matches(); Parts(); Trials(); Versions();
    printf("%s trips_again_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    return g_f != 0;
}
