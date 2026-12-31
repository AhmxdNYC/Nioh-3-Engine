// trips_gate_test.c - the Return object (trips_gate*.h): who has it (rules), then the whole tool with NO Training on the fake game of
// trips_leave_test.c: placed for its owner, its button, the game's own boxes, and that nobody is ever stuck: owner gone, no menu, tool switched off.
// Exit 0 = PASS.
#include <windows.h>
#include "../../../common/tool_bind.h"
static const void* FakeTool(const char* name, uint32_t v, const char* dll);
#define N3ToolGet FakeTool  // the menu and the pads
#define TRIPS_FAKE_GAME_ONLY
#include "trips_leave_test.c"

// ---- the menu and the pad
static int g_menu, g_menuUp, g_pages, g_masks, g_closed; static char g_page[40]; static uint16_t g_btn;
static int MOpen(void) { return g_menuUp; }
static int MClose(const char* w) { (void)w; const int r = g_menuUp; g_menuUp = 0; ++g_closed; return r; }
static int MMask(int m, int ms) { g_masks = ms ? m : 0; return 1; }
static int MPage(const char* s) { if (g_menu != 1 || g_menuUp) return 0; ++g_pages; snprintf(g_page, sizeof g_page, "%s", s); g_menuUp = 1; return 1; }
static int32_t PPad(uint32_t how, N3InputPads* o) { (void)how; o->connected = 1; memcpy((uint8_t*)&o->pad[0] + 4, &g_btn, 2); return 1; }
static const void* FakeTool(const char* name, uint32_t v, const char* dll) {
    static N3MenuStateApi ms = {N3_SVC_HDR(N3MenuStateApi, N3_MENUSTATE_VERSION)}; static N3InputApi in = {N3_SVC_HDR(N3InputApi, N3_INPUT_VERSION)};
    (void)v; (void)dll;
    ms.menu_open = MOpen; ms.menu_close = MClose; ms.mask_buttons = MMask; ms.open_page = MPage; in.pad = PPad;
    return !strcmp(name, N3_INPUT_SVC) ? (const void*)&in : !strcmp(name, N3_MENUSTATE_SVC) && g_menu ? (const void*)&ms : 0;
}
// ---- the game
static uint8_t g_row[0x200]; static int g_there; enum { AWAY = 0x162 };
static uint8_t g_rec[0x100]; static int g_made; static float g_madeAt[4]; static uint32_t g_madeId, g_madeType;
static uint8_t g_row13[0x200]; static int g_there13, g_two;  // a second id, in another arena
static uint64_t FSet(uint32_t id) { return id == 11 || (g_two && id == 13) ? 1 : 0; }
static uint64_t FRec(uint64_t set, uint32_t id) { (void)set; (void)id; *(int32_t*)(g_rec + 8) = 0x353; return (uint64_t)(uintptr_t)g_rec; }
static const float* FMat(void) { static __attribute__((aligned(16))) float m[16]; return m; }
static void FMake(uint64_t rec, uint32_t id, uint32_t mis, float* pos, float* mat, uint8_t f) { GAME_ALIGNED(pos, 16); GAME_ALIGNED(mat, 16); (void)mis; (void)f; int* there = id == 13 ? &g_there13 : &g_there; uint8_t* row = id == 13 ? g_row13 : g_row;
    if (*there) return;  // as the game: it stands already, nothing is done and nothing said
    ++g_made; *there = 1; row[AWAY] = 1; memcpy(row + 0x90, pos, 16); g_madeId = id; g_madeType = *(uint32_t*)(rec + 8); memcpy(g_madeAt, pos, 16); }
