// run_cards_game.h - the run's cards, game side (Boss Rush "Run picks", Roguelike): the picture of a choice (run_cards_draw.h, in the mod's own overlay
// layer) and what the cards (run_cards_calc.h) do. Two halves:
//   the build     : run_cards_build.h (weapon in hand, style, stance, move)
//   the worker    : RunCardsBegin / Won / Died, RunCardsTick (every pass: what counts now), RunPickOpened + RunPickStep (a choice), RunPickTake (the row in the menu)
//                   what a fight changes (g_pkMood: Snowball, Death's Bargain) goes back to the run in PkSettle
//   the game thread: hits through the Combat tool (its judge / adjust / observe / Ki scale stages), health and Ki of the player once per frame (Core's tick)
// Written in the game: once at the start of a fight the Arts Proficiency gauge ("Ready Arts"), and the player's current health ([actor+3A0]+58) and Ki (+AC), the two values Training's Infinite health and Infinite Ki write. A boss's
// speed, health and damage go through the mod's own config (PickOnBoss). Nothing here outlives the run: everything asks PkNow, which says no
// as soon as the run is over, a load begins, the game is online or the worker stopped; health held back by a card is given back then.
//
// Included inside the mod's namespace, after run_cards_build.h. One mod per DLL. The mod brings:
//   RUN_CARDS_OWNER, RUN_CARDS_TITLE   its name for the log and the tools (RUN_CARDS_OWNER), and in words ("Boss Rush"): string literals, before run_cards_build.h
//   RUN_CARDS_LAYER                    its overlay layer (N3OV_LAYER_...)
//   g_core, g_combat, g_overlay, g_menuState, On(), Ms(), ToastF(), cGreen / cYellow / cOrange; mod_base.h, card_fight.h, arts_gauge.h, player_read_calc.h, world_read.h
// and these:
bool RcActive();              // a run is on, not its end card
bool RcFighting();            // its fight (Boss Rush: the boss, Roguelike: the room) is on
int RcFight();                // which one, 0 = the first: the index the cards count by
std::string RcWhere(int fight);  // that one in words for the log: "fight 3/8", "room 12"
bool RcFoePart();             // the cards' part of a boss (PickOnBoss) can be carried out
void RcFoeSoon();             // the cards changed: send that part again now
bool RcTripBusy();            // a trip, no moment to touch the player's style
bool RcCanPress();            // the game takes a press for our picture: its window is in front, no menu is open
int RcFreeHealth();           // > 0: something else holds the player's health, no card may cost any
constexpr uint32_t kPkBurstCounter = 0x0447;  // the player's action of a Burst Counter (common/move_names/an_name_calc.h AO_BURST_CTR)
n3run::PickRun g_pk;      // the run's cards: the worker's
uint32_t g_pkCan = 0;    // n3run::PickNeed: what this game version can do

int RunCardsNewCode() { LARGE_INTEGER q; QueryPerformanceCounter(&q); return n3run::PickCodeFrom((uint32_t)q.QuadPart ^ (uint32_t)Ms()); }

// ---- the game thread ----
struct PkLive { n3run::PickFx fx; bool fight = false, judge = false, free = false;  /* free: Training holds the health, no card may cost any */ int cur = -1; uint32_t run = 0; bool boss = true;  /* the fight is a boss's */ };
SRWLOCK g_pkLock = SRWLOCK_INIT;
PkLive g_pkLive;                       // g_pkLock
volatile long g_pkGate = 0;            // hits: a card counts now
volatile long g_pkTickGate = 0;        // the frame tick
volatile LONG64 g_pkBeat = 0;          // the worker's last pass
volatile LONG g_pkHeal = 0;            // 1/1000 of max health earned by hits, taken by the tick
volatile LONG g_pkKiGive = 0;          // 1/1000 of max Ki earned by cards (Wind Taker), taken by the tick
volatile LONG g_pkFoes = 1;            // living enemies in this fight (Roguelike updates; Boss Rush stays 1)
volatile LONG g_pkSpiritHigh = 0;      // Amrita or Spirit Force gauge >= 50% (Roguelike updates)
volatile LONG g_pkSpiritFill = 0;      // % of Amrita + Spirit Force gauge earned by cards, drained by Roguelike
volatile LONG g_pkArmHpPct = 0;        // extra max HP % from Roguelike armour traits
volatile LONG g_pkArmKiRegen = 0;      // extra Ki regen % from Roguelike armour traits
volatile LONG g_pkHeld = 0;            // the tick still holds health back: 1 a cap, 2 the health bar is longer than the game's own
volatile LONG g_pkStyleOnly = 0;       // the tick runs only to give the style back
volatile LONG g_pkFresh = 0;           // a new run: the tick forgets the last one
std::atomic<const N3FramesApi*> g_pkFrames{nullptr};
SRWLOCK g_pkMoodLock = SRWLOCK_INIT;
n3run::PickMood g_pkMood;              // g_pkMoodLock: the fight as the odd cards see it; written by the game thread, read by the worker
uint32_t g_pkRun = 0;                  // the worker: counts the runs, so an old fight never counts for a new one
struct PkMoodHold {                    // the mood of this fight, locked while it is used
    n3run::PickMood& m;
    explicit PkMoodHold(const PkLive& n) : m(g_pkMood) { AcquireSRWLockExclusive(&g_pkMoodLock); if (n.fight) n3run::PickMoodFight(m, n.run, n.cur); }
    ~PkMoodHold() { ReleaseSRWLockExclusive(&g_pkMoodLock); }
};
n3run::PickMood PkMoodCopy() {
    AcquireSRWLockShared(&g_pkMoodLock);
    const n3run::PickMood m = g_pkMood;
    ReleaseSRWLockShared(&g_pkMoodLock);
    return m;
}
std::string RunCardsList(bool plain = false) {  // for the HUD; "" = no run, no cards
    if (!RcActive()) return std::string();
    const n3run::PickMood m = PkMoodCopy();
    return n3run::PickList(g_pk, RcFight(), RcFighting() && m.run == g_pkRun ? &m : nullptr, plain);
}

