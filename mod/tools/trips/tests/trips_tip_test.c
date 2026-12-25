// trips_tip_test.c - the load tip page hook (trips_tip.h) in the whole tool (trips.c), on a small stand-in for the game's code: the exact
// bytes it writes, that any other byte in the game's code leaves everything untouched, and who may answer the prompt: the player's
// switch, a loading cover, or nobody (no Skip Load Prompt mod, no overlay, no Core). Exit 0 = PASS.
#include "../trips.c"
static int g_n, g_f;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_f; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

// The thunk EngineFix wrote before the hook moved here (its page read back from the last build that had it). S / P / O = the addresses
// of the switch, the permission function and the original.
static const char kGolden[] =
    "4881ECC800000048894C242048895424284C894424304C894C24384C89542440"
    "4C895C2448F30F7F842450000000F30F7F8C2460000000F30F7F942470000000"
    "F30F7F9C2480000000F30F7FA42490000000F30F7FAC24A000000048B8SSSSSSSS"
    "8038000F850E00000048B8PPPPPPPPFFD0EB02B001F30F"
    "6F842450000000F30F6F8C2460000000F30F6F942470000000F30F6F9C248000"
    "0000F30F6FA42490000000F30F6FAC24A0000000488B4C2420488B5424284C8B"
    "4424304C8B4C24384C8B5424404C8B5C244884C00F8411000000B001F0FF0521"
    "0200004881C4C8000000C34881C4C8000000FF2500000000OOOOOOOO";
static int Hex(char c) { return c <= '9' ? c - '0' : c - 'A' + 10; }
static size_t Golden(uint8_t* out, uint64_t s, uint64_t p, uint64_t o) {
    size_t n = 0;
    for (const char* c = kGolden; *c;) {
        const uint64_t* a = *c == 'S' ? &s : *c == 'P' ? &p : *c == 'O' ? &o : 0;
        if (a) { memcpy(out + n, a, 8); n += 8; c += 8; } else { out[n++] = (uint8_t)(Hex(c[0]) << 4 | Hex(c[1])); c += 2; }
    }
    return n;
}

// ---- the stand-in game: the check with its four calls, its tail, the tick head, ConfirmPressed. Runs for real.
static volatile uint8_t g_pressed; static int g_closed;
static void Closed(void* self, int a) { (void)self; (void)a; ++g_closed; }
static void* g_vt[8]; static void* g_page_obj[1] = {g_vt};
static void Call(uint32_t at, uint32_t to) { const int32_t d = (int32_t)(to - (at + 5)); *(uint8_t*)(B + at) = 0xE8; memcpy((void*)(B + at + 1), &d, 4); }
static void Game(void) {
    static const uint8_t tail[] = {0xEB, 2, 0x32, 0xC0, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3}, no[] = {0x31, 0xC0, 0xC3};
    uint8_t press[10 + 1] = {0xA0}; const uint64_t p = (uint64_t)(uintptr_t)&g_pressed;  // mov al, [g_pressed]; ret
    memcpy(press + 1, &p, 8); press[9] = 0xC3;
    memcpy((void*)(B + kTipCheck), kTtCheck, sizeof kTtCheck); memcpy((void*)(B + kTipCheck + sizeof kTtCheck), tail, sizeof tail);
    memcpy((void*)(B + kTipTick), kTtTick, sizeof kTtTick);
    memcpy((void*)(B + kTipCallee), press, 10); memcpy((void*)(B + 0x1000), no, sizeof no);
    Call(kTipCheck + 9, kTipCallee); Call(kTipCheck + 18, 0x1000); Call(kTipCheck + 27, 0x1000); Call(kTipCheck + 36, 0x1000);
    g_vt[7] = (void*)Closed;
}
static int Ask(void) { g_closed = 0; const int r = ((uint8_t(*)(void*))(B + kTipCheck))(g_page_obj); CHECK(g_closed == (r != 0)); return r; }  // 1 = the page closed

