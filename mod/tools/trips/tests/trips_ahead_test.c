// trips_ahead_test.c - loading a place of the same world ahead and swapping to it (trips_ahead_calc.h, trips_ahead.h): the rules, the two hooked
// radius tests, whole swaps on the made-up game of trips_scroll_test.c. Arguments: unpacked game images, in each of them both tests must be found
// (nothing of them runs; not there = skipped). Exit 0 = PASS.
#define N3_SCROLL_GAME_ONLY
#include "trips_scroll_test.c"

static void AheadRules(void) {
    AhLand s; AhIn in; char id[24]; int e;
    // falls 1 m, comes to rest
    AhLandStart(&s); CHECK(AhLandStep(&s, 1000, 100, 100, 0) == AH_WAIT && AhLandStep(&s, 1050, 100, 60, 0) == AH_WAIT && AhLandStep(&s, 1100, 100, 0, 0) == AH_WAIT && AhLandStep(&s, 1199, 100, 0.5f, 0) == AH_WAIT && AhLandStep(&s, 1200, 100, 0, 0) == AH_LANDED);
    // hangs at the pose: no ground yet, however long; the pose on the floor itself needs every cell
    AhLandStart(&s); for (uint32_t t = 0; t < 9000; t += 50) CHECK(AhLandStep(&s, t, 100, 100, 0) == AH_WAIT);
    CHECK(AhLandStep(&s, 9000, 100, 100, 1) == AH_WAIT && AhLandStep(&s, 9400, 100, 100, 1) == AH_WAIT && AhLandStep(&s, 9450, 100, 100, 0) == AH_WAIT && AhLandStep(&s, 9500, 100, 100, 1) == AH_WAIT && AhLandStep(&s, 10002, 100, 100, 1) == AH_STANDS);
    AhLandStart(&s); CHECK(AhLandStep(&s, 1, 100, -299, 1) == AH_WAIT && AhLandStep(&s, 200, 100, -301, 1) == AH_FALLS);
    memset(&in, 0, sizeof in); CHECK(!AhInStep(&in, 0, 0, 9, 0) && !AhInStep(&in, 1000, 0, 9, 0) && !AhInStep(&in, 1000, 1, 9, 0) && !AhInStep(&in, 1200, 1, 10, 0) && !AhInStep(&in, 1450, 1, 10, 1) && !AhInStep(&in, 1500, 1, 10, 0) && AhInStep(&in, 1802, 1, 10, 0));
    // the surroundings: calm = soon; something was missing = quiet for longer; steady = taken as it is; moving = the limit; not readable = never "there"
    ArWait w; ArNow n = {1, 0, 0, 0, 0, 900, 400, 0}; ArStart(&w, 1000); CHECK(!ArStep(&w, 1000, &n) && !ArStep(&w, 1200, &n) && ArStep(&w, 1251, &n) == AR_READY);
    ArStart(&w, 1000); n.near_ = 40; CHECK(!ArStep(&w, 1000, &n)); n.near_ = 0; n.all = 900; CHECK(!ArStep(&w, 2000, &n) && !ArStep(&w, 2300, &n)); n.near_ = 5; CHECK(!ArStep(&w, 2400, &n)); n.near_ = 0; CHECK(!ArStep(&w, 2500, &n) && !ArStep(&w, 2990, &n) && ArStep(&w, 3001, &n) == AR_READY);
    { ArWait v; ArNow m = {1, 0, 0, 36, 0, 900, 400, 0}; ArStart(&v, 1000); CHECK(!ArStep(&v, 1000, &m) && !ArStep(&v, 1200, &m)); m.all = 224; CHECK(!ArStep(&v, 1251, &m) && !ArStep(&v, 1700, &m));  // the loads only begin: it goes on
      m.near_ = 90; CHECK(!ArStep(&v, 1740, &m) && !ArStep(&v, 2740, &m)); m.near_ = 0; m.all = 100; CHECK(!ArStep(&v, 2800, &m) && ArStep(&v, 3302, &m) == AR_READY && v.msNear == 1040 && !v.msCells && v.msMore == 51); }
    ArStart(&w, 1000); n.near_ = 7; CHECK(!ArStep(&w, 1000, &n) && !ArStep(&w, 6900, &n) && ArStep(&w, 7000, &n) == AR_STUCK);
    ArStart(&w, 1000); for (uint32_t k = 1000; k < 21000; k += 100) { n.all = (int)k; CHECK(!ArStep(&w, k, &n)); } CHECK(ArStep(&w, 21000, &n) == AR_LATE);
    ArStart(&w, 1000); memset(&n, 0, sizeof n); CHECK(!ArStep(&w, 1000, &n) && !ArStep(&w, 3000, &n) && ArStep(&w, 7000, &n) == AR_STUCK);
    // 12-25, 22:55:47, 'Mikatagahara': 6 loads elsewhere, then nothing on its way and an empty list; 2380 pieces come into it later, then their loads
    { ArStart(&w, 1000); ArNow m = {1, 0, 0, 6}; uint32_t t = 1000; for (; t < 1250; t += 10) { m.all = 6 + (int)(t - 1000) / 50; CHECK(!ArStep(&w, t, &m)); } m.all = 0; for (; t < 4000; t += 10) CHECK(!ArStep(&w, t, &m));  // lifted at 2203
      m.known = 2380; for (; t < 4500; t += 10) CHECK(!ArStep(&w, t, &m)); m.near_ = 1300; m.all = 2136; for (; t < 11500; t += 10) CHECK(!ArStep(&w, t, &m));  // none of them is loaded: no "it does not move any more"
      for (; m.near_; t += 10) { m.near_ -= 10; m.loaded += 10; CHECK(!ArStep(&w, t, &m)); } m.all = 0; const uint32_t end = t; int r = 0; for (; !r && t < end + 2000; t += 10) r = ArStep(&w, t, &m); CHECK(r == AR_READY && t - end >= AR_QUIET_MS && t - end < 700); }
    { ArStart(&w, 1000); ArNow m = {1}; uint32_t t = 1000; int r = 0; for (; !r && t < 30000; t += 10) r = ArStep(&w, t, &m); CHECK(r == AR_BARE && t > 1000 + AR_BARE_MS && t < 1100 + AR_BARE_MS && strstr(ArWord(r), "known here")); }  // a place that has none
    { ArStart(&w, 1000); ArNow m = {1, 0, 0, 0, 0, 900, 400, 3}; CHECK(!ArStep(&w, 1000, &m) && !ArStep(&w, 2400, &m) && ArStep(&w, 2502, &m) == AR_READY); }  // cells without a record: a moment longer
    { ArStart(&w, 1000); ArNow m = {1, 0, 0, 0, 0, 100, 40, 0}; for (uint32_t t = 1000; t < 3000; t += 100) { m.known += 100; m.loaded += 40; CHECK(!ArStep(&w, t, &m)); } CHECK(!ArStep(&w, 3000, &m) && ArStep(&w, 3501, &m) == AR_READY); }  // the list still grows
    // the pace: not before the usual frame is known; slower frames hold it, a scene that stays slower becomes the usual one
    AhPace a; memset(&a, 0, sizeof a); uint32_t at = 1000; for (int i = 0; i < 29; ++i) AhPaceFrame(&a, at += 8, 8); CHECK(!AhPaceOk(&a, at)); AhPaceFrame(&a, at, 900); CHECK(!AhPaceOk(&a, at)); AhPaceFrame(&a, at += 8, 8); CHECK(AhPaceOk(&a, at) && a.base == 8);
    for (int i = 0; i < 30; ++i) AhPaceFrame(&a, at += 9, 9); CHECK(AhPaceOk(&a, at)); for (int i = 0; i < 30; ++i) AhPaceFrame(&a, at += 12, 12); CHECK(!AhPaceOk(&a, at) && !AhPaceOk(&a, at + 1900) && AhPaceOk(&a, at + 2002) && a.holds == 1);
    for (int i = 0; i < 30; ++i) AhPaceFrame(&a, at += 8, i == 5 ? 60 : 8); CHECK(!AhPaceOk(&a, at)); for (int i = 0; i < 1200; ++i) AhPaceFrame(&a, at += 12, 12); CHECK(AhPaceOk(&a, at));
    CHECK(AhParse("swap REA75 wait\r\n", id, &e) && !strcmp(id, "REA75") && e == AH_UNTIL_IN && AhParse("swap back off", id, &e) && e == AH_NOLOAD && AhParse("swap x 1500", id, &e) && e == 1500 && AhParse("swap x 0", id, &e) && e == 0);
    CHECK(!AhParse("swap x", id, &e) && !AhParse("swap x 1500 y", id, &e) && !AhParse("swap x -5", id, &e) && !AhParse("swap x 99999999999", id, &e) && !AhParse("swap x 5s", id, &e) && !AhParse("arenas", id, &e));
}

