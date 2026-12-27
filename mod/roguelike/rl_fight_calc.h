// rl_fight_calc.h - Roguelike: the enemies of one room, without the game: where one may stand, who is still to come, stands, fell or got lost, when the next group is
// due and when the room is won. Part of rl_driver_calc.h, which includes it. Pure; tests: tests/rl_driver_calc_test.cpp.
#pragma once
#include <cmath>
#include "rl_rooms_calc.h"
#include "../shared/abi/combat_abi.h"
#include "../shared/abi/bosses_abi.h"

namespace rl {

// ---- places on the ground, cm. Heading in degrees as the game's camera has it: 0 = +z ----
struct Spot { float x = 0, y = 0, z = 0; };
inline float Flat(const Spot& a, const Spot& b) { const float x = a.x - b.x, z = a.z - b.z; return std::sqrt(x * x + z * z); }
inline Spot SpotAt(const Spot& me, float heading, float dist) { const float a = heading * 0.01745329252f; return {me.x + std::sin(a) * dist, me.y, me.z + std::cos(a) * dist}; }
inline float HeadingTo(const Spot& a, const Spot& b) { return std::atan2(b.x - a.x, b.z - a.z) * 57.29577951f; }
constexpr float kRoomToStand = 130.0f;  // two enemies closer than this stand in each other
// The heading nearest to the wanted one where nobody stands: 15 degrees more to one side and the other, all the way round.
inline float FreeHeading(const Spot& me, float want, float dist, const Spot* others, int n) {
    for (int k = 0; k < 24; ++k) {
        const float h = want + (k % 2 ? 1.0f : -1.0f) * (float)((k + 1) / 2) * 15.0f;
        const Spot s = SpotAt(me, h, dist); bool free = true;
        for (int i = 0; i < n && free; ++i) free = Flat(s, others[i]) >= kRoomToStand;
        if (free) return h;
    }
    return want;
}
inline float FreeDist(const Spot& me, float want, float dist, const Spot* others, int n) {  // a crowd may fill the whole ring: then nearer, then farther. Nowhere: as it was
    for (const float d : {dist, dist - kRoomToStand, dist + kRoomToStand, dist + 2 * kRoomToStand}) {
        if (d < 180.0f) continue;
        const Spot s = SpotAt(me, FreeHeading(me, want, d, others, n), d); bool free = true;
        for (int i = 0; i < n && free; ++i) free = Flat(s, others[i]) >= kRoomToStand;
        if (free) return d;
    }
    return dist;
}

// ---- the enemies of a room ----
enum FoeState : int { kFsFree = 0, kFsAsk, kFsComing, kFsHere, kFsDead, kFsLost };  // ask = to be asked for at askAt; lost = given up, it never counts again
constexpr int kFoesMax = 40, kTries = 3, kBossTries = 2, kBacks = 4;
constexpr uint64_t kComeMs = 40000, kClearMs = 1000;
struct FoeNow {
    int state = kFsFree;
    bool boss = false, lead = false;  // boss: a slot of the "bosses" service. lead: the elite or the boss of the room
    int kind = N3RK_NORMAL, mate = -1;  // mate: its partner, an index here
    uint32_t rules = 0, chr = 0;
    float dist = 0, angle = 0;        // from the player and where he looks
    int id = 0; uint32_t handle = 0;  // of the one asked for last
    int tries = 0, backs = 0;         // asked for in vain / brought back
    uint64_t askAt = 0, askedAt = 0;
    int hpPct = 100, restore = 0;     // restore: health in 1/1000 a new one starts with
    Spot at, anchor; bool placed = false;  // where it is, where it was when it last moved
    int group = 0; bool here = false; Spot spot;  // here: it comes at `spot`, where one of the group before fell
    int swaps = 0;                    // a boss: how many others came in his place
    int stillMs = 0, offMs = 0;
    int awayMs = 0, fars = 0; float nearest = 0;  // FoeAway: how long it is far off without coming nearer, how often it was brought back for that
    int quietMs = 0, quiets = 0, quietHp = 100;  // FightQuiet: since when nobody hit anybody, how often it was fetched for that, the health it had then
};
struct FightNow {
    Room room; FoeNow foe[kFoesMax]; int n = 0;
    bool came[kGroupsMax] = {};       // the group was asked for
    bool seen = false; int dead = 0;  // somebody stood there / how many fell
    uint64_t calmAt = 0;              // since when nobody is left
    int idleMs = 0, lastHp = -1, falls = 0;  // idle: no health was lost on either side. falls: a room that nobody came into was filled anew
    uint64_t nextAt = 0;              // no group before this
    int restMs = 0;                   // since when nobody is left of the last group
    int waveMs = 0;                   // a wave fight: how long the last group stands there
    Spot meAt; int moveMs = 0;        // FightQuiet: where the player was, and how long he still counts as looking for them
};
inline FoeNow* AddNow(FightNow& f, uint32_t chr, int kind, float dist, float angle, uint64_t askAt) {
    if (f.n >= kFoesMax) return nullptr;
    FoeNow& e = f.foe[f.n++];
    e = FoeNow{}; e.state = kFsAsk; e.chr = chr; e.kind = kind; e.dist = dist; e.angle = angle; e.askAt = askAt;
    return &e;
}
inline int LeadOf(const FightNow& f) { for (int i = 0; i < f.n; ++i) if (f.foe[i].lead) return i; return -1; }
inline uint32_t RulesOf(int rule) { return rule == kPartner ? N3ER_PARTNER : rule == kRushesTwice ? N3ER_TWICE : rule == kWakesAgain ? N3ER_SECOND : rule == kRisesAgain ? N3ER_RISES : 0u; }  // kCallsHelp is a group of the room
inline void AddGroup(FightNow& f, int g, uint64_t now) {
    const Group& q = f.room.group[g];
    f.came[g] = true; f.waveMs = 0;
    const int before = f.n; int fell = 0;
    for (int i = 0; i < q.n; ++i) {
        const bool lead = f.room.type == kElite && g == 0 && i == 0;
        FoeNow* e = AddNow(f, q.s[i].chr, lead ? N3RK_ELITE : N3RK_NORMAL, q.s[i].dist, q.s[i].angle, now);
        if (!e) return;
        e->lead = lead; e->group = g;
        if (q.s[i].dist <= 0) {  // where the next one of the group before fell; when that is not known: near the player
            e->dist = 300;
            while (fell < before && !(f.foe[fell].group == g - 1 && f.foe[fell].placed)) ++fell;
            if (fell < before) { e->here = true; e->spot = f.foe[fell++].at; }
        }
        if (f.room.fight >= 0 && g && AmbushAt(f.room.fight).rage && LeadOf(f) >= 0) { e->rules = N3ER_PARTNER; e->mate = LeadOf(f); }  // the twin: faster, because the first one is dead
        if (lead) e->rules = RulesOf(f.room.rule);
        const int l = LeadOf(f);
        if (f.room.rule == kPartner && l >= 0 && f.foe[l].mate < 0 && !lead) { e->rules = N3ER_PARTNER; e->mate = l; f.foe[l].mate = f.n - 1; }
    }
}
inline void FightStart(FightNow& f, const Room& r, uint64_t now) {
    f = FightNow{}; f.room = r;
    if (r.type == kBoss) if (FoeNow* b = AddNow(f, r.bossChr, N3RK_BOSS, r.bossDist, r.mate >= 0 ? -25.0f : 0.0f, now)) b->boss = b->lead = true;
    if (r.mate >= 0) if (FoeNow* b = AddNow(f, r.mateChr, N3RK_BOSS, r.bossDist, 25.0f, now)) b->boss = true;
    for (int g = 0; g < r.nGroups; ++g) if (r.group[g].when == kAtStart) AddGroup(f, g, now);
}
inline int LeftNow(const FightNow& f) { int n = 0; for (int i = 0; i < f.n; ++i) n += f.foe[i].state >= kFsAsk && f.foe[i].state <= kFsHere; return n; }
inline int HereNow(const FightNow& f) { int n = 0; for (int i = 0; i < f.n; ++i) n += f.foe[i].state == kFsHere; return n; }
inline int ComingNow(const FightNow& f) { int n = 0; for (int i = 0; i < f.n; ++i) n += f.foe[i].state == kFsComing; return n; }
// the group that is due now, or -1. Those who are still on their way count as alive.
inline int GroupDue(const FightNow& f, uint64_t now) {
    if (now < f.nextAt) return -1;
    const int left = LeftNow(f), l = LeadOf(f);
    for (int g = 0; g < f.room.nGroups; ++g) {
        if (f.came[g]) continue;
        const Group& q = f.room.group[g];
        if (f.room.hard.pauseMs && q.when != kLeaderHalf && q.when != kAtStart) return !left && f.restMs >= f.room.hard.pauseMs ? g : -1;  // a warm-up room: a breath between the groups
        if (q.when == kWhenTrig) {  // a wave fight: as AmbushDue, with who is really there
            if (!left) return g;
            if (left + q.n > f.room.most || f.n <= 0) return -1;  // no room: it waits
            const int last = f.room.group[g - 1].n; const FoeNow& a = f.foe[0];
            if (q.trig.seconds && f.waveMs >= q.trig.seconds * 1000) return g;
            if (q.trig.trig == kTrigHalf) return f.dead > 0 && left * 2 <= last ? g : -1;
            return q.trig.trig == kTrigFirstHurt && ((a.state == kFsHere && a.hpPct <= q.trig.value) || a.state == kFsDead || a.state == kFsLost) ? g : -1;
        }
        if (q.when == kLeaderHalf) { if (l >= 0 && f.foe[l].state == kFsHere && f.foe[l].hpPct <= 50 && f.foe[l].hpPct > 0) return g; continue; }
        return q.when == kAtStart || ((f.seen || !left) && left <= q.left) ? g : -1;  // one after the other
    }
    return -1;
}
inline bool MoreComes(const FightNow& f) { for (int g = 0; g < f.room.nGroups; ++g) if (!f.came[g] && f.room.group[g].when != kLeaderHalf) return true; return false; }  // help nobody called for does not come

inline void FightClock(FightNow& f, int dt) {  // dt 0 while the game is paused. Runs once all of the last group stand there
    f.restMs = LeftNow(f) ? 0 : f.restMs + dt;
    for (int i = 0; i < f.n; ++i) if (f.foe[i].state == kFsAsk || f.foe[i].state == kFsComing) return;
    if (f.seen) f.waveMs += dt;
}

// ---- one enemy, every pass ----
struct Report { bool known = false; int state = 0; uint32_t handle = 0; bool missing = false; };  // N3_BS_* of the Bosses tool. missing: this game has no such character
inline void AskAgain(FoeNow& e, uint64_t at) { e.state = kFsAsk; e.askAt = at; e.id = 0; e.handle = 0; e.placed = false; e.stillMs = e.offMs = e.quietMs = e.awayMs = 0; }
// It could not come, or was lost too often. A boss: another one of his strength (Room.spare), and when none of them comes a strong
// enemy in his place, so the run goes on. The second of two bosses is left out.
inline void GiveUp(FoeNow& e, const Room& r, uint64_t now) {
    if (!e.boss) { e.state = kFsLost; e.id = 0; e.handle = 0; return; }
    if (!e.lead) { e.state = kFsLost; e.id = 0; e.handle = 0; return; }
    const int lead = e.lead, mate = e.mate, k = e.swaps;
    if (k < 2) { e = FoeNow{}; e.boss = true; e.kind = N3RK_BOSS; e.chr = r.spare[k]; e.dist = r.bossDist; e.swaps = k + 1; }
    else { e = FoeNow{}; e.kind = N3RK_ELITE; e.chr = FoeAt(6).chr; e.dist = 300; }
    e.lead = lead != 0; e.mate = mate; AskAgain(e, now + 500);
}
inline void NotHere(FoeNow& e, const Room& r, uint64_t now) {  // it will never come: left out. The elite of the room: another one in its place
    if (e.boss || !e.lead || e.chr == FoeAt(6).chr) { GiveUp(e, r, now); return; }
    e.chr = FoeAt(6).chr; e.tries = 0; AskAgain(e, now + 300);
}
inline void Failed(FoeNow& e, const Room& r, uint64_t now) {  // asked for in vain
    if (++e.tries >= (e.boss ? kBossTries : kTries)) { NotHere(e, r, now); return; }
    AskAgain(e, now + 700);
}
inline void BringBack(FoeNow& e, const Room& r, uint64_t now, bool away = false) {  // it stands somewhere useless or is gone without having died: a new one with the health it had
    if (away) ++e.fars;  // it is no loss for the room: FoeAway counts
    else if (++e.backs > kBacks) { GiveUp(e, r, now); return; }
    e.restore = e.hpPct > 0 && e.hpPct < 100 ? e.hpPct * 10 : 0;
    AskAgain(e, now + 700);
}
enum Saw : int { kSawSame = 0, kSawCame, kSawFell, kSawBack, kSawLate, kSawFailed, kSawGone };  // late: it takes too long, the caller takes it out
inline int FoeSee(FightNow& f, int i, const Report& p, uint64_t now) {
    FoeNow& e = f.foe[i];
    if (e.state < kFsComing || e.state == kFsLost) return kSawSame;
    if (p.known && p.handle) e.handle = p.handle;
    const int s = p.known ? p.state : N3_BS_GONE;
    if (e.state == kFsDead) {
        if (!p.known || s != N3_BS_ALIVE) return kSawSame;  // its body may be gone by now
        e.state = kFsHere; --f.dead; return kSawBack;       // it got up again
    }
    if (s == N3_BS_LOADING) { if (now - e.askedAt < kComeMs) return kSawSame; Failed(e, f.room, now); return kSawLate; }
    if (s == N3_BS_ALIVE) { if (e.state == kFsHere) return kSawSame; e.state = kFsHere; f.seen = true; return kSawCame; }
    if (s == N3_BS_DEAD || (e.state == kFsHere && e.hpPct <= 0)) { e.state = kFsDead; e.hpPct = 0; ++f.dead; f.seen = true; return kSawFell; }
    if (p.missing && !e.boss && e.state == kFsComing) { NotHere(e, f.room, now); return kSawFailed; }
    if (s == N3_BS_FAILED || e.state == kFsComing) { Failed(e, f.room, now); return kSawFailed; }
    BringBack(e, f.room, now);
    return kSawGone;
}
// Is it of no use where it is? From 6 m a lone enemy only idles, one below or above cannot be reached, one inside a wall never gets hit.
// dt = 0 while the game is paused. true = take it out and bring it back near the player.
inline bool FoeStuck(FightNow& f, int i, const Spot& me, int dt) {
    FoeNow& e = f.foe[i];
    if (e.state != kFsHere || !e.placed || dt <= 0) return false;
    if (Flat(e.at, e.anchor) > 100.0f) { e.anchor = e.at; e.stillMs = 0; } else e.stillMs += dt;
    const float d = Flat(e.at, me), up = std::fabs(e.at.y - me.y);
    if (up > 500.0f && d < 3000.0f) e.offMs += dt; else e.offMs = 0;
    const float far_ = LeftNow(f) > 2 || f.room.fight >= 0 ? kFightFar + 300.0f : 700.0f;  // in a crowd one may well stand back and wait for its turn
    return (d > (e.boss ? 1500.0f : far_) && e.stillMs >= (e.boss ? 20000 : 12000)) || e.offMs >= 10000 || (f.idleMs >= 90000 && (d > 450.0f || f.idleMs >= 180000));
}
// Far away, and for kAwayMs not nearer by a metre, whether it stands or walks about there (a Kappa did that for a minute): it is brought near the player with the health it has.
// One that comes is left alone. kFarTries times, and none of them costs the room an enemy; then only FoeStuck and FightQuiet look after it.
constexpr int kAwayMs = 8000, kFarTries = 4;
inline bool FoeAway(FightNow& f, int i, const Spot& me, int dt) {
    FoeNow& e = f.foe[i];
    if (e.state != kFsHere || !e.placed || e.boss || dt <= 0 || e.fars >= kFarTries) return false;
    const float d = Flat(e.at, me);
    if (d <= (LeftNow(f) > 2 || f.room.fight >= 0 ? kFightFar + 300.0f : 1000.0f)) { e.awayMs = 0; return false; }
    if (!e.awayMs || d < e.nearest - 100.0f) { e.nearest = d; e.awayMs = 0; }
    e.awayMs += dt;
    return e.awayMs >= kAwayMs;
}
// No room waits for ever for one that cannot be reached, wherever it is and however it moves: when only enemies are left that for kQuietMs neither lost health nor
// (as far as can be told) took any from the player, they are fetched to a free place near him; after kQuietTries times they count as fallen. A boss never does:
// another one comes instead. Only while the player walks about: one who stands and waits loses no enemy.
constexpr int kQuietMs = 45000, kQuietTries = 2, kLooksMs = 5000;
inline void FightQuiet(FightNow& f, const Spot& me, bool hurt, int dt) {  // every pass; hurt: the player lost health
    if (Flat(me, f.meAt) > 100.0f) { f.meAt = me; f.moveMs = kLooksMs; }
    for (int i = 0; i < f.n; ++i) {
        FoeNow& e = f.foe[i];
        if (e.state != kFsHere) continue;
        const bool hit = e.hpPct < e.quietHp - 1;  // one point may be the rounding of a health that was given back
        if (hit || e.hpPct > e.quietHp) e.quietHp = e.hpPct;
        if (hit || hurt) e.quietMs = e.quiets = 0; else if (f.moveMs > 0) e.quietMs += dt;
    }
    f.moveMs = f.moveMs > dt ? f.moveMs - dt : 0;
}
inline bool OnlyQuiet(const FightNow& f) {
    int n = 0;
    for (int i = 0; i < f.n; ++i) {
        const FoeNow& e = f.foe[i];
        if (e.state == kFsComing || (e.state == kFsHere && e.quietMs < kQuietMs)) return false;  // kFsAsk: it may wait for room until these are gone
        n += e.state == kFsHere;
    }
    return n > 0;
}
enum Fetch : int { kFetched = 0, kCounted, kOther };
inline int FoeFetch(FightNow& f, int i, uint64_t now) {  // one of those; the caller has taken it out
    FoeNow& e = f.foe[i];
    if (e.quiets < kQuietTries) {
        ++e.quiets; e.quietHp = e.hpPct; e.here = false; e.dist = 250;
        e.restore = e.hpPct > 0 && e.hpPct < 100 ? e.hpPct * 10 : 0;
        AskAgain(e, now + 700); return kFetched;
    }
    if (e.boss) { GiveUp(e, f.room, now); return kOther; }
    e.state = kFsDead; e.hpPct = 0; e.id = 0; e.handle = 0; e.placed = false; ++f.dead;  // placed: nobody comes where it was
    return kCounted;
}
enum Won : int { kNotYet = 0, kWon, kNobodyCame };
inline int FightOver(FightNow& f, uint64_t now) {
    if (LeftNow(f) || MoreComes(f)) { f.calmAt = 0; return kNotYet; }
    if (!f.calmAt) f.calmAt = now ? now : 1;
    if (now - f.calmAt < kClearMs) return kNotYet;
    return f.dead > 0 ? kWon : kNobodyCame;
}
// Nobody of this room could be made: once more with a common enemy that was not among them.
inline bool FightRefill(FightNow& f, uint64_t now) {
    if (f.falls++) return false;
    for (bool& c : f.came) c = true;
    int k = 0; for (bool was = true; was && k < kFoes - 1; k += was) { was = false; for (int i = 0; i < f.n; ++i) was = was || f.foe[i].chr == FoeAt(k).chr; }
    f.n = 0; f.calmAt = 0;
    AddNow(f, FoeAt(k).chr, N3RK_NORMAL, 260, -30, now); AddNow(f, FoeAt(k).chr, N3RK_NORMAL, 260, 30, now);
    return true;
}

}  // namespace rl