bool PkNow(PkLive* o) {
    if (!g_pkGate || (LONG64)GetTickCount64() - g_pkBeat > 3000) return false;
    AcquireSRWLockShared(&g_pkLock);
    *o = g_pkLive;
    ReleaseSRWLockShared(&g_pkLock);
    return true;
}
__attribute__((noinline)) bool PkBurst() {
    const N3FramesApi* f = g_pkFrames.load();
    if (!f) return false;
    const FmSlot& p = static_cast<const FmSlot*>(f->fp)[N3FR_PLAYER];
    return p.valid && p.run.act == kPkBurstCounter;
}
bool PkByPlayer(uint32_t flags) { return (flags & N3CB_HIT_ATK_PLAYER) && !(flags & N3CB_HIT_VIC_PLAYER); }
bool PkOnPlayer(uint32_t flags, uint64_t attacker) { return (flags & N3CB_HIT_VIC_PLAYER) && !(flags & N3CB_HIT_ATK_PLAYER) && attacker; }
__attribute__((noinline)) bool PkHpOf(uint64_t hp, uint64_t* cur, uint64_t* max) {  // a hit's HP object (status + 38): the health the hit is about to be taken from
    __try { *max = *(volatile uint64_t*)(hp + 0x18); *cur = *(volatile uint64_t*)(hp + 0x20); return *max && *cur <= *max; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
__attribute__((noinline)) bool PkTargetBroken(uint64_t hp) {  // victim's Ki block is status + 0x98 = hp + 0x60 (+0x14 cur, +0x18 max)
    __try { const float ki = *(volatile float*)(hp + 0x74), max = *(volatile float*)(hp + 0x78); return max > 0.f && max < 1e7f && ki <= 0.f; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// The hit of a yokai that a soul core called: one that fights on the player's side and is not him. The Soul Cores mod says so itself when it is there.
__attribute__((noinline)) int PkTeam(uint64_t actor) {
    __try { const uint64_t c = actor ? *(volatile uint64_t*)(actor + 0xB0) : 0; return c ? *(volatile int32_t*)(c + 0x10) : -999; } __except (EXCEPTION_EXECUTE_HANDLER) { return -999; }
}
template <class H> bool PkCoreHit(const H* h) {
    if (h->flags & N3CB_HIT_VIC_PLAYER) return false;
    if (h->flags & (N3CB_HIT_SOUL_SUMMON | N3CB_HIT_SOUL_FORM)) return true;
    if ((h->flags & N3CB_HIT_ATK_PLAYER) || !h->attacker || !h->player || h->attacker == h->player) return false;
    const int team = PkTeam(h->player);
    return team != -999 && PkTeam(h->attacker) == team;
}
bool PkHeavyAct(const PkAct* a) {
    if (!a) return false;
    const AoSkillName* s = AoSkill(a->word);
    if (s) return s->kind == AO_K_MA;
    const char* lab = AoBasicLabel(PkArmOf(g_pkArm.load() >> 8), a->id >= 0x6000, (uint16_t)a->id);
    return lab && strstr(lab, "Strong");
}
void PkActSee(const PkLive& n, n3run::PickMood& m, const PkAct* a) {  // under the mood's lock; the frame tick or the first hit, whichever comes first
    if (!a) return;
    const AoSkillName* s = AoSkill(a->word);
    const int throws0 = m.play.habit.throws;
    const int cost = n3run::PickOnAct(m.play, n.fx.b, a->act, a->t0, s ? (int)(a->word & 0xFFFF) : -1, s && s->kind == AO_K_MA, PkThrows(a->act));
    if (cost && !n.free) InterlockedExchangeAdd(&g_pkHeal, -cost);
    if (m.play.habit.throws > throws0) {
        const int gain = n3run::PickOnThrow(m, n.fx);
        if (gain > 0) InterlockedExchangeAdd(&g_pkHeal, gain);
    }
}
// a boss's hit: less damage before the game decides whether it kills (a softened hit must not play the death), more damage after it, as the boss's own %
int PkTaken(const PkLive& n, const N3CbHpHit* h, bool judge) {
    PkMoodHold k(n);
    int dmg = h->dmg;
    const int pct = n3run::PickTakenNow(n.fx, k.m, n.fight);
    if (judge ? pct < 100 : pct > 100 || !n.judge) dmg = n3run::PickScale(dmg, pct);
    uint64_t cur = 0, max = 0;
    if (n.fight && n.fx.lives && PkHpOf(h->hp, &cur, &max)) dmg = n3run::PickSave(k.m, n.fx, dmg, cur);
    return dmg;
}
void PkHpJudge(void*, N3CbHpHit* h) {
    PkLive n;
    if (h->dmg > 0 && PkOnPlayer(h->flags, h->attacker) && PkNow(&n)) h->dmg = PkTaken(n, h, true);
}
void PkHpAdjust(void*, N3CbHpHit* h) {
    PkLive n;
    if (h->dmg <= 0 || !PkNow(&n)) return;
    if (PkByPlayer(h->flags)) {
        const int burst = n.fx.burst > 100 && PkBurst() ? n.fx.burst : 100;  // reads the game: never while the mood is locked
        const PkAct* const a = n.fight ? PkActNow(g_pkFrames.load()) : nullptr;
        const bool broken = n.fight && n.fx.shatter && PkTargetBroken(h->hp);
        PkMoodHold k(n);
        if (n.fight) { PkActSee(n, k.m, a); n3run::PickBeforeHit(k.m.play, a && a->hits > 0); k.m.targetBroken = broken; }
        const int64_t pct = (int64_t)n3run::PickDealtNow(n.fx, k.m, n.fight) * burst / 100;
        h->dmg = n3run::PickScale(h->dmg, (int)pct);
    } else if (n.fight && n.fx.coreFury && PkCoreHit(h)) h->dmg = n3run::PickScale(h->dmg, n3run::PickCoreNow(n.fx));
    else if (PkOnPlayer(h->flags, h->attacker)) h->dmg = PkTaken(n, h, false);
}
void PkHpSeen(void*, N3CbHpHit* h) {
    static ULONGLONG last = 0;  // game thread only
    PkLive n;
    if (h->dmg <= 0 || !PkNow(&n) || !n.fight) return;
    const bool mine = PkByPlayer(h->flags), core = !mine && n.fx.spiritKill && PkCoreHit(h);
    if (!mine && !core && !PkOnPlayer(h->flags, h->attacker)) return;
    uint64_t cur = 0, max = 0;
    if (!PkHpOf(h->hp, &cur, &max)) cur = max = 0;
    const uint64_t left = cur > (uint64_t)h->dmg ? cur - (uint64_t)h->dmg : 0;
    if ((mine || core) && max && cur && !left && n.fx.spiritKill) InterlockedExchangeAdd(&g_pkSpiritFill, n.fx.spiritKill);
    if (core) return;
    int small = n.fx.hitHeal;
    {
        PkMoodHold k(n);
        if (mine) n3run::PickOnHitBoss(k.m, n.fx, left, n.boss && (h->flags & N3CB_HIT_RUSH_TO_BOSS) ? max : 0);  // half health: the run's boss, not what it calls in
        else n3run::PickOnHitMe(k.m, n.fx, left, max);
        const int heal = mine ? n3run::PickBuildHeal(n.fx.b, k.m.play) : 0;  // Soul Reaper's part always, Moon Drinker's as Life Thief's: at most 4 a second
        small += heal % 30;
        if (heal >= 30) InterlockedExchangeAdd(&g_pkHeal, heal / 30 * 30);
    }
    if (!mine || !small) return;
    const ULONGLONG t = GetTickCount64();
    if (t - last < 250) return;
    last = t;
    InterlockedExchangeAdd(&g_pkHeal, small);
}
int PkSpeed(void*, uint64_t, int isPlayer) {  // Fast Forward, the player's half; the boss's goes through its config
    PkLive n;
    if (!isPlayer || !PkNow(&n) || !n.fight) return 100;
    int v = n.fx.mySpeed;
    if (n.fx.b.sig[5] || n.fx.b.sig[9]) { PkMoodHold k(n); v += n3run::PickBuildSpeed(n.fx.b, k.m.play); }
    return 100 + (v > 50 ? 50 : v < -30 ? -30 : v);
}
void PkKiScale(void*, N3CbKiHit* h) {
    PkLive n;
    if (!(h->amt > 0.f) || !PkNow(&n)) return;
    if (PkByPlayer(h->flags)) {
        const int burst = n.fx.burst > 100 && PkBurst() ? n.fx.burst : 100;
        const bool heavy = n.fight && n.fx.heavyHands && PkHeavyAct(PkActNow(g_pkFrames.load()));
        int pct = n.fx.kiDealt;
        if (n.fight) { PkMoodHold k(n); pct = n3run::PickKiDealtNow(n.fx, k.m, true, heavy); }
        pct = pct * burst / 100;
        h->amt *= (float)pct / 100.f;
    } else if (n.fight && n.fx.coreFury && PkCoreHit(h)) h->amt *= (float)n3run::PickCoreNow(n.fx) / 100.f;
    else if (PkOnPlayer(h->flags, h->attacker)) h->amt *= (float)n.fx.kiTaken / 100.f;
}
void PkKiSeen(void*, N3CbKiHit* h) {
    PkLive n;
    if (!PkNow(&n) || !n.fight || !n.fx.windTaker) return;
    if (PkByPlayer(h->flags) && h->before > 0.f && h->after <= 0.f) {
        const int lv = n3run::PickLvl(n.fx.windTaker, 2);
        InterlockedExchangeAdd(&g_pkHeal, 40 * lv);
        InterlockedExchangeAdd(&g_pkKiGive, 350 * lv);
    }
}
n3run::PickHp g_pkHp;  // game thread only, with g_pkKi
n3run::PickKi g_pkKi;
n3run::PickArts g_pkArts;
std::atomic<int32_t> g_pkGauge{0};  // where the Arts Proficiency gauge is in the status (common/arts_gauge.h), 0 = not known
__attribute__((noinline)) void PkArts(uint64_t me, uint64_t st, const PkLive& n) {  // "now" and the time since the last gain, which the game counts up to the drain
    const int32_t at = g_pkGauge.load();
    if (!at) return;
    __try {
        const uint64_t o = st + (uint64_t)at - 0x10;
        if (*(volatile uint64_t*)(o + APG_CHAR) != me) return;  // not (yet) the object we know
        volatile float* const g = (volatile float*)(o + 0x10);
        if (!n3run::PickArtsNow(g_pkArts, n.fx, n.fight ? n.cur : -1, g[0], g[1])) return;
        g[0] = g[1];
        volatile float* const since = (volatile float*)(o + 0x38);
        if (*since > 0.f && *since < 1e6f) *since = 0.f;
        Log(RUN_CARDS_OWNER ": Ready Arts: Arts Proficiency is full for fight %d", n.cur + 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
struct PkBody { uint64_t hp, max; float ki, kiMax, pool, window, after; };
__attribute__((noinline)) bool PkRead(uint64_t me, uint64_t* st, PkBody* b) {
    if (!me || !Rd64(me + 0x3A0, st) || !*st) return false;
    __try {
        b->hp = *(volatile uint64_t*)(*st + 0x58); b->max = *(volatile uint64_t*)(*st + 0x50);
        b->ki = *(volatile float*)(*st + 0xAC); b->kiMax = *(volatile float*)(*st + 0xB0);
        b->pool = *(volatile float*)(*st + 0x98 + 0x5C); b->window = *(volatile float*)(*st + 0x98 + 0x74); b->after = *(volatile float*)(*st + 0x98 + 0x7C);
        return *(volatile int32_t*)(*st + 0x48) != 1;  // 1 = the death is applied
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
__attribute__((noinline)) void PkWriteMaxHp(uint64_t st, uint64_t v) { __try { *(volatile uint64_t*)(st + 0x50) = v; } __except (EXCEPTION_EXECUTE_HANDLER) {} }
__attribute__((noinline)) void PkWriteHp(uint64_t st, uint64_t v) { __try { *(volatile uint64_t*)(st + 0x58) = v; } __except (EXCEPTION_EXECUTE_HANDLER) {} }
__attribute__((noinline)) void PkWriteKi(uint64_t st, float v) { __try { *(volatile float*)(st + 0xAC) = v; } __except (EXCEPTION_EXECUTE_HANDLER) {} }
volatile LONG g_pkTook = 0;  // a card just took health from the player: no enemy did, and no poison
void PkFrame(void*) {
    static ULONGLONG lastT = 0;
    static float window0 = -1.f, after0 = -1.f, ki0 = 0.f;
    static uint64_t me0 = 0;
    static int spiritFight = -1;
    const ULONGLONG t = GetTickCount64();
    const int dt = lastT && t - lastT < 1000 ? (int)(t - lastT) : 0;
    lastT = t;
    if (InterlockedExchange(&g_pkFresh, 0)) { const n3run::PickHp w = g_pkHp; g_pkHp = n3run::PickHp{}; g_pkHp.who = w.who; g_pkHp.baseMax = w.baseMax; g_pkHp.appliedMax = w.appliedMax; /* a bar still longer than the game's own */ g_pkKi = n3run::PickKi{}; g_pkArts = n3run::PickArts{}; spiritFight = -1; }
    PkLive n;
    const bool live = PkNow(&n);
    if (!live) n = PkLive{};
    const uint64_t me = PlayerChar();
    if (live || !g_pkRunOn || (LONG64)GetTickCount64() - g_pkBeat > 3000) PkStyleTick(me, n.fx.b, live && n.fight, live && n.fx.b.restless ? PkMoodCopy().ms : 0, dt);  // a pause in a run changes nothing
    if (g_pkStyleOnly) { me0 = 0; return; }
    int heal = (int)InterlockedExchange(&g_pkHeal, 0);
    const int kiGive = (int)InterlockedExchange(&g_pkKiGive, 0);
    uint64_t st = 0;
    PkBody b{};
    if (!PkRead(me, &st, &b)) { me0 = 0; return; }
    uint64_t curAfterMax = 0;
    const int totalHpMult = live ? n.fx.hpMult + (int)g_pkArmHpPct : 100;
    if (const uint64_t newMax = n3run::PickHpMaxStep(g_pkHp, me, b.hp, b.max, totalHpMult, &curAfterMax)) {
        PkWriteMaxHp(st, newMax); b.max = newMax;
        if (curAfterMax && curAfterMax != b.hp) { PkWriteHp(st, curAfterMax); b.hp = curAfterMax; }
    }
    int regen = n.fx.kiRegen + (live ? (int)g_pkArmKiRegen : 0);
    if (live && n.fight) {
        if (n.fx.spiritStart && spiritFight != n.cur) { spiritFight = n.cur; InterlockedExchangeAdd(&g_pkSpiritFill, n.fx.spiritStart); }
        const int grade = me == me0 ? FmKiPulseGrade(window0, b.window, ki0, b.ki, 1.f, after0) : 0;
        if (grade == 2 && n.fx.b.pouch) { const int got = N3PsNinjutsuFull(me); if (got > 0) Log(RUN_CARDS_OWNER ": Endless Pouch: ninjutsu uses back in %d slots", got); }
        if (grade == 2 && n.fx.spiritPulse) InterlockedExchangeAdd(&g_pkSpiritFill, n.fx.spiritPulse);
        const PkHandNow hand = PkHand(me);
        const PkAct* const act = PkActNow(g_pkFrames.load());
        PkMoodHold k(n);
        k.m.foes = (int)g_pkFoes;
        k.m.spiritHigh = g_pkSpiritHigh != 0;
        n3run::PickPlay& pl = k.m.play;
        n3run::PickOnHand(pl, hand.style, hand.place, PkArmOf(hand.style * 2 + hand.place), hand.stance);
        PkActSee(n, k.m, act);
        pl.myHp = b.max ? (int)(b.hp * 100 / b.max) : 100;
        if (pl.banned >= 0 && !pl.name[0]) { const AoSkillName* s = AoSkill((uint32_t)pl.banned); snprintf(pl.name, sizeof pl.name, "%s", s ? s->name : "?"); }
        regen = regen * n3run::PickBuildRegen(n.fx.b, pl, n.fx.seed) / 100;
        n3run::PickOnTime(k.m, dt);
        heal -= n3run::PickOnPulse(k.m, n.fx, grade);
        if (grade == 2) heal += n.fx.pulseHeal;
        const int drunk = (int)g_pkHp.drunk;
        g_pkHp.drunk -= drunk;
        n3run::PickOnDrunk(k.m, drunk);
    } else g_pkHp.drunk = 0;
    if (const uint64_t v = n3run::PickHpStep(g_pkHp, me, b.hp, b.max, n.fx, n.fight, live && n.fight ? heal : 0, dt)) { if (v < b.hp) InterlockedExchange(&g_pkTook, 1); PkWriteHp(st, v); }
    float ki = n3run::PickKiStep(g_pkKi, me, b.ki, b.kiMax, regen, b.pool > 0.f || b.window > 0.f);
    if (live && n.fight && kiGive > 0 && b.kiMax > 0.f) {
        const float base = ki >= 0.f ? ki : b.ki;
        const float add = (float)kiGive * b.kiMax / 1000.f;
        ki = base + add > b.kiMax ? b.kiMax : base + add;
        g_pkKi.last = ki;
    }
    if (ki >= 0.f) PkWriteKi(st, ki);
    if (live && n.fx.arts) PkArts(me, st, n);
    me0 = me; window0 = b.window; after0 = b.after; ki0 = ki >= 0.f ? ki : b.ki;
    g_pkHeld = g_pkHp.appliedMax ? 2 : g_pkHp.cap < 100;
}

// ---- the worker: what counts now ----
bool g_pkAdded = false, g_pkSpeedIn = false, g_pkJudgeIn = false;
void PkHooks(uint64_t now) {  // while a run with picks is on: our places in the tools, and what they can do here
    static uint64_t next = 0;
    if (now < next) return;
    next = now + 1000;
    if (!g_pkAdded && g_combat && NIOH3_CORE_HAS_V4(g_core)) {
        g_pkAdded = true;
        const int a = g_combat->hdr.version >= 4 ? g_combat->hp_add(N3CB_JUDGE, 50, PkHpJudge, nullptr, &g_pkGate, RUN_CARDS_OWNER) : 0;
        const int b = g_combat->hp_add(N3CB_ADJUST, 10, PkHpAdjust, nullptr, &g_pkGate, RUN_CARDS_OWNER), c = g_combat->hp_add(N3CB_OBSERVE, 60, PkHpSeen, nullptr, &g_pkGate, RUN_CARDS_OWNER);
        const int d = g_combat->ki_add(N3CB_SCALE, 60, PkKiScale, nullptr, &g_pkGate, RUN_CARDS_OWNER), e = g_core->tick_add(200, PkFrame, nullptr, &g_pkTickGate, RUN_CARDS_OWNER);
        g_combat->ki_add(N3CB_OBSERVE, 60, PkKiSeen, nullptr, &g_pkGate, RUN_CARDS_OWNER);
        g_pkSpeedIn = g_combat->speed_add(50, PkSpeed, nullptr, &g_pkGate, RUN_CARDS_OWNER) > 0;
        Log(RUN_CARDS_OWNER ": run picks: judge %d, damage %d, hits %d, Ki %d, frame %d, speed %d (0 = refused)", a, b, c, d, e, g_pkSpeedIn);
        g_pkJudgeIn = a > 0;
    }
    const auto* f = (const N3FramesApi*)N3ToolGet(N3_FRAMES_SVC, 1, nullptr);
    if (f && f->fp && f->fp_stride == sizeof(FmSlot)) { f->need(RUN_CARDS_OWNER "Picks", N3FR_NEED_PLAYER); g_pkFrames.store(f); }
    const uint32_t caps = g_combat && g_combat->hooks_want ? g_combat->hooks_want(N3CB_CAP_HP | N3CB_CAP_KI | N3CB_CAP_ATTACKER | N3CB_CAP_JUDGE | N3CB_CAP_SPEED, RUN_CARDS_TITLE " run picks") : 0;
    uint32_t can = 0;
    if ((caps & N3CB_CAP_HP) && (caps & N3CB_CAP_ATTACKER)) can |= n3run::kPnHit;
    if ((caps & N3CB_CAP_KI) && (caps & N3CB_CAP_ATTACKER)) can |= n3run::kPnKi;
    if (NIOH3_CORE_HAS_V4(g_core) && g_core->tick_state() == 1) can |= n3run::kPnTick;
    if (RcFoePart()) can |= n3run::kPnBoss;
    if (g_combat && g_combat->move_cancel_state && g_combat->move_cancel_state() > 0) can |= n3run::kPnCancel;
    if (!g_pkGauge.load()) g_pkGauge.store(ApgGauge());  // it looks once
    if (g_pkGauge.load()) can |= n3run::kPnArts;
    if (g_pkFrames.load()) can |= n3run::kPnMove;
    PkFactsFind();
    uint32_t facts = g_pkFacts.load();
    if (!g_pkFrames.load()) facts &= ~(uint32_t)n3run::kPnAct;
    if (!g_menuState || !g_menuState->game_menu_gate) facts &= ~(uint32_t)n3run::kPnStyle;  // it could not tell when a menu is open
    can |= facts;
    if (g_pkJudgeIn && (caps & N3CB_CAP_JUDGE)) can |= n3run::kPnJudge;
    if (g_pkSpeedIn && (caps & N3CB_CAP_SPEED)) can |= n3run::kPnSpeed;
    AcquireSRWLockExclusive(&g_pkLock);
    g_pkLive.judge = g_pkJudgeIn && (caps & N3CB_CAP_JUDGE);
    ReleaseSRWLockExclusive(&g_pkLock);
    if (can != g_pkCan) { g_pkCan = can; Log(RUN_CARDS_OWNER ": run picks: this game version can do 0x%X of 0x%X (combat 0x%X)", can, (uint32_t)n3run::kPnAll, caps); }
}
// what the fight did to the cards, and the Sealed Scroll opened. Before every use of g_pk that counts (a won or lost fight, the next frame's cards).
void PkSettle() {
    if (!g_pk.on || !RcActive()) return;
    const n3run::PickMood m = PkMoodCopy();
    const int what = m.run == g_pkRun ? n3run::PickSettle(g_pk, m, RcFight()) : 0;
    if (what & 1) { Log(RUN_CARDS_OWNER ": Snowball: a hit left the player low, the bonus is gone"); ToastF(cOrange, 3000, "Snowball: melted"); }
    if (what & 4) { Log(RUN_CARDS_OWNER ": Sworn Blade: another weapon in hand, the bonus is gone"); ToastF(cOrange, 3000, "Sworn Blade: you swapped, the bonus is gone"); }
    if (what & 2) {
        RcFoeSoon();  // the boss's part of the lost cards goes at once
        Log(RUN_CARDS_OWNER ": Death's Bargain: a deadly hit left 1 health, the other cards are gone (%d left)", g_pk.taken[n3run::PickIndex("deathsbargain")]);
        ToastF(cOrange, 5000, "Death's Bargain: you live. Your other cards are gone.");
    }
    const int cur = RcFight();
    if (!RcFighting() || g_pk.shown == cur) return;
    g_pk.shown = cur;
    if (const int n = n3run::PickSum(g_pk, cur).scroll) {
        const std::string t = n3run::PickScrollText(g_pk, cur, n);
        Log(RUN_CARDS_OWNER ": Sealed Scroll for fight %d: %s", cur + 1, t.c_str());
        ToastF(cYellow, 6000, "Sealed Scroll: %s", t.c_str());
    }
}
void RunCardsTick(uint64_t now) {  // every worker pass, a run or not, the mod on or off
    static uint64_t onlineAt = 0, endAt = 0;
    static int online = -1;
    static bool was = false;
    const bool run = On() && RcActive() && g_pk.on;
    if (!run && !was && !g_pkTickGate && !g_pkStyleHeld && g_pkHeld != 2) return;
    if (!onlineAt || now - onlineAt >= 250) { onlineAt = now ? now : 1; online = N3OnlineRead(); }
    N3World w;
    N3WorldRead(&w);
    const bool here = !online && w.player && !w.loading && !w.paused;
    const bool calm = here && !RcTripBusy() && g_menuState && g_menuState->game_menu_gate && !g_menuState->game_menu_gate() && !(g_menuState->repeat_gate && g_menuState->repeat_gate() & 2);
    InterlockedExchange(&g_pkCalm, calm);
    InterlockedExchange(&g_pkRunOn, run && !online);
    if (run) {
        PkHooks(now);
        if (here) PkArmTick(now);
        PkSettle();
        PkLive n;
        n.run = g_pkRun;
        n.fx = n3run::PickSum(g_pk, RcFight());
        n.fight = RcFighting();
        n.cur = RcFight();
        n.boss = g_pk.foe == n3run::kFoeBoss;
        n.free = RcFreeHealth() > 0;
        if (n.free) { n.fx.noHeal = n.fx.drain = n.fx.medicine = n.fx.monk = n.fx.lives = 0; n.fx.hpCap = 100; n.fx.hpMult = 100; }  // Training holds the health: not two hands on it
        AcquireSRWLockExclusive(&g_pkLock);
        n.judge = g_pkLive.judge;
        g_pkLive = n;
        ReleaseSRWLockExclusive(&g_pkLock);
        endAt = 0;
    } else if (was) {
        endAt = now;
        Log(RUN_CARDS_OWNER ": run picks are over: everything is the game's own again%s", g_pkHeld ? ", the health a card held back is given back" : "");
        if (const N3FramesApi* f = g_pkFrames.exchange(nullptr)) f->need(RUN_CARDS_OWNER "Picks", 0);
    }
    was = run;
    InterlockedExchange64(&g_pkBeat, (LONG64)GetTickCount64());
    InterlockedExchange(&g_pkGate, run && here);
    const bool full = here && (run || g_pkHeld == 2 || (g_pkHeld && now - endAt < 3000));  // a longer bar goes back however long that takes
    const bool style = (!run || online) && w.player && !w.loading && g_pkStyleHeld;  // the lock comes off and the style goes back however the run ended
    InterlockedExchange(&g_pkStyleOnly, !full && style);
    InterlockedExchange(&g_pkTickGate, full || style);
}

// ---- the picture ----
std::vector<uint32_t> g_pkPx;
PkView g_pkView;                      // what is drawn now
int g_pkAtW = 0, g_pkAtH = 0;         // for which window size; 0 = nothing drawn
bool g_pkUp = false;                  // the layer is up: the mod's HUD in the same layer waits
void PkShow(const PkView& v) {
    const HWND game = GetForegroundWindow();
    RECT c;
    if (!game || !GetClientRect(game, &c) || c.right < 640 || c.bottom < 360) return;
    const int H = c.bottom * 16 > c.right * 9 ? c.right * 9 / 16 : c.bottom;  // a narrow window: as wide as it would be at 16:9
    const int w = PkPx(PkWide(v), H), h = PkPx(PkTall(v), H), x = (c.right - w) / 2, y = v.half ? (c.bottom - h) / 2 : (c.bottom - H) / 2 + H * kPkY / 1000;
    const bool paint = g_pkAtW != c.right || g_pkAtH != c.bottom || memcmp(&v, &g_pkView, sizeof v);
    if (paint) {
        g_pkPx.assign((size_t)w * h, 0);
        if (!PkPaint(g_pkPx.data(), w, h, H, v)) return;
        g_pkView = v; g_pkAtW = c.right; g_pkAtH = c.bottom;
    }
    if (!g_pkUp && g_overlay->card) g_overlay->card(nullptr);
    g_pkUp = g_overlay->layer_set(RUN_CARDS_LAYER, x, y, w, h, c.right, c.bottom, paint ? g_pkPx.data() : nullptr, w * 4, 1.f) != 0;
    if (!g_pkUp) g_pkAtW = 0;
}
void PkHide() {
    if (g_pkUp && g_overlay) g_overlay->layer_hide(RUN_CARDS_LAYER);
    g_pkUp = false;
    g_pkAtW = 0;
}

// ---- a choice between up to eight places: cards, and for a mod's own (doors, weapons) any PickFaces ----
N3CardPads g_pkPads;
n3run::PickPad g_pkPad;
uint64_t g_pkOpenAt = 0, g_pkDark = 0;
void RunPickClose() {
    PkHide();
    N3CardPadsTick(&g_pkPads, RUN_CARDS_OWNER, 0, 0, 0, 0, 0);
    g_pkDark = 0;
}
void RunPickOpened(uint64_t now, int places = n3run::kPickOffer) {  // a new choice waits: its buttons start from nothing. places: 2 to 8
    g_pkOpenAt = now;
    N3CardPadsNew(&g_pkPads);
    n3run::PickPadOpen(g_pkPad, now, places);
}
uint32_t PkButtons(uint64_t now, bool press) {
    if (g_pkPads.p.why && g_pkPads.p.why != N3CARD_FIGHT) N3CardPadsNew(&g_pkPads);  // a swing at the air after the kill: A and the D-pad stay the pick's
    const uint16_t pad = N3CardPadsTick(&g_pkPads, RUN_CARDS_OWNER, (double)now, (double)g_pkOpenAt, 1, press, 0);
    if (!press) return ~0u;  // looks like "still down": nothing counts until everything is let go
    auto key = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
    return ((pad & 0x0004) || key(VK_LEFT) ? n3run::kPbLeft : 0u) | ((pad & 0x0008) || key(VK_RIGHT) ? n3run::kPbRight : 0u) |
           ((pad & 0x0001) || key(VK_UP) ? n3run::kPbUp : 0u) | ((pad & 0x0002) || key(VK_DOWN) ? n3run::kPbDown : 0u) | (N3CardConfirmDown(pad) ? n3run::kPbTake : 0u);
}
enum RunPickSaw : int { kSawNothing = -1, kSawAway = -2, kSawNoOverlay = -3 };  // away: a menu or another window is in front. no overlay: nothing can be drawn
int RunPickInput(uint64_t now) {  // every pass while a choice waits. 0 and up = that place was taken, or RunPickSaw
    if (!(g_overlay && g_overlay->layer_set && g_overlay->layer_live && g_overlay->layer_live())) return kSawNoOverlay;
    const bool press = RcCanPress();
    const uint32_t down = PkButtons(now, press);
    if (down == ~0u) { g_pkPad.seen = false; return kSawAway; }
    return n3run::PickPadStep(g_pkPad, down, now) ? g_pkPad.sel : kSawNothing;
}
PkView RunPickBlank() { PkView v; memset((void*)&v, 0, sizeof v); return v; }  // views are compared byte by byte: start from this one
void RunPickShow(PkView& v) {  // after RunPickInput said kSawNothing
    v.sel = g_pkPad.sel; v.places = g_pkPad.n;
    const bool ps = N3_SVC_HAS(g_menuState, N3MenuStateApi, button_style) && g_menuState->button_style && g_menuState->button_style() == 1;
    snprintf(v.take, sizeof v.take, "%s", ps ? "Cross / Enter" : "A / Enter");
    PkShow(v);
}

// ---- the choice of a card ----
n3run::PickHabit PkHabit() { const n3run::PickMood m = PkMoodCopy(); return m.run == g_pkRun ? m.play.habit : n3run::PickHabit{}; }
bool RunPickTake(int i) {  // the picture's button, or the row in the menu. true = the pick is over
    const int fight = g_pk.fight, stage = g_pk.stage;
    const n3run::PickHabit habit = PkHabit();
    const n3run::PickResult r = n3run::PickPress(g_pk, i, g_pkCan, &habit);
    if (r.did == n3run::kDidNo) return false;
    if (r.did == n3run::kDidPoor) { ToastF(cOrange, 2500, stage == n3run::kStWay ? "The trader wants more score than you have" : "You have too little score for that"); return false; }
    if (r.did == n3run::kDidWay) {
        Log(RUN_CARDS_OWNER ": the way to %s: %s", RcWhere(fight).c_str(), g_pk.stage == n3run::kStTrade ? "the trader" : g_pk.elite == fight ? "an elite fight" : "a normal fight");
        for (int k = 0; k < n3run::kPickOffer; ++k) Log(RUN_CARDS_OWNER ":   %d. %s", k + 1, n3run::PickFaceOf(g_pk, k).name);
        n3run::PickPadOpen(g_pkPad, Ms());
        return false;
    }
    RunPickClose();
    RcFoeSoon();  // the boss's part goes out at once
    if (r.did == n3run::kDidCut) { Log(RUN_CARDS_OWNER ": the trader took %s for %d score", n3run::PickAt(r.card).name, n3run::kPriceCurse); ToastF(cGreen, 4000, "The trader took %s from you", n3run::PickAt(r.card).name); return true; }
    if (r.card < 0) return true;  // moved on, or no cards after all
    const n3run::PickCard& k = n3run::PickAt(r.card);
    const int have = g_pk.taken[r.card] - 1;
    Log(RUN_CARDS_OWNER ": pick for %s: %s (%s), score %s", RcWhere(fight).c_str(), k.name, k.key, n3run::PickPctText(n3run::PickScorePct(n3run::PickSum(g_pk, fight))).c_str());
    if (g_pk.merged >= 0) {
        const n3run::PickCard& to = n3run::PickAt(g_pk.merged);
        Log(RUN_CARDS_OWNER ": two cards became %s", to.name);
        ToastF(cYellow, 7000, "Two cards became one. %s: %s", to.name, n3run::PickTextOf(g_pk, g_pk.merged, 0));
    } else if (r.card == n3run::PickIndex("hungryghost") && g_pk.ate >= 0) {
        const char *ate = n3run::PickAt(g_pk.ate).name, *twice = n3run::PickAt(g_pk.doubled).name;
        Log(RUN_CARDS_OWNER ": Hungry Ghost: ate %s, %s is now x%d", ate, twice, g_pk.taken[g_pk.doubled]);
        ToastF(cOrange, 6000, "Hungry Ghost: ate %s, doubled %s", ate, twice);
    } else ToastF(k.kind == n3run::kPkCurse ? cOrange : cGreen, 4000, "%s: %s", k.name, n3run::PickTextOf(g_pk, r.card, have < 0 ? 0 : have));
    return true;
}
void RunPickLog(int fight) {
    const n3run::PickHabit habit = PkHabit();
    Log(RUN_CARDS_OWNER ": pick for %s (code %05d); so far: Samurai %d s, Ninja %d s, %d swaps, %d moves that hit, %d Martial Arts, %d soul cores thrown, weapons 0x%X", RcWhere(fight).c_str(), g_pk.code,
        habit.ms[0] / 1000, habit.ms[1] / 1000, habit.swaps, habit.moves, habit.arts, habit.throws, habit.weapons);
}
// Every worker pass while a choice of cards waits (PickOpen(g_pk)). fight = the one it is for; next = the line at the top right.
// waitMs: how long it waits while nothing can be drawn, then the choice is dropped. 0 = it is never dropped: the picture comes back with the overlay, and all
// the while the three places are there for the mod's menu rows (PickFaceOf, RunPickTake). false = it was dropped.
bool RunPickStep(uint64_t now, int fight, const char* next, uint64_t waitMs) {
    const int got = RunPickInput(now);
    if (got == kSawNoOverlay) {
        if (!waitMs) {
            if (!g_pkDark) { g_pkDark = now ? now : 1; Log(RUN_CARDS_OWNER ": the pick cannot be shown now (no overlay): it waits, and it is in the menu"); }
            PkHide();             // drawn again from nothing
            g_pkPad.seen = false;  // a button that went down meanwhile takes nothing
            return true;
        }
        if (!g_pkDark) g_pkDark = now;
        if (now - g_pkDark > waitMs) { Log(RUN_CARDS_OWNER ": the pick cannot be shown (no overlay): the run goes on without it"); n3run::PickSkip(g_pk, fight); RunPickClose(); return false; }
        return true;
    }
    g_pkDark = 0;
    if (got >= 0 && RunPickTake(got)) return true;
    if (got == kSawAway) { PkHide(); return true; }  // another window, a menu
    PkView v = RunPickBlank();
    for (int i = 0; i < n3run::kPickOffer; ++i) { const n3run::PickFace f = n3run::PickFaceOf(g_pk, i); PkSet(v, i, f); }
    snprintf(v.head, sizeof v.head, "%s", g_pk.stage == n3run::kStWay ? "Choose your way" : g_pk.stage == n3run::kStTrade ? "The trader" : "Choose one");
    snprintf(v.next, sizeof v.next, "%s", next);
    snprintf(v.score, sizeof v.score, "Score %s  %s", n3run::PickScoreText(g_pk.score).c_str(), n3run::PickPctText(n3run::PickScorePct(n3run::PickSum(g_pk, fight))).c_str());
    snprintf(v.foot, sizeof v.foot, "Run code %05d", g_pk.code);
    std::string have = n3run::PickList(g_pk, fight);
    have = have.find('\n') == std::string::npos ? std::string() : "You have: " + have.substr(have.find('\n') + 1);
    for (size_t at; (at = have.find('\n')) != std::string::npos;) have.replace(at, 1, ", ");
    snprintf(v.list, sizeof v.list, "%s", have.c_str());
    RunPickShow(v);
    return true;
}

// ---- the run ----
void RunCardsBegin(bool on, int code, bool rooms) {  // rooms: a run of rooms (run_cards_rooms_calc.h); then PickRoom(g_pk, ...) at the start of each
    RunPickClose();
    ++g_pkRun;
    n3run::PickStart(g_pk, on, code);
    if (rooms) n3run::PickRooms(g_pk);
    InterlockedExchange(&g_pkArmHpPct, 0); InterlockedExchange(&g_pkArmKiRegen, 0);  // what the armour of the last run gave
    InterlockedExchange(&g_pkFresh, 1);
}
void RunCardsWon(int fight, uint64_t splitMs) {
    if (!g_pk.on) return;
    if (PkMoodCopy().run == g_pkRun) n3run::PickSettle(g_pk, PkMoodCopy(), fight);  // the last frames of the fight count too
    const int g = n3run::PickWon(g_pk, fight, splitMs);
    Log(RUN_CARDS_OWNER ": score +%d = %lld", g, (long long)g_pk.score);
}
void RunCardsDied(int fight) {
    if (PkMoodCopy().run == g_pkRun) n3run::PickSettle(g_pk, PkMoodCopy(), fight);
    n3run::PickDied(g_pk, fight);
}
