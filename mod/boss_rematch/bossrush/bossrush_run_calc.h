// bossrush_run_calc.h - Boss Rush run: the state machine (queued -> starting -> fighting -> next / done), the win / death observers and
// the time text. Pure, no game access: Nioh3BossRematch/tests/boss_rush_test.cpp. Driver: bossrush_driver.h.
//   win   = the script's BossBattleModeEnd (the hook Boss Matches already reads as the win) with no new BossBattleMode inside
//           kWinSettleMs (a multi-phase fight starts its next phase), or Nioh3Training's "boss defeated" bit (in-place swap / summon here).
//   death = the player's native DEAD status (the read the hosted transition cover already uses) going alive -> dead; it ends the run.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "bossrush_list_calc.h"  // kMaxEntries

namespace brush {

constexpr uint64_t kBetweenMs = 4000;         // after a kill: the player sees it before the next boss is requested
constexpr uint64_t kStartTimeoutMs = 120000;  // a posted boss that never starts ends the run (load + gate request fit easily)
constexpr uint64_t kWinSettleMs = 3000;       // a boss-mode end counts once no new boss mode began for this long

// ---- time text: "m:ss.t" under an hour, else "h:mm:ss" ----
inline const char* TimeText(uint64_t ms, char* buf, size_t n) {
    const uint64_t t = ms / 100, s = ms / 1000;
    if (s >= 3600) snprintf(buf, n, "%llu:%02llu:%02llu", (unsigned long long)(s / 3600), (unsigned long long)(s / 60 % 60), (unsigned long long)(s % 60));
    else snprintf(buf, n, "%llu:%02llu.%llu", (unsigned long long)(s / 60), (unsigned long long)(s % 60), (unsigned long long)(t % 10));
    return buf;
}

// ---- the run ----
enum Phase : int { kIdle = 0, kQueued = 1, kStarting = 2, kFighting = 3, kDone = 4 };
inline const char* PhaseName(int p) { return p == kIdle ? "idle" : p == kQueued ? "queued" : p == kStarting ? "starting" : p == kFighting ? "fighting" : p == kDone ? "done" : "?"; }
enum Outcome : int { kNone = 0, kCleared = 1, kDiedEnd = 2, kAborted = 3, kFailed = 4 };
struct Entry {
    std::string id, name;
    int row = -1;          // catalogue row index at the run's start (re-checked against the id before every request)
    uint64_t splitMs = 0;  // previous kill (or the run start) -> this kill
    int deaths = 0;
    bool cleared = false;
};
struct Run {
    Phase phase = kIdle;
    Outcome outcome = kNone;
    int cur = 0;
    int deaths = 0;
    std::vector<Entry> e;
    std::string label;
    std::string diff = "Default";  // difficulty name (Rush modifiers), shown in the overlay and the summary
    uint64_t t0 = 0, tEnd = 0, segT0 = 0, readyAt = 0, postAt = 0;
    char why[128] = "";
    int infHp = 0;  // N3HUD_INFHP_* bits: the player's Infinite health modes seen while the run was live (the end card says so)
    bool Active() const { return phase == kQueued || phase == kStarting || phase == kFighting; }
    int Total() const { return (int)e.size(); }
    int Cleared() const { int k = 0; for (const auto& x : e) k += x.cleared; return k; }
    uint64_t Elapsed(uint64_t now) const { return !t0 ? 0 : (phase == kDone ? tEnd : now) - t0; }
    uint64_t Segment(uint64_t now) const { return !segT0 || phase == kDone ? 0 : now - segT0; }
    const Entry* Current() const { return cur >= 0 && cur < (int)e.size() ? &e[(size_t)cur] : nullptr; }
};
inline void Finish(Run& r, Outcome o, uint64_t now, const char* why) {
    if (r.phase == kIdle || r.phase == kDone) return;
    r.phase = kDone;
    r.outcome = o;
    r.tEnd = now;
    snprintf(r.why, sizeof r.why, "%s", why ? why : "");
}
inline bool Begin(Run& r, std::vector<Entry> entries, const std::string& label, uint64_t now) {
    if (r.Active() || entries.empty() || (int)entries.size() > kMaxEntries) return false;
    r = Run{};
    r.e = std::move(entries);
    r.label = label;
    r.phase = kQueued;
    r.t0 = r.segT0 = r.readyAt = now ? now : 1;
    return true;
}
// the player's Infinite health mode (Nioh3Training PlayerCantDie: 0 off, 1 ON = no HP lost, 2 Can't die) while the run is live:
// remembered as bits for the end card. Returns true when this mode is new for the run (the driver logs it).
inline bool NoteInfHp(Run& r, int mode) {
    if (!r.Active() || mode < 1 || mode > 2) return false;
    const int bit = mode == 1 ? 1 : 2;
    if (r.infHp & bit) return false;
    r.infHp |= bit;
    return true;
}
// the driver may post the current boss now (it still checks the game's own gates)
inline bool WantPost(const Run& r, uint64_t now) { return r.phase == kQueued && now >= r.readyAt; }
inline void Posted(Run& r, uint64_t now) { if (r.phase == kQueued) { r.phase = kStarting; r.postAt = now; } }
inline void Started(Run& r) { if (r.phase == kStarting) r.phase = kFighting; }
// whole seconds left before the queued boss is requested (4..1 after a kill; 0 = due now / not queued)
inline int NextInSecs(const Run& r, uint64_t now) {
    return r.phase == kQueued && now < r.readyAt ? (int)((r.readyAt - now + 999) / 1000) : 0;
}
inline bool StartTimedOut(const Run& r, uint64_t now) { return r.phase == kStarting && now - r.postAt > kStartTimeoutMs; }
// the current boss died: split, then the next boss (after kBetweenMs) or the run is cleared
inline bool Won(Run& r, uint64_t now) {
    if (r.phase != kFighting && r.phase != kStarting) return false;
    Entry& x = r.e[(size_t)r.cur];
    x.cleared = true;
    x.splitMs = now - r.segT0;
    r.segT0 = now;
    if (++r.cur >= r.Total()) { r.cur = r.Total() - 1; Finish(r, kCleared, now, "every boss defeated"); return true; }
    r.phase = kQueued;
    r.readyAt = now + kBetweenMs;
    return true;
}
// the player died during the current boss: the run ends here, always ("Died to <boss> (k/N)"). A finished run never resumes, so the
// game's own retry or Training's auto-retry that follows cannot continue it (Won / Posted / Started do nothing once kDone).
inline bool Died(Run& r, uint64_t now) {
    if (r.phase != kFighting && r.phase != kStarting) return false;
    ++r.e[(size_t)r.cur].deaths;
    ++r.deaths;
    char w[128];
    snprintf(w, sizeof w, "Died to %.80s (%d/%d)", r.e[(size_t)r.cur].name.c_str(), r.cur + 1, r.Total());
    Finish(r, kDiedEnd, now, w);
    return true;
}
inline const char* OutcomeText(Outcome o) {
    return o == kCleared ? "Cleared" : o == kDiedEnd ? "Died" : o == kAborted ? "Ended" : o == kFailed ? "Stopped" : "";
}

// ---- observers ----
// BossBattleModeEnd count (ends) / BossBattleMode start count (fights) / boss mode open (active): true once per confirmed win.
struct WinWatch {
    long ends0 = 0, fightsAtEnd = 0;
    uint64_t endAt = 0;
    bool armed = false;
    void Arm(long ends) { ends0 = ends; endAt = 0; armed = true; }
    void Disarm() { armed = false; endAt = 0; }
    // hold: something still owns the fight (Training's multi-boss roster): the settle time starts again once it lets go
    bool Step(long ends, long fights, bool active, uint64_t now, uint64_t settleMs = kWinSettleMs, bool hold = false) {
        if (!armed) return false;
        if (!endAt && ends != ends0) { endAt = now ? now : 1; fightsAtEnd = fights; ends0 = ends; }
        if (!endAt) return false;
        if (fights != fightsAtEnd || active) { endAt = 0; ends0 = ends; return false; }  // the next phase began: still fighting
        if (ends != ends0 || hold) { ends0 = ends; endAt = now ? now : 1; return false; }  // another end, or held: settle again
        if (now - endAt < settleMs) return false;
        armed = false;
        endAt = 0;
        return true;
    }
};
// alive -> dead edge of a passive status read; unknown samples never count
struct DeathEdge {
    int last = -1;
    void Reset() { last = -1; }
    bool Step(bool known, bool notDead) {
        if (!known) return false;
        const int v = notDead ? 1 : 0;
        const bool edge = last == 1 && v == 0;
        last = v;
        return edge;
    }
};

// The queued boss waits on Boss Matches' own gates (the style meter result screen pauses the game, a Fight now attempt still open, a
// load, ...). Each new reason is logged once; the same reason held for kGateWaitMaxMs ends the run (the boss could not be requested).
// A paused game (result screen, pause menu) is the player's own time: it never times out.
constexpr uint64_t kGateWaitMaxMs = 90000;
struct GateWait {
    std::string why;
    uint64_t since = 0;
    void Reset() { why.clear(); since = 0; }
    // gate: the current reason (nullptr / "" = clear). changed: a new reason began (log it). true = held too long.
    bool Step(const char* gate, uint64_t now, bool* changed, bool paused = false) {
        *changed = false;
        if (!gate || !*gate) { Reset(); return false; }
        if (why != gate) { why = gate; since = now; *changed = true; return false; }
        if (paused) { since = now; return false; }
        return now - since >= kGateWaitMaxMs;
    }
};

}  // namespace brush
