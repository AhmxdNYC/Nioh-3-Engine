// run_cards_world.h - a small game to run common/run_cards_game.h in: one player, one enemy, a clock, the Combat / Frames / Core / overlay tables, a pad.
// Everything the cards write or say goes into a trace (Say), so that two runs can be compared line by line. No game, no window. Used by run_cards_game_test.cpp.
#pragma once
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <atomic>
#include <string>
#include <vector>
static uint64_t g_now = 1000000;  // the only clock
static uint64_t FakeTick() { return g_now; }
static HWND FakeWindow() { return (HWND)1; }
static BOOL FakeRect(HWND, RECT* r) { *r = RECT{0, 0, 1280, 720}; return TRUE; }
static SHORT FakeKey(int) { return 0; }
#define GetTickCount64 FakeTick
#define GetForegroundWindow FakeWindow
#define GetClientRect FakeRect
#define GetAsyncKeyState FakeKey
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/abi/combat_abi.h"
#include "../../shared/abi/overlay_abi.h"
#include "../../shared/abi/menustate_abi.h"
#include "../../shared/abi/frames_abi.h"
#include "../../common/frame_probe.h"
#include "../../common/player_read_calc.h"
#include "../../common/move_names/an_name_calc.h"
#include "../../common/move_names/an_row_calc.h"
#include "../../common/weapon_hand_calc.h"

// ---- the trace ----
static std::string g_trace;
static void Say(const char* fmt, ...) {
    char b[1200];
    va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    g_trace += b; g_trace += '\n';
}
static void Log(const char* fmt, ...) {
    char b[1200];
    va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    Say("log %s", b);
}

// ---- the characters ----
alignas(16) static uint8_t g_me[0x800], g_st[0x1000], g_comp[0x40], g_ctrl[0x400], g_foe[0x800], g_foeSt[0x1000];
template <class T> static T& At(uint8_t* p, size_t o) { return *(T*)(p + o); }
constexpr uint32_t kApAt = 0x700, kStance = 0x120;
static CtHandOffs g_ctHand = {0x3A0, 0x800, 4, 0x808, 0x804, 0, 0, 0, 0};
static int g_ctHandOk = 0, g_weapon = 1, g_online = 0, g_seal = 0, g_freeHealth = 0;
static bool g_loading = false, g_paused = false, g_gameMenu = false;
static uint64_t PlayerChar() { return (uint64_t)g_me; }
static bool Rd64(uint64_t at, uint64_t* out) { *out = *(uint64_t*)at; return true; }
static void SetHand(int style, int place, int weapon, int stance) {
    At<uint32_t>(g_st, 0x800) = (uint32_t)style; At<uint32_t>(g_st, 0x804) = (uint32_t)style;
    g_st[0x808 + style * 4] = place ? 0 : 1; g_weapon = weapon; At<int32_t>(g_ctrl, kStance) = stance;
}
static void WorldReset() {
    memset(g_me, 0, sizeof g_me); memset(g_st, 0, sizeof g_st); memset(g_foe, 0, sizeof g_foe); memset(g_foeSt, 0, sizeof g_foeSt); memset(g_ctrl, 0, sizeof g_ctrl);
    At<uint64_t>(g_me, 0x3A0) = (uint64_t)g_st; At<uint64_t>(g_me, 0x3B0) = (uint64_t)g_comp; At<uint64_t>(g_comp, 8) = (uint64_t)g_ctrl;
    At<uint64_t>(g_foe, 0x3A0) = (uint64_t)g_foeSt;
    At<uint64_t>(g_st, 0x50) = At<uint64_t>(g_st, 0x58) = 10000; At<uint64_t>(g_foeSt, 0x50) = At<uint64_t>(g_foeSt, 0x58) = 50000;
    At<float>(g_st, 0xAC) = 800.f; At<float>(g_st, 0xB0) = 1000.f; At<float>(g_st, 0x10C) = -1.f;
    At<uint64_t>(g_st, kApAt - 0x10 + 0x28) = (uint64_t)g_me; At<float>(g_st, kApAt + 4) = 1000.f; At<float>(g_st, kApAt - 0x10 + 0x38) = 5.f;
    SetHand(0, 0, 1, 1);
}
static uint64_t& Hp() { return At<uint64_t>(g_st, 0x58); }
static float& Ki() { return At<float>(g_st, 0xAC); }