static int g_ret, g_box, g_script, g_pm, g_dlg, g_freed;
static void OReq(const uint32_t* p, uint8_t f) { (void)p; (void)f; ++g_ret; }
static uint64_t OBox(void* c, int a) { (void)c; (void)a; ++g_box; return 5; }
static uint64_t OScr(void* c) { (void)c; ++g_script; return 5; }
static void OPm(void* m) { (void)m; ++g_pm; }
static void ODlg(void* a, void* b, void* c, void* d, void* e, int f, uint8_t g) { (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; ++g_dlg; }
static void FFree(void* p) { (void)p; ++g_freed; }
static const wchar_t* FText(uint32_t id) { (void)id; return L"Dies beendet die Mission"; }
static uint32_t g_vmText = 0x3E0C230; static uint64_t g_vm[8], g_vmTop;
static int g_pops;
static void* FArgs(uint8_t* rd, void* ctx) { GAME_ALIGNED(rd, 16); const uint16_t n = 1; memcpy(rd + 0x10C, &n, 2); uint64_t* top = *(uint64_t**)(*(uint8_t**)((uint8_t*)ctx + 8) + 0x20); *top -= 8; ++g_pops; return rd; }  // it takes them off the stack
static uint32_t FArg(void* rd, uint32_t* i) { (void)rd; (void)i; return g_vmText; }
static uint64_t FGadget(uint64_t c) { (void)c; return 0; }

// the characters and the row the game keeps for the object. Its byte is set from the start (a dump of the user's game, 12-24) and takes nothing out. Only the game's delete does
static uint8_t g_chars[6][0x900], g_chHp[6][0x100], g_chTeam[6][0x40]; static uint64_t g_buckets[32]; static int g_lazy;
static uint8_t g_rows2[2][0x40]; static uint64_t g_rowVt[8], g_rowList[6], g_charMgr[1];
static uint64_t FRowGet(uint64_t w) { return (w == (uint64_t)(uintptr_t)g_row13 ? g_there13 * 0x2000 : g_there * 0x1000); }
static uint8_t g_goneMgr[0x100]; static uint64_t g_goneMgrAt; static int g_dels;
static void FDel(uint64_t o) { ++g_dels; CHECK(!*(int32_t*)(g_goneMgr + 0xE4) && (o == 0x1000 ? g_there : o == 0x2000 && g_there13)); if (g_lazy) return; if (o == 0x1000) g_there = 0; else g_there13 = 0; }
static void GoneOn(void) { g_goneMgrAt = (uint64_t)(uintptr_t)g_goneMgr; g_tg_goneAt = (TgGoneAt){(uint64_t)(uintptr_t)FDel, (uint64_t)(uintptr_t)&g_goneMgrAt, 0xE4, AWAY}; g_tg_gone = 1; }
static uint64_t Ch(int i) { return (uint64_t)(uintptr_t)g_chars[i]; }
static void Link(int first, int n) {  // the table: the player, then the enemies first..first+n-1
    uint64_t* next = &g_buckets[4]; memset(g_buckets, 0, sizeof g_buckets);
    *next = g_player + 0xE0; next = (uint64_t*)(uintptr_t)(g_player + 0xE0);
    for (int i = first; i < first + n; ++i) { *next = Ch(i) + 0xE0; next = (uint64_t*)(uintptr_t)(Ch(i) + 0xE0); }
    *next = 0; *(uint64_t*)(TAB + 0xBA0) = (uint64_t)(uintptr_t)g_buckets;
}
static void Foe(int i, int team, uint64_t hp, float x) {
    uint8_t* c = g_chars[i]; const float p[4] = {x, 100, 1000, 0};
    *(uint64_t*)(c + 0x3A0) = (uint64_t)(uintptr_t)g_chHp[i]; *(uint64_t*)(c + 0xB0) = (uint64_t)(uintptr_t)g_chTeam[i]; *(uint32_t*)(c + 4) = 0x10000000u + (uint32_t)i;
    *(int32_t*)(g_chTeam[i] + 0x10) = team; *(uint64_t*)(g_chHp[i] + 0x50) = 1000; *(uint64_t*)(g_chHp[i] + 0x58) = hp; *(int32_t*)(g_chHp[i] + 0x48) = hp ? 0 : 1; memcpy(c + 0x110, p, 16);
}
static void NoList(void) { *(uint64_t*)(TAB + 0xBA0) = 0; }
static void FoeGame(void) {
    static uint64_t pteam[8]; *(uint64_t*)(uintptr_t)(g_player + 0xB0) = (uint64_t)(uintptr_t)pteam;  // the player's team: 0
    g_rowVt[4] = (uint64_t)(uintptr_t)FRowGet; *(uint64_t*)g_row = (uint64_t)(uintptr_t)g_rowVt; *(uint32_t*)(g_row + 0x74) = 0x353; *(uint32_t*)(g_row + 0x78) = 11;
    g_rowList[0] = 7 | 5ull << 32; g_rowList[2] = (0x353u << 4 | 6u) | 11ull << 32; g_rowList[3] = (uint64_t)(uintptr_t)g_row;
    *(uint64_t*)(g_rows2[0] + 0x18) = (uint64_t)(uintptr_t)g_rowList; *(uint64_t*)(g_rows2[0] + 0x20) = 3;
    *(uint64_t*)g_row13 = (uint64_t)(uintptr_t)g_rowVt; *(uint32_t*)(g_row13 + 0x74) = 0x353; *(uint32_t*)(g_row13 + 0x78) = 13; g_rowList[4] = (0x353u << 4 | 6u) | 13ull << 32; g_rowList[5] = (uint64_t)(uintptr_t)g_row13;
    static uint8_t c0[0x80]; *(uint64_t*)(c0 + 0x48) = (uint64_t)(uintptr_t)g_rows2[0]; g_charMgr[0] = (uint64_t)(uintptr_t)c0; *(uint64_t*)(B + 0x45B9E40) = (uint64_t)(uintptr_t)g_charMgr;
}

static void Pos(float x, float y, float z) { float p[4] = {x, y, z, 0}; memcpy((void*)(g_player + 0x110), p, 16); }
static void Tick(int ms) { for (int t = 0; t < ms; t += 50) { g_skip += 50; TgTick(); } }
static N3GateReq Ask(const char* owner, uint32_t flags) { N3GateReq r; memset(&r, 0, sizeof r); r.size = sizeof r; r.flags = flags; snprintf(r.owner, sizeof r.owner, "%s", owner); snprintf(r.page, sizeof r.page, "page.%s", owner);
    r.at[0] = 1000; r.at[1] = 100; r.at[2] = 1000; r.from[0] = 0; r.from[1] = 100; r.from[2] = 1000; return r; }
static int Hold(const N3GateReq* r, int ms) { int k = 0; for (int t = 0; t < ms; t += 50) { k = g_tp_api.gate_hold(r); Tick(50); } return k; }
static int Script_(void) {  // the end object's script asks; its arguments leave the stack once when we answer, never when the game does
    static uint64_t ctx[2]; ctx[1] = (uint64_t)(uintptr_t)g_vm; g_vm[4] = (uint64_t)(uintptr_t)&g_vmTop; g_vmTop = 800; *(volatile int32_t*)(B + 0x44BAE44) = 7;
    const uint64_t n = h_tg_cw2(ctx); const int r = *(volatile int32_t*)(B + 0x44BAE44);
    CHECK(r == -1 ? n == 1 && g_vmTop == 792 : n == 5 && g_vmTop == 800); return r;
}
static void Reset(const char* name) {
    printf("-- %s\n", name);
    NoList(); g_lazy = 0; g_tg_again = 0; g_tg_page = 0; g_menuUp = 0; g_btn = 0; TgSvcDrop("A"); TgSvcDrop("B"); TgSvcDrop("BossRush"); g_skip += 10000;
    At(HOME, M_HOME, 1); TgTick(); At(HOME, M_HOME, 0); Player(1); Pos(1000, 100, 1000); g_skip += 10000; TgTick();
    memset(&g_rh, 0, sizeof g_rh); g_home.valid = 1; g_home.world = HOME; g_home.mission = M_HOME; g_tg_trailN = 0; g_tg_tUse = g_tg_native = 0;
    g_there = g_there13 = g_two = 0; g_dels = 0; g_tg_goneTold = 0;  // the load took them away
    g_made = g_ret = g_box = g_script = g_pm = g_dlg = g_freed = g_pages = g_closed = 0; g_page[0] = 0; g_tp_boss = 0; g_tp_trace.on = 0; g_tg_ended = 0;
    N3TripGateCfg d = N3_TRIP_GATE_CFG; g_tgc = d;
}
#define UP(o) (Pos(1005, 100, 1000), g_tp_api.gate_hold(o), Hold(o, 6000))

static void Rules2(void) {
    printf("-- who has it\n");
    TgHolders t; memset(&t, 0, sizeof t); N3GateReq a = Ask("A", N3GATE_F_OBJECT), b = Ask("B", N3GATE_F_OBJECT), m = Ask("M", N3GATE_F_MISSION);
    CHECK(TgHold(&t, &a, 1000) && !TgHold(&t, &b, 1000) && TgHold(&t, &m, 1000));       // the mission's end is another thing
    CHECK(TgHold(&t, &a, 3000) && !TgHold(&t, &b, 3000) && TgHold(&t, &b, 6100) && !TgHold(&t, &a, 6200));  // A stopped: B, and A waits behind it
    CHECK(TgDrop(&t, "B") && TgHold(&t, &a, 6300) && !TgDrop(&t, "B") && TgFirst(&t, 6300, N3GATE_F_MISSION) == -1);
    TgUsedSet(&t, "A", 1, 6400); CHECK(!TgUsedTake(&t, "B", 6400) && TgUsedTake(&t, "A", 6500) && !TgUsedTake(&t, "A", 6500));
    TgUsedSet(&t, "A", 1, 6400); CHECK(!TgUsedTake(&t, "A", 9500));                      // too late: the fight is another one
    TgUsedSet(&t, "A", 1, 6400); a.flags = N3GATE_F_MISSION; TgHold(&t, &a, 6500); CHECK(!TgUsedTake(&t, "A", 6500));
    b.owner[0] = 0; CHECK(!TgHold(&t, &b, 1)); b = Ask("B", 0); CHECK(!TgHold(&t, &b, 1)); b = Ask("B", N3GATE_F_OBJECT); b.size = 20; CHECK(!TgHold(&t, &b, 1) && !TgHold(&t, 0, 1));
    memset(&t, 0, sizeof t); for (int i = 0; i < TG_HOLDERS + 2; ++i) { char n[4] = {'c', (char)('0' + i), 0}; N3GateReq r = Ask(n, N3GATE_F_OBJECT); CHECK(TgHold(&t, &r, 100) == (i == 0)); }
    a = Ask("A", N3GATE_F_OBJECT); CHECK(TgHold(&t, &a, 9000));                          // lapsed holds make room
}
static void Object(void) {
    const uint32_t F = N3GATE_F_OBJECT | N3GATE_F_AT | N3GATE_F_PLACE; N3GateReq a = Ask("A", F), b = Ask("B", F);
    Reset("placed beside the start, once, on the floor the player stood on");
    CHECK(g_tp_api.hdr.version >= 13 && N3_SVC_HAS(&g_tp_api, N3TripsApi, gate_used) && (TpCaps() & N3TRIPS_CAP_GATE));
    Pos(1005, 40, 1000); CHECK(UP(&a) == (N3GATE_HELD | N3GATE_UP) && g_made == 1 && g_madeId == 11 && g_madeType == 0x353 && fabsf(g_madeAt[0] - 1220) < 1 && g_madeAt[1] == 100);
    CHECK(Hold(&a, 9000) == 3 && g_made == 1);
    b = Ask("B", F); CHECK(!g_tp_api.gate_hold(&b));
    Reset("not before the owner says so, not while it loads, not without a way home");
    a.flags &= ~N3GATE_F_PLACE; UP(&a); CHECK(!g_made); a.flags = F;
    GM[0x58A] = GM[0x592] = 1; Hold(&a, 6000); CHECK(!g_made); GM[0x58A] = GM[0x592] = 0;
    g_home.valid = 0; Hold(&a, 6000); CHECK(!g_made); g_home.valid = 1; Hold(&a, 6000); CHECK(g_made == 1);
    Reset("switched off in the settings"); g_tgc.on = 0; CHECK(!g_tp_api.gate_hold(&a)); Tick(6000); CHECK(!g_made);
    Reset("no gadget record on this map: a made-up one, or none");
    Jump(B + 0x7D4480, (void*)FGadget); UP(&a); CHECK(g_made == 1 && g_madeId == 0x7FFF0353u && g_madeType == 0x353);
    Reset("... none"); g_tgc.fake = 0; UP(&a); Hold(&a, 20000); CHECK(!g_made && g_tg.tried == 3); Jump(B + 0x7D4480, (void*)FSet);
    Reset("the game stands still for a while: still its owner's; let go and held again: the same one, no second");
    UP(&a); g_skip += 20000; TgTick(); CHECK(g_tg.session && g_tg.up && g_tp_api.gate_hold(&a) == 3); g_tp_api.gate_drop("A"); Tick(100); CHECK(!g_tg.session); CHECK(Hold(&a, 6000) == 3 && g_made == 1);
    Reset("the next owner takes the one that stands; another arena gets its own"); g_two = 1;
    UP(&a); g_tp_api.gate_hold(&b); g_tp_api.gate_drop("A"); Hold(&b, 6000); CHECK(g_made == 1 && !strcmp(g_tg.owner, "B") && g_tg.up);
    b.at[0] = 9000; Pos(9005, 100, 1000); Hold(&b, 6000); CHECK(g_made == 2 && fabsf(g_madeAt[0] - 9220) < 1);
}
static void Button(void) {
    const uint32_t F = N3GATE_F_OBJECT | N3GATE_F_AT | N3GATE_F_PLACE; N3GateReq a = Ask("A", F);
    g_menu = 1; (Sleep)(1100); N3Ef(); Reset("the button at it: hidden from the game, opens the owner's page");
    g_skip += 2000; UP(&a); CHECK(g_masks == 0xF000); g_btn = 0x1000; Hold(&a, 100); g_btn = 0; Hold(&a, 100);
    CHECK(g_pages == 1 && !strcmp(g_page, "page.A") && g_tp_api.gate_used("A") == 1 && g_tp_api.gate_used("A") == 0 && !g_tp_api.gate_used("B") && !g_rh.want);
    g_menuUp = 0; Hold(&a, 1000); Pos(3000, 100, 1000); Hold(&a, 3000); CHECK(g_masks == 0); g_btn = 0x1000; Hold(&a, 100); g_btn = 0; Hold(&a, 100); CHECK(g_pages == 1);  // away from it
    Reset("after a Boss Rush only right at it, and not by standing there"); a.flags |= N3GATE_F_CLOSE; UP(&a); g_btn = 0x1000; Hold(&a, 100); g_btn = 0; Hold(&a, 9000); CHECK(!g_pages);
    Pos(1220, 100, 1000); Hold(&a, 9000); CHECK(!g_pages); g_btn = 0x1000; Hold(&a, 100); g_btn = 0; Hold(&a, 100); CHECK(g_pages == 1);
    Reset("standing on it, after having left it once"); a.flags = F; UP(&a); Pos(1220, 100, 1000); Hold(&a, 1000); CHECK(!g_pages); Hold(&a, 1000); CHECK(g_pages == 1);
    Reset("a menu that opens itself"); a.flags = F | N3GATE_F_OWN_MENU; UP(&a); g_btn = 0x1000; Hold(&a, 100); g_btn = 0; Hold(&a, 100); CHECK(!g_pages && g_tp_api.gate_used("A") == 1);
    Reset("its owner is gone: the buttons are the game's again"); a.flags = F; UP(&a); CHECK(g_masks); Tick(4000); CHECK(!g_masks && !g_tg.session);
    Reset("no menu can open: straight home"); UP(&a); g_menu = 2; g_btn = 0x1000; Hold(&a, 100); g_btn = 0; Hold(&a, 100); CHECK(g_rh.want && !g_tp_api.gate_used("A")); g_menu = 1;
}
static void Boxes(void) {
    const uint32_t F = N3GATE_F_OBJECT | N3GATE_F_AT | N3GATE_F_PLACE; N3GateReq a = Ask("A", F); const uint32_t prm[4] = {0};
    Reset("the game's box at the object: the page instead");
    UP(&a); CHECK(Script_() == -1 && !g_script && g_pages == 1); CHECK(h_tg_endconf(0, 0x2613) == 0 && !g_box && g_pages == 1);  // two ways, one page
    g_menuUp = 0; g_skip += 2000; g_tp_api.gate_hold(&a); h_tg_reqret(prm, 1); CHECK(!g_ret && g_pages == 2);
    g_vmText = 0x1234; g_menuUp = 0; g_skip += 2000; g_tp_api.gate_hold(&a); CHECK(Script_() == 7 && g_script == 1); g_vmText = 0x3E0C230;   // another question of the game
    Pos(5000, 100, 1000); CHECK(h_tg_endconf(0, 0x536) == 5 && g_box == 1);                                              // far away, another action
    Reset("the pause menu's end of mission, and the box by its text");
    UP(&a); static int ids[4] = {1, 3, 5, 0}; static uint8_t pm[0x500]; *(int*)(pm + 0x3C8) = 1; *(int*)(pm + 0x3FC) = *(int*)(pm + 0x400) = 1; *(int**)(pm + 0x3D0) = ids;
    h_tg_pmdec1(pm); CHECK(!g_pm && g_pages == 1); *(int*)(pm + 0x3FC) = *(int*)(pm + 0x400) = 0; h_tg_pmdec1(pm); CHECK(g_pm == 1);
    struct { const wchar_t* p; uint64_t r, len, cap; } s = {L"Dies beendet die Mission. Weiter?", 0, 33, 40}, o = {L"Sell this item now?", 0, 19, 40};
    h_tg_dlgopen(0, &s, 0, 0, 0, 0, 0); CHECK(!g_dlg && g_freed == 3); h_tg_dlgopen(0, &o, 0, 0, 0, 0, 0); CHECK(g_dlg == 1 && g_freed == 3);
    Tick(50); CHECK(g_closed == 1 && !g_masks);  // the player answers the game's box: our page closes, the buttons are the game's
    Reset("a boss is alive"); a.flags = F | N3GATE_F_FIGHT; UP(&a); CHECK(!g_made && !g_masks && Script_() == 7);  // whatever ReturnGateAlways says
    Reset("the box setting is off: the game's box, our page out of its way"); a.flags = F; UP(&a); g_tgc.block = 0; CHECK(Script_() == 7 && g_script == 1 && h_tg_endconf(0, 0x2613) == 5 && g_box == 1);
}
// ---- not while an enemy is there
static void FoeRule(void) {
    printf("-- when it may stand\n");
    TgFoe f; TgFoeIn in; uint32_t t = 100000; int k;
#define STEP(ms, l, d, fi, ag) (in.live = (l), in.dying = (d), in.fight = (fi), in.again = (ag), t += (ms), TgFoeStep(&f, &in, t))
#define RUN(ms, l, d, fi) do { for (k = 0; k < (ms); k += 50) CHECK(!STEP(50, l, d, fi, 0)); } while (0)
    memset(&f, 0, sizeof f); CHECK(!STEP(0, 0, 0, 0, 0)); RUN(2450, 0, 0, 0); CHECK(STEP(50, 0, 0, 0, 0));     // first look: a moment
    CHECK(!STEP(50, 1, 0, 0, 0)); RUN(2450, 0, 0, 0); CHECK(!STEP(20, 1, 0, 0, 0)); RUN(2450, 0, 0, 0); CHECK(STEP(50, 0, 0, 0, 0));  // a wave within the moment starts it again
    CHECK(!STEP(50, 1, 0, 0, 0)); RUN(7950, 0, 1, 0); CHECK(STEP(50, 0, 1, 0, 0));                              // a body: longer, but not for ever
    CHECK(!STEP(50, 1, 0, 0, 0)); RUN(60000, 0, 0, 1); RUN(2450, 0, 0, 0); CHECK(STEP(50, 0, 0, 0, 0));         // hidden, or between two forms: the fight is known to run
    RUN(60000, -1, 0, 1); RUN(2450, -1, 0, 0); CHECK(STEP(50, -1, 0, 0, 0));                                    // no list: only as long as the fight runs
    CHECK(!STEP(50, 0, 0, 0, 1)); RUN(19900, 0, 0, 0); CHECK(STEP(50, 0, 0, 0, 0) || STEP(50, 0, 0, 0, 0));      // Fight again, and no enemy ever comes
    CHECK(!STEP(50, 1, 0, 0, 1)); RUN(3000, 1, 0, 0); RUN(9000, 0, 0, 0); RUN(500, 1, 0, 0); RUN(2450, 0, 0, 0); CHECK(STEP(50, 0, 0, 0, 0));  // ... the old one, the gap, the new one, dead
    CHECK(!STEP(3000, 0, 0, 0, 0)); RUN(2450, 0, 0, 0); CHECK(STEP(50, 0, 0, 0, 0));                             // nobody looked for a while
    { TgFoe z; memset(&z, 0, sizeof z); uint32_t w = 0xFFFFFF00u; TgFoeIn n0 = {0, 0, 0, 0}; for (k = 0; k < 2500; k += 50, w += 50) CHECK(!TgFoeStep(&z, &n0, w)); CHECK(TgFoeStep(&z, &n0, w)); }  // the clock runs over
}
#define STANDS (g_tg.up && g_there)
#define GONE (!g_tg.up && !g_there && !g_masks && !g_tg_stand.world)
static void Foes(void) {
    const uint32_t F = N3GATE_F_OBJECT | N3GATE_F_AT | N3GATE_F_PLACE; N3GateReq a = Ask("A", F); const uint32_t prm[4] = {0};
    GoneOn(); g_menu = 1;
    Reset("an enemy is alive: no object, no buttons taken, nothing of ours in the game's boxes"); Foe(0, 1, 500, 1500); Link(0, 1);
    UP(&a); Hold(&a, 30000); CHECK(!g_made && !g_masks && !(g_tp_api.gate_hold(&a) & N3GATE_UP)); CHECK(Script_() == 7 && !g_pages); h_tg_reqret(prm, 1); CHECK(g_ret == 1);
    Reset("the last one dies: there after a moment"); Foe(0, 1, 500, 1500); Link(0, 1); UP(&a); Foe(0, 1, 0, 1500); Hold(&a, 7800); CHECK(!g_made);  // its body lies there
    Hold(&a, 400); CHECK(g_made == 1 && STANDS);
    Reset("... and at once shorter when the body is gone"); Foe(0, 1, 500, 1500); Link(0, 1); UP(&a); Link(0, 0); Hold(&a, 2400); CHECK(!g_made); Hold(&a, 200); CHECK(g_made == 1 && STANDS);
    Reset("two enemies: the first one's death is not enough"); Foe(0, 1, 500, 1500); Foe(1, 1, 500, 1600); Link(0, 2); UP(&a); Foe(0, 1, 0, 1500); Hold(&a, 20000); CHECK(!g_made);
    Link(1, 1); Hold(&a, 20000); CHECK(!g_made); Foe(1, 1, 0, 1600); Hold(&a, 8300); CHECK(g_made == 1);
    Reset("an enemy comes while it stands: gone with the next frame, back when it is dead"); Link(0, 0); UP(&a); CHECK(STANDS && g_masks);
    Foe(0, 1, 500, 1500); Link(0, 1); Hold(&a, 50); CHECK(GONE && g_made == 1 && g_dels == 1); Hold(&a, 50); CHECK(GONE && g_dels == 1); CHECK(Script_() == 7);
    Pos(1220, 100, 1000); g_btn = 0x1000; Hold(&a, 100); g_btn = 0; Hold(&a, 5000); CHECK(!g_pages && !g_tp_api.gate_used("A"));   // the button and standing there do nothing
    Link(0, 0); Hold(&a, 2600); CHECK(g_made == 2 && STANDS); g_btn = 0x1000; Hold(&a, 100); g_btn = 0; Hold(&a, 100); CHECK(g_pages == 1);
    Reset("... in the middle of its page: the page closes, the answer counts no more"); Link(0, 0); UP(&a); g_btn = 0x1000; Hold(&a, 100); g_btn = 0; Hold(&a, 100); CHECK(g_menuUp);
    Foe(0, 1, 500, 1500); Link(0, 1); Hold(&a, 50); CHECK(!g_menuUp && g_closed == 1 && !g_tp_api.gate_used("A") && !g_tg.up);
    Reset("... another page of the menu stays open"); Link(0, 0); UP(&a); g_menuUp = 1; Hold(&a, 100); Foe(0, 1, 500, 1500); Link(0, 1); Hold(&a, 100); CHECK(g_menuUp && !g_closed && GONE);
    Reset("who does not count: helpers and spirits on the player's side, far away, another floor, scenery"); Foe(0, 0, 500, 1100); Foe(1, 1, 500, 5000); Foe(2, 1, 500, 1100); { float y = 1200; memcpy(g_chars[2] + 0x114, &y, 4); }
    Foe(3, 1, 500, 1100); *(uint64_t*)(g_chHp[3] + 0x50) = 0; Link(0, 4); UP(&a); CHECK(g_made == 1 && STANDS); *(uint64_t*)(g_chHp[3] + 0x50) = 1000;
    Reset("a phase change: the old form is gone, the new one not there yet"); a.flags = F | N3GATE_F_FIGHT; Foe(0, 1, 500, 1500); Link(0, 1); UP(&a); Link(0, 0); Hold(&a, 30000); CHECK(!g_made);
    Foe(1, 1, 900, 1500); Link(1, 1); Hold(&a, 3000); CHECK(!g_made); Foe(1, 1, 0, 1500); a.flags = F; Hold(&a, 8300); CHECK(g_made == 1);
    Reset("Fight again: gone before the new boss is there, and it stays away until that one is dead"); Link(0, 0); UP(&a); CHECK(STANDS); InterlockedExchange(&g_tg_again, 1); Hold(&a, 50); CHECK(!g_tg.up && !g_there);
    Hold(&a, 9000); CHECK(g_made == 1); Foe(0, 1, 500, 1500); Link(0, 1); Hold(&a, 9000); CHECK(g_made == 1); Link(0, 0); Hold(&a, 2700); CHECK(g_made == 2 && STANDS);
    Reset("the next wave comes before the moment is over: it never shows"); Foe(0, 1, 500, 1500); Link(0, 1); UP(&a);
    for (int i = 0; i < 6; ++i) { Link(0, 0); Hold(&a, 2300); CHECK(!g_made); Foe(0, 1, 500, 1500); Link(0, 1); Hold(&a, 1000); CHECK(!g_made); }
    Reset("the list cannot be read: hidden only while the fight is known to run"); a.flags = F | N3GATE_F_FIGHT; UP(&a); Hold(&a, 20000); CHECK(!g_made); a.flags = F; Hold(&a, 2700); CHECK(g_made == 1 && STANDS);
    Hold(&a, 20000); CHECK(STANDS && g_made == 1); a.flags = F | N3GATE_F_FIGHT; Hold(&a, 100); CHECK(GONE); a.flags = F;
    Reset("nobody holds the one that stands, a Boss Rush goes on: gone too"); Link(0, 0); UP(&a); g_tp_api.gate_drop("A"); Tick(200); CHECK(g_tg_stand.world && g_there); g_tp_trace.on = 1; g_tp_boss = 0x55; Tick(100);
    CHECK(!g_tg_stand.world && !g_there); g_tp_trace.on = 0; g_tp_boss = 0; Tick(9000); CHECK(g_made == 1);
    Reset("the game does not take it out, or it is not known how: it stands and does nothing, the way home stays"); Link(0, 0); UP(&a); g_lazy = 1; Foe(0, 1, 500, 1500); Link(0, 1); Hold(&a, 5000);
    CHECK(g_there && g_dels == 1 && !g_tg.up && !g_masks && g_tg_stand.away); CHECK(Script_() == -1 && h_tg_endconf(0, 0x2613) == 0 && !g_pages && !g_rh.want); h_tg_reqret(prm, 1); CHECK(g_ret == 1); CHECK(TpReturnHome() == 1); memset(&g_rh, 0, sizeof g_rh);
    Link(0, 0); Hold(&a, 2700); CHECK(g_made == 1 && STANDS); g_btn = 0x1000; Hold(&a, 100); g_btn = 0; Hold(&a, 100); CHECK(g_pages == 1);
    Reset("... the same without the delete"); g_tg_gone = 0; Link(0, 0); UP(&a); Foe(0, 1, 500, 1500); Link(0, 1); Hold(&a, 3000); CHECK(g_there && !g_tg.up && !g_dels && Script_() == -1 && !g_pages); Link(0, 0); Hold(&a, 2700); CHECK(g_tg.up && g_made == 1); g_tg_gone = 1;
    Reset("the game walks its list of objects just then: the delete waits for the next frame"); Link(0, 0); UP(&a); *(int32_t*)(g_goneMgr + 0xE4) = 1; Foe(0, 1, 500, 1500); Link(0, 1); Hold(&a, 200); CHECK(g_there && !g_dels && !g_tg.up);
    *(int32_t*)(g_goneMgr + 0xE4) = 0; Hold(&a, 50); CHECK(GONE && g_dels == 1);
    Reset("a load in between"); Foe(0, 1, 500, 1500); Link(0, 1); UP(&a); GM[0x58A] = GM[0x592] = 1; Hold(&a, 500); GM[0x58A] = GM[0x592] = 0; Link(0, 0); Hold(&a, 2000); CHECK(!g_made); Hold(&a, 1500); CHECK(g_made == 1);
    NoList();
}
// Used again and again in one arena, each round's place another one (the user, 12-24: "stopped working after like 2 tries")
static void AtIt(const N3GateReq* r, const uint8_t* row) {  // he walks to the object he sees and presses A
    const float* at = (const float*)(row + 0x90); const int pages = g_pages, box = g_box + g_script;
    CHECK(g_tg.up && TgFlat(g_tg.pos, at) < 1 );
    Pos(at[0] + 60, at[1], at[2]); Hold(r, 300); g_btn = 0x1000; Hold(r, 100); g_btn = 0; Hold(r, 100); CHECK(g_pages == pages + 1 && g_tp_api.gate_used("A"));
    g_menuUp = 0; Hold(r, 3000); CHECK(Script_() != 7 && g_box + g_script == box && g_pages == pages + 2); g_menuUp = 0; Hold(r, 3000);
}
static void AgainAndAgain(void) {
    N3GateReq a = Ask("A", N3GATE_F_OBJECT | N3GATE_F_AT | N3GATE_F_PLACE);
    g_menu = 1;
    for (int how = 0; how < 3; ++how) {  // 0: it goes while the enemy lives; 1: the game does not take it out; 2: not known how
        Reset(how == 0 ? "12 rounds in one arena, the place differs: its page every time" : how == 1 ? "... the game does not take it out" : "... not known how to take it out");
        g_tg_gone = how != 2; g_lazy = how == 1; Link(0, 0);
        for (int k = 0; k < 12; ++k) {
            a.at[0] = 1000 + 370.0f * (k % 5); a.at[2] = 1000 - 290.0f * (k % 4); Pos(a.at[0] + 5, 100, a.at[2]); g_tp_api.gate_hold(&a); Hold(&a, 6000);
            AtIt(&a, g_row); CHECK(g_made == (how ? 1 : k + 1));
            if (k & 1) { InterlockedExchange(&g_tg_again, 1); Hold(&a, 100); }                                     // Fight again; else the next boss
            if (k % 3 == 2) { g_tp_api.gate_drop("A"); Tick(100); }                                              // the session ends, a new one holds it
            Foe(0, 1, 500, a.at[0] + 500); Link(0, 1); Hold(&a, 2000); CHECK(!g_tg.up && Script_() != 5); Link(0, 0); Hold(&a, 3000);
        }
    }
    g_tg_gone = 1; g_lazy = 0;
    Reset("another arena without a load: the next id"); g_two = 1; Link(0, 0); a.at[0] = a.at[2] = 1000; UP(&a); AtIt(&a, g_row);
    a.at[0] = 9000; Pos(9005, 100, 1000); Hold(&a, 6000); CHECK(g_made == 2 && g_tg.id == 13 && g_there); AtIt(&a, g_row13);
    Reset("... no other id: the one that stands works"); Link(0, 0); a.at[0] = 1000; UP(&a); a.at[0] = 9000; Pos(9005, 100, 1000); Hold(&a, 6000); CHECK(g_made == 1); AtIt(&a, g_row);
    NoList();
}
static void FindGone(void) {  // the game's own delete out of its code; twice there, not there, or another delete behind it: off
    printf("-- the code that takes it away\n");
    static const uint8_t code[] = {0x44,0x38,0xAF,0x62,1,0,0,0x74,0x1B,0xFF,0x50,0x20,0x48,0x85,0xC0,0x74,0x5F,0x48,0x8B,7,0x48,0x8B,0xCF,0xFF,0x50,0x20,0x48,0x8B,0xC8,0xE8,0,0,0,0,0xEB,0x4C},
        del[] = {0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0xD9,0x48,0x8B,0x0D,0,0,0,0,0x48,0x8B,0xD3,0x48,0x83,0xC4,0x20,0x5B,0xE9,0,0,0,0}, rest[] = {0x55,0x83,0xBD,0xE4,0,0,0,0,0x74,0x3B};
    static uint8_t p[2048]; uint8_t* const e = p + sizeof p; TgGoneAt o; int32_t v;
    #define REL(at, to) (v = (int32_t)((to) - ((at) + 4)), memcpy(p + (at), &v, 4))
    CHECK(TgGoneIn(p, e, p, e, &o) == 0);
    memcpy(p + 100, code, sizeof code); REL(130, 600); memcpy(p + 600, del, sizeof del); REL(611, 1500); REL(624, 900); memcpy(p + 900, rest, sizeof rest);
    CHECK(TgGoneIn(p, e, p, e, &o) == 1 && o.del == (uint64_t)(uintptr_t)(p + 600) && o.mgr == (uint64_t)(uintptr_t)(p + 1500) && o.busy == 0xE4 && o.byte == AWAY);
    CHECK(TgGoneIn(p, p + 120, p, e, &o) == 0);
    p[901] = 0; CHECK(TgGoneIn(p, e, p, e, &o) == 1 && !o.del); p[901] = 0x83;          // it does not wait for the list as we know it
    REL(130, 100000); CHECK(TgGoneIn(p, e, p, e, &o) == 1 && !o.del); REL(130, 600);   // the call leads out of the game
    memcpy(p + 300, code, sizeof code); REL(330, 600); CHECK(TgGoneIn(p, e, p, e, &o) == 2);
    g_tg_gone = -1; TgFoeFind(); CHECK(g_tg_gone == 0); GoneOn();                          // a game without it: off, asked once
}
static void NeverStuck(void) {
    const uint32_t F = N3GATE_F_OBJECT | N3GATE_F_AT | N3GATE_F_PLACE; N3GateReq a = Ask("A", F); const uint32_t prm[4] = {0};
    Reset("the owner was switched off, the object still stands: home");
    UP(&a); Tick(4000); CHECK(!g_tg.up && g_tg_stand.world); CHECK(Script_() == -1 && !g_script && g_rh.want == 1 && !g_pages);
    Reset("... by the other two ways too"); UP(&a); g_tp_api.gate_drop("A"); CHECK(h_tg_endconf(0, 0x2613) == 0 && g_rh.want); g_rh.want = 0; h_tg_reqret(prm, 1); CHECK(!g_ret && g_rh.want);
    Reset("... away from it, or no stored way home: the game's own"); UP(&a); g_tp_api.gate_drop("A"); Pos(5000, 100, 1000); CHECK(Script_() == 7 && h_tg_endconf(0, 0x2613) == 5); h_tg_reqret(prm, 1); CHECK(g_ret == 1 && !g_rh.want);
    Pos(1000, 100, 1000); g_home.valid = 0; CHECK(Script_() == 7 && h_tg_endconf(0, 0x2613) == 5 && !g_rh.want);
    Reset("... after a load it is gone: the game's own"); UP(&a); g_tp_api.gate_drop("A"); At(HOME, M_HOME, 1); TgTick(); At(HOME, M_HOME, 0); TgTick(); CHECK(Script_() == 7 && g_script == 1 && !g_rh.want);
    Reset("nobody ever held one"); CHECK(Script_() == 7 && h_tg_endconf(0, 0x2613) == 5); h_tg_reqret(prm, 1); CHECK(g_ret == 1 && !g_rh.want && !g_pages && !g_masks);
}
static int g_exit; static int HExit(void) { return g_exit; }
static int g_ready; static int HReady(void) { return g_ready; }
static int HSpot(float* at, float* from) { at[0] = 1000; at[1] = 100; at[2] = 1000; from[0] = 1000; from[1] = 100; from[2] = 0; return 1; }
static int g_rush, g_practice; static int HSession(int w) { return w == N3TRIPS_SESSION_PRACTICE ? g_practice : w == N3TRIPS_SESSION_RUSH && g_rush; }
static void Mission(void) {
    N3GateReq m = Ask("A", N3GATE_F_MISSION | N3GATE_F_OWN_MENU); m.mission = M_ARENA; const uint32_t prm[4] = {0};
    Reset("the end of a mod's mission: its page"); At(HOME, M_ARENA, 0); CHECK(g_tp_api.gate_hold(&m) == N3GATE_HELD);
    CHECK(Script_() == -1 && g_tp_api.gate_used("A") == 1 && h_tg_endconf(0, 0x2613) == 0 && !g_box && !g_tp_api.gate_used("A"));  // the same press: once
    g_skip += 1600; g_tp_api.gate_hold(&m); CHECK(h_tg_endconf(0, 0x2613) == 0 && g_tp_api.gate_used("A") == 1); h_tg_reqret(prm, 1); CHECK(g_ret == 1);  // the page's own end of the mission
    At(HOME, M_LESSON, 0); CHECK(Script_() == 7 && h_tg_endconf(0, 0x2613) == 5);   // another mission
    At(HOME, M_ARENA, 0); Tick(4000); CHECK(Script_() == 7);                          // its owner is gone
    Reset("... no menu can open it: the game's box"); At(HOME, M_ARENA, 0); m.flags = N3GATE_F_MISSION; g_menu = 2; g_tp_api.gate_hold(&m); CHECK(Script_() == 7 && h_tg_endconf(0, 0x2613) == 5 && !g_tp_api.gate_used("A") && !g_rh.want);
    g_menu = 1; g_skip += 2000; g_tp_api.gate_hold(&m); CHECK(Script_() == -1 && g_pages == 1);
    Reset("... its end object's own box is left alone"); At(HOME, M_ARENA, 0); m.flags |= N3GATE_F_KEEP_SCRIPT; g_tp_api.gate_hold(&m); CHECK(Script_() == 7 && h_tg_endconf(0, 0x2613) == 0 && g_pages == 1);
    static N3TripsHost h; h.size = sizeof h; h.version = N3_TRIPS_HOST_VERSION; h.MissionExit = HExit;
    Reset("Training's native fight ends: the game's exit"); TpAttach(&h); g_exit = 1; N3GateReq a = Ask("A", N3GATE_F_OBJECT | N3GATE_F_AT | N3GATE_F_PLACE); UP(&a); h_tg_reqret(prm, 1); CHECK(g_ret == 1); g_exit = 0; g_menuUp = 0; g_skip += 2000; g_tp_api.gate_hold(&a); h_tg_reqret(prm, 1); CHECK(g_ret == 1); TpAttach(0);
}
static void AfterRush(void) {
    N3GateReq r = Ask("BossRush", N3GATE_F_OBJECT | N3GATE_F_PLACE | N3GATE_F_LAST_ARENA | N3GATE_F_CLOSE); const float at[4] = {1000, 100, 1000}, from[4] = {0, 100, 1000};
    Reset("a Boss Rush is over, no Training: after its end was shown"); TrainAttachArena(&g_rows[0], at, from, 0); Pos(1300, 100, 1000);
    Hold(&r, 6000); CHECK(!g_made); TpRushFlowEnd("Cleared"); Hold(&r, 3500); CHECK(!g_made); Hold(&r, 1500); CHECK(g_made == 1 && fabsf(g_madeAt[0] - 1220) < 1);
    Reset("... not where the run did not end"); TpRushFlowEnd("Cleared"); Pos(90000, 100, 1000); Hold(&r, 9000); CHECK(!g_made);
    Reset("... given up: once the run's boss is away"); g_tg_arena.valid = 1; TpRushFlowEnd("Given up"); g_rf.ended = 1; Hold(&r, 6000); CHECK(!g_made); g_rf.ended = 0; Hold(&r, 5000); CHECK(g_made == 1);
    Reset("the next run in the same arena: the old one is dead"); Pos(1300, 100, 1000); TpRushFlowEnd("Cleared"); Hold(&r, 6000); CHECK(g_made == 1); g_tp_api.gate_drop("BossRush"); g_tp_trace.on = 1; g_tp_boss = 0x55;
    CHECK(Script_() == -1 && !g_rh.want && !g_pages && h_tg_endconf(0, 0x2613) == 0); { const uint32_t p[4] = {0}; h_tg_reqret(p, 1); } CHECK(!g_ret && !g_rh.want); g_tp_boss = 0; g_tp_trace.on = 0;
    static N3TripsHost h; h.size = sizeof h; h.version = N3_TRIPS_HOST_VERSION; h.EndReady = HReady; h.GateSpot = HSpot; h.Session = HSession;
    Reset("Training is there: it says when and where"); Pos(1000, 100, 1005); TpAttach(&h); TpRushFlowEnd("Cleared"); Hold(&r, 9000); CHECK(!g_made); g_ready = 1; Hold(&r, 6000); CHECK(g_made == 1 && fabsf(g_madeAt[2] - 1220) < 1);
    g_rush = 1; g_tp_api.gate_drop("BossRush"); CHECK(Script_() == -1 && !g_rh.want && !g_pages); g_rush = 0;
    g_practice = 1; CHECK(TpState() & N3TRIPS_ST_PRACTICE); g_practice = 0; CHECK(!(TpState() & N3TRIPS_ST_PRACTICE)); g_practice = 1; TpAttach(0); CHECK(!(TpState() & N3TRIPS_ST_PRACTICE));  // a practice boss stands there; Training gone: none
}
// ---- one press, no holding (trips_gate_press.h). The game's part as its code does it (2.02 270BBD-270E7B, 3.00 3959D9-395C97): types 1 and 2 start on the
// press alone, type 0 also on a button that is down for up to 30 frames; then the ring fills by 1 / (the time asked for) in each 60th of a second, full = the script runs
static uint32_t FHold(const uint8_t* it) { const int t = *(const int*)(it + 0xB0); return t == 1 ? 120 : t == 2 ? 75 : 15; }
typedef uint32_t (*AskFn)(const uint8_t*);
static struct { int down, was, frames, started, done; float fill; } g_pg; static uint8_t g_entry[0x200]; static uint32_t g_obj[2]; static int g_near, g_ran;
static uint32_t Asked(void) {  // the caller keeps three numbers in xmm0, xmm2 and xmm3 meanwhile
    uint32_t r; float a = 1.5f, b = 2.5f, c = 3.5f; register float x0 __asm__("xmm0") = a; register float x2 __asm__("xmm2") = b; register float x3 __asm__("xmm3") = c;
    register const void* cx __asm__("rcx") = g_entry; void* const f = (void*)TgPressAsk;
    __asm__ volatile("subq $40, %%rsp\n\tcall *%4\n\taddq $40, %%rsp" : "=a"(r), "+x"(x0), "+x"(x2), "+x"(x3) : "r"(f), "r"(cx) : "rdx", "memory", "cc");
    CHECK(x0 == a && x2 == b && x3 == c); return r;
}
static void PFrame(int down) {  // one 60th: the pad, the game, then our tick
    g_pg.was = g_pg.down; g_pg.down = down; g_pg.frames = down ? g_pg.frames + 1 : 0;
    const int edge = down && !g_pg.was, type = *(int*)(g_entry + 0xB0);
    if (!g_near || !g_there) { g_pg.started = 0; g_pg.fill = 0; }
    else {
        if (!g_pg.started && (type ? edge : down && g_pg.frames <= 30)) g_pg.started = 1;
        if (g_pg.started && down) { g_pg.fill += 1.0f / (float)Asked(); if (g_pg.fill >= 1.0f) { g_pg.started = 0; g_pg.fill = 0; ++g_ran; Script_(); } }
        else if (!down) { g_pg.started = 0; g_pg.fill = 0; }
    }
    g_skip += 16; TgTick();
}
static void Frames(int n, int down) { while (n--) PFrame(down); }
static void PressStart(const char* name, N3GateReq* a, uint32_t flags) {
    Reset(name); g_menu = 1; *a = Ask("A", flags); memset(&g_pg, 0, sizeof g_pg); g_near = 1; g_ran = 0;
    g_obj[0] = 0x353u << 4 | 6u; g_obj[1] = 11; *(uint64_t*)g_entry = (uint64_t)(uintptr_t)g_obj; *(int*)(g_entry + 0xB0) = 2; g_tg_pressNext = (void*)FHold;
    g_tgc.open_a = g_tgc.touch = 0;  // the way by the game's own button picture, as in the user's game; the other one: Button()
    UP(a); Pos(1200, 100, 1000);
}
static void Press(void) {
    const uint32_t F = N3GATE_F_OBJECT | N3GATE_F_AT | N3GATE_F_PLACE; N3GateReq a, b;
    PressStart("a short press: one page, on the first frame", &a, F); Frames(10, 0); CHECK(!g_pages); Frames(1, 1); CHECK(g_pages == 1 && g_ran == 1); Frames(5, 0); CHECK(g_pages == 1);
    PressStart("a long press: one page too, and nothing more while it stays down", &a, F); Frames(10, 0); g_tp_api.gate_hold(&a); Frames(120, 1); CHECK(g_pages == 1 && g_ran == 1);
    g_menuUp = 0; g_tp_api.gate_hold(&a); Frames(150, 1); CHECK(g_pages == 1); g_tp_api.gate_hold(&a); Frames(10, 0); Frames(2, 1); CHECK(g_pages == 2);
    PressStart("down before the object is near: nothing until it was up once", &a, F); g_near = 0; Frames(60, 1); g_near = 1; Frames(100, 1); CHECK(!g_ran && !g_pages); Frames(1, 0); Frames(1, 1); CHECK(g_pages == 1);
    Reset("down before the object is there"); g_menu = 1; a = Ask("A", F); g_near = 1; g_ran = 0; g_tgc.open_a = 0; memset(&g_pg, 0, sizeof g_pg); Pos(1005, 100, 1000);
    for (int i = 0; i < 400; ++i) { g_tp_api.gate_hold(&a); PFrame(1); } CHECK(g_made == 1 && g_tg.up && !g_ran && !g_pages);
    Frames(1, 0); Frames(1, 1); g_tp_api.gate_hold(&a); Frames(1, 0); Frames(4, 0); Frames(1, 1); CHECK(g_pages == 1);
    PressStart("the short type of the game takes a held button; ours does not get it, and at another object it stays as it is", &a, F);
    g_obj[1] = 12; Frames(10, 0); Frames(74, 1); CHECK(!g_ran && Asked() == 75); Frames(1, 0); g_obj[1] = 11; g_obj[0] = 0x38B6; *(int*)(g_entry + 0xB0) = 0; CHECK(Asked() == 15); *(int*)(g_entry + 0xB0) = 1; CHECK(Asked() == 120);
    *(uint64_t*)g_entry = 0; CHECK(Asked() == 120);
    PressStart("a double press: one page", &a, F); Frames(10, 0); for (int i = 0; i < 4; ++i) { Frames(3, 1); Frames(3, 0); } CHECK(g_pages == 1 && g_ran == 1);
    PressStart("... also when the menu needs a moment, and no game box", &a, F); Frames(10, 0); Frames(2, 1); g_menuUp = 0; for (int i = 0; i < 6; ++i) { Frames(3, 0); Frames(3, 1); } CHECK(g_pages == 1 && !g_script && !g_box);
    PressStart("the way home was chosen: presses while it begins and loads do nothing, no box of the game", &a, F); Frames(10, 0); Frames(2, 1); g_menuUp = 0; g_tg_tUse = 0; g_rh.want = 1;
    for (int i = 0; i < 20; ++i) { Frames(3, 0); Frames(3, 1); } CHECK(g_pages == 1 && g_ran == 1); g_rh.want = 0; GM[0x58A] = GM[0x592] = 1; for (int i = 0; i < 20; ++i) { Frames(3, 0); Frames(3, 1); }
    CHECK(g_pages == 1 && g_ran == 1 && !g_script && !g_box); GM[0x58A] = GM[0x592] = 0;
    PressStart("a hold that began while it had to do nothing counts for nothing afterwards", &a, F); Frames(10, 0); g_tg_tUse = 0; g_rh.want = 1; Frames(5, 0); Frames(20, 1); g_rh.want = 0; Frames(100, 1); CHECK(!g_ran);
    Frames(5, 0); Frames(1, 1); CHECK(g_ran == 1);
    PressStart("its fight runs, or an enemy came", &a, F); Frames(10, 0); a.flags = F | N3GATE_F_FIGHT; g_tp_api.gate_hold(&a); Frames(2, 0);
    for (int i = 0; i < 10; ++i) { Frames(3, 1); Frames(3, 0); } CHECK(!g_pages && !g_box && !g_ran);
    PressStart("nobody holds it any more: one press goes home; no way home: the game's own time", &a, F); g_tp_api.gate_drop("A"); Frames(10, 0); CHECK(g_tg_press[0] == TG_PRESS_ONE); g_home.valid = 0; Frames(2, 0); CHECK(g_tg_press[0] == TG_PRESS_GAME && Asked() == 75);
    PressStart("the box setting is off: the game's own time", &a, F); g_tgc.block = 0; Frames(10, 0); CHECK(Asked() == 75);
    Reset("the end of a mod's mission: any clear gadget, one press; without the mod the game's own"); g_menu = 1; b = Ask("B", N3GATE_F_MISSION); g_obj[0] = 0x3536; g_obj[1] = 4711; *(uint64_t*)g_entry = (uint64_t)(uintptr_t)g_obj; *(int*)(g_entry + 0xB0) = 2;
    Frames(5, 0); CHECK(Asked() == 75); g_tp_api.gate_hold(&b); Frames(5, 0); CHECK(Asked() == 1); g_tp_api.gate_drop("B"); Frames(1, 0); CHECK(Asked() == 75);
    b.flags |= N3GATE_F_KEEP_SCRIPT; g_tp_api.gate_hold(&b); Frames(5, 0); CHECK(Asked() == 75);
}
// ---- its colour (trips_gate_color.h): one effect as the game lays it out: a list with a group the CPU moves, and outside of it a card group and a light
static uint8_t g_fxm[0x2000], g_fxTypes[0x28 + 22 * 0x170], *g_fxLeaf, *g_fxCard, *g_fxLight; static uint32_t g_fxOwner[2]; static void* g_fxStack; static int g_fxSetups, g_fxFades;
static uint8_t* FxBytes(uint8_t* g, uint8_t* p) { (void)g; return p + 0x30; }
static void FxFade(uint8_t* g, uint8_t* p) { (void)g; p[0x33] = 9; ++g_fxFades; }
static __attribute__((noinline)) void FxSetup(uint8_t* r) {  // as the game: nothing without a fade
    g_fxStack = __builtin_frame_address(0); ++g_fxSetups;
    if (*(float*)(r + 0x88) > 0.f || *(float*)(r + 0x8C) > 0.f) { *(void**)(g_fxLeaf + 0x180) = (void*)FxFade; *(void**)(g_fxLeaf + 0x188) = r; }
}
static void FxRel(uint8_t* s, uint8_t* to) { *(int32_t*)s = (int32_t)(to - s); }
static uint8_t* FxNew(uint32_t type, uint32_t id) {
    uint8_t *m = g_fxm, *r = m, *a = m + 0x240, *b = m + 0x280, *e = m + 0x340, *it = m + 0x600, *set = m + 0x700, *list = m + 0x780; static uint8_t* items[1]; memset(m, 0, sizeof g_fxm); items[0] = it;
    g_fxOwner[0] = type << 4 | 6; g_fxOwner[1] = id; *(void**)r = a; *(void**)(r + 8) = g_fxOwner; *(uint32_t*)(r + 0x60) = 65950; *(void**)(a + 0x28) = b; *(void**)(b + 0xA0) = e;
    *(uint32_t*)(e + 0xC8) = 1; *(void**)(e + 0x148) = items; *(uint32_t*)(e + 0x150) = 1; *(uint32_t*)(it + 0x80) = 1; *(void**)(it + 0x90) = set;
    g_fxLeaf = m + 0xA00; g_fxCard = m + 0xC80; g_fxLight = m + 0xF00; *(uint32_t*)set = 0x1800; *(uint32_t*)(set + 0x10) = 3; *(uint32_t*)(set + 0x20) = 4;
    FxRel(set + 0x24, list); FxRel(set + 0x28, g_fxCard); FxRel(set + 0x2C, g_fxLight); *(uint32_t*)(list + 4) = 3; *(uint32_t*)(list + 0x220) = 1; *(uint32_t*)(list + 0x230) = 4; FxRel(list + 0x234, g_fxLeaf);
    *(uint32_t*)(g_fxCard + 8) = 0x200; FxRel(g_fxCard + 0x14, m + 0x1200); *(uint32_t*)(m + 0x1230) = 0x4D20FF80; *(uint32_t*)(g_fxLight + 4) = 10; FxRel(g_fxLight + 0x14, m + 0x1300);
    ((float*)(m + 0x1330))[0] = 2.f; ((float*)(m + 0x1330))[1] = 1.f; return r;
}
static __attribute__((noinline)) void FxCall(void* f, uint8_t* r) { ((void (*volatile)(uint8_t*))f)(r); __asm__ volatile(""); }
static int FxOurs(void) {  // 1 = every part is light blue now, 0 = every part is the game's, -1 = mixed
    uint8_t p[0x40]; memset(p, 200, sizeof p); void (*const each)(uint8_t*, uint8_t*) = *(void (**)(uint8_t*, uint8_t*))(g_fxLeaf + 0x180); if (each) each(g_fxLeaf, p);
    const uint32_t card = *(uint32_t*)(g_fxm + 0x1230); const float* l = (const float*)(g_fxm + 0x1330);
    const int a = p[0x30] == 200 && p[0x31] == 166 && p[0x32] == 100, b = card == 0x4D7FD4FF, c = l[2] == 2.f && fabsf(l[0] - 2.f * 127 / 255) < 0.001f;
    return a && b && c ? 1 : a || b || c || card != 0x4D20FF80 || l[0] != 2.f || (each && each != FxFade) ? -1 : 0;
}
static int FxStart(uint32_t type, uint32_t id, float fade) { uint8_t* r = FxNew(type, id); *(float*)(r + 0x88) = fade; const int n = g_fxSetups; FxCall((void*)TbAsk, r); CHECK(g_fxSetups == n + 1 && *(float*)(r + 0x88) == fade && *(float*)(r + 0x8C) == 0.f); return FxOurs(); }
// 65952 as the game's file has it: twelve pictures, one part by subtraction. In the made-up effect: a list of twelve groups
static uint8_t g_fxp[0x8000]; static const uint8_t k_fxPic[12] = {0x15, 0x23, 0x11, 0x27, 5, 0x19, 0x1E, 9, 0, 0x2B, 0x2F, 0xD};
static uint8_t* FxPicSample(int i) { return g_fxp + 0x4800 + i * 0x80; }
static uint8_t* FxPics(uint32_t type, uint32_t id, uint32_t fx) {
    uint8_t* r = FxNew(type, id); uint8_t *set = g_fxp, *list = g_fxp + 0x80; memset(g_fxp, 0, sizeof g_fxp); *(uint32_t*)(r + 0x60) = fx; *(void**)(g_fxm + 0x600 + 0x90) = set;
    *(uint32_t*)set = sizeof g_fxp; *(uint32_t*)(set + 0x10) = 1; *(uint32_t*)(set + 0x20) = 4; FxRel(set + 0x24, list); *(uint32_t*)(list + 4) = 3; *(uint32_t*)(list + 0x220) = 12; *(uint32_t*)(list + 0x230) = 4;
    for (int i = 0; i < 12; ++i) {
        uint8_t *g = g_fxp + 0x400 + i * 0x280, *s = FxPicSample(i); FxRel(list + 0x234 + 4 * i, g); *(uint32_t*)(g + 4) = 7; FxRel(g + 0x14, s); *(void**)(g + 0x180) = (void*)FxFade; *(void**)(g + 0x188) = r;
        *(uint32_t*)(s + 0x28) = i == 5 ? 0x10960003 : 0x10960000; *(uint32_t*)(s + 0x2C) = 0x40120000u | k_fxPic[i]; }
    return r;
}
static int FxPicsAre(int swapped) {
    for (int i = 0; i < 12; ++i) { const int to = swapped ? TgGrey(k_fxPic[i]) : -1; if (*(uint32_t*)(FxPicSample(i) + 0x2C) != (0x40120000u | (uint32_t)(to >= 0 ? to : k_fxPic[i]))) return 0; }
    return 1;
}
static uint32_t FxPicParticle(int i, uint32_t pic, uint32_t* now) {  // one particle through its group's painter: its colour, *now = its picture
    uint8_t p[0x40], *g = g_fxp + 0x400 + i * 0x280; memset(p, 200, sizeof p); *(uint32_t*)(p + 0x2C) = 0x40120000u | pic; (*(void (**)(uint8_t*, uint8_t*))(g + 0x180))(g, p); *now = *(uint32_t*)(p + 0x2C) & 0xFFFF; return *(uint32_t*)(p + 0x30) & 0xFFFFFF;
}
static void Pictures(void) {
    uint32_t c, pic;
    FxCall((void*)TbAsk, FxPics(0x353, g_madeId, 65952)); CHECK(FxPicsAre(1)); c = FxPicParticle(0, 0x15, &pic); CHECK(c == 0x64A6C8 && pic == 9);  // the rainbow, made before the change
    c = FxPicParticle(0, 9, &pic); CHECK(c == 0x64A6C8 && pic == 9); c = FxPicParticle(4, 5, &pic); CHECK(pic == 9); c = FxPicParticle(10, 0x2F, &pic); CHECK(pic == 0x1E); c = FxPicParticle(1, 0x23, &pic); CHECK(pic == 0x23);
    c = FxPicParticle(5, 0x19, &pic); CHECK(pic == 0x19 && (c & 255) == 0 && (c >> 16) == 200 && (c >> 8 & 255) > 100 && (c >> 8 & 255) < 180);  // by subtraction: takes the red, some green, no blue
    { TbTick(); const LONG n = g_tb_nseen - 1; CHECK(n < 8 && g_tb_seen[n].grey == 3 && g_tb_seen[n].take == 1); }
    FxCall((void*)TbAsk, FxPics(0x353, g_madeId + 1, 65952)); CHECK(FxPicsAre(0)); FxCall((void*)TbAsk, FxPics(0x352, g_madeId, 65952)); CHECK(FxPicsAre(0));  // the game's own object, something else
    FxCall((void*)TbAsk, FxPics(0x353, g_madeId, 65950)); CHECK(FxPicsAre(0));  // another effect: its numbers mean other pictures
    uint8_t* r = FxPics(0x353, g_madeId, 65952); *(uint16_t*)(FxPicSample(8) + 0x2C) = 1; FxCall((void*)TbAsk, r); CHECK(*(uint16_t*)(FxPicSample(0) + 0x2C) == 0x15 && *(uint16_t*)(FxPicSample(10) + 0x2C) == 0x2F);  // built in another way
    r = FxPics(0x353, g_madeId, 65952); *(int32_t*)(g_fxp + 0x400 + 0x14) = 0x7FFFFF00; { TbParts t; memset(&t, 0, sizeof t); const ApSrcBlock b = {g_fxp, g_fxp + sizeof g_fxp}; TbPart(&b, g_fxp + 0x80, 0, &t); CHECK(t.bad); }  // a sample outside of the block
    CHECK(TgTakeAway(0) == 0 && TgTakeAway(TgColorWord("FFFFFF")) == TgColorWord("FFFFFF") && TgTakeAway(TgColorWord("0000FF")) == TgColorWord("FFFF00") && TgTakeAway(TgColorWord("800000")) == ((TgColorWord("800000") & 0xFF000000u) | 0x00FFFF));
}
static void Colour(void) {
    CHECK(TgColorWord("7FD4FF") == (COLOR_ON | 100u << 24 | 0x7FD4FF) && TgColorWord(" #7fd4ff ; blue") == TgColorWord("0x7FD4FF") && TgColorWord(TG_BLUE) == TgColorWord("7FD4FF"));
    CHECK(TgColorWord("800000") == (COLOR_ON | 50u << 24 | 0xFF0000) && TgColorWord("010101") >> 24 == (0x80 | 1)); static const char* const none[] = {"0", "", "000000", "blue", "7FD4F", "7FD4FFF", "0x", "7FD4FG"};
    for (int i = 0; i < 8; ++i) CHECK(!TgColorWord(none[i]));
    for (int i = 0; i < 22; ++i) *(void**)(g_fxTypes + 0x28 + 0x170 * i) = (void*)FxBytes;
    const uint32_t F = N3GATE_F_OBJECT | N3GATE_F_AT | N3GATE_F_PLACE; N3GateReq a;
    Reset("colour: not found on this version, all stays the game's"); g_tb_state = -1; a = Ask("A", F); UP(&a); CHECK(!g_tb_on);
    g_tb_next = (void*)FxSetup; g_tb_fx = (Efx){g_fxTypes + 0x28, (void*)FxFade, (void*)TbPaint, TgColorWord(TG_BLUE)}; g_tb_take = TgTakeAway(g_tb_fx.c); g_tb_state = 2;
    Reset("colour: before there is one"); g_tb_on = 0; CHECK(FxStart(0x353, 11, 1.f) == 0);
    Reset("colour: ours is light blue, everything else of the game is not"); a = Ask("A", F); UP(&a); CHECK(g_tb_on && (uint32_t)g_tb_id == g_madeId);
    CHECK(FxStart(0x353, g_madeId, 1.f) == 1); CHECK(FxStart(0x353, g_madeId, 0.f) == 1);   // also an effect without a fade
    CHECK(FxStart(0x353, g_madeId + 1, 1.f) == 0); CHECK(FxStart(0x352, g_madeId, 1.f) == 0); Tick(50); CHECK(g_tb_told == 2);
    { uint8_t* r = FxNew(0x353, g_madeId); *(void**)(r + 8) = 0; FxCall((void*)TbAsk, r); CHECK(FxOurs() == 0); *(void**)(r + 8) = (void*)16; FxCall((void*)TbAsk, r); CHECK(FxOurs() == 0); }  // no owner, a bad one
    {   // an effect of somebody else: the game's function sees the stack as without us (Combat Colors reads it)
        uint8_t* r = FxNew(0x352, 5); FxCall((void*)FxSetup, r); void* const was = g_fxStack; FxCall((void*)TbAsk, r); CHECK(g_fxStack == was); g_tb_on = 0; FxCall((void*)TbAsk, r); CHECK(g_fxStack == was); g_tb_on = 1; }
    TbTick(); InterlockedExchange(&g_tb_nseen, 0); g_tb_told = 0; for (int i = 0; i < 8; ++i) g_tb_seen[i].ready = 0;
    Pictures();
    int painted = g_fxFades; CHECK(FxStart(0x353, g_madeId, 1.f) == 1 && g_fxFades == painted + 1);
    Link(1, 1); Foe(1, 1, 1000, 1000); Tick(400); CHECK(!g_there && !g_tb_on); CHECK(FxStart(0x353, g_madeId, 1.f) == 0);   // gone: the game's own at that place is the game's
    Link(0, 0); Reset("colour: a load takes it away"); a = Ask("A", F); UP(&a); CHECK(g_tb_on); GM[0x58A] = GM[0x592] = 1; Tick(50); GM[0x58A] = GM[0x592] = 0; CHECK(!g_tb_on);
    Reset("colour: the game's own stands there already: it stays as it is"); g_tb_on = 0; g_there = 1; const float at[4] = {1000, 100, 1000, 1}; memcpy(g_row + 0x90, at, 16); a = Ask("A", F); g_tp_api.gate_hold(&a); Tick(4000); CHECK(!g_tb_on);
    g_tb_state = 0; g_tb_on = 0;
}
int main(void) {
    ToolWithoutTraining(); Guards();
    g_player = *(uint64_t*)(TAB + 0x1338); g_rows[0].mission = M_DOJO; g_rows[0].world = DOJO; g_nrows = 1; memset(&g_tn, 0, sizeof g_tn);
    Jump(B + 0x7D4480, (void*)FSet); Jump(B + 0x7D41E0, (void*)FRec); Jump(B + 0x20F030, (void*)FMat); Jump(B + 0x7D39E8, (void*)FMake);
    Jump(B + 0x5A4B04, (void*)FText); Jump(B + 0x310C18, (void*)FFree); Jump(B + 0x705218, (void*)FFree); Jump(B + 0x7073FC, (void*)FFree);
    Jump(B + 0x1399B0, (void*)FArgs); Jump(B + 0x139904, (void*)FArg); Jump(B + 0x3624D4, (void*)FGadget);
    o_tg_reqret = OReq; o_tg_endconf = OBox; o_tg_cw2 = OScr; o_tg_pmdec1 = o_tg_pmdec2 = OPm; o_tg_dlgopen = ODlg;
    FoeGame(); FindGone(); FoeRule(); Foes(); AgainAndAgain(); Rules2(); Object(); NeverStuck(); Button(); Press(); Boxes(); Mission(); AfterRush(); Colour();
    printf("%s trips_gate_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    fflush(stdout); TerminateProcess(GetCurrentProcess(), g_f != 0); return 0;
}
