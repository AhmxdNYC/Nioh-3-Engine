// trips_scroll_test.c - Picture Scrolls in the tool (trips_scroll_map.h, trips_scroll_game.h), the whole tool on a made-up game: the scroll map is
// put back on every way out, the empty arena's course, and that nothing of it reaches the save. Exit 0 = PASS.
#define main keepgear_main
#include "trips_keepgear_test.c"  // the fake game image, its script table and bindings
#undef main
enum { SCROLL = 0xCC96, HOME = 0x1CBC, RECS = 20, SLOTS = 41 };
static const uint8_t kBytes[RECS] = {0xD4, 0x8E, 0xA3, 0xD1, 0x0B, 0x79, 0x2D, 0x37, 0x57, 0x2C, 0xD8, 0x74, 0xEE, 0x63, 0x08, 0xB9, 0x40, 0x45, 0x64, 0xFB};
static uint8_t g_map[SLOTS * 8], g_orig[SLOTS * 8]; static int g_failWrite, g_failRead;
static int Wr(void* d, const void* s, size_t n) { if (g_failWrite == 1) return 0; if (g_failWrite == 2) { memcpy(d, s, n / 2); return 0; } memcpy(d, s, n); return 1; }
static int Rd_(void* d, const void* s, size_t n) { if (g_failRead) return 0; memcpy(d, s, n); return 1; }
static uint32_t Hash(uint8_t b) { const uint32_t h = b * 9u; return (((h >> 11) ^ h) * 0x8001u) % SLOTS; }
static void MapMake(void) {
    memset(g_map, 0, sizeof g_map); for (int i = 0; i < SLOTS; ++i) g_map[i * 8] = 0xFF;
    for (uint32_t i = 0; i < RECS; ++i) { int s = (int)Hash(kBytes[i]); while (g_map[s * 8] != 0xFF) s = (s + 1) % SLOTS; g_map[s * 8] = kBytes[i]; memcpy(g_map + s * 8 + 4, &i, 4); }
    memcpy(g_orig, g_map, sizeof g_map);
}
#define SAME() (!memcmp(g_map, g_orig, sizeof g_map))
static void MapRules(void) {
    static TmPatch m; MapMake();
    CHECK(TmRedirect(&m, g_map, SLOTS, 0xFF, 7, RECS, Wr, Rd_));
    int all = 1; for (int i = 0; i < SLOTS; ++i) { uint32_t r; memcpy(&r, g_map + i * 8 + 4, 4); all &= r == 7 && (!i || g_map[i * 8] == g_orig[i * 8]); }
    CHECK(all && g_map[0] != 0xFF);
    for (uint32_t picked = 0; picked < RECS; ++picked) {  // the game's steps: a record from the key -> the first slot naming it, else slot 0 -> byte -> record
        int hit = 0; for (int i = 0; i < SLOTS; ++i) { uint32_t r; memcpy(&r, g_map + i * 8 + 4, 4); if (r == picked) { hit = i; break; } }
        const uint8_t b = g_map[hit * 8]; uint32_t rec = ~0u; int pos = (int)Hash(b);
        for (int k = 0; k < SLOTS; ++k, pos = (pos + 1) % SLOTS) { if (g_map[pos * 8] == b) { memcpy(&rec, g_map + pos * 8 + 4, 4); break; } if (g_map[pos * 8] == 0xFF) break; }
        CHECK(b != 0xFF && rec == 7);
    }
    CHECK(!TmRedirect(&m, g_map, SLOTS, 0xFF, 3, RECS, Wr, Rd_));   // one at a time
    CHECK(TmRestore(&m, Wr, Rd_) == 0 && SAME() && TmRestore(&m, Wr, Rd_) == -1);
    CHECK(!TmRedirect(&m, g_map, SLOTS, 0xFF, RECS, RECS, Wr, Rd_) && SAME());
    for (g_failWrite = 1; g_failWrite <= 2; ++g_failWrite) {        // the write failed, whole or half way: owned, and put back when it works again
        CHECK(!TmRedirect(&m, g_map, SLOTS, 0xFF, 2, RECS, Wr, Rd_) && m.active);
        const int keep = g_failWrite; const int r = TmRestore(&m, Wr, Rd_);
        g_failWrite = 0;
        if (keep == 1) CHECK(r == 0 && SAME()); else { CHECK(r == -3 && m.active && m.conflict); memset(&m, 0, sizeof m); MapMake(); }  // half written bytes are nobody's: never guessed at
        g_failWrite = keep;
    }
    g_failWrite = 0;
    CHECK(TmRedirect(&m, g_map, SLOTS, 0xFF, 2, RECS, Wr, Rd_)); g_failRead = 1; CHECK(TmRestore(&m, Wr, Rd_) == -4 && m.active); g_failRead = 0;
    g_map[5 * 8 + 1] ^= 1; CHECK(TmRestore(&m, Wr, Rd_) == -3 && m.active && m.conflict);  // another owner's bytes stay
    // the net under every user
    TmWatch w = {1000, 0, 0};
    CHECK(!TmWatchStep(&w, 200000, 0, 0) && !TmWatchStep(&w, 500000, 0, 1) && TmWatchStep(&w, 241000, 0, 0));
    w = (TmWatch){1000, 0, 0}; CHECK(!TmWatchStep(&w, 9000, 1, 0) && !TmWatchStep(&w, 900000, 1, 0) && !TmWatchStep(&w, 900100, 0, 0) && !TmWatchStep(&w, 910000, 0, 1) && !TmWatchStep(&w, 911000, 0, 0) && !TmWatchStep(&w, 930000, 0, 0) && TmWatchStep(&w, 931000, 0, 0));
}
static int Loop(SaState* s, SaIn i, uint32_t ms, int want) {  // a tick every 100 ms: how often `want` came
    int n = 0; const uint32_t end = i.now + ms; for (; (int32_t)(end - i.now) > 0; i.now += 100) n += SaStep(s, &i) == want; return n;
}
static void Course(void) {
    SaState s; SaIn i;
    const SaIn home = {1000, 0, 0, 0, 1, SL_OTHER, 0};
#define AT(t, sc, ld, pl, lv) (i = (SaIn){t, sc, ld, 0, pl, lv, 0}, SaStep(&s, &i))
    // asked for: 30 s without a load, 180 s of loading; then it stays protected until the request is gone and home has stood for 5 s
    SaBegin(&s, SA_LOADING, 1000); CHECK(Loop(&s, home, 29000, SE_NEVER) == 0);
    { SaIn p = home; p.now = 30000; p.paused = 1; CHECK(Loop(&s, p, 600000, SE_NEVER) == 0 && s.st == SA_LOADING); p.paused = 0; p.now = 630000; p.queued = 1; CHECK(Loop(&s, p, 3000, SE_NEVER) == 1 && s.st == SA_LATE);  // a pause is no waiting
      p.now = 640000; CHECK(Loop(&s, p, 600000, SE_OVER) == 0 && s.st == SA_LATE);  // still in the queue
      p.now = 1300000; p.queued = 0; p.live = SL_UNKNOWN; CHECK(Loop(&s, p, 60000, SE_OVER) == 0); p.now = 1400000; p.live = SL_TRIP; CHECK(Loop(&s, p, 60000, SE_OVER) == 0);
      p.now = 1500000; p.live = SL_OTHER; p.player = 0; CHECK(Loop(&s, p, 60000, SE_OVER) == 0); p.now = 1600000; p.player = 1; CHECK(Loop(&s, p, 4000, SE_OVER) == 0); p.now = 1604000; CHECK(Loop(&s, p, 2000, SE_OVER) == 1 && s.st == SA_OFF); }
    SaBegin(&s, SA_LOADING, 1000); { SaIn l = home; l.loading = 1; l.player = 0; CHECK(Loop(&s, l, 179000, SE_NEVER) == 0); l.now = 180000; CHECK(Loop(&s, l, 3000, SE_NEVER) == 1 && s.st == SA_LATE); CHECK(AT(200000, 1, 1, 0, SL_TRIP) == SE_ENTERED && s.st == SA_IN); }  // it opens late: the same trip
    SaBegin(&s, SA_LOADING, 1000); { SaIn g = home; g.now = 500000; CHECK(SaStep(&s, &g) == SE_NONE); }  // nothing ticked for minutes: no waiting either
    SaBegin(&s, SA_LOADING, 1000);
    CHECK(AT(9000, 1, 1, 0, SL_TRIP) == SE_ENTERED && AT(9100, 1, 1, 0, SL_TRIP) == SE_NONE && AT(12000, 1, 0, 1, SL_TRIP) == SE_WARP && AT(13000, 1, 0, 1, SL_TRIP) == SE_NONE && AT(16000, 1, 0, 1, SL_TRIP) == SE_WARP && AT(20000, 1, 0, 1, SL_TRIP) == SE_PLACED);
    CHECK(AT(900000, 1, 0, 1, SL_TRIP) == SE_NONE);                                       // stays as long as the player likes, and moves nobody again
    CHECK(AT(900100, 1, 1, 0, SL_TRIP) == SE_NONE && AT(905000, 1, 0, 1, SL_TRIP) == SE_WARP && AT(909100, 1, 0, 1, SL_TRIP) == SE_WARP && AT(913200, 1, 0, 1, SL_TRIP) == SE_PLACED);  // a death reloads inside: the same trip, on the spot again
    for (int sc = -1; sc <= 0; ++sc) { SaIn g = {920000, sc, 0, 0, 1, SL_TRIP, 0}; CHECK(Loop(&s, g, 60000, SE_LEFT) == 0 && s.st == SA_IN); g.live = SL_UNKNOWN; CHECK(Loop(&s, g, 60000, SE_LEFT) == 0); }  // the flag is off or not readable, the trip's mission runs
    CHECK(AT(990000, 0, 1, 0, SL_OTHER) == SE_NONE && AT(999000, 0, 0, 1, SL_OTHER) == SE_NONE && AT(999600, 0, 0, 1, SL_OTHER) == SE_LEFT);  // home
    SaBegin(&s, SA_WANTED, 1000); i = home; i.now = 2000; i.paused = 1; CHECK(SaStep(&s, &i) == SE_NONE); i.paused = 0; CHECK(SaStep(&s, &i) == SE_SAVE && s.st == SA_SAVING);
    for (int p = 0; p < 2; ++p) { SaBegin(&s, SA_WANTED, 1000); i = home; i.now = 16001; i.paused = p; CHECK(SaStep(&s, &i) == SE_GIVE_UP); }
}
static int Title(int in, int player, int loading, int gm, uint32_t ms) { StState s; memset(&s, 0, sizeof s); for (uint32_t t = 0; t <= ms; t += 250) if (StStep(&s, 5000 + t, player, loading, gm, in)) return (int)t; return -1; }
static void TitleRule(void) {
    CHECK(Title(1, 1, 0, 1, 60000) == -1 && Title(1, 0, 1, 1, 600000) == -1);             // in the world; a long load
    CHECK(Title(1, 0, 0, 1, 60000) == 2000 && Title(0, 0, 0, 1, 60000) == 10000);
    CHECK(Title(1, 0, 0, 0, 60000) == 10000 && Title(1, 0, 1, 0, 60000) == 10000);        // the game state is not readable
    StState s; memset(&s, 0, sizeof s); CHECK(!StStep(&s, 5000, 0, 0, 0, 1) && !StStep(&s, 7100, 0, 0, 0, 1) && StStep(&s, 7300, 1, 0, 1, 1));  // ... and then a player again: a save was loaded
    memset(&s, 0, sizeof s); CHECK(!StStep(&s, 5000, 0, 0, 0, 1) && !StStep(&s, 5500, 1, 0, 1, 1) && !StStep(&s, 5600, 0, 0, 1, 1) && !StStep(&s, 7500, 1, 0, 1, 1));  // short gaps
}
static void SaveRule(void) {
    SwState s; SwIn i = {10000, 0, 0, 5, 5};
#define SW(t) (i.now = (t), SwStep(&s, &i))
    memset(&s, 0, sizeof s); s.t0 = 10000; CHECK(SW(10500) == SW_WAIT && SW(11000) == SW_ASK && SW(11100) == SW_WAIT && s.seq == 5);
    i.begun = 6; i.busy = 1; i.tLast = 11200; CHECK(SW(11300) == SW_WAIT); i.busy = 0; i.okSeq = 6; i.tLast = 11400; CHECK(SW(11500) == SW_WAIT && SW(12500) == SW_DONE);
    memset(&s, 0, sizeof s); s.t0 = 20000; i.tLast = 0; CHECK(SW(21000) == SW_ASK && SW(24900) == SW_WAIT && SW(25000) == SW_ASK && SW(29000) == SW_ASK && SW(33000) == SW_FAILED);  // the game never writes
    memset(&s, 0, sizeof s); s.t0 = 40000; i.busy = 1; CHECK(SW(69000) == SW_WAIT && SW(70000) == SW_FAILED && !s.asked);  // a save that was already running is not ours
    SwWriters w; memset(&w, 0, sizeof w); CHECK(!SwFresh(&w, 50000)); w.begun = w.okSeq = 3; w.okAt = w.last = 50000;
    CHECK(!SwFresh(&w, 50500) && SwFresh(&w, 51000) && SwFresh(&w, 69999) && !SwFresh(&w, 70000)); w.begun = 4; CHECK(!SwFresh(&w, 52000)); w.begun = 3; w.busy = 1; CHECK(!SwFresh(&w, 52000));  // a later one failed or runs
}
// ---- the made-up game
static uint8_t g_ch[0x4000], g_ms[0x100], g_tabT[0x40], g_tabB[8 + RECS * 0x34], g_tabM[0x20], g_net[0x200], g_pmo[0x40]; static uint64_t g_cm[1], g_db[0x200], g_msm[2];
static uint32_t g_saveErr; static uint8_t* g_game; static int g_reqs, g_reqMode, g_returns, g_saves, g_baks, g_autos; static uint32_t g_reqSeed, g_reqStart; static uint64_t g_reqRef;
#define MIS (*(uint32_t*)(g_ms + 0x28))
static uint8_t FakeTier(uint32_t table, uint32_t seed) { (void)table; return (uint8_t)(seed % 3); }
static uint8_t FakeDraw(uint32_t kind, uint32_t table, uint32_t seed, uint32_t tier) { return kind == 1 && table == 0 && tier == seed % 3 ? kBytes[(seed * 7u) % RECS] : 0; }
static void FakeEmaki(uint64_t ref, const uint8_t* key, uint32_t start, const uint32_t* p) {
    GAME_ALIGNED(p, 16);  // 24BAA37
    uint8_t* q = (uint8_t*)(B + 0x45BC420); const uint64_t mode = 2; const uint32_t m = SCROLL;
    ++g_reqs; memcpy(&g_reqSeed, key, 4); g_reqRef = ref; g_reqStart = start;
    if (g_reqMode == 1) return;                             // the game did not queue it
    memcpy(q + 4, &m, 4); memcpy(q + 0xC, &start, 4); memcpy(q + 0x14, &mode, 8); memcpy(q + 0x20, key, 12); memcpy(q + 0x30, &ref, 8);
}
static void FakeReturn(const uint32_t* p, uint8_t f) { GAME_ALIGNED(p, 16); g_returns += f == 1; }
static uint32_t g_disk, g_bakAt[2];  // which save is in SAVEDATA.BIN, and in the BACKUP.BIN of the two folders (0 = no file)
static uint8_t FakeSave(void* a, void* b, void* c, uint32_t n, uint32_t* e) { (void)a; (void)b; (void)c; (void)n; ++g_saves; if (!g_saveErr) g_disk = (uint32_t)g_saves; *e = g_saveErr; return !g_saveErr; }
static uint8_t* SiteFn2(uint32_t rva) { const uint8_t* p = (const uint8_t*)(B + rva); int32_t r; memcpy(&r, p + 1, 4); return (uint8_t*)(p + 5 + (intptr_t)r); }
static uint8_t FakeBak(void* a, void* b, void* c, uint32_t n) { (void)b; (void)n; ++g_baks; g_bakAt[(uintptr_t)a - 1] = *(uint32_t*)c; return 1; }
// 3.00.x's two other backup functions, as code that runs: the game's own start (common/writer_calls.h), then out again and into these
enum { WRITER = 0x421000, ROLL = 0x2268250, RESTORE = 0x226DA50, ROLL1 = 0x56956F, ROLL2 = 0x5695E3, REST1 = 0x2271396, UNKNOWN = 0x2270000 };
static int g_rolls, g_restores; static uint8_t FakeRoll(void) { ++g_rolls; return 1; } static uint8_t FakeRest(void) { ++g_restores; return 1; }
static uint8_t* Put(uint8_t* p, const char* hex) { WcPat x; WcParse(hex, &x); memcpy(p, x.b, x.n); return p + x.n; }
static void WriterCode(void) {
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)(B + 0x100); nt->FileHeader.NumberOfSections = 1; nt->FileHeader.SizeOfOptionalHeader = sizeof nt->OptionalHeader;
    IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt); s->VirtualAddress = 0x1000; s->Misc.VirtualSize = 0x2800000; s->Characteristics = IMAGE_SCN_MEM_EXECUTE;
    IMAGE_DATA_DIRECTORY* d = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION]; uint32_t* f = (uint32_t*)(B + 0x2900000); d->VirtualAddress = 0x2900000; d->Size = 24;
    f[0] = ROLL; f[1] = ROLL + 0x1BE; f[3] = RESTORE; f[4] = RESTORE + 0x443;
    uint8_t* p = Put((uint8_t*)(B + WRITER), WC_WRITER_3); *p++ = 0;                      // no folder: straight out
    p = Put(p, "48 83 C4 30 5F 48 8B 5C 24 10 48 8B 6C 24 18 48 8B 74 24 20"); Jump((uintptr_t)p, (void*)FakeBak);
    p = Put((uint8_t*)(B + ROLL), WC_ROLL_FN); memset(p, 0, 4); p += 4;                    // n > 3: straight out
    memcpy((void*)(B + ROLL + 22), "\x60\xF8", 2); memcpy((void*)(B + ROLL + 29), "\xA0\x08", 2); memcpy((void*)(B + ROLL + 46), "\x90\x07", 2);
    p = Put(p, "4C 8D 9C 24 A0 08 00 00 49 8B 5B 30 49 8B 73 48 49 8B E3 41 5F 41 5E 41 5C 5F 5D"); Jump((uintptr_t)p, (void*)FakeRoll);
    p = Put((uint8_t*)(B + RESTORE), WC_RESTORE_FN); Rel(p, B + 0x420060); *(uint8_t*)(B + 0x420060) = 0xC3; p += 4;
    memcpy((void*)(B + RESTORE + 27), "\xE8\xF5", 2); memcpy((void*)(B + RESTORE + 34), "\xF0\x0A", 2); memcpy((void*)(B + RESTORE + 51), "\xE0\x09", 2);
    p = Put(p, "4C 8D 9C 24 F0 0A 00 00 49 8B 5B 38 49 8B 73 40 49 8B 7B 48 49 8B E3 41 5F 41 5E 41 5D 41 5C 5D"); Jump((uintptr_t)p, (void*)FakeRest);
    for (int i = 0; i < 6; ++i) { uint8_t* q = (uint8_t*)(B + (i < 2 ? ROLL + 0xE6 + i * 0x9E : RESTORE + 0x22A + i * 0x40)); *q = 0xE8; Rel(q + 1, B + WRITER); }
    Put((uint8_t*)(B + ROLL1), WC_ROLL_CALL); Rel((uint8_t*)(B + ROLL1 + 1), B + ROLL); Put((uint8_t*)(B + ROLL2), WC_ROLL_CALL); Rel((uint8_t*)(B + ROLL2 + 1), B + ROLL);
    Put((uint8_t*)(B + REST1), WC_RESTORE_CALL); Rel((uint8_t*)(B + REST1 + 1), B + RESTORE);
}
static uint8_t Roll(int i) { return ((uint8_t (*)(void*, void*, uint32_t, void*))SiteFn2(i ? ROLL2 : ROLL1))(0, 0, 9, 0); }
static uint8_t Restore(void) { return ((uint8_t (*)(void*))SiteFn2(REST1))(0); }
static uint8_t g_pl[0xB000]; static int g_warps; static float g_at[4];
static uint64_t FakePl(int i) { (void)i; return (uint64_t)(uintptr_t)g_pl; }
static void FakeNop(void) {}
static void FakePos(uint64_t pl, const float* p, float yaw) { GAME_ALIGNED(p, 16); (void)pl; memcpy(g_at, p, 12); g_at[3] = yaw; ++g_warps; }
static int g_autoMode; static int SaveNow(void);
static void FakeAuto(void) { ++g_autos; if (!g_autoMode) SaveNow(); }  // 1 = the game does not save now
static void CallSite(uintptr_t at, uintptr_t to) { uint8_t* p = (uint8_t*)at; *p = 0xE8; Rel(p + 1, to); *p = 0xE8; p[5] = 0xC3; }
static uint8_t* SiteFn(uintptr_t at) { int32_t r; memcpy(&r, (void*)(at + 1), 4); return (uint8_t*)(at + 5 + (intptr_t)r); }
// a save is loaded: the game reads SAVEDATA.BIN, then deletes BACKUP.BIN and writes it again with those bytes, in one folder after the other
static void LoadASave(void) {
    uint32_t file = g_disk; static const uint32_t site[2] = {0x1FDF2D0, 0x1FDF62A};
    for (int i = 0; i < 2; ++i) { g_bakAt[i] = 0; CHECK(((uint8_t (*)(void*, void*, void*, uint32_t))SiteFn(B + site[i]))((void*)(uintptr_t)(i + 1), 0, &file, 4) == 1 && g_bakAt[i] == g_disk); }
}
static int SaveNow(void) {  // what the game's save thread does at each of the calls, with both rolling backups due: how many saves were written
    const uint32_t d0 = g_disk; const int w0 = g_saves, r0 = g_rolls; uint32_t e = 9;
    const int r = ((uint8_t (*)(void*, void*, void*, uint32_t, uint32_t*))SiteFn(B + 0x5B6F37))(0, 0, 0, 1, &e); CHECK(g_saveErr ? 1 : r == 1 && e == 0);
    if (r) { CHECK(Roll(0) == 1 && Roll(1) == 1 && g_rolls - r0 == (g_saves - w0) * 2); }  // the rolling backup: with a save that was written, never with one that was held
    CHECK((g_disk != d0) == (g_saves != w0 && !g_saveErr)); LoadASave();  // held or not: a loaded save always has its backup, a copy of the file on the disk
    return g_saves - w0;
}
// Boss Matches' hold at the same three calls: it is on them before this tool's
static struct { int armed; uint32_t trip; int skipped; SwSaveFn save; SwBackupFn bak[2], roll[2], restore; } g_bm;
static int BmBlocks(void) { uint32_t live = 0; const int ok = SgRunning(&live), b = N3ResumeBlocks(g_bm.armed, g_bm.trip, HOME, live, ok, 0); g_bm.skipped += b; return b; }
static uint8_t BmSave(void* d, void* n, void* b, uint32_t s, uint32_t* e) { if (BmBlocks()) { *e = 0; return 1; } return g_bm.save(d, n, b, s, e); }
static uint8_t BmBak0(void* a, void* b, void* c, uint32_t n) { return g_bm.bak[0](a, b, c, n); }
static uint8_t BmBak1(void* a, void* b, void* c, uint32_t n) { return g_bm.bak[1](a, b, c, n); }
static uint8_t BmRoll0(void* a, void* b, void* c, uint32_t n) { return BmBlocks() ? 1 : g_bm.roll[0](a, b, c, n); }
static uint8_t BmRoll1(void* a, void* b, void* c, uint32_t n) { return BmBlocks() ? 1 : g_bm.roll[1](a, b, c, n); }
static uint8_t BmRest(void* a, void* b, void* c, uint32_t n) { return BmBlocks() ? 0 : g_bm.restore(a, b, c, n); }
static void BmHooks(void) {
    static uint8_t* p; p = HcNearPage((const uint8_t*)(B + 0x5B6F37), 0x1000);
    CHECK(p && ShHook(0x5B6F37, (void*)BmSave, &g_bm.save, p) && ShHook(0x1FDF2D0, (void*)BmBak0, &g_bm.bak[0], p + 16) && ShHook(0x1FDF62A, (void*)BmBak1, &g_bm.bak[1], p + 32));
    WcCalls w; CHECK(WcFind(B, 0x1FDF2D0, 0x1FDF62A, &w) && w.roll[0] == ROLL1 && w.roll[1] == ROLL2 && w.restore == REST1);
    CHECK(ShHookAt(w.roll[0], (void*)BmRoll0, &g_bm.roll[0], p + 48) && ShHookAt(w.roll[1], (void*)BmRoll1, &g_bm.roll[1], p + 64) && ShHookAt(w.restore, (void*)BmRest, &g_bm.restore, p + 80));
}
static int64_t g_matchHeld; static int64_t CtxGet(const char* key, int64_t def) { return !strcmp(key, N3CTX_MATCH_HELD) ? g_matchHeld : def; }
static const void* SvcGet(const char* n, uint32_t v, uint32_t* z) { (void)n; (void)v; (void)z; return 0; }
static int Wave(int i) { g_ctorN = g_finN = g_bodyN = 0; const uint64_t r = ((uint64_t (*)(uint64_t))(B + 0x180000 + (uintptr_t)i * 0x600))(0x1234); CHECK(r == 7 && g_ctorN == 1 && g_finN == 1); return g_bodyN; }  // 0 wave request, 1 mission clear, then the story and quest calls
static int Progress(void) { int n = 0; for (int i = 1; i < SG_NATS; ++i) n += Wave(i); return n; }  // how many of them the game got