// ---- what the headers of the game would give ----
struct N3World { int gm, loading, paused, player; };
static void N3WorldRead(N3World* w) { *w = N3World{1, g_loading, g_paused, 1}; }
static int N3OnlineRead() { return g_online; }
static int N3EventSceneCheck() { return 1; }
static int N3EventScene() { return 0; }
#define APG_CHAR 0x28
static int32_t ApgGauge() { return kApAt; }
static int N3PsFind() { return 3; }
static int N3PsStyle(uint64_t) { return (int)At<uint32_t>(g_st, 0x800); }
static int N3PsSeal(uint64_t, int set) { const int was = g_seal; if (set >= 0) { g_seal = set; Say("seal %d", set); } return was; }
static int N3PsAsk(uint64_t) { Say("style asked"); if (g_seal) return 0; SetHand(1 - N3PsStyle(0), 0, g_weapon, 1); return 1; }
static int N3PsNinjutsuFull(uint64_t) { Say("ninjutsu filled"); return 2; }
struct GrPat { int n; };
static uint8_t g_code[64];
static int GrParse(const char*, GrPat* p) { p->n = 1; return 1; }
static int GrScan(GrPat*, const uint8_t** at) { *(uint32_t*)(g_code + 6) = 0x100; *(uint32_t*)(g_code + 38) = kStance; *at = g_code; return 1; }
enum { ANS_N = 2 };
static int AoFindOffsets(AoOffs* o, int*) { o->act = 1; return 1; }
static void CtHandFind() { g_ctHandOk = 1; }
static int CtHandWeapon(const AoOffs*, AoTables*) { return g_weapon; }
static int g_carried[4] = {1, 9, -1, -1};
static int CtSetWeapon(const AoOffs*, AoTables*, int place) { return g_carried[place & 3]; }
static uint32_t g_skill = 0x80000000u;
static int AoReadRow(const AoOffs*, uint64_t, uint32_t, uint32_t* word, uint32_t*, uintptr_t*) { *word = g_skill; return 1; }

// ---- the pad of a card ----
enum { N3CARD_KEEPS = 0, N3CARD_FIGHT };
struct N3CardPads { struct { int why; } p; };
static uint16_t g_pad = 0;
static void N3CardPadsNew(N3CardPads* c) { *c = N3CardPads{}; Say("pads new"); }
static uint16_t N3CardPadsTick(N3CardPads*, const char* who, double now, double t0, int open, int up, int) { Say("pads %s %.0f %d %d", who, open ? now - t0 : 0., open, up); return open ? g_pad : 0; }
static int N3CardConfirmDown(uint16_t pad) { return (pad & 0x1000) != 0; }