// ---- a fake Core: the overlay service, the hook ledger
static N3OverlayApi g_ov = {N3_SVC_HDR(N3OverlayApi, 3)}; static int g_ovOn, g_cover, g_asked, g_claimOk = 1, g_claims;
static int Allowed(void) { ++g_asked; return g_cover; }
static const void* FakeGet(const char* name, uint32_t minv, uint32_t* size) { if (size) *size = g_ov.hdr.size; return g_ovOn && !strcmp(name, "overlay") && g_ov.hdr.version >= minv ? &g_ov : 0; }
static int FakeClaim(uintptr_t site, uint32_t len, const char* owner) { ++g_claims; CHECK(site == B + kTipSite && len == 5 && !strcmp(owner, "Trips")); return g_claimOk; }
static const char* FakeOwner(uintptr_t site) { (void)site; return "Other"; }
static int g_published, g_session; static int FakePub(const char* n, uint32_t v, const void* t, uint32_t s, const char* o) { (void)o; if (!strcmp(n, N3_SESSION_SVC)) { g_session = v == N3_SESSION_VERSION && t == &g_ss_api && s == sizeof g_ss_api; return g_session; } g_published = !strcmp(n, "trips") && v >= 10 && t == &g_tp_api && s == sizeof g_tp_api; return 1; }
static int FakeTick(int order, void (*fn)(void*), void* ctx, volatile long* fl, const char* o) { (void)order; (void)fn; (void)ctx; (void)fl; (void)o; return 1; }
static void Refused(const char* what, int i) {  // nothing written, the switch is taken nowhere, the page behaves as the plain game
    static uint8_t before[96]; memcpy(before, (void*)(B + kTipCheck), sizeof before);
    g_tt.state = N3TRIPS_TIP_PENDING; g_tt.page = 0;
    const int ok = TtInstall();
    if (ok || memcmp(before, (void*)(B + kTipCheck), sizeof before) || g_tp_api.tip_state() != N3TRIPS_TIP_NONE || g_tp_api.tip_skip(1) || g_tp_api.tip_count()) { ++g_f; printf("FAIL not refused: %s %d\n", what, i); }
    ++g_n; g_tp_api.tip_skip(0);
}
// The check spots of shared/code_ready.h: the tool looks nothing up before they are there.
static void Unpacked(void) {
    for (int i = 0; i < N3CR_SPOTS; ++i) {
        uint8_t* at = (uint8_t*)(B + 0x2000 + 0x100 * (uint32_t)i);
        for (const char* c = n3cr_spots[i]; *c; c += c[2] ? 3 : 2) *at++ = (uint8_t)(Hex(c[0]) << 4 | Hex(c[1]));
    }
}
int main(void) {
    static Nioh3CoreApi core; core.version = 4; core.size = sizeof core; core.svc_get = FakeGet; core.svc_publish = FakePub; core.hook_claim = FakeClaim; core.hook_owner = FakeOwner; core.tick_add = FakeTick;
    InitializeCriticalSection(&g_logcs);
    { char t[MAX_PATH]; GetTempPathA(sizeof t, t); snprintf(g_dir, sizeof g_dir, "%sn3tip_%lu", t, GetCurrentProcessId()); }
    B = (uintptr_t)VirtualAlloc(0, 0x4800000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); CHECK(B != 0); if (!B) return 1;
    g_gr_base = B;
    const N3TripsApi* t = &g_tp_api;
    CHECK(t->hdr.version >= 10 && offsetof(N3TripsApi, tip_state) == offsetof(N3TripsApi, set_setting) + sizeof(void*) && N3_SVC_HAS(t, N3TripsApi, tip_count) && t->tip_state && t->tip_skip && t->tip_count);
    // the pure bytes
    {   static uint8_t a[TT_PAGE], g[TT_PAGE]; const size_t n = TtBuild(a, 0x1122334455667788, 0x99AABBCCDDEEFF00);
        CHECK(n == 0x100 && Golden(g, (uint64_t)(uintptr_t)(a + 0x300), 0x99AABBCCDDEEFF00, 0x1122334455667788) == n && !memcmp(a, g, sizeof a));
        CHECK(TT_SWITCH == 0x300 && TT_COUNT == 0x304 && TT_UNWIND == 0x380 && !memcmp(kTtUnwind, "\x01\x07\x02\x00\x07\x01\x19\x00", 8)); }
    // any byte of the game's code changed (but a call's distance) = refused, nothing written
    Game(); g_core = &core;
    for (int i = 0; i < (int)sizeof kTtCheck; ++i) if (!TtRel32Byte((size_t)i)) for (int f = 1; f < 256; f += 254) { Game(); *(uint8_t*)(B + kTipCheck + i) ^= (uint8_t)f; Refused("check byte", i); }
    for (int i = 0; i < (int)sizeof kTtTick; ++i) for (int f = 1; f < 256; f += 254) { Game(); *(uint8_t*)(B + kTipTick + i) ^= (uint8_t)f; Refused("tick byte", i); }
    for (int i = 1; i < 5; ++i) { Game(); *(uint8_t*)(B + kTipSite + i) ^= 1; Refused("the call goes elsewhere (another mod's hook)", i); }
    CHECK(g_claims == 0);  // never claimed before the bytes are right
    Game(); g_claimOk = 0; Refused("claimed by another mod", 0); CHECK(g_claims == 1); g_claimOk = 1;
    CHECK(!Ask()); g_pressed = 1; CHECK(Ask()); g_pressed = 0;
    // the player's switch before the hook is there: kept
    Game(); g_tt.state = N3TRIPS_TIP_PENDING; CHECK(t->tip_state() == N3TRIPS_TIP_PENDING && t->tip_skip(1) == 1 && t->tip_count() == 0 && !Ask());
    *(uint8_t*)(B + kTipCheck + 29) ^= 0x55; *(uint8_t*)(B + kTipCheck + 38) ^= 0x55;  // other builds: the other calls' distances differ
    g_core = 0;  // and no Core: the hook works without it
    CHECK(TtInstall() && t->tip_state() == N3TRIPS_TIP_READY);
    Call(kTipCheck + 27, 0x1000); Call(kTipCheck + 36, 0x1000);
    {   // what is in memory now: one call moved, the thunk page byte for byte
        static uint8_t g[TT_PAGE]; const uint8_t* s = (const uint8_t*)(B + kTipSite); int32_t rel; memcpy(&rel, s + 1, 4);
        CHECK(s[0] == 0xE8 && s + 5 + rel == g_tt.page);
        CHECK(Golden(g, (uint64_t)(uintptr_t)(g_tt.page + 0x300), (uint64_t)(uintptr_t)&TtCovered, B + kTipCallee) == 0x100);
        memcpy(g + 0x380, kTtUnwind, 8); g[0x300] = 1; CHECK(!memcmp(g, g_tt.page, sizeof g));
        for (int i = 0; i < (int)sizeof kTtCheck; ++i) if (!TtRel32Byte((size_t)i)) CHECK(*(uint8_t*)(B + kTipCheck + i) == kTtCheck[i]);
        CHECK(!memcmp((void*)(B + kTipTick), kTtTick, sizeof kTtTick));
        DWORD64 ib = 0; const RUNTIME_FUNCTION* rf = RtlLookupFunctionEntry((DWORD64)(uintptr_t)g_tt.page + 4, &ib, 0);
        CHECK(rf && ib == (DWORD64)(uintptr_t)g_tt.page && rf->BeginAddress == 0 && rf->EndAddress == 0x100 && rf->UnwindData == 0x380); }
    CHECK(Ask() && t->tip_count() == 1);                    // the switch asked before the install works after it
    CHECK(t->tip_skip(0) == 1 && !Ask());                   // off, no Core, no overlay: the plain game
    g_pressed = 1; CHECK(Ask() && t->tip_count() == 1); g_pressed = 0;  // the player's own press closes the page, and is not counted
    g_core = &core; CHECK(!Ask());                          // no Engine Fix
    g_ovOn = 1; g_ov.tip_allowed = Allowed; g_cover = 1;
    for (uint32_t v = 1; v < 3; ++v) { g_ov.hdr.version = v; g_ov.hdr.size = (uint32_t)(v == 1 ? offsetof(N3OverlayApi, notice_show) : offsetof(N3OverlayApi, tip_allowed)); CHECK(!Ask() && !g_asked); }  // older ones: toast, the notice box
    g_ov.hdr.version = 3; CHECK(!Ask() && !g_asked);  // a table that ends before the field, whatever its version says
    g_ov.hdr.size = sizeof g_ov; g_ov.tip_allowed = 0; CHECK(!Ask()); g_ov.tip_allowed = Allowed;
    g_cover = 0; CHECK(!Ask() && g_asked == 1);
    g_cover = 1; CHECK(Ask() && g_asked == 2 && t->tip_count() == 2);  // a trip's loading cover, with the player's switch off
    g_cover = 0; CHECK(!Ask());
    CHECK(t->tip_skip(7) == 1 && Ask() && g_asked == 3 && g_tt.page[TT_SWITCH] == 1);  // the switch alone; the overlay is not asked
    t->tip_skip(0); CHECK(!Ask());
    // the tool's start brings the hook up by itself, on its own thread, once the game's code is unpacked
    g_gr_exec[0].p = (const uint8_t*)(B + 0x2000); g_gr_exec[0].n = 0x1000; g_gr_nexec = 1;  // where the spots go
    Game(); g_tt.state = N3TRIPS_TIP_PENDING; g_tt.page = 0; *(uint8_t*)(B + kTipTick) = 0;
    CHECK(Nioh3Mod_Init(&core) == 7 && g_published && g_session); Sleep(600); CHECK(t->tip_state() == N3TRIPS_TIP_PENDING);
    *(uint8_t*)(B + kTipTick) = 0x40; Unpacked(); for (int i = 0; i < 100 && !t->tip_state(); ++i) Sleep(50);
    CHECK(t->tip_state() == N3TRIPS_TIP_READY && !Ask() && t->tip_skip(1) && Ask());
    printf("%s trips_tip_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    fflush(stdout); ExitProcess(g_f ? 1 : 0);
}
