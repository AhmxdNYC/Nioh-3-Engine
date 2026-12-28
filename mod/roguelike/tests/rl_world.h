// rl_world.h - a small game to play whole Roguelike runs in, on top of common/tests/run_cards_world.h: enemies that come, walk, hit and die (the "summon" and
// "bosses" services), the Combat tool's list for a run, the hold on the saves, the kit with a bag of its own, and a player who picks up a pad.
// It checks by itself what must never happen: the character touched while the hold is not ready, a list the Combat tool would refuse, enemies that stay behind.
// Used by rl_driver_test.cpp.
#pragma once
#include <math.h>
#include <algorithm>
#include "../../common/tests/run_cards_world.h"
static DWORD FakePid(HWND, DWORD* pid) { *pid = GetCurrentProcessId(); return 1; }
static BOOL FakeIconic(HWND) { return g_canPress ? FALSE : TRUE; }
#define GetWindowThreadProcessId FakePid
#define IsIconic FakeIconic
#include "../../shared/abi/trips_abi.h"
#include "../../shared/abi/bosses_abi.h"
#include "../../shared/abi/summon_abi.h"
#include "../../shared/page_kit.h"
#include "../../shared/hud_place.h"
#include "../../shared/tsv_file.h"
#include "../../common/dodge_row.h"
#include "../../common/run_cards_draw.h"
#include "../../common/run_watch_calc.h"
#include "../../common/assist_read.h"
#include "../rl_driver_calc.h"
#include "../rl_records_calc.h"
#include "../rl_mind_calc.h"
#include "../rl_drops_calc.h"
#include "../../common/player_style_calc.h"
#include "../rl_show_draw.h"
#include "../rl_moves_draw.h"
#include "../rl_learn_show_calc.h"
#include "rl_art_rows.h"
static char g_dir[MAX_PATH] = "";  // the records and the settings of a test go into a folder of its own
#ifdef WITH_OTHERS  // mod/tests/contracts: the Combat tool's own rules
#include "../../shared/tests/contract_seams.h"
#else               // this module's build: only what combat_abi.h promises
static int CombatRunPlan(const N3RunAsk* q, N3RunPlan* p) {
    if (q->size != sizeof *q || p->size != sizeof *p || q->loop < 1 || q->room < 0 || q->room >= q->rooms) return 0;
    p->bossTier = q->tier + (q->loop - 1) / 2 > 3 ? 3 : q->tier + (q->loop - 1) / 2;
    return 1;
}
static int CombatRunRoomOk(const N3RunRoom* r) {
    if (r->level < 1 || r->level > 999 || r->n < 0 || r->n > N3RN_FOES || r->speedPct < 50 || r->speedPct > 200 || r->dmgPct < 10 || r->dmgPct > 1000) return 0;
    for (int i = 0; i < r->n; ++i) { if (!r->foe[i].handle) return 0; for (int j = 0; j < i; ++j) if (r->foe[j].handle == r->foe[i].handle) return 0; }
    return 1;
}
#endif

static int checks = 0, fails = 0;
static const char* g_what = "";  // which case is on
#define CHECK(c) do { ++checks; if (!(c)) { if (++fails < 40) std::printf("FAIL line %d (%s): %s\n", __LINE__, g_what, #c); } } while (0)