// ---- the tools ----
struct HpUser { int stage, order; N3CbHpFn fn; volatile long* gate; };
static std::vector<HpUser> g_hpUsers;
struct KiUser { int stage; N3CbKiFn fn; volatile long* gate; };
static std::vector<KiUser> g_kiUsers;
static N3CbSpeedFn g_spFn; static volatile long* g_spGate;
struct TickUser { int order; void (*fn)(void*); volatile long* gate; };
static std::vector<TickUser> g_ticks;  // lower order first
static uint32_t g_caps = 0xFF & ~N3CB_CAP_KIBAR;
static int TkHpAdd(int stage, int order, N3CbHpFn fn, void*, volatile long* gate, const char* who) { Say("hp_add %d %d %s", stage, order, who); auto at = g_hpUsers.begin(); while (at != g_hpUsers.end() && at->order <= order) ++at; g_hpUsers.insert(at, {stage, order, fn, gate}); return (int)g_hpUsers.size(); }
static int TkKiAdd(int stage, int order, N3CbKiFn fn, void*, volatile long* gate, const char* who) { Say("ki_add %d %d %s", stage, order, who); g_kiUsers.push_back({stage, fn, gate}); return 9; }
static int TkSpAdd(int order, N3CbSpeedFn fn, void*, volatile long* gate, const char* who) { Say("speed_add %d %s", order, who); g_spFn = fn; g_spGate = gate; return 10; }
static uint32_t TkWant(uint32_t caps, const char* why) { static int n; if (!n++) Say("hooks_want %X %s", caps, why); return caps & g_caps; }
static int TkCancel() { return 1; }
static int TkTickState() { return 1; }
static uint32_t TkNeed(const char* who, uint32_t f) { static uint32_t last = 99; if (f != last) Say("need %s %u", who, f); last = f; return 1; }
static FmSlot g_slots[N3FR_SLOTS + 1];
static N3CombatApi g_combatT; static N3FramesApi g_framesT; static N3OverlayApi g_overlayT; static N3MenuStateApi g_menuT; static Nioh3CoreApi g_coreT;
static const void* N3ToolGet(const char* name, uint32_t, const char*) { return !strcmp(name, N3_FRAMES_SVC) ? &g_framesT : nullptr; }
static int g_live = 1, g_canPress = 1, g_ps = 0;
static std::vector<uint32_t> g_pic;  // the picture that is up
static int g_picW = 0;
static int OvSet(int id, int x, int y, int w, int h, int rw, int rh, const void* px, int stride, float a) {
    uint64_t sum = 1469598103934665603ull;
    if (px) { g_pic.assign((const uint32_t*)px, (const uint32_t*)px + (size_t)w * h); g_picW = w; }
    for (uint32_t p : g_pic) sum = (sum ^ p) * 1099511628211ull;
    Say("layer %d %d,%d %dx%d of %dx%d %s %d %.2f %016llX", id, x, y, w, h, rw, rh, px ? "new" : "same", stride, a, (unsigned long long)sum);
    return g_live;
}
static void OvHide(int id) { g_pic.clear(); Say("hide %d", id); }
static int OvLive() { return g_live; }
static int OvCard(const N3RushHud* h) { Say("card %d", h != nullptr); return 1; }
static int MsGate() { return g_gameMenu; }
static int MsRepeat() { return 0; }
static int MsStyle() { return g_ps; }
static const Nioh3CoreApi* g_core = &g_coreT; static const N3CombatApi* g_combat = &g_combatT;
static const N3OverlayApi* g_overlay = &g_overlayT; static const N3MenuStateApi* g_menuState = &g_menuT;
static int TkTickAdd(int order, void (*fn)(void*), void*, volatile long* gate, const char* who) { Say("tick_add %d %s", order, who); size_t i = 0; while (i < g_ticks.size() && g_ticks[i].order <= order) ++i; g_ticks.insert(g_ticks.begin() + (int)i, {order, fn, gate}); return 11; }
constexpr uint32_t cGreen = 0x6CFF6C, cYellow = 0x40E6FF, cOrange = 0x3C8CFF;
static std::string g_toast;
static void ToastF(uint32_t color, ULONGLONG ms, const char* fmt, ...) {
    char b[160];
    va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    g_toast = b; Say("toast %06X %d %s", color, (int)ms, b);
}
static ULONGLONG Ms() { return g_now; }
static bool g_modOn = true;
static bool On() { return g_modOn; }
static void ToolsReset() {
    g_combatT.hdr = {sizeof g_combatT, 4}; g_combatT.hp_add = TkHpAdd; g_combatT.ki_add = TkKiAdd; g_combatT.speed_add = TkSpAdd; g_combatT.hooks_want = TkWant; g_combatT.move_cancel_state = TkCancel;
    g_coreT.version = 4; g_coreT.size = sizeof g_coreT; g_coreT.tick_state = TkTickState; g_coreT.tick_add = TkTickAdd;
    g_framesT.hdr = {sizeof g_framesT, 1}; g_framesT.fp_stride = sizeof(FmSlot); g_framesT.fp = g_slots; g_framesT.need = TkNeed;
    g_overlayT.hdr = {sizeof g_overlayT, N3_OVERLAY_VERSION}; g_overlayT.layer_set = OvSet; g_overlayT.layer_hide = OvHide; g_overlayT.layer_live = OvLive; g_overlayT.card = OvCard;
    g_menuT.hdr = {sizeof g_menuT, N3_MENUSTATE_VERSION}; g_menuT.game_menu_gate = MsGate; g_menuT.repeat_gate = MsRepeat; g_menuT.button_style = MsStyle;
    for (FmSlot& s : g_slots) { s = FmSlot{}; s.run.act = AO_ACT_NONE; }
}