// ---- the loader's code: two calls of the radius test
enum { LOADER = 0x17FEEC, TOUCH = 0x180644 };
static int g_looks;
static uint8_t FakeTouch(const float* ball, const float* box) { GAME_ALIGNED(ball, 16); ++g_looks; const float x = ball[0] - box[0], y = ball[1] - box[1], z = ball[2] - box[2]; return x * x + y * y + z * z <= ball[4] * ball[4]; }
static uint8_t* Loader(uintptr_t at, uintptr_t fn) {
    uint8_t* p = Put((uint8_t*)at, "48 8D 4D 90 E8 00 00 00 00 44 8B 5C 24 20 84 C0 74 58 83 7C 24 40 00 41 B2 01 74 27"); Rel((uint8_t*)at + 5, fn);
    uint8_t* q = Put(p, "41 8B D3 48 8B CB E8 00 00 00 00 84 C0 75 18 48 8D 55 D0 48 8D 4D B0 E8 00 00 00 00 44 8B 5C 24 20 84 C0 41 0F 95 C2"); Rel(p + 24, fn);
    return q;
}
static uint8_t Look(int i, float x, float z, float r) {  // as the game asks: is this cell in reach of the player (at 0, 0, 0)
    __attribute__((aligned(16))) float ball[8] = {0, 0, 0, 0, r}, box[4] = {x, 0, z}; uint8_t* const site[2] = {(uint8_t*)B + LOADER + 4, (uint8_t*)B + LOADER + 51};
    const uint8_t a = ((uint8_t (*)(const float*, const float*))SiteFn((uintptr_t)site[i]))(ball, box);
    CHECK(ball[0] == 0 && ball[4] == r); return a;
}
static const float *g_from, *g_was; static float g_fromX, g_dt; static int g_cellCalls;
static void FakeCellUpdate(uint64_t o, uint64_t job, float a, float b, const float* from, const float* was) { (void)o; GAME_ALIGNED(from, 16); CHECK(job == 7 && b == 2); g_dt = a; g_from = from; g_was = was; g_fromX = from[0]; ++g_cellCalls; }
static void Hook(void) {
    const char* why = 0; uint8_t* at[2]; uint8_t was[0x100]; g_gr_nexec = 1; g_gr_exec[0].p = (uint8_t*)B + 0x17F000; g_gr_exec[0].n = 0x1200;
    Jump(B + TOUCH, (void*)FakeTouch);
    CHECK(!AhFind(at, &why) && strstr(why, "not found"));
    uint8_t* end = Loader(B + LOADER, B + TOUCH); CHECK(AhFind(at, &why) && at[0] == (uint8_t*)B + LOADER + 4 && *at[1] == 0xE8 && at[1] - at[0] == 47);
    Loader((uintptr_t)end + 32, B + TOUCH); CHECK(!AhFind(at, &why) && strstr(why, "twice")); memset(end, 0, 0x100);
    Rel((uint8_t*)B + LOADER + 5, B + TOUCH + 16); CHECK(!AhFind(at, &why) && strstr(why, "recognised")); Rel((uint8_t*)B + LOADER + 5, B + TOUCH);
    // not possible: nothing is written, and a point ahead does nothing
    memcpy(was, (void*)(B + LOADER), sizeof was); *(uint8_t*)(B + LOADER + 4) = 0x90; CHECK(!AhHook() && !AhHook() && g_ah_hook == -1); *(uint8_t*)(B + LOADER + 4) = 0xE8; CHECK(!memcmp(was, (void*)(B + LOADER), sizeof was));
    const float far1[3] = {50000, 0, 0}; AhPoint(far1); CHECK(!g_ah.on); AhPoint(0);
    uint8_t* const cu = (uint8_t*)B + 0x17F800; Put(cu, kAhCellPat); Rel(cu + AH_CELL_CALL + 1, B + TOUCH + 0x40); Jump(B + TOUCH + 0x40, (void*)FakeCellUpdate);
    g_ah_hook = 0; CHECK(AhHook() && AhHook() && g_ah_hook == 1 && g_ah_cellHook == 1);
    for (int i = 0; i < 2; ++i) {
        g_looks = 0; CHECK(Look(i, 100, 0, 200) && !Look(i, 50100, 0, 200) && g_looks == 2);  // no point: the game's own answer, asked once
        AhPoint(far1); CHECK(g_ah.on && !g_ah.asked && Look(i, 100, 0, 200) && !g_ah.asked && Look(i, 50100, 0, 200) && g_ah.asked == 1 && !Look(i, 50300, 0, 200) && Look(i, 50300, 0, 400) && !Look(i, 25000, 0, 400));  // the cell's own radius
        AhPoint(0); CHECK(!Look(i, 50100, 0, 200));
    }
}