// ---- the enemies ----
struct Foe { bool used = false, boss = false; int id = 0, state = 0, why = 0; uint32_t chr = 0, handle = 0, group = 0; uint64_t born = 0, died = 0; bool still = false; int level = 0; uint8_t* mem = nullptr; uint8_t* st = nullptr; };
constexpr int kActors = 96;
alignas(16) static uint8_t g_foeMem[kActors][0x800], g_foeStat[kActors][0x100];
static Foe g_foes[kActors];
static int g_ids = 100;
static uint32_t g_handles = 0x10000001;
struct Knobs {
    bool bossNever = false, bossRefused = false, enemyRefused = false;  // it stays on its way for ever / no slot / no place in the queue
    int bossFail = 0, enemyFail = 0;      // so many of the next ones fail
    bool enemyFailAll = false, foesStill = false, foesFar = false, foesBelow = false, foesVanish = false;
    bool noHold = false, noKit = false, refuse = false, breakIn = false, notReady = false, clearFails = false, noLevels = false, jobNever = false, noOwn = false, ownFails = false;
    int endRefused = 0;
    bool moveStays = false, moveRefused = false, moveLost = false, moveNever = false, noMove = false, noPlace = false;  // the change of arena
    bool fire = false; float fireAt[3] = {};  // burning ground: hits every 333 ms, and he burns as long as he stands there
    int poison = 0;    // every 750 ms, wherever he is
    int mapFails = 0;  // only another map does not come: 1 he is where he was, 2 neither there nor back, 3 refused
    std::string kitFails;                 // the kit cannot do orders whose name has this in it
    int kitFailsOnce = 0;                 // and forgets it after so many
    uint32_t missing = 0; bool noDlc = false, noKnows = false, oldCombat = false;  // the game has no such character / no expansion / cannot tell enemies about the player
    bool playerIdle = false, playerWalks = false, foesHarmless = true;  // walks: up and down, also while he hits nobody
    int power = 900;                      // the player's hit
    int perRoom = 0; bool payFails = false;  // Amrita of a room; 0 = this game version cannot be paid: no shop
    uint32_t missBoss = 0;                // this boss always fails
};
static Knobs k;
static float& PosOf(uint8_t* a, int i) { return At<float>(a, 0x110 + (size_t)i * 4); }
static Foe* NewFoe(bool boss, uint32_t chr, const float* pos) {
    for (int i = 0; i < kActors; ++i) {
        Foe& f = g_foes[i];
        if (f.used) continue;
        f = Foe{}; f.used = true; f.boss = boss; f.id = ++g_ids; f.chr = chr; f.state = N3_BS_LOADING; f.born = g_now; f.mem = g_foeMem[i]; f.st = g_foeStat[i];
        memset(f.mem, 0, sizeof g_foeMem[i]); memset(f.st, 0, sizeof g_foeStat[i]);
        At<uint64_t>(f.mem, 0x3A0) = (uint64_t)f.st;
        for (int c = 0; c < 3; ++c) PosOf(f.mem, c) = pos[c];
        const uint64_t hp = boss ? 15000 : 1500; At<uint64_t>(f.st, 0x50) = At<uint64_t>(f.st, 0x58) = hp;
        return &f;
    }
    return nullptr;
}
static Foe* FoeOf(int id) { for (Foe& f : g_foes) if (f.used && f.id == id) return &f; return nullptr; }
static Foe* FoeByHandle(uint32_t h) { for (Foe& f : g_foes) if (f.used && h && f.handle == h) return &f; return nullptr; }
static int Living(bool bosses = true) { int n = 0; for (const Foe& f : g_foes) n += f.used && (f.state == N3_BS_ALIVE || f.state == N3_BS_LOADING) && (bosses || !f.boss); return n; }
static float Far(const Foe& f) { const float x = PosOf(f.mem, 0) - PosOf(g_me, 0), z = PosOf(f.mem, 2) - PosOf(g_me, 2); return sqrtf(x * x + z * z); }
static int g_noBar = 0, g_barShown = 0; static float g_bossFar = 0; static int BsBar(int slot) { g_barShown = slot; return 1; }
static int g_asked = 0, g_bossAsked = 0; static std::vector<uint32_t> g_bossChrs; static uint64_t g_lastAsk = 0;
namespace roguelike { bool MayStartFar(const float* pos); }  // rl_driver_test.cpp: a wide arena, or where one of the group before fell
static int g_farAsks = 0, g_missAsks = 0, g_loads = 0, g_held = 0;
static int SvLoad(const char* owner, const uint32_t* c, int n) { CHECK(!strcmp(owner, "Roguelike") && n >= 0 && n <= N3_EN_PRELOAD); for (int i = 0; i < n; ++i) for (int j = 0; j < i; ++j) CHECK(c[i] && c[i] != c[j]); ++g_loads; g_held = n; return k.noDlc ? n / 2 : n; }
static int SvQueue(const N3EnemyReq* r, int n, int* ids) {
    CHECK(n == 1 && r->size == sizeof *r && r->chr && !strcmp(r->owner, "Roguelike") && (r->flags & N3_EF_FLOOR) && !g_loading);
    if (k.enemyRefused) return 0;
    for (const Foe& f : g_foes) if (f.used && (f.state == N3_BS_ALIVE || f.state == N3_BS_LOADING)) { const float x = PosOf(f.mem, 0) - r->pos[0], z = PosOf(f.mem, 2) - r->pos[2]; CHECK(sqrtf(x * x + z * z) > 100.f); }  // never into another one
    const float x = r->pos[0] - PosOf(g_me, 0), z = r->pos[2] - PosOf(g_me, 2), d = sqrtf(x * x + z * z); CHECK(d > 150.f && d < ((r->flags & N3_EF_KNOWS) ? 1520.f : 420.f) && (d < 420.f || roguelike::MayStartFar(r->pos)) && (!(r->flags & N3_EF_KNOWS) || !k.noKnows)); if (d > 420.f) ++g_farAsks;
    if (k.missing == r->chr) { Foe* m = NewFoe(false, r->chr, r->pos); if (!m) return 0; m->state = N3_BS_FAILED; m->why = N3_EW_RESOURCES; m->died = g_now; ids[0] = m->id; ++g_missAsks; return 1; }
    Foe* f = NewFoe(false, r->chr, r->pos); if (!f) return 0;
    f->group = r->group; f->still = k.foesStill; ids[0] = f->id; ++g_asked; g_lastAsk = g_now;
    if (k.foesFar) PosOf(f->mem, 0) += 2500.f;
    if (k.foesBelow) PosOf(f->mem, 1) -= 900.f;
    return 1;
}
static int SvInfo(int id, N3EnemyInfo* o) {
    const Foe* f = FoeOf(id); if (!f || f->boss) return 0;
    const uint32_t size = o->size; memset(o, 0, size); o->size = size; o->id = id; o->state = f->state; o->why = f->why; o->chr = f->chr; o->handle = f->handle; o->actor = f->state == N3_BS_ALIVE || f->state == N3_BS_DEAD ? (uint64_t)f->mem : 0;
    return 1;
}
static int SvRemove(int id) { Foe* f = FoeOf(id); if (!f || f->boss) return 0; f->used = false; return 1; }
static int SvGroupRemove(const char* owner, uint32_t group) { CHECK(!strcmp(owner, "Roguelike")); int n = 0; for (Foe& f : g_foes) if (f.used && !f.boss && (!group || f.group == group)) { f.used = false; ++n; } return n; }
static int SvSpawn(const N3SpawnReq* r) {
    CHECK(r->size == sizeof *r && (r->flags & N3_SP_AT) && (r->flags & N3_SP_BY_CHR)); g_noBar += !(r->flags & N3_SP_BAR);
    { const float x = r->pos[0] - PosOf(g_me, 0), z = r->pos[2] - PosOf(g_me, 2); g_bossFar = sqrtf(x * x + z * z); }
    ++g_bossAsked; g_bossChrs.push_back(r->id); g_lastAsk = g_now;
    if (k.bossRefused) return 0;
    Foe* f = NewFoe(true, r->id, r->pos); return f ? f->id : 0;
}
static int SvDespawn(int slot, int) { Foe* f = FoeOf(slot); if (!f || !f->boss) return 0; f->used = false; return 1; }
static int SvDespawnOwner(const char*, int) { int n = 0; for (Foe& f : g_foes) if (f.used && f.boss) { f.used = false; ++n; } return n; }
static int SvWhy(char* o, int n) { snprintf(o, (size_t)n, "test"); return 4; }
static int BsSlot(int slot, N3BossInfo* o) {
    const Foe* f = FoeOf(slot); if (!f || !f->boss) return 0;
    const uint32_t size = o->size; memset(o, 0, size); o->size = size; o->slot = slot; o->state = f->state; o->chr = f->chr; o->handle = f->handle; o->actor = f->state == N3_BS_ALIVE || f->state == N3_BS_DEAD ? (uint64_t)f->mem : 0;
    return 1;
}
static uint32_t g_deaths = 0; static bool g_deathCounter = true;
static uint32_t BsCounter(int kind) { return kind == N3_BEV_PLAYER_DIED && g_deathCounter ? g_deaths : 0; }
static bool g_onGame = false;  // the game thread runs
static int g_hpSets = 0;
static int BsHpSet(uint32_t h, int thou) { CHECK(g_onGame && thou >= 1 && thou <= 1000); Foe* f = FoeByHandle(h); if (!f) return 0; At<uint64_t>(f->st, 0x58) = At<uint64_t>(f->st, 0x50) * (uint64_t)thou / 1000; ++g_hpSets; return 1; }

