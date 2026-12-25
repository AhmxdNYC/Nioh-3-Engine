// rl_driver_test.cpp - Roguelike: whole runs through the real run loop (rl_driver.h), the real cards (common/run_cards_game.h) and the real rules (rl_fx.h) in the
// stand-in game of rl_world.h: start, weapons, doors, rooms, bosses, gear, death, the title. Then everything that can go wrong, at every moment of a run.
//   rl_driver_test.exe [log | short]     "log" prints what the driver said during the first run; "short" leaves out the runs that are ended at every moment
#include <algorithm>
#include <set>
#include "rl_world.h"

namespace roguelike {
#define RUN_CARDS_OWNER "Roguelike"
#define RUN_CARDS_TITLE "Roguelike"
#define RUN_CARDS_LAYER N3OV_LAYER_ROGUE
#include "../../common/run_cards_build.h"
#include "../../common/run_cards_game.h"
#include "../rl_driver.h"
bool g_mindOn = false; uint64_t g_mindAt = 0; N3RunMind g_mindIs{};
int MdWant(const char* owner, const N3RunMind* m) { CHECK(!strcmp(owner, "Roguelike")); g_mindOn = m != nullptr; if (m) { g_mindIs = *m; g_mindAt = g_now; } return 1; }
int MdState() { return N3RM_READY; }
const N3RunMindApi g_mindT = {{sizeof(N3RunMindApi), N3_RUNMIND_VERSION}, MdWant, nullptr, nullptr, MdState};
const char* g_other = nullptr;  // the boss run (rl_boss.h) is not in this test: only what it answers
const char* RlOtherRun() { return g_other; }
void RlPortsFind(RlPorts* p) {
    p->hold = RlHold{}; p->kit = RlKit{};
    if (!k.noHold) { p->hold.begin = HdBegin; p->hold.begin_as = k.noOwn ? nullptr : HdBeginAs; p->hold.state = HdState; p->hold.ready = HdReady; p->hold.end = HdEnd; p->hold.refusal = HdRefusal; }
    if (!k.noKit) { p->kit.find = KtFind; p->kit.offers = KtOffers; p->kit.clear = KtClear; p->kit.act = KtDo; p->kit.own = KtOwn; p->kit.combos = KtCombos; }
}
bool RlArena(int i, N3ScrollArenaReq* q, char* name, int cap) { snprintf(name, (size_t)cap, "Arena"); memset(q, 0, sizeof *q); q->size = sizeof *q; q->mission = 100u + (uint32_t)i; q->record = i; CHECK(i >= 0 && i < 20); return true; }
uint32_t RlMaps() { return rl::kMapsAll; }
uint32_t RlOwns() { return 3; }
bool RlPlace(const char* id, float* pos, int* world) {
    if (k.noPlace) return false;
    for (int i = 0; i < rl::kArenas; ++i) if (!strcmp(rl::ArenaAt(i).id, id)) { pos[0] = 5000.f * (float)(i + 1); pos[1] = 1000.f; pos[2] = 3000.f; pos[3] = 0; *world = rl::MapAt(rl::ArenaAt(i).map).world; return true; }
    CHECK(false); return false;
}

#include "../rl_config.h"
bool g_mindCombo = true; bool RlMindIsOn(uint64_t) { return g_mindCombo; }
#include "../rl_mind.h"
#include "../rl_records.h"
#include "../rl_hud.h"
#include "../rl_page.h"

struct Bot { bool pad = true; int door = 0; bool gear = true, choose = true, mids = false; } bot;  // mids: he takes the door of the smaller boss, else he never does
int BotDoor() { for (int i = 0; i < 3; ++i) if (g_rl.r.door[i].room.mid) return bot.mids ? i : bot.door % 3 == i ? (i + 1) % 3 : bot.door; return bot.door; }
uint16_t g_padNow = 0;  // a button the test holds
uint64_t g_cleared = 0, g_worst = 0; int g_seenRoom = -1;
void Step(int n = 1) {  // one pass of the worker and two frames of the game
    for (int i = 0; i < n; ++i) {
        const int was = g_rl.state; const int room = g_rl.r.room;
        g_onGame = true; if (!g_paused && !k.jobNever) { Frame(16); Frame(16); } else g_now += 32; g_onGame = false; g_now += 1;
        WorldStep(33);
        g_pad = g_padNow;
        static uint64_t open; if (!g_rl.choice) open = g_now;
        if (g_rl.choice && bot.choose && g_now - open > 200) {  // the pad: down to the place, then A
            const int want = g_rl.state == kRlDoors ? BotDoor() : g_rl.state == kRlGear ? bot.gear ? g_rl.choice == 3 && bot.door == 1 : g_rl.choice - 1 : bot.door % 3;
            if (bot.pad) g_pad = g_now / 33 % 4 ? 0 : g_pkPad.sel == want ? 0x1000 : 2; else RlAskTake(want);
        }
        RlTick(g_now); RlMindTick(g_now); RlRecTick(); RlHudTick(g_now);
        CHECK(!(g_pkUp && g_shown.up));  // one picture at a time in the layer
        if (g_trace.size() > 4000000) g_trace.clear();
        // what must always be true
        const bool in = RlRuns(g_rl.state);
        if (in && g_rl.state > kRlKit && g_rl.state != kRlSwap && g_rl.state != kRlReward) {
            for (int s = 0; s < 4; ++s) CHECK(g_bag.weapon[s].gameId == rl::Arm(g_rl.r, s).gameId && g_bag.weapon[s].level == rl::Arm(g_rl.r, s).level);
            for (int s = 0; s < rl::kStats; ++s) CHECK(g_bag.stat[s] == g_rl.r.stat[s]);
            for (int d = 0; d < rl::kDefs; ++d) if (rl::DefAt(d).kind != rl::kItCard && rl::DefAt(d).kind != rl::kItTrait && rl::Active(g_rl.r, d)) CHECK(std::find(g_bag.has.begin(), g_bag.has.end(), d) != g_bag.has.end());
        }
        if (g_rl.state == kRlFight && g_listOn && g_now - g_listAt < 100) CHECK(g_list.level == g_rl.r.now.hard.level);
        if (in && g_rl.r.phase != rl::kPhNone && g_rl.state > kRlKit) CHECK(g_listOn && g_now - g_listAt < 1200);  // the lease never runs out
        CHECK((g_rl.state != kRlOff && g_rl.state != kRlLeaving && g_mindCombo) == g_mindOn && (!g_mindOn || g_now - g_mindAt < 1200));  // the enemies' minds: from the start of the run to its end
        if (g_mindCombo && g_rl.state == kRlFight) CHECK(g_mindIs.attackers == rl::MindOf(g_rl.tier, rl::LoopOf(g_rl.r), 0).attackers && g_mindIs.on == 1);
        if (was != kRlFight && in) CHECK(!Living());  // between the rooms nobody stands there
        if (was == kRlFight && g_rl.state == kRlReward) g_cleared = g_now;
        if (g_cleared && g_rl.r.room > room) g_seenRoom = room;
        if (g_cleared && g_lastAsk > g_cleared) { if (g_lastAsk - g_cleared > g_worst) g_worst = g_lastAsk - g_cleared; g_cleared = 0; }
    }
}
template <class F> bool Until(F f, int most = 20000) { for (int i = 0; i < most; ++i) { if (f()) return true; Step(); } return f(); }
void Fresh(const char* what) {
    g_mind = &g_mindT; g_what = what; k = Knobs{}; bot = Bot{}; g_live = 1; g_canPress = 1; g_online = 0; g_paused = false; g_modOn = true; g_deathCounter = true; g_pad = 0;
    g_help = 0; RlCardClose(); g_card.open = false;
    if (g_rl.state != kRlOff) { RlAskLeave(); Until([] { return g_rl.state == kRlOff; }); }
    CHECK(g_rl.state == kRlOff && g_hold == 0);
    for (Foe& f : g_foes) f.used = false;
    g_hold = 0; g_loading = false; WorldReset(); MoveReset(); Step(3);
    g_begun = g_ended = g_touched = g_fills = g_asked = g_bossAsked = g_hpSets = 0; g_bossChrs.clear(); g_cleared = g_worst = 0; g_bag = Bag{};
}
void Go(int code = 4711, int cls = rl::kWarrior, int sam = 0, int nin = 0, int tier = 0) { RlAskStart(code, cls, sam, nin, tier); Step(); }
void Pad(uint16_t b) { g_padNow = b; Step(1); g_padNow = 0; }
void PageData() {

    g_rlp = RlPageData{RlLook, RlLookBuild, RlRecCopy, RlCfgGet, RlCfgSet, [](const RlCfg& c) { RlAskStart(c.code, RlCfgCls(c), -1, -1, c.tier); }, [](bool on, const RlCfg& c) { RlAskAgain(on, c.code, RlCfgCls(c), -1, -1, c.tier); }, RlAskTake, RlAskLeave, RunCardsNewCode};
    n3pk_init(&g_rlPageKit, &kRlPageDef);
}
bool Said(const char* what) { return g_trace.find(what) != std::string::npos; }
bool HereAny() { return Living() > 0; }
bool Over() { return g_rl.state == kRlOff; }
void Clean() {  // the run is over and the game is the game's own again
    CHECK(Until([] { return Over(); }, 3000)); Step(5);
    CHECK(!Living() && !g_listOn && !g_modsOn && (!g_pkUp || g_card.open) && !g_refs && g_hold != 3 && g_hold != 4 && !g_pkGate && !g_rlTickGate && !g_pkTickGate);
    const int touched = g_touched; Step(200); CHECK(g_touched == touched);
    Foe* f = NewFoe(false, 1, &PosOf(g_me, 0)); f->state = N3_BS_ALIVE; CHECK(Strike(f, true, 1000) == 1000 && Strike(f, false, 100) == 100); f->used = false; Hp() = 10000;
}
bool ToRoom(int room, int state = kRlFight) { return Until([&] { return g_rl.r.room == room && g_rl.state == state && (state != kRlFight || g_rl.fighting); }, 60000); }

void WholeRuns(bool print) {
    for (int cls = 0; cls < rl::kClasses; ++cls) {
        Fresh("a whole run"); bot.pad = cls != 1; k.foesHarmless = false; k.power = 1200;
        if (print && !cls) g_trace.clear();
        Go(1000 + cls, cls, cls == 2 ? -1 : 0, cls == 2 ? -1 : 1, cls);  // the mage picks his weapons in the arena
        CHECK(g_rl.state == kRlAsk || g_rl.state == kRlHold);
        CHECK(ToRoom(0)); CHECK(g_begun == 1 && g_fills >= 1 && g_bag.elixirs == 3 && g_rl.pick[0] >= 0 && g_rl.pick[1] >= 0);
        for (int room = 0; room < 23; ++room) {
            CHECK(ToRoom(room));
            CHECK(g_pk.foe == (g_rl.r.now.type == rl::kBoss ? n3run::kFoeBoss : n3run::kFoeGroup));
            bot.door = room % 3; bot.gear = room % 2 == 0; Hp() = 10000;
            bool rushed = false, half = false;
            CHECK(Until([&] { rushed |= g_modsOn; for (const Foe& f : g_foes) half |= f.used && f.state == N3_BS_ALIVE; if (Hp() < 6000) Hp() = 10000; return g_rl.state != kRlFight; }));
            CHECK(rushed == (g_rl.r.now.type == rl::kBoss) && half && g_asked && !g_modsOn);
            for (int i = rl::kArtDefs; i < rl::kDefs; ++i) if (rl::DefAt(i).kind == rl::kItCard) CHECK(g_pk.taken[n3run::PickIndex(rl::DefAt(i).key)] == g_rl.r.rank[i]);
        }
        CHECK(ToRoom(23)); const RlView v = RlLook(); CHECK(v.room == 23 && v.bosses == 4 && v.loop >= 3 && v.state == kRlFight && v.title[0]);
        CHECK(g_worst > 0 && g_worst < 10000);  // under 10 s from a cleared room to the next enemies
        Kill(); Step(3); CHECK(g_rl.state == kRlLeaving); Clean();
        const RlEndInfo e = RlLook().end; CHECK(e.have && e.died && e.rooms == 23 && e.bosses == 4 && e.ms > 60000 && e.code == 1000 + cls && e.cls == cls && !strcmp(e.why, "you died"));
        CHECK(g_ended == 1);
        if (print && !cls) { std::printf("%s", g_trace.c_str()); }
    }
    Fresh("a long run"); k.power = 100000; bot.pad = false; Go(77, rl::kShinobi, 1, 1, 3);
    CHECK(Until([&] { bot.door = g_rl.r.room % 3; return g_rl.r.room >= 150; }, 400000));
    CHECK(g_rl.r.now.hard.level == rl::kLevelCap && g_rl.r.bosses == rl::PlaceOf(g_rl.r.room).loop && g_list.dmgPct > 300 && g_rl.r.weapon[0].level <= 200 && g_worst < 10000);
    RlAskLeave(); Clean(); CHECK(!RlLook().end.died && RlLook().end.rooms >= 150);
}
// The run goes until step n, then something happens; whatever it is, the run must end in the title and leave nothing behind.
template <class F> void AtEveryMoment(const char* what, F happen, int most, bool ends = true) {
    int states = 0;
    for (int at = 0; at < most; at += at < 90 ? 4 : at < 170 ? 1 : at < 900 ? 11 : 61) {
        Fresh(what); k.power = 2500; bot.pad = false; bot.door = at % 3; Go(at + 1, at % 3, at % 5 ? 0 : -1, 0);
        Step(at); states |= 1 << g_rl.state;
        happen(); Step(2);
        if (ends) { if (g_rl.state != kRlOff) CHECK(g_rl.state == kRlLeaving); Clean(); }
        else { CHECK(Until([] { return g_rl.r.room >= 2; })); }
    }
    CHECK((states >> kRlHold & 1) && (states >> kRlPick & 1) && (states >> kRlKit & 1) && (states >> kRlDoors & 1) && (states >> kRlFight & 1) && (states >> kRlGear & 1));
}
Foe* Alive() { for (Foe& x : g_foes) if (x.used && x.state == N3_BS_ALIVE) return &x; return nullptr; }
void MyBuild() {  // the player's own character: the same loop, nothing put on, taken off or found
    for (int code = 1; code <= 3; ++code) {
        Fresh("my build"); k.power = 3000; bot.pad = code != 2; k.foesHarmless = false; const int reads = g_ownReads; Go(500 + code, rl::kMine, -1, -1, code - 1);
        CHECK(ToRoom(0)); CHECK(g_mine && g_ownReads == reads + 1 && g_fills >= 1 && g_rl.r.first == 140 && g_list.level >= 140 && g_rl.r.own.weapons == (1u << 1 | 1u << 9) && RlLook().cls == rl::kMine && Said("start: code M00"));
        for (int room = 0; room < 14; ++room) {
            CHECK(ToRoom(room)); bot.door = (room + code) % 3; Hp() = 10000; bool gear = false;
            CHECK(Until([&] { gear |= g_rl.state == kRlGear || g_rl.state == kRlPick || g_rl.state == kRlSwap; if (Hp() < 6000) Hp() = 10000; return g_rl.r.room > room; })); CHECK(!gear);
        }
        CHECK(!g_rl.r.weapon[0].kind && g_bag.has.empty()); Kill(); Clean(); CHECK(RlLook().end.cls == rl::kMine && RlLook().end.died && RlLook().end.rooms >= 14);
        CHECK(g_rec.r[rl::RecordAt(rl::kMine, code - 1, false, false)].runs == 1);
    }
    Fresh("a class run after my build"); Go(9, rl::kMage); CHECK(ToRoom(0)); CHECK(!g_mine && g_bag.weapon[0].gameId); RlAskLeave(); Clean();
    Fresh("my build with an older Trips tool"); k.noOwn = true; Go(9, rl::kMine); Step(50); CHECK(Over() && !g_begun && strstr(g_rlMsg, "newer Trips")); k.noOwn = false;
    Fresh("my build cannot be read"); k.ownFails = true; Go(9, rl::kMine); CHECK(Until([] { return g_rl.state == kRlLeaving; }, 1500)); CHECK(!g_asked && strstr(g_rlMsg, "could not be read")); Clean();
    Fresh("the wrong kind of hold"); Go(9, rl::kMine); CHECK(Until([] { return g_hold == 2; }, 500)); g_mine = false; Step(300); CHECK(!g_touched && !g_fills && g_rl.state == kRlHold); g_mine = true; CHECK(ToRoom(0)); g_mine = false; const int t = g_touched; Step(150); CHECK(g_touched == t && g_rl.state == kRlLeaving); Clean();
    { Fresh("his build for the boss run"); n3run::PickOwn o; CHECK(!RlOwnGet(&o) && RlOwnAsk()); const int touched = g_touched; g_mine = false; CHECK(Until([&] { return RlOwnGet(&o); }, 20)); CHECK(o.known && o.weapons == (1u << 1 | 1u << 9) && o.cores == 4 && g_touched == touched && !RlOwnGet(&o)); Step(2); CHECK(!g_rlTickGate);
      k.ownFails = true; CHECK(RlOwnAsk()); CHECK(Until([&] { return RlOwnGet(&o); }, 20)); CHECK(!o.known); }
}
void Deaths() {  // a deadly hit never kills: the game's own death does not begin
    for (int cls : {(int)rl::kWarrior, (int)rl::kMine}) for (int way = 0; way < 3; ++way) {
        Fresh("a deadly hit is caught"); Go(30 + way, cls); k.playerIdle = true; CHECK(ToRoom(0)); Step(3); CHECK(g_hitMost == rl::TierAt(rl::kHitMost, 0)); g_hitMost = 0; const uint32_t deaths = g_deaths; const int fills = g_fills; Foe* f = Alive(); CHECK(f); if (!f) return;
        if (way == 1) Hp() = 1;
        CHECK(Strike(f, false, 90000) == (way == 1 ? 0 : 9999) && Hp() == 1 && g_deaths == deaths); for (int i = 0; i < 5; ++i) CHECK(Strike(f, false, 90000) == 0);
        Step(4); CHECK(g_rl.state == kRlLeaving && g_deaths == deaths && g_fills == fills + 1 && Hp() == 10000 && g_ended == 1); CHECK(Strike(f, false, 90000) == 0);
        const RlEndInfo e = RlLook().end; CHECK(e.died && !strcmp(e.why, "you died")); Clean(); CHECK(g_deaths == deaths);
    }
    { Fresh("no one-hit death by a normal enemy"); Go(30); k.playerIdle = true; CHECK(ToRoom(0)); Step(3); Foe* f = Alive(); CHECK(f); const int most = rl::TierAt(rl::kHitMost, 0) * 100; if (f && most) { CHECK(Strike(f, false, 90000) == most && Hp() == 10000 - most && RlRuns(g_rl.state) && g_hitN == 1 && g_hitTop == most / 10); Strike(f, false, 90000); Step(4); CHECK(g_rl.state == kRlLeaving && RlLook().end.died); } Clean(); }
    Fresh("poison"); Go(31); k.playerIdle = true; CHECK(ToRoom(0)); Step(10); const uint32_t deaths = g_deaths; Hp() = 1050; Step(8);
    for (int i = 0; i < 12 && RlRuns(g_rl.state); ++i) { if (Hp() > 200) Hp() -= 200; else Kill(); Step(8); } CHECK(g_rl.state == kRlLeaving && RlLook().end.died && g_deaths == deaths && Hp() == 10000); Clean();
    Fresh("low health is no death"); Go(32); k.playerIdle = true; CHECK(ToRoom(0)); Foe* f = Alive(); Hp() = 5000; Step(3); if (f) { Strike(f, false, 4800); Step(60); Strike(f, false, 150); } CHECK(Hp() == 50); Step(80); CHECK(g_rl.state == kRlFight && Hp() == 50); Hp() = 10000;
    Fresh("a hit that cannot be caught"); g_caps &= ~(uint32_t)N3CB_CAP_HP; Go(33); Step(100); CHECK(Over() && !g_begun && strstr(g_rlMsg, "deadly hit")); g_caps |= N3CB_CAP_HP;
}
void EveryMoment() {
    AtEveryMoment("left at any moment", [] { RlAskLeave(); }, 2400);
    AtEveryMoment("dies at any moment", [] { if (!RlRuns(g_rl.state)) { RlAskLeave(); return; } Kill(); }, 2400);
    AtEveryMoment("switched off at any moment", [] { g_modOn = false; }, 2000);
    AtEveryMoment("online at any moment", [] { if (!RlRuns(g_rl.state)) { RlAskLeave(); return; } g_online = 1; }, 2000);
    AtEveryMoment("another load at any moment", [] { if (!RlRuns(g_rl.state) || g_rl.state == kRlMove) { RlAskLeave(); return; } g_loading = true; Step(2); g_loading = false; }, 2000);
    AtEveryMoment("the hold breaks at any moment", [] { if (!RlRuns(g_rl.state)) { RlAskLeave(); return; } g_hold = 4; g_holdAt = g_now; }, 2000);
    AtEveryMoment("paused at any moment", [] { g_paused = true; bot.choose = false; const uint64_t ms = g_rl.runMs; Step(300); CHECK(!RlRuns(g_rl.state) || g_rl.runMs - ms < 40); bot.choose = true; g_paused = false; }, 1500, false);
}
bool MayStartFar(const float* pos) {
    if (rl::ArenaAt(g_rl.acts.here).fit & rl::kFitWide) return true;
    for (int i = 0; i < g_rl.f.n; ++i) { const rl::FoeNow& e = g_rl.f.foe[i]; if (e.here && fabsf(e.spot.x - pos[0]) < 1.f && fabsf(e.spot.z - pos[2]) < 1.f) return true; }
    return false;
}
// The wave fights in whole runs: kinds held loaded ahead and given back, enemies that start farther away, and a game that lacks something
void WaveFights() {
    const auto run = [](const char* what, int code, int rooms) {
        Fresh(what); k.power = 6000; g_farAsks = g_missAsks = g_loads = g_held = 0;
        return [=] { Go(code, code % 3); int fights = 0; for (int room = 0; room < rooms; ++room) { CHECK(ToRoom(room)); fights += g_rl.r.now.fight >= 0; CHECK(g_held <= 8 && (g_held > 0 || g_rl.r.now.type == rl::kBoss)); bot.door = (room + code) % 3; CHECK(Until([&] { return g_rl.r.room > room; })); } return fights; };
    };
    int fights = 0;
    for (int code = 41; code < 47; ++code) { fights += run("the wave fights", code, 20)(); CHECK(g_loads > 20 && g_rl.r.can.rises && g_rl.r.can.dlc); RlAskLeave(); Clean(); CHECK(!g_held); }
    CHECK(fights > 20);
    g_rlDlc = -1; g_rlDlcAt = 0;
    { auto go = run("no expansion, an older Combat tool, enemies that cannot be told", 42, 20); k.noDlc = k.noKnows = k.oldCombat = true; const uint32_t caps = g_summonT.caps; g_summonT.caps &= ~N3_SUMMON_CAP_KNOWS;
      CHECK(go() > 2 && !g_farAsks && !g_rl.r.can.rises && !g_rl.r.can.dlc); RlAskLeave(); Clean(); g_summonT.caps = caps; }
    g_rlDlc = -1; g_rlDlcAt = 0;
    { auto go = run("one kind is not there", 43, 12); k.missing = rl::FoeAt(0).chr; (void)go(); CHECK(g_missAsks >= 1 && g_missAsks <= 6 && g_rlMissN == 1); RlAskLeave(); Clean(); g_rlMissN = 0; }
    { auto go = run("an older Bosses tool", 44, 12); const auto was = g_summonT.enemy_preload; g_rlDlc = -1; g_summonT.enemy_preload = nullptr; const uint32_t size = g_summonT.hdr.size; g_summonT.hdr.size = (uint32_t)offsetof(N3SummonApi, enemy_preload);
      Go(44, 2); CHECK(ToRoom(8)); CHECK(!g_loads && !g_rl.r.can.dlc); (void)go; RlAskLeave(); Clean(); g_summonT.enemy_preload = was; g_summonT.hdr.size = size; g_rlDlc = -1; g_rlDlcAt = 0; }
}
void Refusals() {
    Fresh("a boss run is on"); g_other = "a boss run is on"; Go(); Step(100); CHECK(Over() && !g_begun && !g_touched && strstr(g_rlMsg, "a boss run is on")); g_other = nullptr;
    Fresh("no hold"); k.noHold = true; Go(); Step(100); CHECK(Over() && !g_begun && !g_touched && strstr(g_rlMsg, "saves cannot be protected"));
    Fresh("no kit"); k.noKit = true; Go(); Step(100); CHECK(Over() && !g_begun && !g_touched);
    Fresh("no levels"); k.noLevels = true; Go(); Step(400); CHECK(Over() && !g_begun && !g_touched && !g_refs);
    Fresh("online"); g_online = 1; Go(); Step(100); CHECK(Over() && !g_begun); g_online = 0;
    Fresh("the combo with Enemy AI off, on again in the middle"); g_mindCombo = false; Go(); Step(200); CHECK(!g_mindOn); g_mindCombo = true; Step(5); CHECK(g_mindOn); g_mindCombo = false; Step(5); CHECK(!g_mindOn); g_mindCombo = true;
    Fresh("switched off"); g_modOn = false; Go(); Step(100); g_modOn = true; Step(100); CHECK(Over() && !g_begun);
    Fresh("refused"); k.refuse = true; Go(); Step(100); CHECK(Over() && !g_begun && !g_touched && !g_ended && strstr(g_rlMsg, "a match is on") && !g_refs);
    Fresh("broken on the way"); k.breakIn = true; Go(); Step(400); CHECK(Over() && !g_touched && strstr(g_rlMsg, "start it again")); g_hold = 0; g_loading = false;
    Fresh("never ready"); k.notReady = true; Go(); Step(6000); CHECK(!g_touched && g_rl.state == kRlHold); Step(3000); CHECK(!g_touched); Clean();
    Fresh("not ready any more"); Go(); CHECK(ToRoom(0)); const int t = g_touched; k.notReady = true; Step(150); CHECK(g_touched == t && g_rl.state == kRlLeaving); Clean();
    Fresh("cannot be cleared"); k.clearFails = true; Go(); CHECK(Until([] { return g_rl.state == kRlLeaving; }, 1000)); CHECK(!g_asked && !g_touched); Clean();
    Fresh("the way out is refused at first"); k.endRefused = 5; Go(); CHECK(ToRoom(0)); RlAskLeave(); Step(2); CHECK(g_rl.state == kRlLeaving && !g_ended); Clean(); CHECK(g_ended == 1);
    Fresh("one frame without health is no death"); g_deathCounter = false; Go(); CHECK(ToRoom(0)); const uint64_t hp = Hp(); Hp() = 0; Step(3); Hp() = hp; Step(30); CHECK(g_rl.state == kRlFight || g_rl.state == kRlGear);
    Kill(); Step(30); CHECK(g_rl.state == kRlLeaving); Clean();
}
void KitFails() {
    Fresh("no start weapon"); k.kitFails = rl::WeaponAt(rl::kAxe, 0).name; Go(); CHECK(Until([] { return g_rl.state == kRlLeaving; }, 1000)); CHECK(!g_asked); Clean();
    Fresh("a start art fails"); k.kitFails = rl::ArtAt(rl::kAxe, 0).name; Go(); CHECK(ToRoom(0)); CHECK(!g_rl.r.rank[rl::kAxe * rl::kArtsEach] && g_rl.r.blocked[rl::kAxe * rl::kArtsEach] && g_rl.r.stat[rl::kConstitution] + g_rl.r.stat[rl::kStrength] == 40);
    // every reward fails once in a while: the record and the bag stay the same (Step looks at each pass)
    for (int code = 1; code <= 40; ++code) {
        Fresh("found gear fails"); Go(code, code % 3); k.power = 5000; bot.pad = false; CHECK(ToRoom(0));
        for (int room = 0; room < 8; ++room) {
            CHECK(ToRoom(room)); CHECK(Until([] { return g_rl.state == kRlGear; }));
            static std::string name; name = g_rl.r.drop.name; k.kitFails = room % 2 ? name : std::string(); Step(2);
            CHECK(Until([] { return g_rl.state == kRlDoors; })); k.kitFails.clear();
            const rl::Offer& o = g_rl.r.door[bot.door].reward[0]; k.kitFails = room % 3 == 2 && o.item.kind != rl::kItCard ? o.item.name : ""; k.kitFailsOnce = 1;
        }
        CHECK(RlRuns(g_rl.state));
    }
}
void Bosses() {
    const auto boss = [](uint32_t chr) -> Foe* { for (Foe& f : g_foes) if (f.used && f.boss && f.chr == chr && f.state == N3_BS_ALIVE) return &f; return nullptr; };
    for (int code : {61, 62, 63}) {  // the smaller boss behind one door, in every act; then the boss of the act
        Fresh("a smaller boss"); k.power = 5000; bot.pad = false; bot.mids = true; Go(code);
        for (int act = 0; act < 3; ++act) {
            const int room = rl::LoopStart(act) + rl::MidStep(code, act); CHECK(ToRoom(room));
            CHECK(g_rl.r.now.mid && g_rl.r.now.type == rl::kBoss && g_rl.r.door[g_rl.r.taken].nRewards == 2 && !strncmp(RlLook().title, "Small boss: ", 12) && boss(g_rl.r.now.bossChr) && (rl::ArenaAt(g_rl.acts.here).fit & rl::kFitBoss));
            const int had = g_rl.r.bosses; CHECK(ToRoom(room + 1)); CHECK(g_rl.r.bosses == had + 1);
            CHECK(ToRoom(rl::LoopStart(act + 1))); CHECK(g_rl.r.bosses == 2 * (act + 1));
        }
        RlAskLeave(); Clean();
    }
    for (int tier : {0, 1, 3}) {  // he starts at a distance, holds back for a moment, and takes only so much of the player's health at once
        Fresh("the first seconds of a boss"); k.power = 0; k.foesHarmless = true; bot.pad = false; Go(5, rl::kWarrior, 0, 0, tier); k.power = 5000; CHECK(ToRoom(3)); CHECK(Until([] { return g_rl.r.room == 4 && g_rl.state != kRlFight; })); k.power = 0;
        CHECK(ToRoom(4)); Foe* const b = boss(g_rl.r.now.bossChr); CHECK(b != nullptr); if (!b) continue;
        const bool wide = (rl::ArenaAt(g_rl.acts.here).fit & rl::kFitWide) != 0; CHECK(wide ? g_bossFar >= 800 && g_bossFar <= 1200 : g_bossFar >= 400 && g_bossFar <= 600);
        Hp() = 10000; Step(4); CHECK(g_modsOn && g_mods.basePct == rl::kBossCalmSpeed); CHECK(Strike(b, false, 20000) == 0 && Hp() == 10000);
        Step(70); CHECK(g_mods.basePct > rl::kBossCalmSpeed); CHECK(!g_rl.rhythm && !g_mods.chancePct && g_mods.dmgPct == rl::DamageOf(g_rl.r.now.hard, tier) && g_mods.basePct == rl::SpeedOf(g_rl.r.now.hard, tier));
        { RlCfg c = RlCfgGet(); c.rhythm = 1; RlCfgSet(c); Step(70); CHECK(!g_rl.rhythm && !g_mods.chancePct); }  // the next run's
        const int most = rl::BossMost(tier) * 100;
        if (tier < 3) { CHECK(Strike(b, false, 20000) == most); CHECK(Strike(b, false, 3000) == 0); Step(40); CHECK(Strike(b, false, 1000) == 1000); CHECK(!g_dieGot); }
        else CHECK(Strike(b, false, 6000) == 6000);
        Hp() = 10000; Step(4); const int take = rl::TakeOf(g_rl.r.now, b->chr); CHECK(RlBossTake((uint64_t)b->st + 0x38) == take && RlBossTake((uint64_t)g_st + 0x38) == 100);
        CHECK(Strike(b, true, 1000) > 0);
        k.power = 5000; CHECK(ToRoom(5)); RlAskLeave(); Clean();
        Fresh("a boss in the rhythm"); { RlCfg c = RlCfgGet(); c.rhythm = 1; RlCfgSet(c); } Go(5, rl::kWarrior, 0, 0, tier); CHECK(ToRoom(4) && g_rl.rhythm && RlLook().rhythm); k.power = 0; Hp() = 10000; Step(80);
        CHECK(g_modsOn && (g_mods.chancePct > 0) == rhythm::Has(true, tier) && g_mods.dmgPct == rl::DamageOf(g_rl.r.now.hard, tier)); k.power = 5000; CHECK(ToRoom(5)); RlAskLeave(); Clean();
        CHECK(g_rec.r[rl::RecordAt(rl::kWarrior, tier, false, true)].runs == 1 && std::string(RlEndView().score).find(rhythm::kShort) == (tier ? std::string(RlEndView().score).size() - strlen(rhythm::kShort) : std::string::npos));
        { RlCfg c = RlCfgGet(); c.rhythm = 0; RlCfgSet(c); }
    }
    int code = 1; while (rl::BossOf(code, 2).mate < 0) ++code;  // two at once: both have to fall, and the bar goes to the one who is left
    Fresh("two bosses"); k.power = 5000; bot.pad = false; Go(code); const int end = rl::LoopStart(3) - 1; CHECK(ToRoom(end - 1)); CHECK(Until([&] { return g_rl.r.room == end && g_rl.state != kRlFight; })); k.power = 0; g_barShown = g_noBar = 0; CHECK(ToRoom(end));
    Step(80); Foe *const a = boss(g_rl.r.now.bossChr), *const b = boss(g_rl.r.now.mateChr); CHECK(a && b && g_noBar == 1 && !g_barShown && !strncmp(RlLook().title, "Bosses: ", 8) && RlLook().left == 2);
    if (a && b) { a->state = N3_BS_DEAD; a->died = g_now; At<uint64_t>(a->st, 0x58) = 0; Step(60); CHECK(g_rl.state == kRlFight && g_rl.r.room == end && g_barShown == b->id); }
    k.power = 5000; CHECK(ToRoom(end + 1)); CHECK(g_rl.r.bosses == 3); RlAskLeave(); Clean();
    // the second one never comes: the first one alone is the fight
    Fresh("only one of two bosses"); k.power = 5000; bot.pad = false; Go(code); CHECK(ToRoom(end - 1)); k.missBoss = rl::BossAt(rl::BossOf(code, 2).mate).chr; CHECK(ToRoom(end + 1)); CHECK(g_rl.r.bosses == 3); RlAskLeave(); Clean();
}
void Enemies() {
    // the boss never stands there: twice asked for, then the others, then a strong enemy; the run goes on
    for (int way = 0; way < 2; ++way) {
        Fresh(way ? "a boss that is refused" : "a boss that never comes"); k.power = 5000; bot.pad = false; Go(5); CHECK(ToRoom(3)); (way ? k.bossRefused : k.bossNever) = true;
        CHECK(Until([] { return g_rl.r.room == 5; }, 30000)); CHECK(g_bossAsked == 6 && std::set<uint32_t>(g_bossChrs.begin(), g_bossChrs.end()).size() == 3 && g_rl.r.bosses == 1);
        CHECK(RlRuns(g_rl.state));
    }
    Fresh("a boss that fails once"); k.power = 5000; Go(5); CHECK(ToRoom(3)); k.bossFail = 1; CHECK(Until([] { return g_rl.r.room == 5; })); CHECK(g_bossAsked == 2 && g_bossChrs[0] == g_bossChrs[1]);
    Fresh("enemies that fail now and then"); k.power = 5000; Go(6); CHECK(ToRoom(0)); for (int i = 0; i < 6; ++i) { k.enemyFail = 1 + i % 3; const int r = g_rl.r.room; CHECK(Until([&] { return g_rl.r.room > r; })); }
    Fresh("nobody can come"); k.enemyFailAll = true; Go(7); CHECK(Until([] { return g_rl.state == kRlLeaving; }, 6000)); CHECK(strstr(g_rlMsg, "no enemies can appear")); Clean();
    Fresh("nobody is taken into the queue"); k.enemyRefused = true; Go(7); CHECK(Until([] { return g_rl.state == kRlLeaving; }, 6000)); Clean();
    // they stand 25 m away and idle: brought back near the player, a few times, then given up; the room can always be won
    Fresh("enemies that got stuck far away"); k.power = 700; k.foesFar = true; k.foesStill = true; Go(8); CHECK(Until([] { return g_asked >= 2; })); const int first = g_asked; k.foesFar = false;
    CHECK(Until([] { return Said("brought back"); }, 20000)); k.foesStill = false; CHECK(Until([] { return g_rl.r.room >= 1; }, 20000)); CHECK(g_asked > first && Said("brought back"));
    Fresh("enemies that always get stuck"); k.foesFar = k.foesStill = true; Go(8); CHECK(Until([] { return g_rl.r.room >= 1 || g_rl.state == kRlLeaving; }, 40000)); Clean();
    Fresh("enemies under the floor"); k.foesBelow = true; Go(9); CHECK(ToRoom(0)); Step(900); k.foesBelow = false; CHECK(Until([] { return g_rl.r.room >= 1; }, 20000));
    Fresh("enemies that vanish"); k.foesVanish = true; k.playerIdle = true; Go(9); CHECK(ToRoom(0)); Step(200); k.foesVanish = false; k.playerIdle = false; CHECK(Until([] { return g_rl.r.room >= 1; }, 20000));
    // one that was hurt comes back as hurt as it was
    Fresh("a hurt one comes back hurt"); k.playerIdle = true; Go(10); CHECK(ToRoom(0)); Step(40);
    { Foe* f = nullptr; for (Foe& x : g_foes) if (x.used && x.state == N3_BS_ALIVE) f = &x; CHECK(f); if (f) { At<uint64_t>(f->st, 0x58) = 450; Step(10); PosOf(f->mem, 0) += 2600.f; f->still = true; CHECK(Until([] { return g_hpSets > 0; }, 1500)); } }
    bool hurt = false; for (Foe& x : g_foes) hurt |= x.used && x.state == N3_BS_ALIVE && At<uint64_t>(x.st, 0x58) == 450; CHECK(hurt);
    // enemies that nobody can reach and that reach nobody: fetched twice, then the room goes on without them, one line in the log each time
    for (const int code : {11, 12, 40}) {
        Fresh("nobody can be reached"); k.playerIdle = k.playerWalks = true; Go(code); CHECK(ToRoom(0)); g_trace.clear(); const uint64_t t0 = g_now;
        CHECK(Until([] { return g_rl.r.room >= 1 || g_rl.state == kRlOff; }, 60000)); CHECK(g_rl.r.room == 1 && RlRuns(g_rl.state));
        const uint64_t ms = g_now - t0; CHECK(ms > 3 * (uint64_t)rl::kQuietMs && ms < 900000); CHECK(Said("is out of reach") && Said("fetched") && Said("counted as fallen"));
        k.playerIdle = k.playerWalks = false; CHECK(Until([] { return g_rl.r.room >= 2; }));
    }
    // a player who does nothing for ten minutes loses no room and no enemy
    Fresh("a player who waits"); k.playerIdle = true; Go(11); CHECK(ToRoom(0)); Step(18000); CHECK(g_rl.state == kRlFight && HereAny()); k.playerIdle = false; CHECK(Until([] { return g_rl.r.room >= 1; }));
}
void Seconds() {  // the second place: a run with every find; the moment both are full
    int full = 0, put = 0;
    for (int code = 1; code <= 6; ++code) {
        Fresh("two weapons a style"); k.power = 100000; bot.pad = code % 2 != 0; Go(code * 13, code % 3); bot.gear = true;
        for (int i = 0; i < 40; ++i) {
            const int room = g_rl.r.room; CHECK(Until([] { return g_rl.state == kRlGear; }, 20000)); bot.door = i % 3; const bool ask = g_rl.r.drop.kind == rl::kItWeapon && g_rl.r.drop.place < 0; const rl::Run r = g_rl.r;
            CHECK(g_rl.choice == (ask ? 3 : 2) && g_pkPad.sel == g_rl.choice - 1); put += rl::GearAsks(r) && !ask;
            if (ask && !full++) {  // nothing chosen: a hasty A leaves it; then the second one goes, by the row in the menu
                bot.choose = false; Step(20); CHECK(g_pkUp && g_pkView.places == 3 && !strcmp(g_pkView.head, "You already carry two") && !strncmp(g_pkView.list, "Found: ", 7) && !strcmp(g_pkView.face[2].name, "Leave it") && RlLook().choice == 3);
                RlAskTake(1); CHECK(Until([] { return g_rl.state == kRlDoors; }, 50)); const int s = rl::StyleOf(r.drop.weapon);
                CHECK(g_rl.r.weapon[s].gameId == r.weapon[s].gameId && g_rl.r.second[s].gameId == r.drop.gameId && g_bag.weapon[s + 2].gameId == r.drop.gameId); bot.choose = true;
            }
            CHECK(Until([&] { return g_rl.r.room > room; }, 20000));
        }
    }
    CHECK(full > 3 && put > 3); if (full <= 3 || put <= 3) printf("  both full %d, into the empty place %d\n", full, put);
}
void Choices() {
    Fresh("no overlay for ten minutes"); k.power = 5000; Go(12); CHECK(ToRoom(1)); CHECK(Until([] { return g_rl.state == kRlGear; })); bot.choose = false; g_live = 0; g_pad = 0x1000; Step(20000);
    CHECK(g_rl.state == kRlGear && RlLook().choice == 2 && RlLook().face[0].name[0] && RlLook().face[1].name[0]);
    const int level = g_rl.r.drop.level; const bool weapon = g_rl.r.drop.kind == rl::kItWeapon; const int at = weapon ? rl::StyleOf(g_rl.r.drop.weapon) : g_rl.r.drop.slot;
    RlAskTake(0); CHECK(Until([] { return g_rl.state == kRlDoors; }, 50)); CHECK((weapon ? g_bag.weapon[at].level : g_bag.armour[at].level) == level);
    Step(20000); const RlView v = RlLook(); CHECK(v.choice == 3 && v.more[2][0] && v.line[0]); RlAskTake(7); Step(5); CHECK(g_rl.state == kRlDoors); RlAskTake(2); Step(10); CHECK(g_rl.state == kRlFight && g_rl.r.taken == 2);
    g_live = 1; bot.choose = true;
    Fresh("keep is what a hasty A takes"); k.power = 5000; Go(12); CHECK(ToRoom(1)); CHECK(Until([] { return g_rl.state == kRlGear; })); CHECK(g_pkPad.sel == 1 && g_pkPad.n == 2);
    bot.gear = false; const int worn = g_bag.weapon[0].level; CHECK(Until([] { return g_rl.state == kRlDoors; })); CHECK(g_bag.weapon[0].level == worn);
    Fresh("a menu is open"); Go(12); CHECK(ToRoom(0)); k.power = 5000; CHECK(Until([] { return g_rl.state == kRlGear; })); bot.pad = false; bot.choose = false; g_canPress = 0; Step(50); CHECK(!g_pkUp && g_rl.state == kRlGear); g_canPress = 1; Step(3); CHECK(g_pkUp);
}
void Pictures() {
    // eight weapons twice, take or keep, then the doors: the picture never goes away between the last two, and every line fits its place
    const auto fits = [](const PkView& v) { for (int H : {720, 1080}) { int cut = -1; CHECK(PkPaint(nullptr, PkPx(kPkW, H), PkPx(kPkH, H), H, v, &cut)); CHECK(!cut); if (cut) for (int i = 0; i < v.places; ++i) std::printf("  %d cut at %d: %s | %s | %s | %s | %s\n", cut, H, v.face[i].name, v.face[i].text, v.face[i].foot, v.face[i].tag, v.face[i].right); } };
    for (int code = 1; code <= 12; ++code) {
        Fresh("the pictures"); g_show = 1 + code % 3; k.power = 5000; bot.choose = false; Go(code * 31, code % 3, -1, -1);
        for (int style = 0; style < 2; ++style) { CHECK(Until([&] { return g_rl.state == kRlPick && g_rl.pick[0] >= style - 1 && g_pkUp && g_pkView.places == 8 && !strcmp(g_pkView.head, style ? "Your Ninja weapon" : "Your Samurai weapon"); })); fits(g_pkView); RlAskTake(style ? 7 : code % 8); Step(2); }
        CHECK(Until([] { return g_rl.state == kRlDoors; })); CHECK(g_rl.r.weapon[0].weapon == rl::StartWeapon(code % 3, 0, code % 8) && g_rl.r.weapon[1].weapon == rl::StartWeapon(code % 3, 1, 7));
        for (int room = 0; room < 12; ++room) {
            CHECK(Until([] { return g_rl.state == kRlDoors && g_pkUp && g_pkView.places == 3; })); fits(g_pkView); RlAskTake(room % 3); CHECK(Until([] { return g_rl.state == kRlGear && g_pkUp && g_pkView.places == rl::GearRows(g_rl.r); }));
            fits(g_pkView); if (rl::GearAsks(g_rl.r)) CHECK(strstr(g_pkView.list, g_rl.r.drop.name) && Said("You got: ")); else CHECK(strstr(g_pkView.list, "You got: ") && !strcmp(g_pkView.face[0].name, g_rl.r.drop.name)); g_trace.clear();
            RlAskTake(room % 2); CHECK(Until([] { return g_rl.state == kRlDoors && g_pkView.places == 3; }, 30)); CHECK(!Said("hide") && g_pkUp);
        }
        RlAskTake(0); CHECK(Until([] { return g_rl.state == kRlFight; }, 30)); CHECK(!g_pkUp);
    }
    g_show = 1; Fresh("the buttons of the arts"); k.power = 5000; bot.choose = false; Go(31, 0, -1, -1); CHECK(Until([] { return g_rl.state == kRlPick && g_pkUp && g_pkView.face[0].keys[0]; }));
    { char was[96]; snprintf(was, sizeof was, "%s", g_pkView.face[0].keys); g_show = 3; Step(40); CHECK(g_pkView.face[0].keys[0] && strcmp(was, g_pkView.face[0].keys)); g_show = 0; Step(40); CHECK(!g_pkView.face[0].keys[0]); g_show = 1; Step(40); CHECK(!strcmp(was, g_pkView.face[0].keys)); }
    RlAskTake(0); Step(3); RlAskTake(0); bot.choose = true; g_trace.clear(); CHECK(ToRoom(0));
    for (int s = 0; s < 2; ++s) { const int d = g_rl.r.weapon[s].weapon * rl::kArtsEach; if (g_rl.r.rank[d]) { char l[160]; snprintf(l, sizeof l, "%s: %s", rl::DefAt(d).name, g_rl.combos.t[d]); CHECK(Said(l)); } else CHECK(false); }
    { const int d = g_rl.r.weapon[0].weapon * rl::kArtsEach; g_trace.clear(); CHECK(ToRoom(1)); char l[160]; snprintf(l, sizeof l, "%s: %s", rl::DefAt(d).name, g_rl.combos.t[d]); CHECK(!Said(l)); } RlAskLeave(); Clean();  // said once; a new weapon has its own line
    Fresh("the HUD"); Go(20); k.playerIdle = true; CHECK(ToRoom(0)); Step(3); CHECK(g_shown.up && !strcmp(g_shown.hud.room, "Room 1") && g_shown.hud.title[0]);
    { RlCfg c = RlCfgGet(); c.hud = 0; RlCfgSet(c); Step(1); CHECK(!g_shown.up); c.hud = 1; RlCfgSet(c); Step(1); CHECK(g_shown.up); g_live = 0; Step(1); CHECK(!g_shown.up); g_live = 1; }
    // the end card: how far, the record; Leave, or a new run that begins by itself with the character back
    Fresh("the end card"); g_rec = rl::Records(); k.power = 5000; Go(21, 1, 0, 0, 2); CHECK(ToRoom(3)); Kill(); Step(2); CHECK(!g_pkUp); Step(60); CHECK(g_pkUp && !strcmp(g_pkView.head, "You died") && g_pkView.sel == 1 && g_pkView.places == 2 && strstr(g_pkView.next, "3 rooms, ") && strstr(g_pkView.next, "New best!"));
    CHECK(g_rec.r[rl::RecordAt(1, 2, false, false)].rooms == 3 && g_rec.r[rl::RecordAt(1, 2, false, false)].code == 21 && g_recNote.saved);
    bot.choose = false; for (int i = 0; i < 40 && g_card.open; ++i) { Pad(i % 2 ? 0x1000 : 0); } CHECK(!g_card.open); Step(2); CHECK(!g_pkUp && !g_shown.up && !RlLook().again); Clean();
    Fresh("a new run from the end card"); { RlCfg c = RlCfgGet(); c.cls = 2; c.code = 77; RlCfgSet(c); } k.power = 5000; Go(22); CHECK(ToRoom(1)); Kill(); Step(60); CHECK(g_pkUp); bot.choose = false; g_begun = 0;
    for (int i = 0; i < 60 && g_card.open; ++i) Pad(i % 2 ? 0 : g_pkPad.sel ? 1 : 0x1000);
    Step(1); CHECK(RlLook().again && g_rl.state == kRlLeaving && !g_begun); bot.choose = true; CHECK(ToRoom(0)); CHECK(g_begun == 1 && g_rl.cls == 2 && g_rl.code == 77 && !RlLook().again); RlAskLeave(); Clean(); RlCfgSet(RlCfg{});
    Fresh("a new run is taken back"); Go(23); CHECK(ToRoom(0)); RlAskLeave(); Step(1); RlAskAgain(true, 5, 0, 0, 0, 0); Step(1); CHECK(RlLook().again); RlAskAgain(false, 0, 0, 0, 0, 0); Clean(); Step(200); CHECK(Over() && g_begun == 1);
    Fresh("no new run after a broken end"); Go(24); CHECK(ToRoom(0)); RlAskLeave(); Step(1); RlAskAgain(true, 5, 0, 0, 0, 0); g_hold = 5; Step(2); CHECK(Over()); g_hold = 0; g_loading = false; Step(200); CHECK(Over() && !RlLook().again);
    // with help the run has a record of its own
    Fresh("with help"); g_rec = rl::Records(); k.power = 5000; Go(25); CHECK(ToRoom(2)); g_help = 1; Step(20); g_help = 0; CHECK(ToRoom(4)); Kill(); Step(3);
    CHECK(g_rl.end.assist && g_rec.r[rl::RecordAt(0, 0, true, false)].rooms == 4 && !g_rec.r[rl::RecordAt(0, 0, false, false)].runs); Clean();
    // the files: what was set and what was reached is there again
    { RlCfg c; c.cls = 1; c.tier = 3; c.code = 999; c.hud = 0; c.x = 500; RlCfgTick(g_now += 1000); RlCfgSet(c); RlCfgTick(g_now += 1000); g_cfg = RlCfg{}; RlCfgTick(g_now += 1000);  // the page's own change
      g_cfg = c; char ini[MAX_PATH]; snprintf(ini, sizeof ini, "%s\\Nioh3Roguelike.ini", g_dir); RlCfgTick(g_now += 1000); CHECK(GetPrivateProfileIntA("Roguelike", "RunCode", 0, ini) == 999 && GetPrivateProfileIntA("Roguelike", "HudX", 0, ini) == 500);
      Sleep(30); WritePrivateProfileStringA("Roguelike", "Difficulty", "1", ini); WritePrivateProfileStringA("Roguelike", "HudScale", "9999", ini); RlCfgTick(g_now += 1000); CHECK(RlCfgGet().tier == 1 && RlCfgGet().code == 999 && RlCfgGet().scale == 100); RlCfgSet(RlCfg{}); }
    { const rl::Records was = g_rec; g_rec = rl::Records(); RlRecLoad(); CHECK(g_rec.Count() == was.Count() && g_rec.r[rl::RecordAt(0, 0, true, false)].rooms == 4 && !g_recBad);
      char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\Nioh3Roguelike_records.tsv", g_dir); if (FILE* f = fopen(p, "ab")) { fputs("rubbish\n", f); fclose(f); } RlRecLoad(); CHECK(g_recBad && g_rec.r[rl::RecordAt(0, 0, true, false)].rooms == 4);
      Go(26); CHECK(ToRoom(0)); Kill(); Step(3); CHECK(!g_recBad); strncat(p, ".bad", 5); CHECK(GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES); Clean(); }
    // the page reads the same run
    Fresh("the page"); PageData(); uint64_t ses = 0; CHECK(RlPages_attach(1, &ses) == N3PG_OK); Go(27); CHECK(ToRoom(0)); N3PkSink s; static N3PkLine line[N3PK_MAXROWS]; s.line = line; s.n = 0; s.cap = N3PK_MAXROWS; RlpRoot(&s); CHECK(s.n > 6);
    s.n = 0; RlpBuild(&s); CHECK(s.n > 15); g_rlp.leave(); Clean(); RlPages_detach(ses);
}
void Cards() {
    Fresh("Death's Bargain"); Go(13); k.playerIdle = true; CHECK(ToRoom(0));
    const int death = rl::DefByKey("deathsbargain"), pulse = rl::DefByKey("livingpulse"), edge = rl::DefByKey("glasscannon");
    g_rl.r.rank[death] = g_rl.r.rank[pulse] = g_rl.r.rank[edge] = 1; Step(3); CHECK(g_pk.taken[n3run::PickIndex("glasscannon")] == 1 && Hp() == 5000);
    Foe* f = nullptr; for (Foe& x : g_foes) if (x.used && x.state == N3_BS_ALIVE) f = &x;
    CHECK(f && Strike(f, true, 100) == 140); if (f) Strike(f, false, 90000); CHECK(Hp() >= 1); Step(3);
    CHECK(g_rl.state == kRlFight && !g_rl.r.rank[death] && !g_rl.r.rank[pulse] && !g_rl.r.rank[edge] && !g_pk.taken[n3run::PickIndex("livingpulse")]);
    // the rules of a class: the Warrior's strong attack pays the hit back, once; the Mage's twelfth hit gives a talisman back
    Fresh("the Mage's hits"); Go(14, rl::kMage); k.playerIdle = true; CHECK(ToRoom(0)); const int one = g_bag.one; for (int i = 0; i < 24; ++i) { for (Foe& x : g_foes) if (x.used && x.state == N3_BS_ALIVE) { Act(0x6100, 0x80000000u); g_slots[N3FR_PLAYER].run.hits = 1; Strike(&x, true, 1); break; } } Step(3); CHECK(g_bag.one == one + 2);
    Fresh("an art's better damage"); Go(15); k.playerIdle = true; CHECK(ToRoom(0)); const int art = rl::kAxe * rl::kArtsEach; g_rl.r.rank[art] = 5; RlFxSet(g_rl.r, false); Step(3); SetHand(0, 0, rl::kAxe, 1); Step(3);
    for (Foe& x : g_foes) if (x.used && x.state == N3_BS_ALIVE) { Act(0x6200, rl::ArtAt(rl::kAxe, 0).skill); g_slots[N3FR_PLAYER].run.hits = 1; CHECK(Strike(&x, true, 100) == 130); Act(0x6201, 0x80000000u); g_slots[N3FR_PLAYER].run.hits = 1; CHECK(Strike(&x, true, 100) == 100); break; }
}
void Soak(int runs) {  // anything at any time: it never hangs and never leaves anything behind
    uint32_t s = 7; const auto roll = [&s](int n) { s = rl::Mix(s, 3); return (int)(s % (uint32_t)n); };
    for (int i = 0; i < runs; ++i) {
        Fresh("anything at any time"); k.power = 500 + roll(4000); bot.pad = roll(2) != 0; k.foesHarmless = roll(3) != 0; Go(1 + roll(90000), roll(3), roll(4) - 1, roll(4) - 1, roll(4));
        for (int n = 20 + roll(60); n > 0 && !Over(); --n) {
            bot.door = roll(3); bot.gear = roll(2) != 0; k.enemyFail = roll(12) == 0; k.bossFail = roll(6) == 0; k.foesFar = roll(20) == 0; k.foesVanish = roll(25) == 0; k.bossNever = roll(10) == 0;
            g_live = roll(8) != 0; g_canPress = roll(8) != 0; g_paused = roll(15) == 0; k.kitFails = roll(8) ? "" : roll(2) ? "of" : "a"; k.kitFailsOnce = 2;
            Step(20 + roll(300)); g_paused = false;
        }
        k.kitFails.clear(); g_live = g_canPress = 1; if (!Over()) { if (roll(2) && RlRuns(g_rl.state)) Kill(); else RlAskLeave(); Step(2); } Clean();
    }
}
#include "rl_acts_run_test.h"
}  // namespace roguelike