// ---- whole swaps
static uint8_t g_stage[0x2000], g_cell[16][0x200], g_cobj[16][0x200]; static uint64_t FakeCell(uint64_t t, uint64_t i) { (void)t; return i < 16 ? (uint64_t)(uintptr_t)g_cell[i] : 0; }
static float g_floor; static int g_ground; static uint32_t g_groundAt; static int g_puts; static float g_pose[4];
#define PL ((float*)(g_pl + 0x110))
static void PosPut(uint64_t pl, const float* p, float yaw) { GAME_ALIGNED(p, 16); (void)pl; memcpy(PL, p, 12); memcpy(g_pose, p, 12); g_pose[3] = yaw; ++g_puts; g_groundAt = GetTickCount() + 40; }
static float FakeYaw(uint64_t pl) { (void)pl; return 1.0f; }
static struct { uint8_t a[0x70]; float scale[4], pos[4], ext[4]; uint8_t b[0x10D - 0xA0], state, c[18]; } g_wide = {.scale = {1, 1, 1}, .ext = {1e7f, 1, 1}, .state = 5}; static uint64_t g_wideList[1][2];  // the ground: loaded, near to everything
static int g_noGround;  // the game has not listed any piece yet
static void Cells(int n, int blocking) {
    g_wideList[0][1] = (uint64_t)(uintptr_t)&g_wide; *(uint64_t*)(g_stage + 0x560) = (uint64_t)n; for (int i = 0; i < 16; ++i) { *(uint64_t*)(g_cell[i] + 0x30) = (uint64_t)(uintptr_t)g_cobj[i]; g_cobj[i][0x1F0] = 1; *(uint64_t*)(g_cobj[i] + 0x180) = 0; *(int32_t*)(g_cobj[i] + 0x1EC) = i < blocking ? 30 : 0; }
    if (n && !g_noGround) { *(uint64_t*)(g_cobj[n - 1] + 0x180) = (uint64_t)(uintptr_t)g_wideList; *(uint64_t*)(g_cobj[n - 1] + 0x188) = 1; }
}
static struct { uint8_t a[0x70]; float scale[4], pos[4], ext[4]; uint8_t b[0x10D - 0xA0], state, c[18]; } g_piece[64]; static uint64_t g_list[64][2];
static void Pieces(int cells, int each, float x) {  // the first cells wait for that many pieces, all at x
    _Static_assert(offsetof(__typeof__(g_piece[0]), state) == 0x10D, "the piece's state"); Cells(9, cells); memset(g_piece, 0, sizeof g_piece);
    for (int i = 0; i < 64; ++i) { g_list[i][1] = (uint64_t)(uintptr_t)&g_piece[i]; g_piece[i].state = i < each ? 3 : 5; g_piece[i].scale[0] = 1; g_piece[i].pos[0] = x; g_piece[i].pos[1] = 100; g_piece[i].pos[2] = 2000; }
    for (int i = 0; i < cells; ++i) { *(int32_t*)(g_cobj[i] + 0x1EC) = each; *(uint64_t*)(g_cobj[i] + 0x180) = (uint64_t)(uintptr_t)g_list; *(uint64_t*)(g_cobj[i] + 0x188) = 64; }
}
// the camera as the game has it: the old one follows at 50 units a frame, a reset builds a new one, which stands behind him in the next frame
static uint8_t g_camMgr[0x200]; static int g_camResets, g_camNew, g_camDeaf;  // deaf: that many resets do nothing
#define EYE ((float*)(g_camMgr + 0x40))
static void FakeCamReset(void* m) { CHECK(m == g_camMgr); ++g_camResets; if (g_camDeaf > 0) --g_camDeaf; else g_camNew = 1; }
static void CamAt(void) { EYE[0] = PL[0] - 580; EYE[1] = PL[1] + 250; EYE[2] = PL[2]; g_camNew = 0; }
static void CamFrame(void) {
    const float d[3] = {PL[0] - 580 - EYE[0], PL[1] + 250 - EYE[1], PL[2] - EYE[2]}, l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (g_camNew || l <= 50) { CamAt(); return; }
    for (int i = 0; i < 3; ++i) EYE[i] += d[i] / l * 50;
}
static void CamHook(void) {  // 3B3B1C: sub rsp,28; mov rcx,[4751490]; the reset; add rsp,28; ret
    uint8_t* c = (uint8_t*)B + 0x3B3B1C; const uint64_t fn = (uint64_t)(uintptr_t)FakeCamReset; const int32_t rel = 0x4751490 - (0x3B3B1C + 11);
    memcpy(c, "\x48\x83\xEC\x28\x48\x8B\x0D", 7); memcpy(c + 7, &rel, 4); c[11] = 0x48; c[12] = 0xB8; memcpy(c + 13, &fn, 8); memcpy(c + 21, "\xFF\xD0\x48\x83\xC4\x28\xC3", 7);
    *(uint64_t*)(B + 0x4751490) = (uint64_t)(uintptr_t)g_camMgr;
}
static void World(void) {  // one frame: the ground answers 40 ms after a put
    CamFrame(); PcTick();
    if ((int32_t)(GetTickCount() - g_groundAt) < 0) return;
    if (g_ground == 1) PL[1] = g_floor; else if (g_ground == 2) PL[1] -= 60;  // 1 = floor, 0 = hangs, 2 = falls through
}
static void Frames(uint32_t ms) { const uint32_t t0 = GetTickCount(); while (GetTickCount() - t0 < ms) { World(); Sleep(10); } }  // by the clock: a busy PC makes 100 sleeps last over PC_MS
static int Run(uint32_t ms, int allowed) { const uint32_t t0 = GetTickCount(); while (GetTickCount() - t0 < ms && (g_pw.st || g_pw_ask)) { World(); PwTick(allowed); Sleep(5); } return g_pw.st; }
static void Ask2(const char* id, int early) { snprintf(g_pw_req.id, sizeof g_pw_req.id, "%s", id); g_pw_req.early = early; g_pw_ask = 1; }
static void Fresh2(void) {
    Now(1, 0, 1, SCROLL); { uint8_t* tab = *(uint8_t**)(B + 0x4745348); *(uint64_t*)(tab + 0x1338) = *(uint64_t*)(tab + 0x1360) = (uint64_t)(uintptr_t)g_pl; }
    PL[0] = 1000; PL[1] = 50; PL[2] = 2000; g_ground = 1; g_floor = 0; g_puts = 0; g_pw_backWorld = -1; memset(&g_pw, 0, sizeof g_pw); AhPoint(0); Cells(9, 0); g_fd_want = 0; g_camResets = g_camDeaf = 0; memset(&g_pc, 0, sizeof g_pc); CamAt();
}
static void CellSides(void) {  // whose place a cell's pieces are loaded from
    AhCellFn f = (AhCellFn)SiteFn(B + 0x17F800 + AH_CELL_CALL); __attribute__((aligned(16))) float me[4] = {0, 0, 0, 1}, was[4] = {1, 0, 0, 1}; const float far1[3] = {60000, 100, 2000}; const uint64_t o = (uint64_t)(uintptr_t)g_cobj[0];
    AhPoint(0); Pieces(1, 0, 60000); f(o, 7, 1, 2, me, was); CHECK(g_from == me && g_was == was && g_dt == 1);  // no point: nothing changes
    AhPoint(far1); f(o, 7, 1, 2, me, was); CHECK(g_from != me && g_fromX == 60000 && g_was == g_from && g_ah.cells == 1 && AhSeen(o)); { ArNow n = ArReadEx(far1, AhSeen); CHECK(n.there == 64 && !n.near_ && !AhMissing(&n)); n.there = 0; CHECK(AhMissing(&n)); }
    AhPoint(far1); g_piece[63].pos[0] = 20000; f(o, 7, 1, 2, me, was); CHECK(g_from == me && !g_ah.cells && !AhSeen(o));  // one piece near the player: the whole cell stays his
    AhPoint(far1); Pieces(1, 0, 90000); f(o, 7, 1, 2, me, was); CHECK(g_from == me);  // neither
    AhPoint(far1); f(0, 7, 1, 2, me, was); CHECK(g_from == me && g_cellCalls == 5);
    // while a fight is on: one cell after the other, the next when the last has its pieces
    Pieces(3, 0, 60000); AhPoint(far1); AhPaceTick(GetTickCount()); f(o, 7, 1, 2, me, was); CHECK(g_from == me && g_ah.paced && g_ah.waitAt); { ArNow n = {1, 0, 0, 0, 9}; CHECK(AhMissing(&n)); }
    const uint64_t o2 = (uint64_t)(uintptr_t)g_cobj[1]; uint32_t t0 = GetTickCount(); while (!g_ah.go && GetTickCount() - t0 < 5000) { AhPaceTick(GetTickCount()); Sleep(4); }
    CHECK(g_ah.go); f(o, 7, 1, 2, me, was); CHECK(g_from != me && !g_ah.go && g_ah.nOpen == 1); f(o2, 7, 1, 2, me, was); CHECK(g_from == me); f(o, 7, 1, 2, me, was); CHECK(g_from != me);
    *(int32_t*)(g_cobj[0] + 0x1EC) = 5; t0 = GetTickCount(); while (GetTickCount() - t0 < 500) { AhPaceTick(GetTickCount()); Sleep(4); } CHECK(!g_ah.go);
    *(int32_t*)(g_cobj[0] + 0x1EC) = 0; t0 = GetTickCount(); while (!g_ah.go && GetTickCount() - t0 < 5000) { AhPaceTick(GetTickCount()); Sleep(4); } f(o2, 7, 1, 2, me, was); CHECK(g_from != me && g_ah.nOpen == 2);
    AhPoint(far1); f(o2, 7, 1, 2, me, was); CHECK(g_from != me && !g_ah.paced);  // the change itself: all of them at once
 AhPoint(0); g_ah_cellHook = 0;  // the made-up cells of the swaps have no pieces
}
static void Swaps(void) {
    Jump(B + 0xD3B9C, (void*)FakeCell); *(uint64_t*)(B + 0x45B9E58) = (uint64_t)(uintptr_t)g_stage; CellSides();
    static uint8_t am[0x200]; *(uint64_t*)(g_ch + 0x48) = (uint64_t)(uintptr_t)am;
    *(uint64_t*)(B + 0x45B9E58) = (uint64_t)(uintptr_t)g_stage; g_stage[0x500] = 0xB1; g_stage[0x889] = 5;
    Jump(B + 0x1C27010, (void*)PosPut); Jump(B + 0xD3B9C, (void*)FakeCell); Jump(B + 0x356018, (void*)FakeYaw); Jump(B + 0x3A083C, (void*)FakeNop); Jump(B + 0xA429B4, (void*)FakeNop); Jump(B + 0x1C2A3CC, (void*)FakeNop);
    CamHook(); g_cfg_fade = 1; g_fd_ok = 1; g_fd_alpha = 255; g_nrows = 2;
    ArenaRow* r = &g_rows[0]; memset(r, 0, 2 * sizeof *r); r->mission = 0xEA75; r->world = 0xB1; strcpy(r->id, "REA75"); strcpy(r->name, "There"); r->p[0] = 51000; r->p[1] = 100; r->p[2] = 2000; r->p[3] = 90;
    r[1] = r[0]; r[1].mission = 0x15FF; r[1].world = 0x96; strcpy(r[1].id, "R15FF"); const char* why;
    Fresh2(); CHECK(PwList() == 1);
    // refused: not in a run, another world, unknown, nothing to go back to
    Ask2("REA75", AH_NOLOAD); PwTick(0); CHECK(!g_pw.st && !g_puts); Ask2("R15FF", AH_NOLOAD); PwTick(1); CHECK(!g_pw.st); Ask2("nowhere", AH_NOLOAD); PwTick(1); CHECK(!g_pw.st); Ask2("back", AH_NOLOAD); PwTick(1); CHECK(!g_pw.st && !g_puts && !g_fd_want);
    g_game[0x58B] = 1; CHECK(!PwStart("x", r->p, AH_NOLOAD, &why) && strstr(why, "paused")); g_game[0x58B] = 0;
    // without loading ahead: black at once, one put, the cover only lifts on the floor
    g_fd_alpha = 0; Ask2("ea75", AH_NOLOAD); PwTick(1); PwTick(1); CHECK(g_pw.st == PW_COVER && g_fd_want == 1 && !g_puts && !g_ah.on);
    g_fd_alpha = 255; g_ground = 0; Run(400, 1); CHECK(g_pw.st == PW_LAND && g_puts == 1 && g_pose[0] == 51000 && g_pose[3] == 90 && g_fd_want == 1);  // hangs: every cell is done, but not for long enough
    Cells(9, 3); Run(700, 1); CHECK(g_pw.st == PW_LAND && g_fd_want == 1); g_ground = 1; Run(900, 1); CHECK(g_pw.st == PW_LAND && g_pw.floor && g_fd_want == 1);  // on the floor, but not everything is there: still dark
    PL[0] += 400; Run(100, 1); CHECK(g_puts == 2 && PL[0] == 51000);  // he does not walk away in the dark
    Pieces(3, 40, 51000 + 40000); CHECK(Run(1500, 1) == PW_OFF && g_puts == 2 && !g_fd_want && g_pw.tDone && g_pw.how == AR_READY && g_pw.ar.last.all == 120);  // what is far away does not hold it
    Pieces(3, 40, 51000 + 9000); { const float at[3] = {51000, 100, 2000}; ArNow n = ArRead(at); CHECK(n.read && n.near_ == 120 && n.all == 120 && !n.unset); g_piece[0].ext[0] = 1; g_cobj[8][0x1F0] = 0; n = ArRead(at); CHECK(n.unset == 1); }
    Pieces(1, 0, 51000); { const float at[3] = {51000, 100, 2000};  // loaded and still not to be seen: the line says what holds it back
        for (int i = 0; i < 64; ++i) { uint8_t* q = (uint8_t*)&g_piece[i]; *(uint64_t*)(q + 0xB8) = i < 10 ? 1 : i < 50 ? 0x21 : 0x41; q[0x111] = i < 50 ? 7 : 0; q[0x10E] = 0xFF; }
        g_stage[0x842] = 1; g_stage[0x840] = 5; g_stage[0x19F0] = 0x80; ArLook("test", at); CHECK(strstr(g_ar_said, "65 pieces nearby, 65 loaded, 10 of them to be seen; held back: 8:0 10:0 group:40 phase:14") && strstr(g_ar_said, "groups 7:40; stage phase 5, groups off 80 0")); }
    Pieces(3, 40, 51000 + 40000); g_piece[0].ext[0] = 60000; { const float at[3] = {51000, 100, 2000}; CHECK(ArRead(at).near_ == 3); } Cells(9, 0);  // a large one reaches him
    // back, with the cells first: the cover waits for them, the point is off afterwards
    Ask2("back", AH_UNTIL_IN); PwTick(1); CHECK(g_pw.st == PW_LOAD && !g_fd_want && g_ah.on && g_ah.p[0] == 1000); Run(500, 1); CHECK(g_pw.st == PW_LOAD);
    CHECK(Look(0, 1100, 0, 5000) && !g_ah.asked); { const float here[3] = {60000, 0, 0}; memcpy(g_ah.p, here, 12); CHECK(Look(1, 60000, 0, 500) && g_ah.asked); }
    Cells(9, 3); Run(400, 1); CHECK(g_pw.st == PW_LOAD); Cells(12, 0); CHECK(Run(3000, 1) == PW_OFF && g_pw.inAt && !g_fd_want && !g_ah.on && PL[0] == 1000 && g_pose[3] > 57 && g_pose[3] < 58);
    // a fixed time: goes although they are not in
    Cells(12, 2); Ask2("REA75", 200); PwTick(1); const uint32_t t0 = GetTickCount(); while (g_pw.st == PW_LOAD) { PwTick(1); Sleep(5); } CHECK(GetTickCount() - t0 < 400 && !g_pw.inAt); Run(1000, 1); CHECK(g_pw.floor && g_fd_want); Cells(12, 0); CHECK(Run(3000, 1) == PW_OFF);
    // no ground there at all: put again, then home, and the player stands where he was
    Fresh2(); g_ground = 2; Ask2("REA75", AH_NOLOAD); PwTick(1); Run(1500, 1); CHECK(g_pw.st == PW_LAND && g_puts >= 2 && PL[1] > -1000); g_pw.tPh -= PW_LAND_MAX; Run(20, 1); CHECK(g_pw.st == PW_HOME && PL[0] == 1000 && g_fd_want); g_ground = 1; CHECK(Run(1000, 1) == PW_OFF && PL[0] == 1000 && !g_fd_want);
    // the run ends, the world changes, a load: given up, no cover and no point stay
    for (int k = 0; k < 3; ++k) { Fresh2(); Ask2("REA75", 5000); PwTick(1); CHECK(g_pw.st == PW_LOAD && g_ah.on); if (k == 1) g_stage[0x500] = 0x96; if (k == 2) g_game[0x58A] = 1; PwTick(k != 0); CHECK(!g_pw.st && !g_ah.on && !g_fd_want && !g_puts); g_stage[0x500] = 0xB1; g_game[0x58A] = 0; }
    // the game version without the two tests: only "off" goes
    Fresh2(); g_ah_hook = -1; CHECK(!PwStart("x", r->p, AH_UNTIL_IN, &why) && strstr(why, "use off") && PwStart("x", r->p, AH_NOLOAD, &why) && Run(3000, 1) == PW_OFF); g_ah_hook = 1;
}
// ---- the Boss run's trip (trips_place.h ArenaTick): boss and control wait for what is around the arena's start
static uint8_t g_resE[0x300]; static uint64_t g_resM; static int g_spawns; static uint64_t FakeKey(uint64_t a, uint32_t id) { (void)a; return id; } static uint64_t FakeRes(uint64_t m, uint64_t k) { (void)m; (void)k; return (uint64_t)(uintptr_t)g_resE; }
static int g_scene; static void SceneHook(void) {  // DA7C0: mov rcx,[scene]; test rcx,rcx; jne -> 1, else 0
    uint8_t* c = (uint8_t*)B + 0xDA7C0; static const uint8_t k[] = {0x48, 0x8B, 0x0D, 0x40, 0, 0, 0, 0x48, 0x85, 0xC9, 0x0F, 0x85, 3, 0, 0, 0, 0x31, 0xC0, 0xC3, 0xB0, 1, 0xC3}; memcpy(c, k, sizeof k); *(uint64_t*)(c + 7 + 0x40) = (uint64_t)g_scene; g_n3_ev_state = 0;
}
static void HSpawn(float* b, uint32_t owner, uint32_t now, uint32_t dt) { (void)b; (void)owner; (void)dt; ++g_spawns; g_ar.spawned = 1; g_ar.tSpawn = now; }
static uint32_t HOwner(void) { return 9; } static void HGone(const char* why) { (void)why; }
static int Bring(uint32_t ms) { const uint32_t t0 = GetTickCount(); while (GetTickCount() - t0 < ms && g_ar.active && !g_ar.released) { CamFrame(); PcTick(); ArenaTick(); Sleep(5); } return g_ar.released; }
static int HomeIn(uint32_t ms) { const uint32_t t0 = GetTickCount(); while (GetTickCount() - t0 < ms && g_rh.active) { CamFrame(); PcTick(); XrTick(); RhTick(); Sleep(5); } return !g_rh.active; }
static void GoHome(int deaf) { Fresh2(); g_camDeaf = deaf; PL[0] = 101000; CamAt(); memset(&g_rh, 0, sizeof g_rh); memset(&g_xr, 0, sizeof g_xr); g_home.valid = 1; g_home.world = 0xB1; g_home.mission = 0; g_home.pos[0] = 1000; g_home.pos[1] = 50; g_home.pos[2] = 2000; g_home.pos[3] = 0; CHECK(TpReturnHome() == 1); RhTick(); CHECK(g_rh.active); }
static void Cameras(void) {  // every move of the tool brings the camera (1000 m each)
    const float p[4] = {101000, 100, 2000, 90}, b[4] = {101500, 100, 2000, 0};
    for (int boss = 0; boss < 2; ++boss) {  // Boss Rush: neither boss nor control before it is there, and not for ever
        Fresh2(); g_spawns = 0; CHECK(StartArenaEx(5, p, b, 0, 0, !boss) == 1 && !FadeBaseReady() && Bring(3000) && PcFar() < PC_NEAR && g_camResets == 1);
        Fresh2(); g_spawns = 0; g_camDeaf = 99; StartArenaEx(5, p, b, 0, 0, !boss); CHECK(!Bring(2000) && !g_spawns && g_camResets > 1); CHECK(Bring(3000) && g_spawns == boss && PcFar() > PC_NEAR);
    }
    g_ar.active = 0;
    GoHome(0); CHECK(HomeIn(6000) && PL[0] == 1000 && PcFar() < PC_NEAR && g_camResets == 1);
    GoHome(99); HomeIn(1500); CHECK(g_rh.active && PL[0] == 1000 && !FadeSettled()); CHECK(HomeIn(6000) && !g_pc.busy);
    // back from another world
    Fresh2(); memset(&g_xr, 0, sizeof g_xr); g_xr.active = 1; g_xr.world = 0xB1; g_xr.t0 = GetTickCount(); g_xr.pos[0] = 101000; g_xr.pos[2] = 2000; { const uint32_t t0 = GetTickCount(); while (g_xr.active && GetTickCount() - t0 < 6000) { World(); XrTick(); Sleep(5); } } World(); World(); CHECK(PL[0] == 101000 && g_camResets == 1 && PcFar() < PC_NEAR);
    // near already: left as it is
    Fresh2(); CHECK(PcWarp(1800, 50, 2000, 0) == 1 && !g_camResets && !PcBusy());
    // an event scene has the camera: not touched; when the scene is over it comes
    Fresh2(); g_scene = 1; SceneHook(); PcWarp(101000, 50, 2000, 0); Run(1, 0); Frames(1000); CHECK(!g_camResets && PcBusy()); g_scene = 0; SceneHook(); Frames(700); CHECK(g_camResets == 1 && !PcBusy());
    // a load begins: the game's own matter. Paused: the time stands still
    Fresh2(); g_camDeaf = 99; PcWarp(101000, 50, 2000, 0); g_game[0x58A] = 1; World(); CHECK(!PcBusy() && g_camResets == 1); g_game[0x58A] = 0;
    // Training's way in: the put alone
    Fresh2(); CHECK(Warp(101000, 50, 2000, 0, 1) == 1 && !g_camResets && !PcBusy());
}
static void BossRun(void) {
    const float p[4] = {51000, 100, 2000, 90}, b[4] = {51500, 100, 2000, 0}; Jump(B + 0x134314, (void*)FakeKey); Jump(B + 0x133440, (void*)FakeRes); g_resE[0x2C8] = 1; g_resM = 1; *(uint64_t*)(B + 0x45B9E60) = (uint64_t)(uintptr_t)&g_resM;
    const N3TripsHost was = g_th; const LONG on = g_th_on; memset(&g_th, 0, sizeof g_th); g_th.size = sizeof g_th; g_th.Spawn = HSpawn; g_th.PickOwner = HOwner; g_th.DespawnAll = HGone; g_th_on = 1;
    for (int boss = 0; boss < 2; ++boss) {  // the way there without a boss, and with the boss placed on arrival
        Fresh2(); g_spawns = 0; Pieces(2, 20, 51000); g_tp_rush_place = boss; CHECK(StartArenaEx(5, p, b, 0, 0, !boss) == 1); g_tp_rush_place = 0;
        CHECK(!Bring(1500) && !g_spawns && g_ar.tReady && !FadeBaseReady());  // pieces are on their way: dark, no boss, no control
        PL[0] += 700; Bring(30); CHECK(PL[0] == 51000);
        Pieces(2, 20, 200000); const uint32_t t0 = GetTickCount(); CHECK(Bring(4000) && g_spawns == boss && GetTickCount() - t0 >= AR_QUIET_MS && GetTickCount() - t0 < 1500);  // what is left is far away
        Fresh2(); g_spawns = 0; Pieces(2, 20, 51000); g_tp_rush_place = boss; StartArenaEx(5, p, b, 0, 0, !boss); g_tp_rush_place = 0; CHECK(Bring(9000) && g_spawns == boss);  // they never come: not for ever
        Fresh2(); g_spawns = 0; g_tp_rush_place = boss; StartArenaEx(5, p, b, 0, 0, !boss); g_tp_rush_place = 0; const uint32_t t1 = GetTickCount(); CHECK(Bring(3000) && g_spawns == boss && GetTickCount() - t1 < 1300);  // all there
    }
    Fresh2(); g_spawns = 0; Pieces(2, 20, 51000); StartArenaEx(5, p, b, 0, 0, 0); CHECK(Bring(1200) && g_spawns == 1);  // every other trip: as before
    Cameras(); g_ar.active = 0; g_th = was; g_th_on = on; Cells(9, 0);
}
#ifndef N3_AHEAD_GAME_ONLY
static void Dump(const char* path) {
    FILE* f = fopen(path, "rb"); IMAGE_DOS_HEADER dos; IMAGE_NT_HEADERS64 nt; const char* why = ""; uint8_t* at[2]; if (!f) { printf("  no dump %s - skipped\n", path); return; }
    CHECK(fread(&dos, sizeof dos, 1, f) == 1 && !fseek(f, dos.e_lfanew, SEEK_SET) && fread(&nt, sizeof nt, 1, f) == 1);
    const uintptr_t b = (uintptr_t)VirtualAlloc(0, nt.OptionalHeader.SizeOfImage, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); CHECK(b != 0); if (!b) { fclose(f); return; }
    rewind(f); fread((void*)b, 1, nt.OptionalHeader.SizeOfImage, f); fclose(f); GrInit(b, Log);
    { GrPat p; const uint8_t* h = 0; CHECK(GrParse(kAhCellPat, &p) && GrScan(&p, &h) == 1 && h[AH_CELL_CALL] == 0xE8); }
    const int ok = AhFind(at, &why); CHECK(ok); if (ok) { CHECK(SiteFn((uintptr_t)at[0]) == SiteFn((uintptr_t)at[1])); printf("  %s: +%llX, +%llX -> +%llX\n", path, (unsigned long long)((uintptr_t)at[0] - b), (unsigned long long)((uintptr_t)at[1] - b), (unsigned long long)((uintptr_t)SiteFn((uintptr_t)at[0]) - b)); } else printf("  %s: %s\n", path, why);
    VirtualFree((void*)b, 0, MEM_RELEASE);
}
int main(int argc, char** argv) {
    InitializeCriticalSection(&g_logcs); snprintf(g_dir, sizeof g_dir, "%s", getenv("N3_RUN_TEST_LOG") ? getenv("N3_RUN_TEST_LOG") : "C:\\none");
    AheadRules();
    B = (uintptr_t)VirtualAlloc(0, 0x4800000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); CHECK(B != 0); if (!B) return 1;
    g_gr_known = 1; FakeScripts(); MakeGame(); Hook(); Swaps(); BossRun();
    for (int i = 1; i < argc; ++i) Dump(argv[i]);
    printf("%s trips_ahead_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    fflush(stdout); TerminateProcess(GetCurrentProcess(), g_f != 0); return 0;
}
#endif