// ---- the Combat tool ----
static N3RunRoom g_list; static bool g_listOn = false; static uint64_t g_listAt = 0; static N3RushCfg g_mods; static bool g_modsOn = false; static uint64_t g_modsAt = 0;
static int CbSet(const char* owner, const N3RunRoom* r) {
    CHECK(!strcmp(owner, "Roguelike"));
    if (!r) { g_listOn = false; return 1; }
    CHECK(r->size == sizeof *r && CombatRunRoomOk(r));
    for (int i = 0; i < r->n; ++i) { if (Foe* f = FoeByHandle(r->foe[i].handle)) f->level = r->level; }
    g_list = *r; g_listOn = true; g_listAt = g_now; return 1;
}
static int CbFoe(uint32_t h, N3RunFoeInfo* o) { const Foe* f = FoeByHandle(h); if (!f || !g_listOn) return 0; o->state = f->level ? N3RS_SET : N3RS_WAIT; o->level = f->level; return 1; }
static const char* CbRule(uint32_t r, int) { return r == N3ER_RISES && !k.oldCombat ? "Rises again" : ""; }
static int CbMods(const char* owner, const N3RushCfg* c) { CHECK(!strcmp(owner, "Roguelike")); g_modsOn = c != nullptr; if (c) { N3RushCfg t = *c; CHECK(N3RushSanitize(&t) && !memcmp(&t, c, sizeof t)); g_mods = *c; g_modsAt = g_now; } return 1; }
static uint32_t CbWant(uint32_t caps, const char*) { return caps & (g_caps | (k.noLevels ? 0u : N3CB_CAP_RUN)); }

