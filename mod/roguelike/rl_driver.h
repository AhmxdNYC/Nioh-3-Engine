// rl_driver.h - Roguelike: the run loop. One run from "Start" until his own character is back: the hold on the saves, the arena, the start kit, three doors, the room, its
// rewards, take or keep, the next doors, without end until the player dies or leaves. What is offered: rl_run_calc.h. What is decided here without the game:
// rl_driver_calc.h. What a card does: common/run_cards_*. The rules of a class or a weapon: rl_fx.h. The character: the kit and the hold (rl_ports.h).
//
// "My build" (class rl::kMine): the player's own character. The same hold, but nothing of his is put away and nothing is handed out: no weapon to choose, no kit, no
// find after a room. The character is read instead (RlKit::own), and what is offered follows from it.
//
// THE RULE: nothing of the player is touched unless the hold says "ready" (saves protected, his own things put away). Without the hold or the kit a run does not
// start. Once it began there is one way out, whatever happens: RlEnd -> everything of ours off -> the hold's end -> his own character. The driver never travels.
// Between two runs (kRlRest): a death that was caught leaves him standing in the arena, healed, with the hold as it is. A new run with a class starts from there;
// "My build" needs his own character back first, because the run changed it.
//
// Threads: the worker (RlTick, every ~33 ms, also when the mode is off) decides everything. The game thread (RlFrame, Core's tick) carries out the kit's orders,
// reads where the enemies stand and gives a new enemy the health of the one it stands for. The menu's thread only leaves a wish (RlAsk*) and reads RlLook.
//
// Included inside the mod's namespace. The mod (or a test) brings before it:
//   g_core, g_trips, g_summon, g_bosses, g_combat, g_overlay, g_menuState (tool tables, may be nullptr), Log, On(), Ms(), ToastF(), cGreen / cYellow / cOrange
//   RUN_CARDS_OWNER "Roguelike", RUN_CARDS_TITLE, RUN_CARDS_LAYER; common/run_cards_build.h, common/run_cards_game.h, common/dodge_row.h, common/world_read.h
//   rl_driver_calc.h (before the namespace), N3CamYawDeg() (common/boss_spawn.h), PlayerPos(), common/assist_read.h
// and after it rl_ports_game.h. The page (mod's shell) uses only what stands under "for the page".
#pragma once
#include "rl_ports.h"
RlPorts g_ports;
#include "rl_fx.h"

#include "rl_view.h"

struct RlActs {  // the arenas of the run (rl_acts.h): the one he is in and its map, the one he goes to and the door that leads there
    uint32_t maps = 0; int here = 0, map = 0, to = 0, door = 0, act = 0, fails = 0; uint64_t saidAt = 0;
    bool stay = false;  // the act's own map did not come: its rooms are on the map he is on
};
struct RlRun {
    int state = kRlOff; uint64_t since = 0;
    int code = 0, cls = 0, pick[2] = {-1, -1}, tier = 0, spirit = 0;
    rl::Run r; rl::FightNow f;
    bool fighting = false;       // somebody stands there: the cards and the clock of the room run
    uint64_t roomMs = 0, runMs = 0;
    int tidy = 0; uint64_t tidyAt = 0;  // rl_acts.h RlTidy: 1 = he is taken away from where he died, 2 = and healed once more
    bool rhythm = false;  // Boss Rush's way of fighting, as chosen when the run began
    int bossId = 0; uint64_t bossAt = 0; bool calm = false, barMoved = false;  // the boss that stood there last and since when; calm: he has just appeared
    RlActs acts;
    int livesUsed = 0;           // Death's Bargain, as the run content knows it
    N3RunRoom sent; uint64_t sentAt = 0, modsAt = 0; bool mods = false;
    uint32_t diedCount = 0;
    uint64_t gonePlayer = 0, unready = 0, diedAt = 0, endAsk = 0;
    bool asked = false;          // My build: his character is being read
    int kitStep = 0, kitRounds = 0; bool redraw = false; rl::Run was; rl::Orders doing;
    rl::Combos combos;           // the buttons of the Martial Arts now
    uint8_t told[rl::kMoveBytes] = {};  // the Martial Arts he had when the last room began, by line of rl::kFull
    rl::LearnQ learn;            // the moves he is learning, shown big in a fight (rl_moves_hud.h)
    int choice = 0;              // how many places wait for the player, 0 = none
    char got[200] = "";          // what the last room gave
    int power = -1;              // the starting power (rl_powers_calc.h), -1 = not chosen yet
    char kitText[1200] = "";     // what he starts with, a line each: the last look before a run
    uint32_t assist = 0; uint64_t assistAt = 0;  // help seen during the run (common/assist_calc.h)
    char leaveWhy[96] = "";      // for the hold
    bool onSame = false;         // it began straight after another one, on the same hold
    rl::Shop shop; int64_t pay = 0, price = 0; uint64_t shopAt = 0;  // shopAt: of the last purchase; pay: goes with the next orders of the kit (rl_shop.h)
    RlEndInfo end;               // the last run that was played
};
RlRun g_rl;                      // the worker's
void RlSet(int state) { g_rl.state = state; g_rl.since = Ms(); }

// ---- for the page: wishes and one picture of the run, any thread ----
SRWLOCK g_rlViewLock = SRWLOCK_INIT;
RlView g_rlView;                 // g_rlViewLock
rl::Run g_rlBuild;               // g_rlViewLock: what the player has
rl::Combos g_rlCombos;           // g_rlViewLock: the game thread's
char g_rlMsg[128] = "";          // the worker's; the last thing that has to be said
struct { int start = 0, code = 0, cls = 0, sam = -1, nin = -1, tier = 0, take = -1, leave = 0, again = 0; } g_rlWish;  // g_rlViewLock
RlView RlLook() { AcquireSRWLockShared(&g_rlViewLock); const RlView v = g_rlView; ReleaseSRWLockShared(&g_rlViewLock); return v; }
void RlLookBuild(rl::Run* out) { AcquireSRWLockShared(&g_rlViewLock); *out = g_rlBuild; ReleaseSRWLockShared(&g_rlViewLock); }
// cls: rl::kMine = My build. sam, nin: which of the eight weapons (rl::StartWeapon), -1 = asked for in the arena. tier 0..3. code 0 = a new one
bool RlRhythmWant();  // rl_config.h: the boss rhythm for the next run
bool RlMovesOn();     // rl_config.h: the moves are shown in a fight
int RlSpiritWant();   // rl_config.h: the starting Guardian Spirit pair for the next run
rl::MetaBonus RlMetaBonusNow();  // rl_meta.h: the upgrades bought for Embers, none when they are off
void RlAskStart(int code, int cls, int sam, int nin, int tier) {
    AcquireSRWLockExclusive(&g_rlViewLock);
    g_rlWish.start = 1; g_rlWish.code = code; g_rlWish.cls = cls; g_rlWish.sam = sam; g_rlWish.nin = nin; g_rlWish.tier = tier; g_rlWish.leave = g_rlWish.again = 0;
    ReleaseSRWLockExclusive(&g_rlViewLock);
}
void RlAskTake(int place) { AcquireSRWLockExclusive(&g_rlViewLock); g_rlWish.take = place; ReleaseSRWLockExclusive(&g_rlViewLock); }  // the row in the menu for a place of the picture
void RlAskLeave() { AcquireSRWLockExclusive(&g_rlViewLock); g_rlWish.leave = 1; g_rlWish.start = g_rlWish.again = 0; ReleaseSRWLockExclusive(&g_rlViewLock); }
// From the end card or the page while the last run still leaves: the next one starts by itself once the player's own character is loaded. on = false takes it back
void RlAskAgain(bool on, int code, int cls, int sam, int nin, int tier) {
    AcquireSRWLockExclusive(&g_rlViewLock);
    g_rlWish.again = on; g_rlWish.code = code; g_rlWish.cls = cls; g_rlWish.sam = sam; g_rlWish.nin = nin; g_rlWish.tier = tier;
    ReleaseSRWLockExclusive(&g_rlViewLock);
}
void RlSay(uint32_t color, const char* fmt, ...) {
    va_list a; va_start(a, fmt); vsnprintf(g_rlMsg, sizeof g_rlMsg, fmt, a); va_end(a);
    ToastF(color, 6000, "%s", g_rlMsg);
}