int main(int argc, char** argv) {
    using namespace roguelike;
    { char t[MAX_PATH]; GetTempPathA(sizeof t, t); snprintf(g_dir, sizeof g_dir, "%sn3rogue-%lu", t, GetCurrentProcessId()); CreateDirectoryA(g_dir, nullptr); }
    WorldTools(); WorldReset();
    if (argc > 1 && !strcmp(argv[1], "mine")) { MyBuild(); Deaths(); Cards(); std::printf("%d failed\n", fails); return fails != 0; }
    if (argc > 1 && !strcmp(argv[1], "acts")) { Acts(); std::printf("acts: %d checks, %d failed\n", checks, fails); return fails != 0; }
    WholeRuns(argc > 1 && !strcmp(argv[1], "log")); if (argc < 2 || strcmp(argv[1], "short")) EveryMoment(); MyBuild(); Deaths(); WaveFights(); Acts(); Refusals(); KitFails(); Enemies(); Bosses(); Choices(); Seconds(); Pictures(); Cards(); Soak(60);
    std::printf("rl_driver: %d checks, %d failed\n", checks, fails);
    for (const char* n : {"Nioh3Roguelike.ini", "Nioh3Roguelike_records.tsv", "Nioh3Roguelike_records.tsv.bad"}) { char f[MAX_PATH + 40]; snprintf(f, sizeof f, "%s\\%s", g_dir, n); DeleteFileA(f); }
    RemoveDirectoryA(g_dir);
    return fails != 0;
}