// ---- the saves ----
static int g_hold = 0, g_begun = 0, g_ended = 0, g_touched = 0, g_fills = 0, g_mvWorld = 0; static uint64_t g_holdAt = 0; static std::string g_endWhy;
static bool g_mine = false; static int g_ownReads = 0;  // "My build": the hold puts nothing away
static bool Ready() { return g_hold == 3 && !k.notReady; }
static int HdBegin(const char* owner, const N3ScrollArenaReq* a) { CHECK(!strcmp(owner, "Roguelike") && a->size == sizeof *a && a->mission); if (k.refuse || g_hold) return 0; g_mine = false; g_hold = 1; g_holdAt = g_now; g_mvWorld = 0; ++g_begun; return 1; }
static int HdBeginAs(const char* owner, const N3ScrollArenaReq* a, int how) { CHECK(how == 1); if (!HdBegin(owner, a)) return 0; g_mine = true; return 1; }
static int HdState(char* why, int n) { snprintf(why, (size_t)n, "%s", k.refuse ? "a match is on" : ""); return g_hold; }
static int HdReady(const char* owner) { return !strcmp(owner, "Roguelike") && Ready() ? g_mine ? 2 : 1 : 0; }
static int HdEnd(const char*, const char* why) { if (k.endRefused > 0) { --k.endRefused; return 0; } g_endWhy = why; ++g_ended; if (g_hold == 1) g_hold = 0; else if (g_hold) { g_hold = 4; g_holdAt = g_now; } return 1; }
static int HdRefusal(char* o, int n) { snprintf(o, (size_t)n, "a match is on"); return 1; }
static int TrFill(const char* owner, uint32_t parts) { CHECK(g_onGame && !strcmp(owner, "Roguelike") && Ready() && !(parts & ~(uint32_t)(N3REFILL_BODY | N3REFILL_NINJUTSU | N3REFILL_CORES))); ++g_fills; Hp() = At<uint64_t>(g_st, 0x50); return 1; }

