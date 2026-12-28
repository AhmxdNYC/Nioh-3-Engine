// rl_fx.h - Roguelike: the rules of our own (rl_fx_calc.h) on the hits and the Ki of a fight. Through the Combat tool's stages, right behind the cards
// (common/run_cards_game.h), whose readings it uses: PkNow says whether a fight counts, PkActNow which move is on, g_pkHeal takes the health so that a card like
// No Healing still has the last word. Uses come back through the kit. Included inside the mod's namespace after rl_ports.h.
volatile LONG g_rlMine = 0;           // the run that is on is one with his own character
// THE question before every change to the character. A run with a class needs 1 (his things are put away), one with his own character 2: never the other one's answer
bool RlMayTouch() { return g_ports.hold.ready && g_ports.hold.ready(RL_OWNER) == (g_rlMine ? 2 : 1); }

// ---- his death: the run catches it, so the game's own death never begins (what the game does then with a player who is online belongs to him, not to a run) ----
// A hit that would kill leaves 1 health, everything after it does nothing, and the run ends (rl_driver.h RlWatch). Damage over time goes past the Combat tool: when the
// next tick would kill, that counts as the death too. NOT caught: a fall or a script that kills at once; then the game dies its own death and the run ends as before.
volatile LONG g_dieGate = 0;          // on from the arena until his own character is back
volatile LONG g_dieGot = 0;           // caught: 1 = seen, 2 = and healed
volatile LONG64 g_dieHit = 0;         // when he was hit last
volatile LONG g_meSafe = 0;           // he is on the way to an arena and sees nothing, or the first fight has not begun: no hit does anything to him
volatile LONG g_rlCalm = 0;           // a run is on and nobody fights: nothing takes health
void RlDieHit(void*, N3CbHpHit* h) {  // the last one in the stage: whatever saves him comes first
    if (h->dmg <= 0 || !(h->flags & N3CB_HIT_VIC_PLAYER)) return;
    if (g_meSafe || g_rlCalm) { h->dmg = 0; return; }
    InterlockedExchange64(&g_dieHit, (LONG64)GetTickCount64());
    static bool same = false;  // the hit caught before the game's decision comes by once more, before the damage
    const bool again = same && h->stage == N3CB_ADJUST;
    same = false;
    if (g_dieGot && !again) { h->dmg = 0; return; }
    uint64_t cur = 0, max = 0;
    if (!PkHpOf(h->hp, &cur, &max) || (uint64_t)h->dmg < cur) return;
    h->dmg = cur > 1 ? (int)(cur - 1) : 0;
    same = h->stage == N3CB_JUDGE;
    if (!InterlockedCompareExchange(&g_dieGot, 1, 0)) Log(RL_OWNER ": a deadly hit is caught: the run ends");
}
__attribute__((noinline)) uint64_t RlHeldFrame(uint64_t st, uint64_t hp, uint64_t max) {  // the game thread, every frame of a run. Returns his health
    static rl::FxHeld h; static uint64_t back = 0; static uint32_t at = 0;
    if (!at && g_ports.kit.lostAt) at = g_ports.kit.lostAt();
    if (!g_rlCalm && back) { Log(RL_OWNER ": %llu health was taken outside the fight (burning ground, poison), given back", (unsigned long long)back); back = 0; }
    if (!at || !RlMayTouch()) { h.on = false; return hp; }
    __try {
        volatile uint64_t* l = (volatile uint64_t*)(st + at); uint64_t lost = *l; const uint64_t was = hp;
        if (rl::FxHeldStep(h, g_rlCalm != 0, st, hp, lost, max, g_pkTook != 0)) { *l = lost; if (hp != was) PkWriteHp(st, hp); back += hp - was; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { h.on = false; }
    return hp;
}
void RlDieFrame(uint64_t t, uint64_t hp, uint64_t max) {  // the game thread, every frame of a run. hp 0: not readable, or he is dead already
    static uint64_t last = 0, tick = 0, tickAt = 0;
    const bool card = InterlockedExchange(&g_pkTook, 0) != 0, hit = t - (uint64_t)g_dieHit < 120;
    if (!hp || !max) { last = 0; return; }
    const uint64_t lost = last > hp && !card && !hit ? last - hp : 0;
    last = hp;
    if (lost && lost <= max / 10) { tick = lost; tickAt = t; }
    if (g_rlCalm && RlMayTouch()) tickAt = 0;  // RlHeldFrame gives it back: nobody dies on a page
    if (!g_dieGot && tickAt && t - tickAt < 1500 && hp <= tick) { tickAt = 0; InterlockedExchange(&g_dieGot, 1); Log(RL_OWNER ": the next tick of poison or fire would kill: the run ends"); }
    if (g_dieGot == 1 && RlMayTouch() && g_trips->refill_parts(RL_OWNER, N3REFILL_BODY) == 1) InterlockedExchange(&g_dieGot, 2);  // whatever still burns on the way out kills nobody
}
// ---- a boss: what he may take in a second, and nothing at all while he has just appeared (rl_driver_calc.h BossMost). The same answer in both stages ----
volatile LONG g_bossMost = 100;       // % of the whole health; 100 = no limit, or no boss here
volatile LONG64 g_bossCalmTo = 0;     // until then his hits do nothing
volatile LONG64 g_meBefore[2] = {};   // the player's most health in this half second and in the one before
void RlBossMostFrame(uint64_t t, uint64_t hp) {  // the game thread, every frame
    static uint64_t half = 0;
    if (t / 500 != half) { InterlockedExchange64(&g_meBefore[1], t / 500 == half + 1 ? g_meBefore[0] : 0); InterlockedExchange64(&g_meBefore[0], 0); half = t / 500; }
    if ((LONG64)hp > g_meBefore[0]) InterlockedExchange64(&g_meBefore[0], (LONG64)hp);
}
void RlBossHit(void*, N3CbHpHit* h) {
    if (h->dmg <= 0 || !(h->flags & N3CB_HIT_VIC_PLAYER) || (g_bossMost >= 100 && !g_bossCalmTo)) return;
    if ((LONG64)GetTickCount64() < g_bossCalmTo) { h->dmg = 0; return; }
    uint64_t cur = 0, max = 0;
    if (!PkHpOf(h->hp, &cur, &max)) return;
    h->dmg = rl::BossMostHit(h->dmg, cur, (uint64_t)(g_meBefore[0] > g_meBefore[1] ? g_meBefore[0] : g_meBefore[1]), max, (int)g_bossMost);
}
struct { volatile LONG64 hp; volatile LONG take; } g_fxBoss[2];  // the bosses that stand there (a hit's HP object), and how much of the player's damage reaches them, in %
int RlBossTake(uint64_t hp) { for (const auto& b : g_fxBoss) if (hp && (uint64_t)b.hp == hp) return (int)b.take; return 100; }

// ---- no one-hit death (rl_hard_calc.h kHitMost): on the easier difficulties one hit of a normal enemy takes at most a part of the full health. And what the hits of a room
// were, for the log: that is what the difficulty is tuned with. ----
volatile LONG g_hitMost = 0, g_hitN = 0, g_hitTop = 0, g_hitSum = 0, g_hitCut = 0;  // most: % of the full health, 0 = no limit; top, sum: 1/1000 of it
void RlHitsNew(int most) { InterlockedExchange(&g_hitMost, most); InterlockedExchange(&g_hitN, 0); InterlockedExchange(&g_hitTop, 0); InterlockedExchange(&g_hitSum, 0); InterlockedExchange(&g_hitCut, 0); }
void RlHitsSay() { Log(RL_OWNER ": he was hit %ld times, %ld %% of his full health in all, the hardest one %ld %% (%ld were cut to the limit)", (long)g_hitN, (long)g_hitSum / 10, (long)g_hitTop / 10, (long)g_hitCut); }
void RlHitCut(void*, N3CbHpHit* h) {
    uint64_t cur = 0, max = 0; const int most = (int)g_hitMost;
    if (most <= 0 || h->dmg <= 0 || !(h->flags & N3CB_HIT_VIC_PLAYER) || !PkHpOf(h->hp, &cur, &max) || !max) return;
    const int top = (int)(max * (uint64_t)most / 100);
    if (h->dmg > top) { h->dmg = top; if (h->stage == N3CB_ADJUST) InterlockedIncrement(&g_hitCut); }
}
void RlHitSeen(int part) { InterlockedIncrement(&g_hitN); InterlockedExchangeAdd(&g_hitSum, part); if (part > g_hitTop) InterlockedExchange(&g_hitTop, part); }
SRWLOCK g_fxLock = SRWLOCK_INIT;
rl::FxSet g_fxSet;                    // g_fxLock: the worker writes it, with g_fxNewRoom
rl::FxMind g_fxMind;                  // g_fxLock: the fight
bool g_fxNewRoom = false;
volatile LONG g_fxFoes = 0;           // enemies that stand there now
volatile LONG g_fxKi = 0, g_fxTools = 0, g_fxTalismans = 0, g_fxAny = 0, g_fxSpirit = 0;  // earned, not given yet: the frame gives it
volatile LONG g_fxStruck = 0;         // an enemy took Ki from the player since the last frame
struct RlFxLock { RlFxLock() { AcquireSRWLockExclusive(&g_fxLock); } ~RlFxLock() { ReleaseSRWLockExclusive(&g_fxLock); } };

volatile LONG g_rlKiPct = 100;        // his most Ki, % of the game's own: RlKiFrame writes it
void RlFxSet(const rl::Run& r, bool room) {  // the worker: the build changed, or a room begins
    const rl::FxSet s = rl::FxOf(r);
    InterlockedExchange(&g_pkArmHpPct, rl::FxMaxHpPct(s));
    InterlockedExchange(&g_pkArmKiRegen, rl::FxKiRegen(s));
    InterlockedExchange(&g_rlKiPct, s.kiPct);
    RlFxLock k;
    g_fxSet = s;
    if (room) g_fxNewRoom = true;
}
bool RlLabelHas(const PkAct& a, const char* word) {
    const int arm = PkArmOf(g_pkArm.load() >> 8);
    const char* s = AoBasicLabel(arm, a.id >= 0x6000, (uint16_t)a.id);
    return s && strstr(s, word);
}
rl::FxHitNow RlHitNow(uint64_t victim) {  // reads the game: never under the lock
    rl::FxHitNow h;
    const uint64_t me = PlayerChar(); uint64_t st = 0; PkBody b{};
    const PkAct* const a = PkActNow(g_pkFrames.load());
    const PkHandNow hand = PkHand(me);
    h.victim = victim; h.style = hand.style; h.place = hand.place; h.weapon = PkArmOf(hand.style * 2 + hand.place); h.foes = (int)g_fxFoes;
    if (PkRead(me, &st, &b) && b.max) h.hpPct = (int)(b.hp * 100 / b.max);
    if (!a) return h;
    const AoSkillName* s = AoSkill(a->word);
    h.thrown = PkThrows(a->act) || a->hits <= 0;  // the move that is on has no hit of its own: something that flies or lies there
    if (h.thrown) return h;
    if (s && (s->kind == AO_K_MA || s->kind == AO_K_TA)) h.skill = rl::ArtRoot((uint16_t)a->word);  // a level, a follow-up or another form counts as its art
    h.strong = !s && RlLabelHas(*a, "Strong"); h.quick = !s && !h.strong && RlLabelHas(*a, "Quick");
    return h;
}
void RlFxJudge(void*, N3CbHpHit* h) {
    PkLive n;
    if (h->dmg <= 0 || !PkOnPlayer(h->flags, h->attacker) || !PkNow(&n) || !n.fight) return;
    int pct; { RlFxLock k; pct = rl::FxTaken(g_fxSet); }
    if (pct != 100) h->dmg = n3run::PickScale(h->dmg, pct);
}
void RlFxAdjust(void*, N3CbHpHit* h) {
    PkLive n;
    if (h->dmg <= 0 || !PkNow(&n) || !n.fight) return;
    if (PkOnPlayer(h->flags, h->attacker)) {
        if (!n.judge) { int pct; { RlFxLock k; pct = rl::FxTaken(g_fxSet); } if (pct != 100) h->dmg = n3run::PickScale(h->dmg, pct); }
        return;
    }
    if (PkCoreHit(h)) { int pct; { RlFxLock k; pct = rl::FxCoreDealt(g_fxSet); } h->dmg = n3run::PickScale(n3run::PickScale(h->dmg, pct), RlBossTake(h->hp)); return; }
    if (!PkByPlayer(h->flags)) return;
    const rl::FxHitNow now = RlHitNow(h->hp);
    int pct;
    { RlFxLock k; pct = rl::FxDealt(g_fxSet, g_fxMind, now); }
    h->dmg = n3run::PickScale(n3run::PickScale(h->dmg, pct), RlBossTake(h->hp));
}
void RlFxKiScale(void*, N3CbKiHit* h) {
    PkLive n;
    if (!(h->amt > 0.f) || !PkNow(&n) || !n.fight) return;
    if (PkByPlayer(h->flags)) {
        int pct; { RlFxLock k; pct = rl::FxKiDealt(g_fxSet); }
        if (pct != 100) h->amt *= (float)pct / 100.f;
    } else if (PkOnPlayer(h->flags, h->attacker)) {
        int pct; { RlFxLock k; pct = rl::FxKiTaken(g_fxSet); }
        if (pct != 100) h->amt *= (float)pct / 100.f;
    }
}
void RlLearnHit(uint16_t art);  // rl_moves_read.h
void RlFxSeen(void*, N3CbHpHit* h) {
    PkLive n; uint64_t cur = 0, max = 0;
    if (h->dmg <= 0 || !PkNow(&n) || !n.fight) return;
    const bool known = PkHpOf(h->hp, &cur, &max);
    if (PkOnPlayer(h->flags, h->attacker)) {
        if (!known || !max) return;
        const int part = (int)(((uint64_t)h->dmg < cur ? (uint64_t)h->dmg : cur) * 1000 / max);
        RlHitSeen(part);
        RlFxLock k; rl::FxHurt(g_fxMind, part);
        return;
    }
    if (PkCoreHit(h)) { if (known && cur && (uint64_t)h->dmg >= cur) { int s; { RlFxLock k; s = rl::FxKillSpirit(g_fxSet); } if (s) InterlockedExchangeAdd(&g_fxSpirit, s); } return; }
    if (!PkByPlayer(h->flags)) return;
    const rl::FxHitNow now = RlHitNow(h->hp);
    RlLearnHit(now.skill);
    rl::FxGain g;
    { RlFxLock k; g = rl::FxAfter(g_fxSet, g_fxMind, now, known && cur && (uint64_t)h->dmg >= cur); }
    if (g.heal) InterlockedExchangeAdd(&g_pkHeal, g.heal);
    if (g.ki) InterlockedExchangeAdd(&g_fxKi, g.ki);
    if (g.tools) InterlockedExchangeAdd(&g_fxTools, g.tools);
    if (g.talismans) InterlockedExchangeAdd(&g_fxTalismans, g.talismans);
    if (g.any) InterlockedExchangeAdd(&g_fxAny, g.any);
    if (g.spirit) InterlockedExchangeAdd(&g_fxSpirit, g.spirit);
}
void RlFxKiSeen(void*, N3CbKiHit* h) { if (h->amt > 0.f && PkOnPlayer(h->flags, h->attacker)) InterlockedExchange(&g_fxStruck, 1); }
void RlFxUses(volatile LONG* n, int supply) {
    const LONG k = InterlockedExchange(n, 0);
    if (k <= 0 || !g_ports.kit.Here() || !RlMayTouch()) return;
    rl::Orders o; rl::Item it; bool done[rl::kOrdersMax] = {};
    it.kind = rl::kItSupply; it.supply = (int16_t)supply; it.amount = (int32_t)k; snprintf(it.name, sizeof it.name, "Use back"); o.Add(rl::kOpGive, it);
    g_ports.kit.act(o, done);
    static int lines; if (!done[0] && lines++ < 20) Log(RL_OWNER ": the kit gave no use back (kind %d)", supply);
}
// ---- his most Ki (rl_powers_calc.h KiMostStep). The game's own number in the status, right behind the Ki; only while his things are put away or the run is his own, and back to the game's own when it ends ----
__attribute__((noinline)) bool RlKiPut(uint64_t st, float max, float ki) { __try { *(volatile float*)(st + 0xB0) = max; *(volatile float*)(st + 0xAC) = ki; return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
volatile LONG g_rlKiOurs = 0;         // the number in the game is ours: the frame goes on until it is the game's own again
void RlKiFrame() {  // the game thread, every frame, also in the moments after a run
    static rl::KiMost w; static LONG said = 100;
    const LONG pct = RlMayTouch() ? g_rlKiPct : 100;
    if (pct == 100 && w.mine <= 0.f) return;
    const uint64_t me = PlayerChar(); uint64_t st = 0; PkBody b{};
    if (!PkRead(me, &st, &b)) return;
    const float want = rl::KiMostStep(w, me, b.kiMax, (int)pct); InterlockedExchange(&g_rlKiOurs, w.mine > 0.f);
    if (want <= 0.f) return;
    const float ki = b.kiMax > 0.f ? b.ki * want / b.kiMax : b.ki;  // he keeps his part of the bar
    const bool put = RlKiPut(st, want, ki > want ? want : ki);
    if (pct != said || !put) { said = pct; Log(RL_OWNER ": his most Ki: %.0f -> %.0f (%ld %% of the game's own)%s", b.kiMax, want, (long)pct, put ? "" : ", could not be written"); }
}
void RlFxFrame() {  // the game thread, every frame of a run
    static uint32_t evade = AO_ACT_NONE, lastCoreAct = AO_ACT_NONE; static double evadeAt = -1, lastCoreAt = -1;
    static ULONGLONG lastT = 0;
    const ULONGLONG nowT = GetTickCount64();
    const int dt = lastT && nowT - lastT < 1000 ? (int)(nowT - lastT) : 0;
    lastT = nowT;
    PkLive n;
    const uint64_t me = PlayerChar(); uint64_t st = 0; PkBody b{};
    const bool struck = InterlockedExchange(&g_fxStruck, 0) != 0;
    InterlockedExchange(&g_pkFoes, g_fxFoes > 0 ? g_fxFoes : 1);
    if (g_ports.kit.spiritHigh) InterlockedExchange(&g_pkSpiritHigh, g_ports.kit.spiritHigh() ? 1 : 0);
    if (!PkNow(&n) || !n.fight || !PkRead(me, &st, &b)) { InterlockedExchange(&g_fxKi, 0); InterlockedExchange(&g_fxSpirit, 0); InterlockedExchange(&g_pkSpiritFill, 0); RlFxLock k; g_fxMind.ki = -1; return; }
    const uint16_t usedTal = g_ports.kit.usedTalisman ? g_ports.kit.usedTalisman() : (uint16_t)0;
    const N3FramesApi* const f = g_pkFrames.load();
    const PkAct* const a = PkActNow(f);
    const PkHandNow hand = PkHand(me);
    bool attack = false, threwCore = false; int tools = 0, dodge = 0;
    if (a) {
        const AoSkillName* s = AoSkill(a->word);
        attack = s ? s->kind == AO_K_MA || s->kind == AO_K_TA : AoIsStrike(AoBasicLabel(PkArmOf(g_pkArm.load() >> 8), a->id >= 0x6000, (uint16_t)a->id)) != 0;
        if (SmDodgeRow(static_cast<const FmSlot*>(f->fp)[N3FR_PLAYER].ctrl, a->act, &dodge) && dodge && (a->act != evade || a->t0 != evadeAt)) { evade = a->act; evadeAt = a->t0; tools = -1; }
        if (PkThrows(a->act) && (a->act != lastCoreAct || a->t0 != lastCoreAt)) { lastCoreAct = a->act; lastCoreAt = a->t0; threwCore = true; }
    }
    float ki = (float)InterlockedExchange(&g_fxKi, 0) * b.kiMax / 1000.f;
    int coreSpirit = 0;
    {
        RlFxLock k;
        if (g_fxNewRoom) { rl::FxRoom(g_fxMind); g_fxNewRoom = false; }
        rl::FxTime(g_fxMind, dt);
        if (usedTal) rl::FxTalismanUsed(g_fxSet, g_fxMind, usedTal);
        if (threwCore) coreSpirit = rl::FxCoreSpirit(g_fxSet);
        rl::FxHand(g_fxMind, hand.style, hand.place, PkArmOf(hand.style * 2 + hand.place));
        if (tools < 0) tools = rl::FxEvade(g_fxSet);
        if (a) ki += rl::FxKi(g_fxSet, g_fxMind, a->act, a->t0, attack, b.ki, b.kiMax, struck);
        if (ki > 0.f && b.kiMax > 0.f) { const float v = b.ki + ki > b.kiMax ? b.kiMax : b.ki + ki; g_fxMind.ki = v; PkWriteKi(st, v); }
    }
    if (tools > 0) InterlockedExchangeAdd(&g_fxTools, tools);
    RlFxUses(&g_fxTools, rl::kSupOneTool); RlFxUses(&g_fxTalismans, rl::kSupOneTalisman); RlFxUses(&g_fxAny, rl::kSupOneAny);
    const LONG spiritPct = InterlockedExchange(&g_fxSpirit, 0) + InterlockedExchange(&g_pkSpiritFill, 0) + coreSpirit;
    if (spiritPct > 0 && g_ports.kit.Here() && RlMayTouch()) {
        rl::Orders o; rl::Item it; bool done[rl::kOrdersMax] = {};
        it.kind = rl::kItSupply; it.supply = rl::kSupGauge; it.amount = (int32_t)(spiritPct > 100 ? 100 : spiritPct); snprintf(it.name, sizeof it.name, "Spirit Gauge"); o.Add(rl::kOpGive, it);
        g_ports.kit.act(o, done);
    }
}
bool g_dieIn = false;  // the worker: a deadly hit can be caught
void RlFxHook() {  // the worker, once the first run begins
    static bool in;
    if (in || !g_combat) return;
    in = true;
    if (g_combat->hdr.version >= 4) g_combat->hp_add(N3CB_JUDGE, 52, RlFxJudge, nullptr, &g_pkGate, RL_OWNER);
    const int a = g_combat->hp_add(N3CB_ADJUST, 12, RlFxAdjust, nullptr, &g_pkGate, RL_OWNER), b = g_combat->hp_add(N3CB_OBSERVE, 62, RlFxSeen, nullptr, &g_pkGate, RL_OWNER),
              c = g_combat->ki_add(N3CB_OBSERVE, 62, RlFxKiSeen, nullptr, &g_pkGate, RL_OWNER);
    g_combat->ki_add(N3CB_SCALE, 62, RlFxKiScale, nullptr, &g_pkGate, RL_OWNER);
    const int d = g_combat->hdr.version >= 4 ? g_combat->hp_add(N3CB_JUDGE, 900, RlDieHit, nullptr, &g_dieGate, RL_OWNER) : 0, e = g_combat->hp_add(N3CB_ADJUST, 900, RlDieHit, nullptr, &g_dieGate, RL_OWNER);
    if (g_combat->hdr.version >= 4) g_combat->hp_add(N3CB_JUDGE, 890, RlHitCut, nullptr, &g_dieGate, RL_OWNER);
    g_combat->hp_add(N3CB_ADJUST, 890, RlHitCut, nullptr, &g_dieGate, RL_OWNER);
    Log(RL_OWNER ": the rules of the build: damage %d, hits %d, Ki %d; a deadly hit is caught: %d %d (0 = refused)", a, b, c, d, e);
    g_dieIn = e > 0;
    if (g_combat->hdr.version >= 4) g_combat->hp_add(N3CB_JUDGE, 880, RlBossHit, nullptr, &g_dieGate, RL_OWNER);  // before the deadly hit is looked at
    if (!g_combat->hp_add(N3CB_ADJUST, 880, RlBossHit, nullptr, &g_dieGate, RL_OWNER)) Log(RL_OWNER ": how much a boss may take at once cannot be limited");
}