// ---- what happens ----
static int Hit(bool mine, int dmg, bool boss) {  // one hit through the Combat tool's stages; returns what it took
    N3CbHpHit h{};
    h.size = sizeof h; h.hp = (uint64_t)(mine ? g_foeSt : g_st) + 0x38; h.attacker = (uint64_t)(mine ? g_foe : g_me); h.player = (uint64_t)g_me;
    if (!mine) h.attacker = (uint64_t)g_foe;
    h.raw = h.scaled = h.dmg = dmg; h.pct = 100; h.flags = mine ? N3CB_HIT_ATK_PLAYER : N3CB_HIT_VIC_PLAYER;
    if (boss) h.flags |= mine ? N3CB_HIT_RUSH_TO_BOSS : N3CB_HIT_RUSH_BY_BOSS;
    for (int stage : {N3CB_JUDGE, N3CB_ADJUST, N3CB_OBSERVE}) {
        h.stage = (uint32_t)stage;
        for (const HpUser& u : g_hpUsers) if (u.stage == stage && *u.gate) u.fn(nullptr, &h);
    }
    uint64_t& hp = At<uint64_t>(mine ? g_foeSt : g_st, 0x58);
    hp = hp > (uint64_t)h.dmg ? hp - (uint64_t)h.dmg : 0;
    Say("hit %s %d -> %d, left %llu", mine ? "by me" : "on me", dmg, h.dmg, (unsigned long long)hp);
    return h.dmg;
}
static float KiHit(bool mine, float amt) {
    N3CbKiHit h{};
    h.size = sizeof h; h.attacker = (uint64_t)(mine ? g_me : g_foe); h.player = (uint64_t)g_me; h.raw = h.amt = amt; h.flags = mine ? N3CB_HIT_ATK_PLAYER : N3CB_HIT_VIC_PLAYER;
    for (int stage : {N3CB_SCALE, N3CB_OBSERVE}) for (const KiUser& u : g_kiUsers) if (u.stage == stage && *u.gate) u.fn(nullptr, &h);
    Say("ki hit %s %.2f -> %.3f", mine ? "by me" : "on me", amt, h.amt);
    return h.amt;
}
static void Act(uint32_t act, uint32_t skill) { FmSlot& s = g_slots[N3FR_PLAYER]; s.valid = 1; s.run.act = act; s.run.t0 = (double)g_now; s.run.hits = 0; g_skill = skill; }
static void Frame(int ms) {  // one game frame: the game's own Ki recovery, then the cards
    g_now += (uint64_t)ms;
    if (Ki() < 990.f) Ki() += 4.f;
    for (const TickUser& t : g_ticks) if (*t.gate && !g_loading) t.fn(nullptr);
}
static void Pulse(bool perfect) {  // the window closes with a press: common/player_read_calc.h FmKiPulseGrade
    At<float>(g_st, 0x10C) = perfect ? 3.f : 20.f; Frame(16);
    At<float>(g_st, 0x10C) = -1.f; Ki() += 20.f; Frame(16);
}
static uint32_t SkillOfKind(int kind) { for (uint32_t i = 0; i < 0x10000; ++i) if (const AoSkillName* s = AoSkill(i)) if (s->kind == kind) return i; return 0x80000000u; }