// ---- the next arena ----
static N3ArenaPlace g_aheadP{}, g_moveTo{}; static bool g_aheadOn = false, g_moveAhead = false; static uint64_t g_aheadAt = 0, g_aheadFrom = 0, g_moveAt = 0; static int g_mvState = 0, g_moves = 0, g_slowMoves = 0;
static void MoveReset() { g_moveTo = g_aheadP = N3ArenaPlace{}; g_aheadOn = g_moveAhead = false; g_mvState = g_moves = g_slowMoves = g_mvWorld = 0; }
static int TrAhead(const char* owner, const N3ArenaPlace* p) {
    CHECK(!strcmp(owner, "Roguelike") && !g_onGame && p && p->size == sizeof *p && Ready() && g_mvState != N3MOVE_GOING); if (!p || p->world != g_mvWorld) { CHECK(!g_mvWorld || !p); if (!p) return 0; }
    if (!g_aheadOn || memcmp(&g_aheadP, p, sizeof *p) || g_now - g_aheadAt > 5000) g_aheadFrom = g_now;
    CHECK(!g_aheadOn || g_now - g_aheadAt >= 900); g_aheadP = *p; g_aheadOn = true; g_aheadAt = g_now; return 1;
}
static int TrMove(const char* owner, const N3ArenaPlace* p) {
    CHECK(!strcmp(owner, "Roguelike") && !g_onGame && p->size == sizeof *p && p->world && p->name[0] && Ready() && !Living()); for (const Foe& f : g_foes) CHECK(!f.used);  // nobody is carried along, also no body
    if (k.moveRefused || (k.mapFails == 3 && g_mvWorld && p->world != g_mvWorld)) return 0;
    g_moveAhead = g_aheadOn && !memcmp(g_aheadP.pos, p->pos, sizeof p->pos) && g_now - g_aheadAt < 5000; g_moveTo = *p; g_moveAt = g_now; g_mvState = N3MOVE_GOING; ++g_moves; return 1;
}
static int TrMoveState(char* why, int n) { snprintf(why, (size_t)n, "%s", g_mvState == N3MOVE_LOST || g_mvState == N3MOVE_STAYED ? "test" : ""); return g_mvState; }
static void MoveStep() {
    if (g_mvState != N3MOVE_GOING) return;
    if (g_hold != 3) { g_mvState = N3MOVE_LOST; return; }
    const uint64_t dt = g_now - g_moveAt; const bool other = g_mvWorld && g_moveTo.world != g_mvWorld;
    g_loading = other && dt > 300 && dt < 3500;
    if (k.moveNever || dt < (other ? 3600u : g_moveAhead ? 60u : 900u)) return;
    g_mvState = k.moveLost || (other && k.mapFails == 2) ? N3MOVE_LOST : k.moveStays || (other && k.mapFails == 1) ? N3MOVE_STAYED : N3MOVE_THERE; g_aheadOn = false;
    if (g_mvState == N3MOVE_THERE) { g_slowMoves += other; g_mvWorld = g_moveTo.world; for (int c = 0; c < 3; ++c) PosOf(g_me, c) = g_moveTo.pos[c]; }
}