// ---- the game thread ----
struct RlOwn { n3run::PickOwn own; int level = 0, stat[rl::kStats] = {}; bool ok = false; };
struct RlJob { rl::Orders o; bool readOwn = false; RlOwn own; bool clear = false, again = false, look = false, fill = false; bool done[rl::kOrdersMax] = {}; bool cleared = false; int64_t pay = 0; bool paid = false; bool may[rl::kDefs] = {}; };
RlJob g_rlJob;                          // the worker's while g_rlJobAt is 0 or 2, the game thread's while it is 1
volatile LONG g_rlJobAt = 0;            // 0 none, 1 asked, 2 done
volatile LONG g_rlTickGate = 0;
volatile LONG g_rlRunGate = 0;          // a run of ours is on: everything in the frame but reading his build for the boss run
RlOwn g_rlOwn; volatile LONG g_rlOwnAt = 0;  // for the boss run (RlOwnAsk): 0 none, 1 asked, 2 there; the game thread's while it is 1
struct RlEyeFoe { int id = 0; bool boss = false, ok = false; rl::Spot at; int hpPct = 0; int restore = 0; uint32_t handle = 0; int take = 100;  /* a boss: rl::TakeOf */ };
struct RlEye { uint64_t at = 0; bool me = false; bool dead = false; rl::Spot pos; float yaw = 0; int hp = 0; int n = 0; RlEyeFoe foe[rl::kFoesMax]; };
SRWLOCK g_rlEyeLock = SRWLOCK_INIT;
RlEye g_rlEye;                          // g_rlEyeLock: the worker writes who is looked at, the game thread what it saw
__attribute__((noinline)) bool RlReadActor(uint64_t a, rl::Spot* at, uint64_t* hp, uint64_t* max, uint64_t* obj = nullptr) {  // obj: the HP object a hit names
    uint64_t st = 0;
    __try {
        const volatile float* p = (const volatile float*)(a + 0x110);
        at->x = p[0]; at->y = p[1]; at->z = p[2];
        st = *(const volatile uint64_t*)(a + 0x3A0); if (!st) return false;
        if (obj) *obj = st + 0x38;
        *hp = *(const volatile uint64_t*)(st + 0x58); *max = *(const volatile uint64_t*)(st + 0x50);
        if (*(const volatile int32_t*)(st + 0x48) == 1) *hp = 0;  // the death is applied
        return at->x == at->x && at->y == at->y && at->z == at->z;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
uint64_t RlActorOf(const RlEyeFoe& e, uint32_t* handle) {
    *handle = 0;
    if (e.boss) { N3BossInfo i{}; i.size = sizeof i; if (!g_bosses->slot_info(e.id, &i)) return 0; *handle = i.handle; return i.actor; }
    N3EnemyInfo i{}; i.size = sizeof i; if (!g_summon->enemy_info(e.id, &i)) return 0; *handle = i.handle; return i.actor;
}
void RlOwnRead(RlOwn& o) { o = RlOwn{}; o.ok = g_ports.kit.own && g_ports.kit.own(&o.own, &o.level, o.stat); if (!o.ok) o.own = n3run::PickOwn{}; }
void RlJobRun() {
    RlJob& j = g_rlJob;
    if (j.readOwn) { RlOwnRead(j.own); return; }
    if (j.clear) j.cleared = g_ports.kit.clear(j.again);
    if (j.look) for (int d = 0; d < rl::kDefs; ++d) { const rl::Def k = rl::DefAt(d); j.may[d] = k.kind == rl::kItCard || g_ports.kit.offers(k.kind, k.kind == rl::kItSkill ? k.skillId : k.gameId); }
    if (j.pay) { j.paid = g_ports.kit.pay && g_ports.kit.pay(j.pay); if (!j.paid) return; }
    if (j.o.n && (!j.clear || j.cleared)) g_ports.kit.act(j.o, j.done);
    if (j.pay) for (int i = 0; i < j.o.n && j.paid; ++i) if (!j.done[i]) { g_ports.kit.pay(-j.pay); j.paid = false; }  // it could not be given: the price comes back in the same moment
    if (j.fill && (!j.clear || j.cleared) && RlMayTouch()) g_trips->refill_parts(RL_OWNER, N3REFILL_BODY | N3REFILL_NINJUTSU);  // the shared refill; never Arts Proficiency
}
void RlCombosRead() {  // twice a second: the player may change his controls, or pick up the pad
    static uint64_t next = 0; static rl::Combos c;
    const uint64_t t = GetTickCount64();
    if (!g_ports.kit.combos || (t < next && next - t < 1000)) return;
    next = t + 500;
    c = rl::Combos{}; if (!g_ports.kit.combos(&c)) c = rl::Combos{};
    AcquireSRWLockExclusive(&g_rlViewLock); g_rlCombos = c; ReleaseSRWLockExclusive(&g_rlViewLock);
}
struct RlPurse { int64_t have = 0; bool ok = false, room = false; uint64_t at = 0; };
RlPurse g_rlPurse; volatile LONG g_rlPurseWant = 0;  // g_rlEyeLock: the game thread's; wanted between the rooms only
void RlPurseRead() {
    static uint64_t next = 0; const uint64_t t = GetTickCount64(); RlPurse p;
    if (!g_rlPurseWant || !g_ports.kit.purse || (t < next && next - t < 1000)) return;
    next = t + 200;
    p.ok = RlMayTouch() && g_ports.kit.purse(&p.have, &p.room); p.at = t;
    AcquireSRWLockExclusive(&g_rlEyeLock); g_rlPurse = p; ReleaseSRWLockExclusive(&g_rlEyeLock);
}
volatile LONG g_rlLootLevel = 0;  // of the room, for RlLootRead; 0 = no room yet, or his own character
void RlLootRead() {  // once a second
    static uint64_t next = 0; const uint64_t t = GetTickCount64(); int id = 0, is = 0; const int level = (int)g_rlLootLevel;
    if (!level || !g_ports.kit.above || (t < next && next - t < 2000)) return;
    next = t + 1000;
    if (!RlMayTouch() || !g_ports.kit.above(level, -level, &id, &is)) return;
    rl::Spot at; uint64_t hp = 0, max = 0; const uint64_t me = PlayerChar(); if (me) RlReadActor(me, &at, &hp, &max);
    Log(RL_OWNER ": item 0x%X of level %d came into the bag in a room of level %d, he stands at %.0f %.0f %.0f. No enemy of a run drops anything: it lay in the world, or the game gave it", id, is, level, at.x, at.y, at.z);
}
#include "rl_moves_read.h"
void RlFrame(void*) {
    static uint64_t next = 0;
    if (g_rlOwnAt == 1) { RlOwnRead(g_rlOwn); InterlockedExchange(&g_rlOwnAt, 2); }
    RlKiFrame();  // also after a run: the game's own number comes back
    if (!g_rlRunGate) return;
    { uint64_t st = 0; PkBody b{}; const bool ok = PkRead(PlayerChar(), &st, &b); if (ok) b.hp = RlHeldFrame(st, b.hp, b.max); RlDieFrame(GetTickCount64(), ok ? b.hp : 0, ok ? b.max : 0); RlBossMostFrame(GetTickCount64(), ok ? b.hp : 0); }
    if (InterlockedCompareExchange(&g_rlJobAt, 1, 1) == 1 && RlMayTouch()) { RlJobRun();  // not ready: it waits, and RlWatch ends the run when that lasts
        InterlockedExchange(&g_rlJobAt, 2); }
    RlFxFrame();
    RlCombosRead();
    RlMovesRead();
    RlPurseRead();
    RlLootRead();
    const uint64_t t = GetTickCount64();
    if (t < next && next - t < 1000) return;
    next = t + 80;
    RlEye e;
    AcquireSRWLockShared(&g_rlEyeLock); e = g_rlEye; ReleaseSRWLockShared(&g_rlEyeLock);
    const uint64_t me = PlayerChar(); uint64_t hp = 0, max = 0;
    e.me = me && RlReadActor(me, &e.pos, &hp, &max);
    e.dead = e.me && max && !hp; e.hp = (int)hp;
    e.yaw = N3CamYawDeg(); e.at = t;
    int given[rl::kFoesMax], gave = 0, bosses = 0; uint64_t boss[2] = {}; int take[2] = {100, 100};
    for (int i = 0; i < e.n; ++i) {
        RlEyeFoe& f = e.foe[i]; uint64_t cur = 0, full = 0, obj = 0;
        const uint64_t a = f.id && g_bosses && g_summon ? RlActorOf(f, &f.handle) : 0;
        f.ok = a && RlReadActor(a, &f.at, &cur, &full, &obj) && full;
        if (f.ok && f.boss && bosses < 2) { boss[bosses] = obj; take[bosses++] = f.take; }
        f.hpPct = f.ok ? cur ? (int)(cur * 100 / full) + (cur * 100 / full == 0) : 0 : 0;
        if (!f.ok || !f.restore || !cur || !f.handle || !N3_SVC_HAS(g_bosses, N3BossesApi, hp_set)) continue;
        N3RunFoeInfo r{}; r.size = sizeof r;  // its level first: that changes how much health it has
        if (g_combat->run_foe(f.handle, &r) && r.state != N3RS_WAIT && g_bosses->hp_set(f.handle, f.restore) != 0) given[gave++] = f.id;
    }
    for (int i = 0; i < 2; ++i) { InterlockedExchange(&g_fxBoss[i].take, take[i]); InterlockedExchange64(&g_fxBoss[i].hp, (LONG64)boss[i]); }
    AcquireSRWLockExclusive(&g_rlEyeLock);
    g_rlEye.at = e.at; g_rlEye.me = e.me; g_rlEye.dead = e.dead; g_rlEye.pos = e.pos; g_rlEye.yaw = e.yaw; g_rlEye.hp = e.hp;
    for (int i = 0; i < g_rlEye.n; ++i) for (int k = 0; k < e.n; ++k) {
        RlEyeFoe& f = g_rlEye.foe[i];
        if (f.id != e.foe[k].id || f.boss != e.foe[k].boss) continue;
        f.ok = e.foe[k].ok; f.at = e.foe[k].at; f.hpPct = e.foe[k].hpPct; f.handle = e.foe[k].handle;
        for (int g = 0; g < gave; ++g) if (given[g] == f.id) f.restore = 0;
    }
    ReleaseSRWLockExclusive(&g_rlEyeLock);
}
RlEye RlEyeCopy() { AcquireSRWLockShared(&g_rlEyeLock); const RlEye e = g_rlEye; ReleaseSRWLockShared(&g_rlEyeLock); return e; }

// ---- the kit's orders, from the worker: one list after the other ----
bool RlJobSend(const rl::Orders& o, bool clear, bool look, bool fill) {
    if (g_rlJobAt) return false;
    g_rlJob.o = o; g_rlJob.readOwn = false; g_rlJob.clear = clear; g_rlJob.again = g_rl.onSame; g_rlJob.look = look; g_rlJob.fill = fill; g_rlJob.cleared = false; g_rlJob.pay = g_rl.pay; g_rlJob.paid = false; g_rl.pay = 0;
    memset(g_rlJob.done, 0, sizeof g_rlJob.done);
    rl::FitOrders(g_rlJob.o); rl::FitGear(g_rl.r);
    g_rl.doing = g_rlJob.o;
    InterlockedExchange(&g_rlJobAt, 1);
    return true;
}
bool RlFrameHook() { static bool added; if (!added && g_core->tick_add && g_core->tick_state && g_core->tick_state() >= 0) added = g_core->tick_add(210, RlFrame, nullptr, &g_rlTickGate, RL_OWNER) > 0; return added; }
// For the boss run, which has the player's own character too: which cards suit it. The worker only. Ask when he stands in the world, then Get until it answers true;
// no run of ours is on then, and nothing is changed. known 0 = it could not be read: nothing is held back
bool RlOwnAsk() {
    if (g_rlOwnAt == 1) return true;
    RlPortsFind(&g_ports);
    if (!NIOH3_CORE_HAS_V4(g_core) || !g_ports.kit.own || !g_ports.kit.find || g_ports.kit.find() <= 0 || !RlFrameHook()) return false;
    InterlockedExchange(&g_rlOwnAt, 1); InterlockedExchange(&g_rlTickGate, 1);  // RlTick keeps the gate as it has to be
    return true;
}
bool RlOwnGet(n3run::PickOwn* o) {
    if (g_rlOwnAt != 2) return false;
    *o = g_rlOwn.own; if (o->known) o->weapons = PkWeapons();
    InterlockedExchange(&g_rlOwnAt, 0);
    return true;
}
bool RlJobDone() { if (g_rlJobAt != 2) return false; InterlockedExchange(&g_rlJobAt, 0); return true; }

// ---- what the cards ask of the mod (common/run_cards_game.h) ----
bool RcActive() { return RlRuns(g_rl.state); }
bool RcFighting() { return g_rl.state == kRlFight && g_rl.fighting; }
int RcFight() { return g_rl.r.room; }
std::string RcWhere(int fight) { return "room " + std::to_string(fight + 1); }
bool RcFoePart() { return g_combat && g_combat->mods_set; }
void RcFoeSoon() { g_rl.modsAt = 0; }
bool RcTripBusy() { return !RlRuns(g_rl.state) || g_rl.state == kRlMove; }
bool RcCanPress() {
    if (g_menuState && g_menuState->menu_open && g_menuState->menu_open()) return false;
    const HWND w = GetForegroundWindow(); DWORD pid = 0;
    if (!w || (GetWindowThreadProcessId(w, &pid), pid != GetCurrentProcessId()) || IsIconic(w)) return false;
    return !(g_menuState && g_menuState->overlay_hide && g_menuState->overlay_hide());
}
int RcFreeHealth() {  // Training holds the player's health (Bosses tool v8 assist snapshot)
    if (!g_bosses || !N3_SVC_HAS(g_bosses, N3BossesApi, assist_get) || !g_bosses->assist_get) return 0;
    N3BossAssist a; a.size = sizeof a;
    return g_bosses->assist_get(&a) && a.cant_die > 0 ? a.cant_die : 0;
}

// Characters the Bosses tool holds loaded for us. The same list again costs nothing. Returns how many are there, -1 = it cannot
int RlLoad(const uint32_t* chr, int n) {
    static uint32_t was[N3_EN_PRELOAD]; static int wasN = 0;
    if (!N3_SVC_HAS(g_summon, N3SummonApi, enemy_preload)) return -1;
    if (!n && !wasN) return 0;
    const int r = g_summon->enemy_preload(RL_OWNER, chr, n);
    if (n != wasN || (n && memcmp(was, chr, sizeof *chr * (size_t)n))) Log(RL_OWNER ": %d kinds of enemies are held ready%s", n, r < 0 ? ": refused" : "");
    wasN = n; if (n) memcpy(was, chr, sizeof *chr * (size_t)n);
    return r;
}
void RlLoadRoom(const rl::Room& r) { uint32_t c[N3_EN_PRELOAD]; RlLoad(c, rl::RoomKinds(r, 0, c, 0, N3_EN_PRELOAD)); }
void RlLoadDoors() {  // while the player picks a door: whoever comes first behind each of them, then the rest as far as it goes
    const RlRun& g = g_rl; uint32_t c[N3_EN_PRELOAD]; int n = 0;
    for (const rl::Door& d : g.r.door) { rl::Room first = d.room; if (first.nGroups > 1) first.nGroups = 1; n = rl::RoomKinds(first, 0, c, n, N3_EN_PRELOAD); }
    for (const rl::Door& d : g.r.door) n = rl::RoomKinds(d.room, 1, c, n, N3_EN_PRELOAD);
    RlLoad(c, n);
}
// Does the game have the enemies of the expansion? Asked once, before the first doors: the rooms of a run code depend on it. false = not known yet
int g_rlDlc = -1; uint64_t g_rlDlcAt = 0;
bool RlDlcKnown(uint64_t now) {
    if (g_rlDlc >= 0) return true;
    uint32_t c[N3_EN_PRELOAD]; int n = 0;
    for (int i = 0; i < rl::kAmbushKinds && n < N3_EN_PRELOAD; ++i) if (rl::AmbushKindAt(i).dlc) c[n++] = rl::AmbushKindAt(i).foe.chr;
    for (int i = 0; i < rl::kAmbushKinds; ++i) if (const uint32_t d = N3ChrDlcMask(rl::AmbushKindAt(i).foe.chr); d && !(d & RlOwns())) { g_rlDlc = 0; Log(RL_OWNER ": the enemies of the expansion stay away, their DLC is not owned"); return true; }
    if (!g_rlDlcAt) g_rlDlcAt = now;
    const int r = RlLoad(c, n);
    if (r >= 0 && r < n && now - g_rlDlcAt < 20000) return false;
    g_rlDlc = r == n; RlLoad(nullptr, 0);
    Log(RL_OWNER ": the enemies of the expansion are %s (%d of %d loaded after %llu ms)", g_rlDlc ? "there" : "not there", r, n, (unsigned long long)(now - g_rlDlcAt));
    return true;
}

// ---- the end: one way out ----
void RlRoomOff() {  // nothing of ours acts on anybody any more. The bodies go by themselves (N3_EF_CLEAN, N3_SP_AUTOCLEAN)
    RlRun& g = g_rl;
    g.fighting = false;
    InterlockedExchange(&g_fxFoes, 0); InterlockedExchange(&g_bossMost, 100); InterlockedExchange64(&g_bossCalmTo, 0);
    if (g.mods && g_combat) g_combat->mods_set(RL_OWNER, nullptr);
    g.mods = false;
    AcquireSRWLockExclusive(&g_rlEyeLock); g_rlEye.n = 0; ReleaseSRWLockExclusive(&g_rlEyeLock);
}
void RlFightOff() {  // and nobody is left standing
    RlRoomOff(); RlLoad(nullptr, 0); if (g_rlDlc < 0) g_rlDlcAt = 0;
    if (g_summon) { if (N3_SVC_HAS(g_summon, N3SummonApi, enemy_group_remove)) g_summon->enemy_group_remove(RL_OWNER, 0); g_summon->despawn_owner(RL_OWNER, 0); }
}
void RlTools(bool hold) {
    static bool held;
    if (hold == held || !NIOH3_CORE_HAS_V4(g_core)) return;
    held = hold;
    for (const char* n : {N3_TRIPS_SVC, N3_SUMMON_SVC, N3_BOSSES_SVC, N3_COMBAT_SVC, N3_FRAMES_SVC}) { if (hold) g_core->svc_acquire(n, RL_OWNER); else g_core->svc_release(n, RL_OWNER); }
}
void RlEnd(const char* why, bool died) {
    RlRun& g = g_rl;
    if (g.state == kRlOff || RlOver(g.state)) return;
    const bool move = g.state == kRlMove;
    const bool ran = RlRuns(g.state) && g.r.phase != rl::kPhNone, begun = g.state >= kRlHold;
    Log(RL_OWNER ": the run ends in room %d (state %d): %s", g.r.room + 1, g.state, why);
    if (ran) {
        if (died) RunCardsDied(g.r.room);
        RlEndInfo e; e.have = true; e.died = died; e.rooms = g.r.room; e.bosses = g.r.bosses; e.code = g.code; e.cls = g.cls; e.ms = g.runMs; e.pick[0] = g.pick[0]; e.pick[1] = g.pick[1]; e.spirit = g.spirit;
        e.tier = g.tier; e.rhythm = g.rhythm; e.assist = g.assist; e.at = Ms(); e.no = g.end.no + 1;
        snprintf(e.why, sizeof e.why, "%s", why);
        g.end = e;
        rl::RunOver(g.r);
    }
    RunPickClose();
    InterlockedExchange(&g_rlKiPct, 100);
    g.choice = 0;
    InterlockedCompareExchange(&g_rlJobAt, 0, 1);  // orders nobody carried out yet are not carried out any more
    if (begun) RlFightOff();
    if (g_combat && N3_SVC_HAS(g_combat, N3CombatApi, run_rule) && g_combat->run_set) g_combat->run_set(RL_OWNER, nullptr);
    if (!died) RlSay(cOrange, "The run is over: %s", why);
    if (!begun) { RlTools(false); RlSet(kRlOff); return; }
    g.endAsk = Ms();  // at once: the end card tells what happened, and the game's own death is not waited for
    snprintf(g.leaveWhy, sizeof g.leaveWhy, "%s", why);
    char w[96] = "";
    RlSet(died && ran && !move && g_dieGot && g_bosses->counter(N3_BEV_PLAYER_DIED) == g.diedCount && g_ports.hold.state(w, sizeof w) == kHsIn ? kRlRest : kRlLeaving);
}
void RlLeavingTick(uint64_t now, bool load) {
    RlRun& g = g_rl; char why[96] = "";
    const int s = g_ports.hold.state(why, sizeof why);
    if (s == kHsNone || s == kHsBroken) {
        if (s == kHsBroken) { AcquireSRWLockExclusive(&g_rlViewLock); g_rlWish.again = 0; ReleaseSRWLockExclusive(&g_rlViewLock); }
        if (s == kHsBroken) RlSay(cOrange, "Close the game and start it again before you play on. Your saves are untouched.");
        Log(RL_OWNER ": the run is left (%s)", s == kHsBroken ? why : "his own character is back");
        InterlockedExchange(&g_dieGate, 0); InterlockedExchange(&g_rlMine, 0);
        RlTools(false); RlSet(kRlOff);
        return;
    }
    if (s == kHsLeaving || (now < g.endAsk && !load)) return;
    g.endAsk = now + 1000;
    const int ok = g_ports.hold.end(RL_OWNER, g.leaveWhy);
    static int lines; if (!ok && lines++ < 30) Log(RL_OWNER ": the way out was refused (hold state %d): asked again", s);
}

// ---- the start ----
const char* RlOtherRun();  // the mod's other way to play (rl_boss.h): why no full run can be on beside it, nullptr = it can
const char* RlWhyNot() {  // nullptr = a run may begin
    if (const char* other = RlOtherRun()) return other;
    if (!NIOH3_CORE_HAS_V4(g_core)) return "it needs the loader of this version";
    if (!g_trips) return "the Trips tool is missing";
    if (!g_ports.hold.Here()) return "your saves cannot be protected in this version";
    if (!N3_SVC_HAS(g_trips, N3TripsApi, refill_parts)) return "the Trips tool is too old for it";
    if (!g_ports.kit.Here()) return "the part that gives you gear is missing";
    if (!N3_SVC_HAS(g_summon, N3SummonApi, enemy_group_remove) || !(g_summon->caps & N3_SUMMON_CAP_ENEMY) || !(g_summon->caps & N3_SUMMON_CAP_SPAWN)) return "the Bosses tool cannot bring enemies";
    if (!g_bosses) return "the Bosses tool is missing";
    if (!N3_SVC_HAS(g_combat, N3CombatApi, run_rule) || !g_combat->run_set || !g_combat->mods_set || !g_combat->hooks_want) return "the Combat tool cannot set levels";
    if (N3OnlineRead()) return "not while you are online";
    return nullptr;
}
void RlBegin();
const char* RlWhyNotMine() {  // the same for his own character
    if (!g_ports.hold.begin_as) return "My build needs a newer Trips tool";
    if (!g_ports.kit.own) return "your own build cannot be read in this version";
    return nullptr;
}
void RlStart(bool here) {  // here: straight after a death, on the same hold
    RlRun& g = g_rl;
    AcquireSRWLockExclusive(&g_rlViewLock); auto w = g_rlWish; g_rlWish.start = g_rlWish.again = 0; g_rlWish.take = -1; g_rlWish.leave = 0; ReleaseSRWLockExclusive(&g_rlViewLock);
    if (const char* why = RlWhyNot()) { Log(RL_OWNER ": no start: %s", why); RlSay(cOrange, "No run: %s.", why); return; }
    if (const char* why = w.cls == rl::kMine ? RlWhyNotMine() : nullptr) { Log(RL_OWNER ": no start: %s", why); RlSay(cOrange, "No run: %s.", why); return; }
    if (w.cls < 0 || w.cls >= rl::kWho || w.sam >= rl::kStartPicks || w.nin >= rl::kStartPicks) return;
    const RlEndInfo last = g.end; const RlActs stood = g.acts;
    g = RlRun{};
    g.end = last; g.onSame = here;
    g.code = w.code >= 1 && w.code <= rl::kCodeMax ? w.code : rl::FreshCode((uint32_t)RunCardsNewCode() ^ ((uint32_t)RunCardsNewCode() << 13), last.have ? last.code : 0);
    g.cls = w.cls; g.pick[0] = w.sam; g.pick[1] = w.nin; g.tier = rl::Within(w.tier, 0, 3); g.rhythm = RlRhythmWant(); g.spirit = RlSpiritWant();
    char ct[8]; InterlockedExchange(&g_rlMine, g.cls == rl::kMine);
    g.acts.maps = RlMaps(); g.acts.here = rl::ArenaOf(g.code, 0, g.acts.maps); g.acts.map = rl::ArenaAt(g.acts.here).map;
    Log(RL_OWNER ": start%s: code %s, %s, first arena %s, maps %X", here ? " right after the last run" : "", rl::CodeText(g.cls, g.code, ct), rl::ClassAt(g.cls).name, rl::ArenaAt(g.acts.here).name, g.acts.maps);
    g_rlMsg[0] = 0;
    InterlockedExchange(&g_rlJobAt, 0);  // the frame has been off since the last run, or had nothing to do for half a second
    if (here) { g.acts.here = stood.here; g.acts.map = stood.map; RlBegin(); return; }  // he is brought to the first arena like to every other, when a door is taken
    RlTools(true);
    RlSet(kRlAsk);
}
// ---- between two runs ----
bool RlHere(int cls) { return g_rl.state == kRlRest && !g_rlMine && cls != rl::kMine && !(g_ports.kit.stays && g_ports.kit.stays()); }
void RlGoBack(const char* why) { Log(RL_OWNER ": back to his own character: %s", why); g_rl.endAsk = Ms(); RlSet(kRlLeaving); }
int RlTidy(uint64_t now);  // rl_acts.h
void RlRestTick(uint64_t now, const N3World& w, bool leave) {
    RlRun& g = g_rl; const bool going = g.tidy == 1; char why[96] = ""; static uint64_t blind, gone;
    if (leave) { RlGoBack("he chose it"); return; }
    if (!On()) { RlGoBack("Roguelike was switched off"); return; }
    if (g_ports.hold.state(why, sizeof why) != kHsIn) { RlGoBack(why[0] ? why : "the protection of the saves ended"); return; }
    if (N3OnlineRead()) { RlGoBack("he went online"); return; }
    if (w.loading && !going) { RlGoBack("the game loaded another place"); return; }
    if (g_bosses->counter(N3_BEV_PLAYER_DIED) != g.diedCount) { RlGoBack("he died after all"); return; }
    if (now - g.since < 100) blind = gone = 0;
    if (going || (w.player && RlMayTouch())) gone = 0; else if (!gone) gone = now; else if (now - gone > 3000) { RlGoBack("the character cannot be touched any more"); return; }
    if (g_overlay && g_overlay->layer_live && g_overlay->layer_live()) blind = 0; else if (!blind) blind = now; else if (now - blind > 20000) { RlGoBack("nothing can be shown, so nobody can choose"); return; }  // never left standing there without a word
    AcquireSRWLockShared(&g_rlViewLock); const bool again = g_rlWish.again != 0; const int cls = g_rlWish.cls; ReleaseSRWLockShared(&g_rlViewLock);
    if (!again && !g.tidy) return;
    if (!RlHere(cls)) { RlGoBack("the new run needs it"); return; }  // the wish stays: it starts by itself then
    if (g.tidy || (g_dieGot == 2 && now - g.since > 500 && w.player && !w.paused && RlMayTouch())) {
        if (g.tidy == 2 && w.paused) { g.tidyAt = now; return; }  // no frame that could heal him
        const int s = RlTidy(now);
        if (s < 0) { RlGoBack("he could not be made ready for a new run"); return; }
        if (!s) return;
        if (!again) { g.tidy = 0; return; }  // he took it back
        if (!w.player || w.loading || w.paused || !RlMayTouch()) return;
        RlStart(true); if (g.state == kRlRest) RlGoBack("no new run could start"); }
    else if (now - g.since > 8000 && g_dieGot != 2) RlGoBack("he was not healed");
}
void RlAskTick(uint64_t now) {  // before anything is changed: can enemies be given a level, can the kit work, is the arena known
    RlRun& g = g_rl;
    const uint32_t caps = g_combat->hooks_want(N3CB_CAP_HP | N3CB_CAP_JUDGE | N3CB_CAP_ATTACKER | N3CB_CAP_SPEED | N3CB_CAP_RELEVEL | N3CB_CAP_RUN, RL_OWNER);
    static char name[64]; static uint64_t next = 0; N3ScrollArenaReq q;
    if (now < next && next - now < 2000) return;
    next = now + 500;
    const bool level = caps & N3CB_CAP_RUN, arena = RlArena(rl::ScrollOf(g.acts.here), &q, name, sizeof name);
    if (!level || !arena) {
        if (now - g.since > 10000) RlEnd(level ? "the arena is not in the boss list" : "enemies cannot be given a level on this game version", false);
        return;
    }
    if (g_ports.kit.find() <= 0) { RlEnd("your start gear cannot be given on this game version", false); return; }
    if (!(caps & N3CB_CAP_HP)) { RlEnd("a deadly hit cannot be caught on this game version", false); return; }
    if (!(g.cls == rl::kMine ? g_ports.hold.begin_as(RL_OWNER, &q, kRlOwnGear) : g_ports.hold.begin(RL_OWNER, &q))) {
        char why[96] = ""; if (g_ports.hold.refusal) g_ports.hold.refusal(why, sizeof why);
        RlEnd(why[0] ? why : "it was refused", false);
        return;
    }
    RlSet(kRlHold);
}
void RlBegin() {  // he stands in an arena, the hold is complete
    RlRun& g = g_rl;
    if (g.state == kRlOff) g.state = kRlHold;  // whatever goes wrong from here on: the way back
    g.diedCount = g_bosses->counter(N3_BEV_PLAYER_DIED);
    RunCardsBegin(true, g.code, true);
    RlFxHook();
    if (!RlFrameHook()) { RlEnd("the game's frame is not reachable", false); return; }
    if (!g_dieIn) { RlEnd("a deadly hit cannot be caught", false); return; }
    InterlockedExchange(&g_meSafe, 1); InterlockedExchange(&g_dieGot, 0); InterlockedExchange(&g_dieGate, 1);  // safe first: what killed him may still hit him three times a second
    g.kitStep = 0; RlSet(kRlPick);
}
void RlHoldTick(uint64_t now, const N3World& w) {
    RlRun& g = g_rl; char why[96] = "";
    const int s = g_ports.hold.state(why, sizeof why);
    if (s == kHsIn && RlMayTouch() && w.player && !w.loading) { g.state = kRlHold; RlBegin(); return; }
    if (s == kHsNone && now - g.since > 1000) { g.state = kRlAsk; RlEnd(why[0] ? why : "it did not begin", false); return; }  // nothing was held: nothing to leave
    if (s == kHsBroken || s == kHsLeaving) { RlEnd(why[0] ? why : "the protection of the saves broke off", false); return; }
    if (now - g.since > 240000 && !w.loading) RlEnd("the arena was not reached", false);
}

// ---- a choice ----
void RlBlocks(rl::Run& r) {  // cards this game version cannot do. Asked anew before each draw: a tool's hook may come later
    for (int d = rl::kArtDefs; d < rl::kDefs; ++d) if (rl::DefAt(d).kind == rl::kItCard) r.blocked[d] = !rl::CardCan(d, g_pkCan);
    const uint32_t see = n3run::kPnHit | n3run::kPnAct | n3run::kPnHand;
    r.artsPlain = (g_pkCan & see) != see;
}
void RlChoice(int places, bool last = false) { AcquireSRWLockExclusive(&g_rlViewLock); g_rlWish.take = -1; ReleaseSRWLockExclusive(&g_rlViewLock); g_rl.choice = places; RunPickOpened(Ms(), places); if (last) g_pkPad.sel = places - 1; }  // last: a hasty A takes the last row
// stay: the picture stays up, the next choice follows in it
template <class Face, class More> int RlChoose(uint64_t now, const char* head, const char* next, Face face, More more, bool stay = false) {  // -1 = not yet. It waits for ever, on the picture and in the menu
    RlRun& g = g_rl;
    AcquireSRWLockExclusive(&g_rlViewLock); int take = g_rlWish.take; g_rlWish.take = -1; ReleaseSRWLockExclusive(&g_rlViewLock);
    if (take < 0 || take >= g.choice) {
        const int got = RunPickInput(now);
        take = got >= 0 && got < g.choice ? got : -1;
        if (got == kSawAway) PkHide();
        if (got == kSawNoOverlay) { PkHide(); g_pkPad.seen = false; }  // a button that went down meanwhile takes nothing
        if (got == kSawNothing) {
            PkView v = RunPickBlank(); v.half = 1;
            for (int i = 0; i < g.choice; ++i) { const n3run::PickFace f = face(i); PkSet(v, i, f); }
            snprintf(v.head, sizeof v.head, "%s", head); snprintf(v.next, sizeof v.next, "%s", next);
            char ct[8]; snprintf(v.foot, sizeof v.foot, "Run code %s", rl::CodeText(g.cls, g.code, ct));
            more(g_pkPad.sel, v.list, (int)sizeof v.list);
            RunPickShow(v);
        }
    }
    if (take >= 0) { if (!stay) RunPickClose(); g.choice = 0; }
    return take;
}
bool RlShopFace(int i, n3run::PickFace* f);  // rl_shop.h
int RlPickStep() { const RlRun& g = g_rl; return g.cls != rl::kMine && g.pick[0] < 0 ? 0 : g.cls != rl::kMine && g.pick[1] < 0 ? 1 : g.power < 0 ? 2 : 3; }  // kRlPick: the Samurai weapon, the Ninja weapon, the starting power, the last look
n3run::PickFace RlPowerFace(int i) { return rl::PowerFace(g_rl.code, i, g_rl.cls == rl::kMine ? rl::kKiOwn : rl::kKiStart); }
void RlViewFaces(RlView& v) {  // the same places as rows for the page
    const RlRun& g = g_rl; snprintf(v.kit, sizeof v.kit, "%s", g.state == kRlPick && RlPickStep() == 3 ? g.kitText : "");
    for (int i = 0; i < g.choice && i < 8; ++i) {
        if (RlShopFace(i, &v.face[i])) continue;
        if (g.state == kRlDoors && i < 3) { v.face[i] = rl::DoorFace(g.r, i, g.combos); rl::DoorLine(g.r, i, g.combos, v.more[i], sizeof v.more[i]); }
        else if (g.state == kRlGear) v.face[i] = rl::GearFace(g.r, i, g.combos);
        else if (g.state == kRlPick) { const int step = RlPickStep(); v.face[i] = step == 3 ? rl::StartFace(i) : step == 2 ? RlPowerFace(i) : rl::WeaponFace(g.cls, step, i, g.combos); }
    }
}

// ---- the character ----
void RlRedraw(rl::Run& r) { r.nRecent = 0; rl::RunDoors(r); }
void RlCards() {  // both ways: Death's Bargain takes cards in the fight, everything else is the run content's
    RlRun& g = g_rl;
    for (; g.livesUsed < g_pk.livesUsed; ++g.livesUsed) rl::RunLoseCards(g.r);
    rl::CardsTo(g.r, g_pk);
}
// Sends the orders and what follows from those that failed. true = all of it is done
bool RlKitTick(const rl::Orders* first, bool start) {
    RlRun& g = g_rl;
    if (g.kitStep == 0) {
        rl::Orders none;
        if (first && first->n > 0) none = *first;
        if (!none.n && !start && !g.pay) return true;
        if (RlJobSend(none, start && g.cls != rl::kMine, start, start)) { g.kitStep = 1; g.kitRounds = 0; g.redraw = false; }
        return false;
    }
    if (!RlJobDone()) return false;
    if (g_rlJob.clear && !g_rlJob.cleared) { RlEnd("your character could not be prepared", false); return false; }
    if (g_rlJob.look) for (int d = 0; d < rl::kDefs; ++d) if (!g_rlJob.may[d] && !g.r.rank[d]) rl::RunBlock(g.r, d);
    rl::Orders more;
    const rl::Run now = g.r;
    if (!rl::AfterKit(g.r, g.was, g.doing, g_rlJob.done, start && !g.kitRounds, !g.kitRounds, &g.redraw, more)) { RlEnd("the start gear could not be given", false); return false; }
    g.was = now;
    if (more.n && ++g.kitRounds < 6) { Log(RL_OWNER ": %d orders failed or follow from it, round %d", more.n, g.kitRounds); RlJobSend(more, false, false, false); return false; }
    g.kitStep = 0;
    if (g.redraw && g.r.phase == rl::kPhDoors) RlRedraw(g.r);
    g.redraw = false;
    RlCards(); RlFxSet(g.r, false);
    return true;
}
bool RlOwnStart(uint64_t now) {  // My build: read him, then the run begins at his level. true = the run is there
    RlRun& g = g_rl; static uint32_t arms;
    if (g.r.phase != rl::kPhNone) return true;
    if (!g_pkCan && now - g.since < 5000) return false;  // the cards look at the game first
    if (!g.asked) {
        arms = PkWeapons();
        if ((!arms && now - g.since < 3000) || g_rlJobAt) return false;
        g_rlJob.readOwn = true; g_rlJob.pay = 0; g.asked = true;
        InterlockedExchange(&g_rlJobAt, 1);
        return false;
    }
    if (!RlJobDone()) return false;
    RlOwn& w = g_rlJob.own; w.own.weapons = arms;
    if (!w.ok || !rl::RunStartOwn(g.r, g.code, w.own, w.level, w.stat, rl::kLevelCap, g.power)) { RlEnd("your own build could not be read", false); return false; }
    Log(RL_OWNER ": My build: level %d, weapons %04X, %d Martial Arts, %d ninjutsu, %d talismans, %d soul cores; the first room has level %d", w.level, arms, w.own.arts, w.own.ninjutsu, w.own.talismans, w.own.cores, g.r.first);
    g.was = g.r;
    return true;
}
#include "rl_shop.h"
void RlKitStart(uint64_t now) {
    RlRun& g = g_rl; static rl::Orders o;
    if (!RlDlcKnown(now)) return;  // the rooms of the code depend on it
    if (g.cls == rl::kMine) { o.n = 0; if (!RlOwnStart(now)) return; }
    else if (g.kitStep == 0) {
        if (!g_pkCan && now - g.since < 5000) return;  // the cards look at the game first
        if (!rl::RunStart(g.r, g.code, g.cls, g.pick[0], g.pick[1], o, rl::kLevelCap, g.spirit, RlMetaBonusNow(), g.power)) { RlEnd("the run could not be made", false); return; }
        g.was = g.r;
    }
    if (!RlKitTick(&o, true)) return;
    g.r.noGauge = !(g_ports.kit.gauges && g_ports.kit.gauges());
    { const char* t = g_combat->run_rule(N3ER_RISES, 0); g.r.can.dlc = g_rlDlc > 0; g.r.can.own = RlOwns(); g.r.can.rises = t && t[0]; }  // an older Combat tool has no name for it
    RlBlocks(g.r); RlRedraw(g.r);  // the first doors, now that it is known what can be had
    Log(RL_OWNER ": %s", g.cls == rl::kMine ? "his own build is ready" : "the start kit is on");
    RlToDoors();
}

// ---- the room ----
constexpr uint64_t kLookMs = 2000;  // he looks around first: from the moment he sees the arena (the Trips tool says so) nobody comes for so long
void RlRoom(int door);
#include "rl_acts.h"
void RlRoom(int door) {
    RlRun& g = g_rl;
    if (!rl::RunEnter(g.r, door)) return;
    const rl::Room& r = g.r.now; char t[64]; rl::RoomTitle(r, t, sizeof t);
    rl::FightStart(g.f, r, Ms() + kLookMs);
    RlLoadRoom(r);
    g.fighting = false; g.roomMs = 0; g.sentAt = 0; g.modsAt = 0; g.bossId = 0; g.bossAt = 0; g.calm = g.barMoved = false;
    const rl::Place at = rl::PlaceOf(r.room);
    n3run::PickRoom(g_pk, r.type == rl::kBoss ? n3run::kFoeBoss : n3run::kFoeGroup);
    RlFxSet(g.r, true);
    Log(RL_OWNER ": room %d (act %d): %s, level %d, damage %d %%, %d enemies in %d groups, rule %d, %d attack at once", r.room + 1, at.loop + 1, t, r.hard.level, rl::DamageOf(r.hard, g.tier), rl::RoomFoes(r), r.nGroups, r.rule, rl::AttackersOf(r.hard, g.tier));
    RlHitsNew(r.type == rl::kBoss ? 0 : rl::TierAt(rl::kHitMost, g.tier));
    if (r.rule == rl::kRisesAgain) ToastF(cOrange, 9000, "%s: %s", rl::FoeAt(r.leader).name, rl::RuleText(r.rule));  // the door has no room for all of it
    const bool shown = RlMovesOn() && g_ports.kit.moves && g_overlay && g_overlay->layer_set;
    for (int i = 0; i < rl::kFullArts; ++i) {  // new since the last room: it is shown big in the fight until he has used it (rl_moves_hud.h); with that switched off its buttons are said once
        if (!rl::Learned(g.r, i) || rl::MoveBit(g.told, i)) continue;
        g.told[i >> 3] |= (uint8_t)(1 << (i & 7));
        rl::LearnAdd(g.learn, rl::kFull[i].id, r.room > 0);
        char how[96]; rl::MoveKeys(g.combos, rl::kFull[i], how, sizeof how);
        if (r.room && !shown && how[0]) ToastF(cGreen, 9000, "%s: %s", rl::MoveName(rl::kFull[i].id), how);
    }
    RlSet(kRlFight);
}
// ---- the kinds that are not there, and those that are loaded ahead (summon v4). An older Bosses tool: nothing is loaded ahead and the kinds of the expansion stay out ----
uint32_t g_rlMiss[32]; int g_rlMissN = 0;   // this session: their files did not load
bool RlMissing(uint32_t chr) { for (int i = 0; i < g_rlMissN; ++i) if (g_rlMiss[i] == chr) return true; return false; }
void RlMissingAdd(uint32_t chr) { if (g_rlMissN < 32 && !RlMissing(chr)) { g_rlMiss[g_rlMissN++] = chr; Log(RL_OWNER ": enemy %u cannot be loaded here: left out from now on", chr); } }
void RlTakeOut(int id, bool boss) { if (!id) return; if (boss) g_summon->despawn(id, 0); else g_summon->enemy_remove(id); }
void RlCall(const RlEye& eye, uint64_t now) {  // those whose time has come, one after the other
    RlRun& g = g_rl; rl::Spot others[rl::kFoesMax * 2]; int n = 0;
    if (!eye.me || eye.dead) return;
    const bool knows = (g_summon->caps & N3_SUMMON_CAP_KNOWS) != 0, wide = (rl::ArenaAt(g.acts.here).fit & rl::kFitWide) != 0;
    for (int i = 0; i < g.f.n; ++i) if (g.f.foe[i].placed && g.f.foe[i].state != rl::kFsLost && g.f.foe[i].state != rl::kFsDead) others[n++] = g.f.foe[i].at;
    int there = rl::HereNow(g.f) + rl::ComingNow(g.f); const int most = wide ? rl::kAliveWide : rl::kAliveNarrow;
    for (int i = 0; i < g.f.n; ++i) {
        rl::FoeNow& e = g.f.foe[i];
        if (e.state != rl::kFsAsk || now < e.askAt || (there >= most && !e.lead)) continue;  // no room for it yet: it comes as soon as one falls
        if (!e.boss && RlMissing(e.chr)) { rl::NotHere(e, g.f.room, now); continue; }  // this game has no such enemy: left out
        // a second try stands nearer and on another side: where the first one fell through or found no room, nobody can stand
        const int again = e.tries + e.backs + e.quiets + e.fars;
        const float reach = e.boss ? rl::BossReach(e.dist, wide) : (knows && wide) || e.dist < 400.f ? e.dist : 400.f;  // one that is not told about the player only idles from 6 m; a narrow arena has no floor there
        const float near_ = again ? reach * (again == 1 ? .8f : .6f) : reach, want = eye.yaw + e.angle + (float)(again * 100);
        const float dist = rl::FreeDist(eye.pos, want, near_ < 180.f ? 180.f : near_, others, n), head = rl::FreeHeading(eye.pos, want, dist, others, n); float yaw = head + 180.f;
        rl::Spot s = rl::SpotAt(eye.pos, head, dist);
        if (e.here && !again && rl::Flat(e.spot, eye.pos) >= 180.f && rl::Flat(e.spot, eye.pos) < 1500.f) {  // where one of the group before fell
            bool free = true; for (int k = 0; k < n && free; ++k) free = rl::Flat(e.spot, others[k]) >= rl::kRoomToStand;
            if (free) { s = e.spot; yaw = rl::HeadingTo(e.spot, eye.pos); }
        }
        int id = 0; char why[96] = "";
        if (e.boss) {
            N3SpawnReq q{}; q.size = sizeof q; q.id = e.chr; q.flags = N3_SP_AT | (e.lead ? N3_SP_BAR : 0u) | N3_SP_AUTOCLEAN | N3_SP_BY_CHR;  // one bar: the second boss has it when the first is down
            q.pos[0] = s.x; q.pos[1] = s.y; q.pos[2] = s.z; q.pos[3] = 1.f; q.yaw = head + 180.f; snprintf(q.owner, sizeof q.owner, "%s", RL_OWNER);
            id = g_summon->spawn(&q);
        } else {
            N3EnemyReq q{}; q.size = sizeof q; q.chr = e.chr; q.flags = N3_EF_FLOOR | N3_EF_CLEAN | (knows ? N3_EF_KNOWS : 0u); q.group = 1;
            q.pos[0] = s.x; q.pos[1] = s.y; q.pos[2] = s.z; q.pos[3] = 1.f; q.yaw = yaw; snprintf(q.owner, sizeof q.owner, "%s", RL_OWNER);
            if (g_summon->enemy_queue(&q, 1, &id) != 1) id = 0;
        }
        if (!id) {
            g_summon->last_why(why, sizeof why);
            Log(RL_OWNER ": %s %u was refused: %s", e.boss ? "boss" : "enemy", e.chr, why);
            rl::Failed(e, g.f.room, now);
            continue;
        }
        e.id = id; e.handle = 0; e.state = rl::kFsComing; e.askedAt = now; e.at = e.anchor = s; e.placed = true;
        others[n++] = s; ++there;
    }
}
void RlBossSee(uint64_t now) {  // a boss who has just appeared does nothing for a moment; later his hits have a limit
    RlRun& g = g_rl; const rl::FightNow& f = g.f; int here = 0, id = 0; bool lead = false;
    for (int i = 0; i < f.n; ++i) if (f.foe[i].boss && f.foe[i].state == rl::kFsHere) { ++here; lead = lead || f.foe[i].lead; if (f.foe[i].id > id) id = f.foe[i].id; }
    if (id > g.bossId) { g.bossAt = now; InterlockedExchange64(&g_bossCalmTo, (LONG64)GetTickCount64() + rl::kBossCalmMs); Log(RL_OWNER ": the boss is here (id %d): he holds back for %d ms", id, rl::kBossCalmMs); }
    if (id > g.bossId) g.bossId = id;
    if (here && !lead && !g.barMoved && rl::LeadOf(f) >= 0 && f.foe[rl::LeadOf(f)].state == rl::kFsDead) { g.barMoved = true; if (g_bosses->bar_show) g_bosses->bar_show(id); }  // the bar goes to the one who is left
    InterlockedExchange(&g_bossMost, here ? rl::BossMost(g.tier) : 100);
}
void RlFightTick(uint64_t now, const N3World& w, int dt) {
    RlRun& g = g_rl; rl::FightNow& f = g.f;
    const RlEye eye = RlEyeCopy();
    const bool fresh = eye.at && Ms() - eye.at < 1000;
    if (w.paused) dt = 0;
    // who is there
    for (int i = 0; i < f.n; ++i) {
        rl::FoeNow& e = f.foe[i]; rl::Report p;
        if (e.id && e.state >= rl::kFsComing && e.state <= rl::kFsDead) {
            for (int k = 0; k < eye.n && fresh; ++k) if (eye.foe[k].id == e.id && eye.foe[k].boss == e.boss && eye.foe[k].ok) {
                e.at = eye.foe[k].at; if (!e.placed) e.anchor = e.at;
                e.placed = true; if (!eye.foe[k].restore) { if (eye.foe[k].hpPct != e.hpPct) f.idleMs = 0; e.hpPct = eye.foe[k].hpPct; e.restore = 0; }
            }
            if (e.boss) { N3BossInfo b{}; b.size = sizeof b; p.known = g_bosses->slot_info(e.id, &b) != 0; p.state = b.state; p.handle = b.handle; }
            else { N3EnemyInfo b{}; b.size = sizeof b; p.known = g_summon->enemy_info(e.id, &b) != 0; p.state = b.state; p.handle = b.handle; p.missing = p.known && b.state == N3_BS_FAILED && b.why == N3_EW_RESOURCES; if (p.missing) RlMissingAdd(e.chr); }
            const int id = e.id; const bool boss = e.boss; const uint32_t chr = e.chr;
            const int saw = rl::FoeSee(f, i, p, now);
            if (saw == rl::kSawLate) RlTakeOut(id, boss);
            if (saw != rl::kSawSame) f.idleMs = 0;
            if (saw >= rl::kSawLate) Log(RL_OWNER ": %s %u (id %d) %s: %s", boss ? "boss" : "enemy", chr, id, saw == rl::kSawLate ? "takes too long" : saw == rl::kSawFailed ? "could not come" : "is gone without having died", e.state == rl::kFsLost ? "given up" : e.chr != chr ? "another one comes instead" : "once more");
        }
        if (fresh && eye.me && rl::FoeAway(f, i, eye.pos, dt)) {
            Log(RL_OWNER ": enemy %u (id %d) is %.0f cm away (%.0f up) and came no nearer for %d s, %s: brought to you", e.chr, e.id, rl::Flat(e.at, eye.pos), e.at.y - eye.pos.y, e.awayMs / 1000, e.stillMs >= rl::kAwayMs / 2 ? "it stands there" : "it walks about");
            RlTakeOut(e.id, e.boss);
            rl::BringBack(e, f.room, now, true);
            f.idleMs = 0;
        } else if (fresh && eye.me && rl::FoeStuck(f, i, eye.pos, dt)) {
            Log(RL_OWNER ": enemy %u stands %.0f cm away (%.0f up) and does nothing: brought back", e.chr, rl::Flat(e.at, eye.pos), e.at.y - eye.pos.y);
            RlTakeOut(e.id, e.boss);
            rl::BringBack(e, f.room, now);
            f.idleMs = 0;
        }
    }
    if (fresh && eye.me) {
        rl::FightQuiet(f, eye.pos, eye.hp < f.lastHp, dt);
        if (dt && rl::OnlyQuiet(f)) for (int i = 0; i < f.n; ++i) if (f.foe[i].state == rl::kFsHere) {  // only such are left that nobody can reach
            const rl::FoeNow was = f.foe[i];
            RlTakeOut(was.id, was.boss);
            const int is = rl::FoeFetch(f, i, now);
            Log(RL_OWNER ": %s %u is out of reach (%.0f cm away, %.0f up, %d %% health): %s", was.boss ? "boss" : "enemy", was.chr, rl::Flat(was.at, eye.pos), was.at.y - eye.pos.y, was.hpPct,
                is == rl::kFetched ? "fetched" : is == rl::kCounted ? "counted as fallen" : "another one comes instead");
            f.idleMs = 0;
        }
    }
    if (fresh && eye.hp != f.lastHp) { f.lastHp = eye.hp; f.idleMs = 0; }
    f.idleMs += dt; rl::FightClock(f, dt);
    if (f.seen && !g.fighting) { g.fighting = true; InterlockedExchange(&g_meSafe, 0); f.nextAt = now + 2000; Log(RL_OWNER ": room %d begins", g.r.room + 1); }
    if (g.fighting) g.roomMs += (uint64_t)dt;
    // who comes
    const int due = rl::GroupDue(f, now);
    if (due >= 0) { rl::AddGroup(f, due, now); f.nextAt = now + 1500; Log(RL_OWNER ": group %d of room %d comes", due + 1, g.r.room + 1); }
    RlCall(eye, now);
    RlBossSee(now);
    InterlockedExchange(&g_fxFoes, rl::HereNow(f));
    AcquireSRWLockExclusive(&g_rlEyeLock);
    g_rlEye.n = 0;
    for (int i = 0; i < f.n; ++i) {
        const rl::FoeNow& e = f.foe[i];
        if (!e.id || e.state < rl::kFsComing || e.state > rl::kFsHere) continue;
        RlEyeFoe k; k.id = e.id; k.boss = e.boss; k.restore = e.restore; if (e.boss) k.take = rl::TakeOf(f.room, e.chr);
        for (int j = 0; j < eye.n; ++j) if (eye.foe[j].id == e.id && eye.foe[j].boss == e.boss) { k.ok = eye.foe[j].ok; k.at = eye.foe[j].at; k.hpPct = eye.foe[j].hpPct; k.handle = eye.foe[j].handle; if (k.ok && !eye.foe[j].restore) k.restore = 0; }
        g_rlEye.foe[g_rlEye.n++] = k;
    }
    ReleaseSRWLockExclusive(&g_rlEyeLock);
    // is it over
    const int over = rl::FightOver(f, now);
    if (over == rl::kNobodyCame) {
        Log(RL_OWNER ": nobody of room %d could come", g.r.room + 1);
        if (!rl::FightRefill(f, now)) RlEnd("no enemies can appear in this arena", false);
        return;
    }
    if (over != rl::kWon) return;
    static rl::Orders o; int merged = -1; char b[32];
    RunCardsWon(g.r.room, g.roomMs);
    RlCards();
    RlRoomOff();
    Log(RL_OWNER ": room %d is cleared in %s", g.r.room + 1, n3run::TimeText(g.roomMs, b, sizeof b)); RlHitsSay();
    g.was = g.r;
    rl::RunClear(g.r, o, &merged);
    if (merged >= 0) { const rl::Def d = rl::DefAt(merged); ToastF(cYellow, 7000, "Two cards became one. %s: %s", d.name, d.text); }
    int at = snprintf(g.got, sizeof g.got, "You got: ");
    for (int k = 0; k < g.r.door[g.r.taken].nRewards; ++k) { char t[48]; rl::RewardName(g.r.door[g.r.taken].reward[k], t, sizeof t); at += snprintf(g.got + at, sizeof g.got - (size_t)at, "%s%s", k ? ", " : "", t); }
    if (const int m = g.r.door[g.r.taken].move; m >= 0 && at < (int)sizeof g.got) at += snprintf(g.got + at, sizeof g.got - (size_t)at, ". New move: %s", rl::MoveName(rl::kFull[m].id));
    if (merged >= 0 && at < (int)sizeof g.got) snprintf(g.got + at, sizeof g.got - (size_t)at, ". Two cards became %s", rl::DefAt(merged).name);
    g.kitStep = 0;
    RlSet(kRlReward);
    RlKitTick(&o, false);
}
void RlListTick(uint64_t now) {  // the Combat tool: the level of everyone, how a boss fights. Both on a lease, also between the rooms (then the list is empty)
    RlRun& g = g_rl; N3RunRoom l;
    if (g.r.phase == rl::kPhNone) return;
    rl::ListOf(g.f, g.tier, &l);
    if (g.state != kRlFight) l.n = 0;
    if (!g.sentAt || now - g.sentAt >= 1000 || !rl::SameList(l, g.sent)) {
        const int ok = g_combat->run_set(RL_OWNER, &l);
        static int lines; if (!ok && lines++ < 20) Log(RL_OWNER ": the list of %d enemies (level %d) was refused", l.n, l.level);
        g.sent = l; g.sentAt = now;
        if (ok && N3_SVC_HAS(g_combat, N3CombatApi, run_attackers)) g_combat->run_attackers(RL_OWNER, rl::AttackersOf(g.r.now.hard, g.tier));
    }
    bool boss = false; for (int i = 0; i < g.f.n; ++i) boss = boss || (g.f.foe[i].boss && g.f.foe[i].state == rl::kFsHere);
    const bool calm = boss && now - g.bossAt < rl::kBossCalmMs;
    if (g.state != kRlFight || !boss || (g.modsAt && calm == g.calm && now - g.modsAt < 1000)) return;
    g.calm = calm;
    const N3RushCfg c = rl::BossCfg(g.r.now, g.tier, g.rhythm, g.code, n3run::PickSum(g_pk, g.r.room), calm);
    g.mods = g_combat->mods_set(RL_OWNER, &c) != 0; g.modsAt = now;
}

// ---- the page's picture ----
void RlPublish(const N3World& w) {
    const RlRun& g = g_rl; RlView v;
    v.state = g.state; v.room = g.r.room; v.bosses = g.r.bosses; v.loop = rl::LoopOf(g.r); v.choice = g.choice; v.code = g.code; v.ms = g.runMs; v.end = g.end; v.cls = g.cls; v.tier = g.tier; v.rhythm = g.rhythm; v.combos = g.combos;
    if (g.state == kRlFight) { rl::RoomTitle(g.r.now, v.title, sizeof v.title); v.left = rl::LeftNow(g.f); if (g.r.now.rule || g.r.now.fight >= 0) rl::RoomText(g.r.now, v.line, sizeof v.line); }
    else if (g.state == kRlMove) snprintf(v.line, sizeof v.line, "On the way to %s", rl::ArenaAt(g.acts.to).name);
    else if (g.r.phase == rl::kPhDoors || g.r.phase == rl::kPhGear) rl::BossLine(g.r, v.line, sizeof v.line);
    if (g.choice) RlViewFaces(v);
    snprintf(v.msg, sizeof v.msg, "%s", g_rlMsg);
    if (g.state == kRlOff) { const char* no = !On() ? "Roguelike is switched off" : RlWhyNot(); snprintf(v.no, sizeof v.no, "%s", no ? no : !w.player || w.loading ? "load your character first" : ""); }
    AcquireSRWLockExclusive(&g_rlViewLock); v.again = g_rlWish.again != 0; v.here = g.state == kRlRest && !g_rlMine; g_rlView = v; g_rlBuild = g.r; ReleaseSRWLockExclusive(&g_rlViewLock);
}

// ---- every pass of the worker ----
bool RlWatch(uint64_t now, const N3World& w) {  // whatever ends a run. true = it goes on
    RlRun& g = g_rl; char why[96] = "";
    if (!On()) { RlEnd("Roguelike was switched off", false); return false; }
    if (!RlRuns(g.state)) return true;
    const int s = g_ports.hold.state(why, sizeof why);
    if (s != kHsIn) { RlEnd(why[0] ? why : "the protection of the saves ended", false); return false; }
    if (N3OnlineRead()) { RlEnd("you went online", false); return false; }
    const bool moves = g.state == kRlMove;  // on the way to the next arena the game may load; how that ends is RlMoveTick's
    if (w.loading && !moves) { RlEnd("the game loaded another place", false); return false; }
    if (g_dieGot) {
        if (!g.diedAt) g.diedAt = now;
        if (g_dieGot == 2 || now - g.diedAt > 300) { RlEnd("you died", true); return false; }
        return true;
    }
    const RlEye eye = RlEyeCopy();
    const uint32_t deaths = g_bosses->counter(N3_BEV_PLAYER_DIED);
    if (deaths != g.diedCount || (eye.at && now - eye.at < 1000 && eye.me && eye.dead)) {
        if (deaths != g.diedCount || (g.diedAt && now - g.diedAt > 300)) { RlEnd("you died", true); return false; }  // seen twice: one frame of 0 health is no death
        if (!g.diedAt) g.diedAt = now;
    } else g.diedAt = 0;
    if (w.player || moves) g.gonePlayer = 0; else if (!g.gonePlayer) g.gonePlayer = now; else if (now - g.gonePlayer > 5000) { RlEnd("the character is gone", false); return false; }
    if (RlMayTouch() || moves) g.unready = 0; else if (!g.unready) g.unready = now; else if (now - g.unready > 3000) { RlEnd("the protection of the saves is not complete", false); return false; }
    return true;
}
void RlTick(uint64_t now) {
    static uint64_t last = 0;
    RlRun& g = g_rl;
    const int dt = last && now > last && now - last < 1000 ? (int)(now - last) : 0;
    last = now;
    InterlockedExchange(&g_meSafe, g.state == kRlMove || (RlRuns(g.state) && !g.r.room && !(g.state == kRlFight && g.fighting)));  // also until the first fight begins
    N3World w; N3WorldRead(&w);
    AcquireSRWLockExclusive(&g_rlViewLock);
    const bool start = g_rlWish.start != 0, leave = g_rlWish.leave != 0; g_rlWish.leave = 0;
    if (start && (g.state != kRlOff || !On())) g_rlWish.start = 0;
    if (!On() || RlRuns(g.state)) g_rlWish.again = 0;
    const bool again = g_rlWish.again != 0;
    g.combos = g_rlCombos;
    ReleaseSRWLockExclusive(&g_rlViewLock);
    if (g.state == kRlOff && On()) { RlPortsFind(&g_ports); if (start || (again && w.player && !w.loading && !w.paused && now - g.since > 2000)) RlStart(false); }
    if (g.state == kRlRest) RlRestTick(now, w, leave);
    else if (leave && g.state != kRlOff && g.state != kRlLeaving) RlEnd("you left it", false);
    if (g.state != kRlOff && !RlOver(g.state) && RlWatch(now, w)) {
        if (RlRuns(g.state) && g.state != kRlMove && !w.paused) g.runMs += (uint64_t)dt;
        if (RlRuns(g.state) && now - g.assistAt >= 250) {
            g.assistAt = now; const uint32_t m = n3assist::AssistMask(N3AssistRead(g_bosses));
            if (m & ~g.assist) Log(RL_OWNER ": this run has help from here on (%s): its record is kept apart", n3assist::AssistText(m & ~g.assist).c_str());
            g.assist |= m;
        }
        char next[96]; next[0] = 0;
        if (g.r.phase == rl::kPhDoors || g.r.phase == rl::kPhGear) rl::BossLine(g.r, next, sizeof next);
        static rl::Orders o;
        switch (g.state) {
            case kRlAsk: RlAskTick(now); break;
            case kRlHold: RlHoldTick(now, w); break;
            case kRlPick: {
                RlDlcKnown(now);
                const int style = RlPickStep();
                if (style == 2) {  // what changes how he fights, before the first room
                    if (!g.choice) RlChoice(rl::kPowerPicks);
                    const int t = RlChoose(now, "Your starting power", rl::ClassAt(g.cls).name, RlPowerFace, [&](int, char* out, int cap) { snprintf(out, (size_t)cap, "It holds for the whole run. 100 = without it."); });
                    if (t < 0) break;
                    g.power = rl::PowerOf(g.code, t); Log(RL_OWNER ": starting power: %s", rl::PowerAt(g.power).name);
                    if (g.cls == rl::kMine) { g.kitStep = 0; RlSet(kRlKit); }
                    break;
                }
                if (style == 3) {  // the last look: all of what he starts with
                    static rl::StartText kit; static rl::Run room;
                    if (!g.choice) { rl::StartOf(g.cls, g.pick[0], g.pick[1], g.spirit, g.code, RlMetaBonusNow(), kit, room, o, g.power); g.kitText[0] = 0; for (int i = 0, n = 0; i < kit.n && n < (int)sizeof g.kitText; ++i) n += snprintf(g.kitText + n, sizeof g.kitText - (size_t)n, "%s%s", i ? "\n" : "", kit.line[i]); RlChoice(2); g_pkPad.sel = 0; }
                    const int t = RlChoose(now, "What you start with", rl::ClassAt(g.cls).name, [&](int i) { return rl::StartFace(i); }, [&](int, char* out, int cap) { snprintf(out, (size_t)cap, "%s", g.kitText); });
                    if (t == 1) g.pick[0] = g.pick[1] = g.power = -1; else if (!t) { g.kitStep = 0; RlSet(kRlKit); }
                    break;
                }
                if (!g.choice) RlChoice(rl::kStartPicks);
                const int t = RlChoose(now, style ? "Your Ninja weapon" : "Your Samurai weapon", rl::ClassAt(g.cls).name, [&](int i) { return rl::WeaponFace(g.cls, style, i, g.combos); },
                    [&](int i, char* out, int cap) { rl::ArtLines(rl::StartWeapon(g.cls, style, i), g.combos, out, cap); });
                if (t >= 0) g.pick[style] = t;
                break;
            }
            case kRlKit: RlKitStart(now); break;
            case kRlDoors: {
                RlLoadDoors(); RlShopSee();
                const int t = RlChoose(now, "Choose a door", next, [&](int i) { n3run::PickFace f; return RlShopFace(i, &f) ? f : rl::DoorFace(g.r, i, g.combos); }, [&](int i, char* out, int cap) { if (i < rl::kDoors) rl::DoorLine(g.r, i, g.combos, out, cap); else RlShopLine(out, cap); }, g_pkPad.sel >= rl::kDoors);
                if (t >= rl::kDoors) RlShopOpen(); else if (t >= 0) { RunPickClose(); RlGo(t); }
                break;
            }
            case kRlShop: RlShopTick(now, next); break;
            case kRlMove: RlMoveTick(now); break;
            case kRlFight: RlFightTick(now, w, dt); break;
            case kRlReward:
                if (!RlKitTick(nullptr, false)) break;
                if (g.cls == rl::kMine) { RlBlocks(g.r); g.was = g.r; rl::RunGear(g.r, false, o); ToastF(cGreen, 5000, "%s", g.got); RlToDoors(); break; }  // nothing was found: his own gear stays on
                if (rl::GearAsks(g.r)) ToastF(cGreen, 7000, "%s", g.got);  // the line under the rows is about the weapon then
                RlChoice(rl::GearRows(g.r), true); RlSet(kRlGear);
                break;
            case kRlGear: {
                const int t = RlChoose(now, rl::GearHead(g.r), next, [&](int i) { return rl::GearFace(g.r, i, g.combos); }, [&](int, char* out, int cap) { rl::GearLine(g.r, g.combos, g.got, out, cap); }, true);
                if (t < 0) break;
                RlBlocks(g.r);
                g.was = g.r; rl::RunGear(g.r, t < rl::GearRows(g.r) - 1, o, t == 1);
                g.kitStep = 0; RlSet(kRlSwap);
                if (RlKitTick(&o, false)) RlToDoors();
                break;
            }
            case kRlSwap: if (!RcCanPress()) PkHide();  // the picture stays up for the doors
                if (RlKitTick(nullptr, false)) RlToDoors();
                break;
            default: break;
        }
        if (RlRuns(g.state)) { RlCards(); RlListTick(now); RlAheadTick(now); }
    }
    static uint64_t ruleAt; static bool ruled;  // a run has the game's own boss rules, not the player's Fight options (its save hold decides what drops)
    const bool rules = g.state != kRlOff;
    if ((rules != ruled || (rules && now - ruleAt >= 500)) && N3_SVC_HAS(g_bosses, N3BossesApi, rules_fix)) { g_bosses->rules_fix(RL_OWNER, rules); ruled = rules; ruleAt = now; }
    if (g.state == kRlLeaving) RlLeavingTick(now, w.loading != 0);
    { const bool here = w.player && !w.loading, run = (RlRuns(g.state) || g.state == kRlRest) && here; InterlockedExchange(&g_rlCalm, run && !(g.state == kRlFight && g.fighting)); InterlockedExchange(&g_rlRunGate, run); InterlockedExchange(&g_rlLootLevel, run && RlRuns(g.state) && g.cls != rl::kMine && g.r.phase != rl::kPhNone && g.f.n > 0 ? g.f.room.hard.level : 0); InterlockedExchange(&g_rlPurseWant, run && g.state >= kRlDoors && g.state <= kRlShop && g.state != kRlFight); InterlockedExchange(&g_rlTickGate, run || ((g_rlOwnAt == 1 || g_rlKiOurs) && here)); }
    RunCardsTick(now);
    RlPublish(w);
}