static void Now(int scroll, int loading, int player, uint32_t mission) {
    static uint8_t tab[0x1400], chr[0x1000];
    g_ch[0x2C18] = (uint8_t)scroll; g_game[0x58A] = (uint8_t)loading; MIS = mission;
    *(uint64_t*)(B + 0x4745348) = (uint64_t)(uintptr_t)tab; *(uint64_t*)(tab + 0x1338) = *(uint64_t*)(tab + 0x1360) = player ? (uint64_t)(uintptr_t)chr : 0;
}
static void MakeGame(void) {
    static uint8_t game[0x1000]; g_game = game; MapMake();
    *(uint64_t*)(B + 0x4759910) = (uint64_t)(uintptr_t)game; *(uint64_t*)(B + 0x45B9E40) = (uint64_t)(uintptr_t)g_cm; g_cm[0] = (uint64_t)(uintptr_t)g_ch;
    *(uint64_t*)(B + 0x47514D0) = (uint64_t)(uintptr_t)g_msm; g_msm[1] = (uint64_t)(uintptr_t)g_ms;
    *(uint64_t*)(B + 0x45B9E30) = (uint64_t)(uintptr_t)g_db; g_db[0xA88 / 8] = (uint64_t)(uintptr_t)g_tabT;
    *(uint64_t*)g_tabT = (uint64_t)(uintptr_t)g_tabB; *(uint64_t*)(g_tabT + 0x20) = (uint64_t)(uintptr_t)g_tabM; *(uint32_t*)(g_tabB + 4) = RECS;
    for (int i = 0; i < RECS; ++i) { uint8_t* R = g_tabB + 8 + i * 0x34; *(uint32_t*)(R + 0xC) = 17000000u + (uint32_t)i; *(float*)(R + 0x1C) = 100.f + (float)i; *(float*)(R + 0x20) = 5.f; *(float*)(R + 0x24) = 200.f; }
    g_tabM[4] = 0xFF; *(uint64_t*)(g_tabM + 8) = (uint64_t)(uintptr_t)g_map; *(uint64_t*)(g_tabM + 0x10) = (uint64_t)(uintptr_t)(g_map + sizeof g_map);
    *(uint64_t*)(B + 0x45C84F8) = (uint64_t)(uintptr_t)g_net;
    Jump(B + 0x10DBED0, (void*)FakeEmaki); Jump(B + 0x102BB60, (void*)FakeTier); Jump(B + 0x102B840, (void*)FakeDraw); memcpy((void*)(B + 0x102B840 + 14), "\x40\x8A\xF2\x90", 4);
    Jump(B + 0x22396D8, (void*)FakeReturn); Jump(B + 0x5B635C, (void*)FakeAuto);
    Jump(B + 0x420000, (void*)FakeSave); WriterCode();
    CallSite(B + 0x5B6F37, B + 0x420000); CallSite(B + 0x1FDF2D0, B + WRITER); CallSite(B + 0x1FDF62A, B + WRITER);
    { uint8_t* p = (uint8_t*)(B + 0x85930); static const uint8_t k1[] = {0x48, 0x8B, 0x05}, k2[] = {0x48, 0x85, 0xC0, 0x74, 0x08, 0x83, 0x78, 0x34, 0x01, 0x0F, 0x94, 0xC0, 0xC3}; memcpy(p, k1, 3); Rel(p + 3, B + 0x500100); memcpy(p + 7, k2, sizeof k2); *(uint64_t*)(B + 0x500100) = (uint64_t)(uintptr_t)g_pmo; }
    uint64_t* t = (uint64_t*)(B + 0x300000);  // more script calls behind the ones trips_keepgear_test.c made
    for (int i = 0; i < SG_NATS; ++i) {
        char* nm = (char*)(B + 0x240000 + (uintptr_t)i * 64); snprintf(nm, 63, "%s", g_sg_nat[i].name); const uintptr_t fn = B + 0x180000 + (uintptr_t)i * 0x600;
        t[(GD_N + 2 + i) * 2] = (uint64_t)(uintptr_t)nm; t[(GD_N + 2 + i) * 2 + 1] = fn; Binding(fn, i % 3);
    }
    static uint64_t comp[8], ph[1], vt[32]; Jump(B + 0x20A914, (void*)FakePl); Jump(B + 0x1C27010, (void*)FakePos); Jump(B + 0x420040, (void*)FakeNop);
    memset(g_pl + 0xAB84, 0xFF, 4); *(uint64_t*)(g_pl + 0x3B0) = (uint64_t)(uintptr_t)comp; comp[5] = (uint64_t)(uintptr_t)ph; ph[0] = (uint64_t)(uintptr_t)vt; vt[0xD0 / 8] = B + 0x420040;
    g_nrows = 0; Now(0, 0, 1, HOME);
}
#define OLD(x, ms) ((x) = (x) ? (x) - (ms) : 0)
static void AGE(uint32_t ms) {
    g_sa.t0 -= ms; g_sa.tLast -= ms; g_sa.tWarp -= ms; OLD(g_sa.tOut, ms); g_sh.tArm -= ms; OLD(g_sh.tHome, ms); g_sg_watch.t0 -= ms; OLD(g_sg_watch.tOut, ms);
    OLD(g_sg_title.tGone, ms); OLD(g_sg_title.tBlind, ms); g_sw.t0 -= ms; g_sw.tAsk -= ms; g_sw_w.last -= ms;
}
static void Wait(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 250) { AGE(250); SgTick(); } }
static const N3TripsApi* const T = &g_tp_api;
static int Pick(int rec) { memset((void*)(B + 0x45BC420), 0, 0x138); N3ScrollArenaReq r; memset(&r, 0, sizeof r); r.size = sizeof r; r.mission = SCROLL; r.record = rec; r.offset[0] = 3.f; r.name = "Hamamatsu"; return T->scroll_arena(&r); }
static const char* Why(void) { static char w[200]; T->last_refusal(w, sizeof w); return w; }
static void Ask(int rec) {  // picked, saved, asked for
    CHECK(Pick(rec) == 1 && T->scroll_arena_state() == N3SCROLL_ARENA_COMING); const int n = g_reqs, a = g_autos, s = g_saves;
    SgTick(); CHECK(g_sa.st == SA_SAVING && g_reqs == n); Wait(1250); CHECK(g_autos == a + 1 && g_saves == s + 1 && g_reqs == n); Wait(1250); CHECK(g_autos == a + 1 && g_reqs == n + 1);
}
static void Taken(void) { memset((void*)(B + 0x45BC420), 0, 0x138); }  // the game took the request out of its queue
static void Load(int rec) { Taken(); Now(0, 1, 0, HOME); SgTick(); Now(1, 1, 0, SCROLL); g_ch[0x2BEF] = kBytes[rec]; SgTick(); CHECK(T->scroll_arena_state() == N3SCROLL_ARENA_IN); }
static void Go(int rec) { Ask(rec); CHECK(g_sa.st == SA_LOADING); Load(rec); Now(1, 0, 1, SCROLL); }
static void Home(void) { Now(0, 1, 0, HOME); SgTick(); Now(0, 0, 1, HOME); Wait(5000); }
static void Clean(int autos) { CHECK(T->scroll_arena_state() == N3SCROLL_ARENA_NONE && !SgHolds() && !g_sh_armed && !g_sh_home && !g_sa_mission && !g_sa_leave && SAME() && g_autos == autos); CHECK(SaveNow() == 1 && Wave(0) == 1 && Wave(1) == 1); const int n = g_restores; CHECK(Restore() == 1 && g_restores == n + 1); }
static void Held(void) { const int n = g_restores; CHECK(SaveNow() == 0 && Wave(0) == 0 && Progress() == 0 && Restore() == 0 && g_restores == n); }
static void EmptyArena(void) {
    g_core = 0; CHECK(N3_SVC_HAS(T, N3TripsApi, scroll_arena_state) && T->hdr.version >= 12); g_sg_thread = 1;  // the title watch: asked by hand
    BmHooks(); CHECK(SaveNow() == 1 && Wave(0) == 1 && Wave(1) == 1);
    {   // the game can write a backup in a way nobody knows: no trip, no save asked for, and none of its save calls touched; then it is known again
        uint8_t* u = (uint8_t*)(B + UNKNOWN); uint8_t* const at = SiteFn(B + 0x5B6F37); *u = 0xE8; Rel(u + 1, B + WRITER);
        CHECK(Pick(0) == 1); Wait(3000); CHECK(strstr(Why(), "save backups cannot be protected") && !g_reqs && !g_autos && !SgHolds() && SiteFn(B + 0x5B6F37) == at); memset(u, 0, 5); }
    // refused before anything is asked of the game
    g_pmo[0x34] = 1; CHECK(!Pick(0) && strstr(Why(), "online")); g_pmo[0x34] = 0; g_net[0x1DC] = 1; CHECK(!Pick(0) && strstr(Why(), "co-op")); g_net[0x1DC] = 0;
    Now(1, 0, 1, SCROLL); CHECK(!Pick(0) && strstr(Why(), "in a Picture Scroll")); Now(0, 1, 0, HOME); CHECK(!Pick(0)); Now(0, 0, 1, HOME); CHECK(!Pick(-1) && g_reqs == 0 && g_autos == 0);
    // return: every record's own seed, no map write, nothing skipped at home
    for (int rec = 0; rec < RECS; ++rec) {
        const int a = g_autos;
        g_home.valid = 1; Ask(rec); CHECK(FakeDraw(1, 0, g_reqSeed, g_reqSeed % 3) == kBytes[rec] && g_reqRef == ~0ull && SAME() && !g_home.valid); Load(rec);
        const int w = g_warps; Now(1, 0, 1, SCROLL); memset(&g_pc, 0, sizeof g_pc); SgTick(); CHECK(g_pc.n == 1 && g_warps == w + 1 && g_at[0] == 100.f + (float)rec + 3.f && g_at[1] == 5.f && g_at[2] == 200.f);  // on the arena's spot
        Wait(4250); CHECK(g_warps == w + 2); Wait(60000); CHECK(g_warps == w + 2); Now(1, 1, 0, SCROLL);
        Held();                                                         // no waves, no clear, no save
        CHECK(!T->can_start(0, 0, 0)); { N3TripReq r = Req(0x34); CHECK(!T->travel(&r) && !T->fight_now(&r) && !T->rush_fight(&r) && strstr(Why(), "leave it first")); } CHECK(!Pick(1));
        const int ret = g_returns; CHECK(T->return_home() == 1); SgTick(); CHECK(g_returns == ret);  // not during the load
        Now(1, 0, 1, SCROLL); SgTick(); CHECK(g_returns == ret + 1);
        CHECK(T->return_home() == 1); Wait(1000); CHECK(g_returns == ret + 1);  // pressed twice: the game is asked once
        Now(0, 1, 0, SCROLL); CHECK(T->leave_arena() == 1); SgTick(); CHECK(SaveNow() == 0 && Wave(1) == 0);  // on the way out the mission is still the scroll's
        Home(); CHECK(g_returns == ret + 1); Clean(a + 2);
    }
    CHECK(g_sa_wave > 0 && g_sa_clear > 0);
    { const int a = g_autos;                                             // the last save inside was held, and the home mission runs before its rolling backup is asked for
      Go(4); uint32_t e = 9; const int n = g_rolls, s = g_saves; CHECK(((SwSaveFn)SiteFn(B + 0x5B6F37))(0, 0, 0, 1, &e) == 1 && !e && g_saves == s);
      Now(0, 1, 0, HOME); CHECK(Roll(0) == 1 && Roll(1) == 1 && g_rolls == n); Home(); Clean(a + 2); CHECK(g_rolls > n); }
    { const int a = g_autos;                                             // death: the scroll loads again and stays empty; then the game sends the player home
      Go(4); Now(1, 1, 0, SCROLL); SgTick(); Wait(60000); Held(); CHECK(T->scroll_arena_state() == N3SCROLL_ARENA_IN); Home(); Clean(a + 2); }
    { const int a = g_autos, r = g_returns;                              // Return is pressed while the game already leads home: the home mission gets none
      Go(4); g_ch[0x2C18] = 0; CHECK(T->return_home() == 1); SgTick(); Now(0, 1, 0, HOME); SgTick(); CHECK(g_returns == r); Home(); CHECK(g_returns == r); Clean(a + 2); }
}
static void Late(void) {  // the start takes too long: told, but protected until it is over
    int a = g_autos; Ask(6); CHECK(SaveNow() == 1); Wait(32000);         // nothing loads, the request is still queued
    CHECK(strstr(Why(), "did not start") && g_sa.st == SA_LATE && SgHolds() && !T->can_start(0, 0, 0)); Wait(600000); CHECK(g_sa_mission && g_sh_armed && SaveNow() == 1);
    { const int r = g_returns; Load(6); Now(1, 0, 1, SCROLL); SgTick(); Held(); CHECK(g_returns == r); Home(); Clean(a + 2); }  // ... and the scroll opens after all
    a = g_autos; Ask(6); Wait(32000); Taken(); Wait(4000); CHECK(g_sh_armed); Wait(2000); Clean(a + 1);  // the request is gone
    a = g_autos; Ask(6); g_game[0x58B] = 1; Wait(300000); CHECK(g_sa.st == SA_LOADING); g_game[0x58B] = 0; Load(6); Held(); Home(); Clean(a + 2);  // paused for minutes
    a = g_autos; g_reqMode = 1; Ask(6); CHECK(strstr(Why(), "did not take") && g_sh_armed); Wait(6000); Clean(a + 1); g_reqMode = 0;
    // a load that never ends: one return, only when it is the scroll's own
    { const int r = g_returns; a = g_autos; Ask(6); Taken(); Now(0, 1, 0, SCROLL); Wait(182000); CHECK(g_returns == r + 1 && g_sa.st == SA_LATE); Held(); Wait(200000); Held(); CHECK(g_returns == r + 1); Now(1, 1, 0, SCROLL); SgTick(); Held(); CHECK(T->scroll_arena_state() == N3SCROLL_ARENA_IN);
      Now(0, 1, 0, HOME); SgTick(); Now(0, 0, 1, HOME); Wait(8000); Clean(a + 2); CHECK(g_returns == r + 1); }
    { const int r = g_returns; a = g_autos; Ask(6); Taken(); Now(0, 1, 0, HOME); Wait(182000); CHECK(g_returns == r && g_sa.st == SA_LATE); Now(0, 0, 1, HOME); Wait(9000); CHECK(g_returns == r && !SgHolds()); }
}
static void Titles(void) {
    for (int flag = 0; flag < 2; ++flag) {                               // to the title; flag 1: the scroll flag is not readable there
        const int a = g_autos; Go(5); Wait(1000); Now(0, 0, 0, SCROLL); if (flag) g_cm[0] = 0;
        SgTick(); CHECK(SaveNow() == 0); Wait(1000); CHECK(SaveNow() == 0); Wait(1500); g_cm[0] = (uint64_t)(uintptr_t)g_ch; CHECK(g_sa_st == SA_OFF); Clean(a + 1);
        Now(1, 1, 0, SCROLL); SgTick(); Now(1, 0, 1, SCROLL); Wait(3000); Clean(a + 1); Now(0, 0, 1, HOME);  // another save, in the player's own scroll: its saves and waves are the game's
    }
    { const int a = g_autos; Go(5); *(uint64_t*)(B + 0x4759910) = 0; Now(0, 0, 0, SCROLL); SgTitle(); AGE(2100); SgTitle(); CHECK(g_sh_armed && SaveNow() == 0);  // no game state and no ticks, only the thread looks
      *(uint64_t*)(B + 0x4759910) = (uint64_t)(uintptr_t)g_game; Now(1, 0, 1, SCROLL); SgTitle(); Clean(a + 1); Now(0, 0, 1, HOME); SgTick(); Clean(a + 1); }
    { const int a = g_autos; Go(5); *(uint64_t*)(B + 0x4759910) = 0; Now(0, 0, 0, SCROLL); SgTitle(); AGE(10100); SgTitle(); Clean(a + 1); *(uint64_t*)(B + 0x4759910) = (uint64_t)(uintptr_t)g_game; Now(0, 0, 1, HOME); SgTick(); }
    for (int flag = -1; flag < 1; ++flag) { const int a = g_autos; Go(5); if (flag) g_cm[0] = 0; else g_ch[0x2C18] = 0; Wait(60000); CHECK(g_sa.st == SA_IN); Held(); g_cm[0] = (uint64_t)(uintptr_t)g_ch; Home(); Clean(a + 2); }  // the flag alone ends nothing
    { CHECK(Pick(5)); SgTick(); CHECK(g_sa.st == SA_SAVING); const int n = g_reqs; Now(0, 0, 0, HOME); Wait(1000); Now(0, 0, 1, HOME); Wait(9000); CHECK(g_reqs == n && !SgHolds()); }  // quit while it saves
}
static void Saves(void) {
    int a = g_autos, n = g_reqs; g_autoMode = 1;                         // the game does not save: no trip
    CHECK(Pick(3)); Wait(16000); CHECK(g_autos == a + 3 && g_reqs == n && strstr(Why(), "could not save")); Clean(a + 3);
    g_autoMode = 0; g_saveErr = 5; a = g_autos; CHECK(Pick(3)); Wait(16000); CHECK(g_autos == a + 3 && g_reqs == n && strstr(Why(), "could not save")); g_saveErr = 0; Clean(a + 3);
    a = g_autos; CHECK(Pick(3)); Wait(500); g_sw_w.busy = 1; Wait(20000); CHECK(g_autos == a); g_sw_w.busy = 0; g_sw_w.last = GetTickCount(); Wait(3000); CHECK(g_autos == a + 1 && g_reqs == n + 1); Load(3);  // the save thread is at work: asked after it
    g_autoMode = 1; Home(); CHECK(SgHolds() && !g_sh_armed && g_sh_home && T->scroll_arena_state() != N3SCROLL_ARENA_NONE && !Pick(3)); g_autoMode = 0; Wait(6000); CHECK(!SgHolds() && g_autos == a + 3); Clean(a + 3);  // the save at home is tried again
    a = g_autos; Go(3); g_autoMode = 1; Home(); Wait(16000); CHECK(!SgHolds() && g_autos == a + 4); g_autoMode = 0; Clean(a + 4);  // ... and given up, with a note
    a = g_autos; Go(3); Now(0, 1, 0, HOME); SgTick(); Now(0, 0, 1, HOME); Wait(1000); CHECK(g_sa.st == SA_OFF && g_sh_armed && SgHolds() && !T->can_start(0, 0, 0)); Wait(4000); Clean(a + 2);  // the hold alone holds
    // online in the middle: before the start it is refused, inside it leads out once, and nothing is saved before
    a = g_autos; n = g_reqs; CHECK(Pick(3)); Wait(1500); g_net[0x1DC] = 1; Wait(2000); CHECK(g_reqs == n && strstr(Why(), "co-op")); g_net[0x1DC] = 0; Clean(a + 1);
    for (int k = 0; k < 2; ++k) { const int r = g_returns; a = g_autos; Go(3); *(k ? &g_net[0x1DC] : &g_pmo[0x34]) = 1; Wait(5000); CHECK(g_returns == r + 1); Held(); Home(); g_net[0x1DC] = g_pmo[0x34] = 0; CHECK(g_returns == r + 1); Clean(a + 2); }
    { a = g_autos;                                                       // Training switched off in the middle: the tool goes on alone
      static N3TripsHost host; host.size = sizeof host; host.version = N3_TRIPS_HOST_VERSION; TpAttach(&host); Go(7); TpAttach(0); Held(); Home(); Clean(a + 2); }
    g_game[0x58B] = 1; a = g_autos; n = g_reqs; CHECK(Pick(8)); Wait(3000); CHECK(g_reqs == n && g_autos == a); g_game[0x58B] = 0; Wait(3000); CHECK(g_reqs == n + 1); Load(8); Home(); Clean(a + 2);  // the menu holds the game
}
static void BothHolds(void) {  // Boss Matches' hold and this one at the same calls
    static Nioh3CoreApi core; memset(&core, 0, sizeof core); core.version = 4; core.size = sizeof core; core.ctx_get = CtxGet; core.svc_get = SvcGet; g_core = &core;
    enum { BOSS = 0x34 }; const int a = g_autos, n = g_reqs;
    g_bm.armed = 1; g_bm.trip = BOSS; g_matchHeld = (int64_t)GetTickCount64(); Now(0, 0, 1, BOSS);
    CHECK(!Pick(2) && strstr(Why(), "boss fight") && SaveNow() == 0 && g_autos == a);
    g_matchHeld = 0; CHECK(Pick(2)); SgTick(); g_matchHeld = (int64_t)GetTickCount64(); Wait(3000); CHECK(g_reqs == n && strstr(Why(), "boss fight") && !SgHolds());  // it began while the tool saved
    g_matchHeld = (int64_t)GetTickCount64() - 5000; g_bm.armed = 0; Now(0, 0, 1, HOME); const int a2 = g_autos;  // a mod that is gone holds nothing
    Go(2); Held(); g_bm.skipped = 0; g_bm.armed = 1; Held(); CHECK(g_bm.skipped == 0); g_bm.armed = 0; Home(); Clean(a2 + 2);
    g_bm.armed = 1; Now(0, 0, 1, BOSS); CHECK(SaveNow() == 0 && g_bm.skipped == 3 && Wave(0) == 1); g_bm.armed = 0; Now(0, 0, 1, HOME); Clean(a2 + 2);  // its own trip: this tool passes everything on
    g_core = 0; g_matchHeld = 0;
}
static void Redirect(void) {  // Boss Matches' developer switch: the map comes back on every way out
    N3ScrollKey k; char why[160]; memset(&k, 0, sizeof k); k.size = sizeof k; k.ref = ~0ull; k.record = 3; k.flags = N3SCROLL_F_REDIRECT; k.key[7] = 1;
    for (int way = 0; way < 4; ++way) {
        Now(0, 0, 1, HOME); CHECK(T->scroll_map() == N3SCROLL_MAP_OWN && T->scroll_prepare(&k, why, sizeof why) == 1 && k.start == 17000003u && !SAME() && T->scroll_map() == N3SCROLL_MAP_REDIRECTED);
        CHECK(T->scroll_request(&k) == 0 && g_reqStart == 17000003u);
        if (way == 0) CHECK(T->scroll_restore("return") == 1);                                      // the user does it
        if (way == 1) CHECK(T->scroll_prepare(&k, why, sizeof why) == 1 && T->scroll_restore("x"));  // the next start does it first
        if (way == 2) { Now(1, 0, 1, SCROLL); SgTick(); Now(0, 0, 1, HOME); SgTick(); CHECK(!SAME()); AGE(21000); SgTick(); }  // nobody does: that mod was switched off
        if (way == 3) { SgTick(); CHECK(!SAME()); AGE(241000); SgTick(); }                          // ... and the scroll never began
        CHECK(SAME() && T->scroll_map() == N3SCROLL_MAP_OWN);
    }
    k.flags = 0; CHECK(T->scroll_prepare(&k, why, sizeof why) == 1 && k.start == 0 && SAME()); k.record = RECS; CHECK(!T->scroll_prepare(&k, why, sizeof why) && strstr(why, "range"));
    k.record = -1; k.key[0] = 9; CHECK(T->scroll_prepare(&k, why, sizeof why) == 1 && k.key[0] == 9);
    N3ScrollRecord r; memset(&r, 0, sizeof r); r.size = sizeof r; CHECK(T->scroll_record(kBytes[4], &r) == 1 && r.record == 4 && r.start == 17000004u && r.place[0] == 104.f && !T->scroll_record(0xFF, &r) && !T->scroll_record(1, &r));
    memcpy((void*)(B + 0x102B840 + 14), "\x90\x90\x90\x90", 4); g_sg_seedFor = -1; k.record = 2; CHECK(!T->scroll_prepare(&k, why, sizeof why) && strstr(why, "seed"));  // a draw nobody knows is never called
}
// ---- Boss Rush and Training: a win against a boss the player has not beaten leaves the save's clears alone (trips_clear.h, common/clear_guard.h)
static uint8_t g_clear;
static uint64_t FakeCleared(uint64_t db, uint32_t id) { GAME_ALIGNED(&db, 1); return db == 0x77 && id == 0x40 ? g_clear : 0; }
static void FakeById(uint32_t mission, uint8_t slot, uint32_t start, const uint32_t* p) {
    GAME_ALIGNED(p, 16); (void)slot; uint8_t* q = (uint8_t*)(B + 0x45BC420); const uint64_t mode = 2; ++g_reqs;
    if (g_reqMode == 1) return;
    memcpy(q + 4, &mission, 4); memcpy(q + 0xC, &start, 4); memcpy(q + 0x14, &mode, 8);
}
static void TcAge(uint32_t ms) { while (ms) { const uint32_t d = ms > 250 ? 250 : ms; ms -= d; g_tc.tArm -= d; OLD(g_tc.tOther, d); OLD(g_tc_title.tGone, d); OLD(g_tc_title.tBlind, d); TcTick(); } }
static int Boss(uint32_t mission, uint32_t flags) {  // what Boss Rush and Training's menu ask for
    N3TripReq r = Req(mission); r.flags = flags; memset(&g_tn, 0, sizeof g_tn); g_tn_host = 0; g_tp_state = 0; g_ar.active = 0; Taken();
    g_sv_go = (LONG)GetCurrentThreadId(); const int ok = T->fight_now(&r); g_sv_go = 0;  // the save before it: trips_saves_test.c
    return ok;
}
static void Fight(uint32_t mission) { CHECK(Boss(mission, N3TRIP_F_NATIVE_ONLY) == 1); Taken(); Now(0, 1, 0, HOME); TcAge(1000); Now(0, 1, 0, mission); TcAge(1000); Now(0, 0, 1, mission); TcAge(5000); }
static void ClearGuard(void) {
    enum { BOSS = 0x40, OTHER = 0x41, STORY = 0x42 };
    Jump(B + 0x2239600, (void*)FakeById); Jump(B + 0x702B64, (void*)FakeCleared); *(uint64_t*)(B + 0x4751848) = 0x77;
    for (int i = 0; i < 2; ++i) { g_rows[i].mission = BOSS + (uint32_t)i; g_rows[i].world = 0xB1; g_rows[i].start = 5; snprintf(g_rows[i].id, sizeof g_rows[i].id, "R%X", BOSS + i); }
    g_nrows = 2; g_tp_table_once = 1; Now(0, 0, 1, HOME); CHECK(!g_tc.mission && Wave(1) == 1);
    {   // no hook on the call: an unbeaten boss is refused before anything is asked of the game, a beaten one starts as always
        uint64_t* t = (uint64_t*)(B + 0x300000); const uint64_t was = t[(GD_N + 3) * 2]; const GdNative nat = g_sg_nat[1]; const int n = g_reqs;
        t[(GD_N + 3) * 2] = t[0]; g_sg_nat[1].fn = 0; g_sg_nat[1].on = 0;
        CHECK(!Boss(BOSS, N3TRIP_F_NATIVE_ONLY) && strstr(Why(), "story progress cannot be protected") && g_reqs == n && !g_tc.mission);
        g_clear = 1; CHECK(Boss(BOSS, N3TRIP_F_NATIVE_ONLY) == 1 && g_reqs == n + 1 && !g_tc.mission); g_clear = 0;
        t[(GD_N + 3) * 2] = was; g_sg_nat[1] = nat;
        const uint64_t was4 = t[(GD_N + 4) * 2]; const GdNative story = g_sg_nat[2]; t[(GD_N + 4) * 2] = t[0]; g_sg_nat[2].fn = 0; g_sg_nat[2].on = 0;  // the clear alone is not enough
        CHECK(!Boss(BOSS, N3TRIP_F_NATIVE_ONLY) && strstr(Why(), "story progress cannot be protected") && g_reqs == n + 1); t[(GD_N + 4) * 2] = was4; g_sg_nat[2] = story; }
    g_reqMode = 1; CHECK(!Boss(BOSS, N3TRIP_F_NATIVE_ONLY) && !g_tc.mission); g_reqMode = 0;  // the game did not take it
    static const uint32_t kinds[4] = {N3TRIP_F_NATIVE_ONLY, 0, N3TRIP_F_NATIVE_ONLY | N3TRIP_F_ARENA_ONLY, N3TRIP_F_ARENA_ONLY};
    for (int k = 0; k < 4; ++k) {  // Boss Rush, Training, both with the empty arena
        CHECK(Boss(BOSS, kinds[k]) == 1 && g_tc.mission == BOSS && Wave(1) == 1); Now(0, 1, 0, BOSS); CHECK(Wave(1) == 0 && Progress() == 0);  // from the load on, before any tick: some raise the story as they begin
        TcAge(1000); Now(0, 0, 1, BOSS); TcAge(60000); CHECK(Progress() == 0 && Wave(0) == 1);
        Now(0, 1, 0, 0); TcAge(9000); Now(0, 1, 0, BOSS); TcAge(1000); Now(0, 0, 1, BOSS); TcAge(3000); CHECK(Wave(1) == 0);  // a death
        Now(0, 1, 0, STORY); CHECK(Progress() == CG_NCALLS); TcAge(500); Now(0, 0, 1, STORY); CHECK(Wave(1) == 1); TcAge(4000); CHECK(!g_tc.mission); Now(0, 0, 1, BOSS); CHECK(Wave(1) == 1);  // real missions, that one too
        Now(0, 0, 1, HOME); }
    g_clear = 1; Fight(BOSS); CHECK(!g_tc.mission && Progress() == CG_NCALLS); g_clear = 0;                                        // beaten before: nothing changes
    *(uint64_t*)(B + 0x4751848) = 0; Fight(BOSS); CHECK(g_tc.mission == BOSS && Wave(1) == 0); *(uint64_t*)(B + 0x4751848) = 0x77; TcEnd("test");  // not known: guarded
    Fight(BOSS); { N3TripReq r = Req(OTHER); g_sv_go = (LONG)GetCurrentThreadId(); T->rush_fight(&r); g_sv_go = 0; } CHECK(Wave(1) == 0);                                  // the next boss of a run is put there in place: still that mission
    CHECK(Boss(OTHER, N3TRIP_F_NATIVE_ONLY) == 1 && Wave(1) == 0); Now(0, 1, 0, OTHER); CHECK(Wave(1) == 0); TcAge(500); Now(0, 0, 1, OTHER); TcAge(500); CHECK(Wave(1) == 0); Now(0, 0, 1, BOSS); CHECK(Wave(1) == 1);
    TcEnd("test"); Fight(BOSS); KeepGearReturned(0, "gave up"); CHECK(Wave(1) == 0); KeepGearReturned(1, "back"); CHECK(Wave(1) == 1 && !g_tc.mission);  // put back in the mission the trip began in: the player's own again
    for (int gm = 0; gm < 2; ++gm) {                                                                                    // the title, then a save in that very mission
        Fight(BOSS); Now(0, 0, 0, BOSS); if (!gm) *(uint64_t*)(B + 0x4759910) = 0;
        for (int i = 0; i < 44; ++i) { OLD(g_tc_title.tGone, 250); OLD(g_tc_title.tBlind, 250); TcTitle(); }           // no tick there, only the thread
        CHECK(!g_tc.mission); *(uint64_t*)(B + 0x4759910) = (uint64_t)(uintptr_t)g_game; Now(0, 0, 1, BOSS); CHECK(Wave(1) == 1); }
    Now(0, 0, 1, HOME); Taken(); g_nrows = 0; memset(&g_tn, 0, sizeof g_tn); g_tp_state = 0; KeepGearEnd("test");
}
#ifndef N3_SCROLL_GAME_ONLY  // trips_saves_test.c takes the made-up game
int main(void) {
    MapRules(); Course(); TitleRule(); SaveRule();
    InitializeCriticalSection(&g_logcs);
    B = (uintptr_t)VirtualAlloc(0, 0x4800000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); CHECK(B != 0); if (!B) return 1;
    FakeScripts(); MakeGame(); g_gd_table = 0;
    g_sg_seedFor = -1; EmptyArena(); Late(); Titles(); Saves(); BothHolds(); Redirect(); ClearGuard();
    printf("%s trips_scroll_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    fflush(stdout); TerminateProcess(GetCurrentProcess(), g_f != 0); return 0;
}
#endif