// ---- the kit, with a bag of its own ----
struct Bag { rl::Item weapon[4], armour[rl::kSlots]; int stat[rl::kStats] = {}; std::vector<int> has; int elixirs = 0, uses = 0, one = 0; bool clean = false; };
static Bag g_bag;
static int KtFind() { return 255; }
static bool KtOffers(int, uint16_t) { CHECK(g_onGame); return true; }
static bool KtOwn(n3run::PickOwn* o, int* level, int* stat) {  // reads only
    CHECK(g_onGame); if (k.ownFails) return false;
    ++g_ownReads; o->known = 1; o->arts = 6; o->ninjutsu = 2; o->talismans = 1; o->cores = 4; *level = 140;
    if (Ready() && g_mine) { g_bag = Bag{}; g_bag.clean = true; }
    for (int i = 0; i < rl::kStats; ++i) { stat[i] = 20 + i * 4; if (g_mine) g_bag.stat[i] = stat[i]; }
    return true;
}
static int g_show = 1;
static bool KtCombos(rl::Combos* c) { CHECK(g_onGame); if (!g_show) return false; *c = TestCombos(g_show); return true; }
static bool (*OnSame)();  // rl_driver_test.cpp
static bool KtClear(bool again) { CHECK(!g_mine); CHECK(again == OnSame()); CHECK(g_onGame && Ready()); if (k.clearFails) return false; g_bag = Bag{}; g_bag.clean = true; for (int& s : g_bag.stat) s = 5; ++g_touched; return true; }
static int KtDo(const rl::Orders& o, bool* done) {
    CHECK(g_onGame && Ready() && g_bag.clean);
    int good = 0;
    for (int i = 0; i < o.n; ++i) {
        const rl::Item& t = o.o[i].item; const int op = o.o[i].op; done[i] = false;
        if (g_mine) CHECK(t.kind == rl::kItCard || t.kind == rl::kItTrait || (t.kind == rl::kItStat && op == rl::kOpRaise) || (t.kind == rl::kItSupply && op == rl::kOpGive && t.supply != rl::kSupItem));  // nothing of his
        if (!k.kitFails.empty() && std::string(t.name).find(k.kitFails) != std::string::npos && op != rl::kOpTake) { if (k.kitFailsOnce && !--k.kitFailsOnce) k.kitFails.clear(); continue; }
        ++g_touched;
        const auto at = std::find(g_bag.has.begin(), g_bag.has.end(), (int)t.def);
        switch (t.kind) {
            case rl::kItWeapon: if (op == rl::kOpTake) g_bag.weapon[rl::ArmOf(t)] = rl::Item{}; else { CHECK(t.level >= 1 && t.level <= 200 && t.gameId); CHECK(t.mateId == g_bag.weapon[rl::ArmOf(t) ^ 2].gameId); g_bag.weapon[rl::ArmOf(t)] = t; } break;
            case rl::kItArmour: if (op == rl::kOpTake) g_bag.armour[t.slot] = rl::Item{}; else { CHECK(t.level >= 1 && t.level <= 200 && t.gameId); g_bag.armour[t.slot] = t; } break;
            case rl::kItStat: g_bag.stat[t.stat] = op == rl::kOpGive ? t.amount : g_bag.stat[t.stat] + t.amount; break;
            case rl::kItArt: case rl::kItSkill: case rl::kItTool: case rl::kItTalisman: case rl::kItCore: case rl::kItRanged: case rl::kItAccessory: if (op == rl::kOpTake) { if (at != g_bag.has.end()) g_bag.has.erase(at); } else if (at == g_bag.has.end()) g_bag.has.push_back(t.def); break;
            case rl::kItSupply: if (t.supply == rl::kSupElixir) g_bag.elixirs += t.amount; else if (t.supply == rl::kSupHealth) TrFill("Roguelike", N3REFILL_BODY); else if (t.supply == rl::kSupGauge || t.supply == rl::kSupItem) ; else if (t.supply >= rl::kSupOneTool) g_bag.one += t.amount; else ++g_bag.uses; break;
            default: break;
        }
        done[i] = true; ++good;
    }
    return good;
}
static N3TripsApi g_tripsT; static N3SummonApi g_summonT; static N3BossesApi g_bossesT;
static const N3TripsApi* g_trips = &g_tripsT; static const N3SummonApi* g_summon = &g_summonT; static const N3BossesApi* g_bosses = &g_bossesT;
static float N3CamYawDeg() { return 30.f; }
static int g_refs = 0;
static int CrAcquire(const char*, const char*) { return ++g_refs; }
static int CrRelease(const char*, const char*) { return --g_refs; }
static int g_help = 0;  // Training: infinite health
static int32_t BsAssistFresh() { return g_help ? 1 : 0; }
static int32_t BsAssistGet(N3BossAssist* out) {
    if (!g_help || !out || out->size < 12) return 0;
    N3BossAssist a; a.size = sizeof a; a.cant_die = 1; a.freeze = -1;
    for (int i = 0; i < N3_BOSSES_ASSIST_PS_MAX; ++i) a.ps[i] = -1;
    const uint32_t want = out->size;
    memcpy(out, &a, want < sizeof a ? want : sizeof a);
    out->size = want;
    return 1;
}
static int64_t CrGet(const char*, int64_t def) { return def; }
static int MsNo() { return 0; }
static void WorldTools() {
    ToolsReset();
    g_combatT.hdr = {sizeof g_combatT, N3_COMBAT_VERSION}; g_combatT.hooks_want = CbWant; g_combatT.run_plan = CombatRunPlan; g_combatT.run_set = CbSet; g_combatT.run_foe = CbFoe; g_combatT.run_rule = CbRule; g_combatT.mods_set = CbMods;
    g_tripsT.hdr = {sizeof g_tripsT, N3_TRIPS_VERSION}; g_tripsT.refill_parts = TrFill; g_tripsT.arena_ahead = TrAhead; g_tripsT.run_move = TrMove; g_tripsT.run_move_state = TrMoveState;
    g_summonT.hdr = {sizeof g_summonT, N3_SUMMON_VERSION}; g_summonT.caps = N3_SUMMON_CAP_SPAWN | N3_SUMMON_CAP_ENEMY; g_summonT.spawn = SvSpawn; g_summonT.despawn = SvDespawn; g_summonT.despawn_owner = SvDespawnOwner; g_summonT.last_why = SvWhy;
    g_summonT.caps |= N3_SUMMON_CAP_KNOWS; g_summonT.enemy_preload = SvLoad; g_summonT.enemy_queue = SvQueue; g_summonT.enemy_info = SvInfo; g_summonT.enemy_remove = SvRemove; g_summonT.enemy_group_remove = SvGroupRemove;
    g_bossesT.hdr = {sizeof g_bossesT, N3_BOSSES_VERSION}; g_bossesT.slot_info = BsSlot; g_bossesT.bar_show = BsBar; g_bossesT.counter = BsCounter; g_bossesT.hp_set = BsHpSet;
    g_bossesT.assist_fresh = BsAssistFresh; g_bossesT.assist_get = BsAssistGet;
    g_coreT.svc_acquire = CrAcquire; g_coreT.svc_release = CrRelease; g_coreT.ctx_get = CrGet;
    g_menuT.menu_open = MsNo; g_menuT.overlay_hide = MsNo;
}

// ---- one hit on one of them, through the Combat tool's stages ----
static int Strike(Foe* f, bool mine, int dmg) {
    N3CbHpHit h{};
    h.size = sizeof h; h.hp = (uint64_t)(mine ? f->st : g_st) + 0x38; h.attacker = (uint64_t)(mine ? g_me : f->mem); h.player = (uint64_t)g_me; h.raw = h.scaled = h.dmg = dmg; h.pct = 100;
    h.flags = mine ? N3CB_HIT_ATK_PLAYER | (f->boss ? N3CB_HIT_RUSH_TO_BOSS : 0u) : N3CB_HIT_VIC_PLAYER | (f->boss ? N3CB_HIT_RUSH_BY_BOSS : 0u);
    for (int stage : {N3CB_JUDGE, N3CB_ADJUST, N3CB_OBSERVE}) { h.stage = (uint32_t)stage; for (const HpUser& u : g_hpUsers) if (u.stage == stage && *u.gate) u.fn(nullptr, &h); }
    uint64_t& hp = At<uint64_t>(mine ? f->st : g_st, 0x58); hp = hp > (uint64_t)h.dmg ? hp - (uint64_t)h.dmg : 0;
    if (!hp && !mine) { ++g_deaths; At<int32_t>(g_st, 0x48) = 1; }
    return h.dmg;
}
static void Kill() { Hp() = 0; ++g_deaths; At<int32_t>(g_st, 0x48) = 1; }
static bool g_foesPaused = false;
static void WorldStep(int ms) {  // everything but the clock
    static uint64_t swing = 0, bite = 0;
    if (g_hold == 1 && g_now - g_holdAt > 800) { g_hold = 2; g_holdAt = g_now; g_loading = true; }
    if (g_hold == 2 && g_now - g_holdAt > 2500) { g_hold = k.breakIn ? 5 : 3; g_loading = false; for (int c = 0; c < 3; ++c) PosOf(g_me, c) = 1000.f; }
    if (g_hold == 4) { g_loading = g_now - g_holdAt > 500; for (Foe& f : g_foes) if (g_loading) f.used = false; if (g_now - g_holdAt > 3000) { g_hold = 0; g_loading = false; WorldReset(); } }
    MoveStep();
    if (g_paused || g_loading) return;
    if (g_hold == 3 && Hp()) {
        static uint64_t hit = 0, tick = 0; const float dx = PosOf(g_me, 0) - k.fireAt[0], dz = PosOf(g_me, 2) - k.fireAt[2]; const bool burns = k.fire && dx * dx + dz * dz < 600.f * 600.f;
        if (hit > g_now || tick > g_now) hit = tick = 0;
        if (burns && g_now - hit >= 333) { hit = g_now; Foe ground{}; Strike(&ground, false, 1500); }
        if ((burns || k.poison) && g_now - tick >= 750) { tick = g_now; const uint64_t n = burns ? 60 : (uint64_t)k.poison; if (Hp() > n) Hp() -= n; else if (Hp()) { Hp() = 0; ++g_deaths; At<int32_t>(g_st, 0x48) = 1; } }
    }
    if (swing > g_now) swing = 0;
    if (bite > g_now) bite = 0;
    for (Foe& f : g_foes) {
        if (!f.used) continue;
        if (f.state == N3_BS_LOADING && g_now - f.born > 250) f.handle = f.handle ? f.handle : g_handles++;
        if (f.state == N3_BS_LOADING && g_now - f.born > 500 && !(f.boss && k.bossNever)) {
            int& bad = f.boss ? k.bossFail : k.enemyFail;
            if (bad > 0 || (f.boss && f.chr == k.missBoss) || (!f.boss && k.enemyFailAll)) { if (bad > 0) --bad; f.state = N3_BS_FAILED; f.why = N3_EW_FELL; f.died = g_now; } else f.state = N3_BS_ALIVE;
        }
        if (f.state == N3_BS_ALIVE && !At<uint64_t>(f.st, 0x58)) { f.state = N3_BS_DEAD; f.died = g_now; At<int32_t>(f.st, 0x48) = 1; }
        if (f.state == N3_BS_ALIVE && k.foesVanish && !f.boss && g_now - f.born > 1500) { f.state = N3_BS_GONE; f.died = g_now; }
        if ((f.state == N3_BS_DEAD || f.state == N3_BS_FAILED || f.state == N3_BS_GONE) && g_now - f.died > 10000) f.used = false;  // the tool forgets it
        const float d = Far(f);
        if (f.state == N3_BS_ALIVE && !f.still && d > 180.f && d < 2400.f && !k.foesBelow) for (int c = 0; c < 3; c += 2) PosOf(f.mem, c) += (PosOf(g_me, c) - PosOf(f.mem, c)) / d * .3f * (float)ms;
        if (f.state == N3_BS_ALIVE && d < 300.f && !k.foesHarmless && g_now - bite > 900) { bite = g_now; Strike(&f, false, 300); }
    }
    if (k.playerWalks) PosOf(g_me, 0) += (g_now / 4000 % 2 ? .2f : -.2f) * (float)ms;
    if (!k.playerIdle && Hp() && g_now - swing > 300) for (Foe& f : g_foes) if (f.used && f.state == N3_BS_ALIVE && Far(f) < 320.f && fabsf(PosOf(f.mem, 1) - PosOf(g_me, 1)) < 200.f) { swing = g_now; Act(0x6100 + (uint32_t)(g_now / 300 % 7), 0x80000000u); g_slots[N3FR_PLAYER].run.hits = 1; Strike(&f, true, k.power); break; }
}
