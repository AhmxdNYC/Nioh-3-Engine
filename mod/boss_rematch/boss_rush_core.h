// boss_rush_core.h - Boss Rush v1, the pure parts (no game calls, no Windows types): presets derived from the loaded catalogue
// rows, the custom list (parse / join / edit), the state file text, the run state machine and the win / death observers.
// The game-facing driver is boss_rematch/menu/boss_rush_menu.h; tests: Nioh3BossRematch/tests/boss_rush_test.cpp.
//
// A run fights its bosses one after another with the existing Boss Matches "Fight now (in the arena)" request (kReqFight): the driver
// posts the next boss only when the same gates the menu uses are clear (Gates(), no request pending), so nothing here writes game memory.
//   win   = the script's BossBattleModeEnd (the hook Boss Matches already reads as the win) with no new BossBattleMode inside
//           kWinSettleMs (a multi-phase fight starts its next phase), or Nioh3Training's "boss defeated" bit for an in-place swap.
//   death = the player's native DEAD status (the read the hosted transition cover already uses) going alive -> dead.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "rematch_core.h"
#include "../shared/rush_mods.h"  // the Training ABI + the speed event timer (Nioh3Training_RushSet)

namespace brush {

constexpr int kMaxEntries = 32;               // custom list cap (and the run's)
constexpr size_t kIdMax = 23;                 // rcore::Row::id is char[24]
constexpr uint64_t kBetweenMs = 4000;         // after a kill: the player sees it before the next boss is requested
constexpr uint64_t kStartTimeoutMs = 120000;  // a posted boss that never starts ends the run (load + gate request fit easily)
constexpr uint64_t kWinSettleMs = 3000;       // a boss-mode end counts once no new boss mode began for this long

// ---- ids and the custom list ----
inline bool ValidId(const std::string& id) {
    if (id.empty() || id.size() > kIdMax) return false;
    for (char c : id)
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    return true;
}
// '|' ',' ';' or white space separate ids. Invalid tokens and repeats are dropped; at most kMaxEntries are kept.
inline std::vector<std::string> ParseList(const std::string& text) {
    std::vector<std::string> out;
    std::string tok;
    auto flush = [&]() {
        if (!tok.empty() && ValidId(tok) && (int)out.size() < kMaxEntries) {
            bool dup = false;
            for (const auto& s : out) dup |= s == tok;
            if (!dup) out.push_back(tok);
        }
        tok.clear();
    };
    for (char c : text) {
        if (c == '|' || c == ',' || c == ';' || c == ' ' || c == '\t' || c == '\r' || c == '\n') flush();
        else tok += c;
    }
    flush();
    return out;
}
inline std::string JoinList(const std::vector<std::string>& ids) {
    std::string s;
    for (const auto& id : ids) {
        if (!ValidId(id)) continue;
        if (!s.empty()) s += '|';
        s += id;
    }
    return s;
}
inline int IndexOf(const std::vector<std::string>& ids, const std::string& id) {
    for (size_t i = 0; i < ids.size(); ++i) if (ids[i] == id) return (int)i;
    return -1;
}
enum AddResult : int { kAdded = 0, kAddFull = 1, kAddDup = 2, kAddBad = 3 };
inline int AddEntry(std::vector<std::string>& ids, const std::string& id) {
    if (!ValidId(id)) return kAddBad;
    if (IndexOf(ids, id) >= 0) return kAddDup;
    if ((int)ids.size() >= kMaxEntries) return kAddFull;
    ids.push_back(id);
    return kAdded;
}
inline bool RemoveAt(std::vector<std::string>& ids, int i) {
    if (i < 0 || i >= (int)ids.size()) return false;
    ids.erase(ids.begin() + i);
    return true;
}
// moves entry i one place (dir < 0 earlier, > 0 later); returns its new index (unchanged at an end, -1 for a bad index)
inline int MoveAt(std::vector<std::string>& ids, int i, int dir) {
    if (i < 0 || i >= (int)ids.size()) return -1;
    const int j = dir < 0 ? i - 1 : dir > 0 ? i + 1 : i;
    if (j < 0 || j >= (int)ids.size() || j == i) return i;
    std::swap(ids[(size_t)i], ids[(size_t)j]);
    return j;
}

// ---- presets: derived from the catalogue rows Boss Matches loaded, never a hand-written id list ----
enum Preset : int { kStory = 0, kDlc = 1, kGauntlet = 2, kCustom = 3, kPresetCount = 4 };
inline const char* PresetName(int p) {
    static const char* const n[] = {"Main story", "DLC bosses", "Gauntlet", "Custom"};
    return p >= 0 && p < kPresetCount ? n[p] : "?";
}
inline const char* PresetKey(int p) {
    static const char* const n[] = {"story", "dlc", "gauntlet", "custom"};
    return p >= 0 && p < kPresetCount ? n[p] : "story";
}
inline bool IsDlcRegion(const char* region) { return region && strstr(region, "DLC") != nullptr; }
// one named boss: no "A & B" pair and not a truncated multi-boss name ("A & B & C...")
inline bool SingleBoss(const rcore::Row& r) { return !strstr(r.name, " & ") && !strstr(r.name, "..."); }
// a preset entry: a replayable mission with a Fight now start point and no known live problem (the catalogue warning column)
inline bool PresetCandidate(const rcore::Row& r) {
    return r.route == rcore::kR && r.missionId && r.fightStart && !r.warning[0] && r.id[0];
}
inline bool ClassIs(const rcore::Row& r, const char* c) { return !strcmp(r.missionClass, c); }
// Main story: the prologue, then every base-game 'main' mission in catalogue order (tools/rematch_catalog.py sorts by its era list).
// DLC bosses: every 'main' mission of a DLC region, catalogue order.
// Gauntlet: a short run, the last single-boss 'main' fight of each base-game era (catalogue order).
inline std::vector<std::string> PresetIds(int preset, const std::vector<rcore::Row>& rows) {
    std::vector<std::string> out;
    auto push = [&](const rcore::Row& r) { if ((int)out.size() < kMaxEntries && IndexOf(out, r.id) < 0) out.push_back(r.id); };
    if (preset == kStory) {
        for (const auto& r : rows) if (PresetCandidate(r) && !IsDlcRegion(r.region) && ClassIs(r, "prologue")) push(r);
        for (const auto& r : rows) if (PresetCandidate(r) && !IsDlcRegion(r.region) && ClassIs(r, "main")) push(r);
    } else if (preset == kDlc) {
        for (const auto& r : rows) if (PresetCandidate(r) && IsDlcRegion(r.region) && ClassIs(r, "main")) push(r);
    } else if (preset == kGauntlet) {
        std::vector<std::string> regions;
        std::vector<int> last;
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto& r = rows[i];
            if (!PresetCandidate(r) || IsDlcRegion(r.region) || !ClassIs(r, "main") || !SingleBoss(r)) continue;
            const int k = IndexOf(regions, r.region);
            if (k < 0) { regions.push_back(r.region); last.push_back((int)i); }
            else last[(size_t)k] = (int)i;
        }
        for (int i : last) push(rows[(size_t)i]);
    }
    return out;
}

// ---- difficulty (Rush modifiers: speed events, health, damage, momentum, move cancelling) ----
enum Difficulty : int { kDiffDefault = 0, kDiffVeteran = 1, kDiffDemon = 2, kDiffNightmare = 3, kDiffCustom = 4, kDiffCount = 5 };
inline const char* DiffName(int d) {
    static const char* const n[kDiffCount] = {"Default", "Veteran", "Demon", "Nightmare", "Custom"};
    return d >= 0 && d < kDiffCount ? n[d] : "?";
}
inline const char* DiffKey(int d) {
    static const char* const n[kDiffCount] = {"default", "veteran", "demon", "nightmare", "custom"};
    return d >= 0 && d < kDiffCount ? n[d] : "default";
}
// The slider values (Custom shows every one; a preset fills them in). Speeds in %, weights relative, chance in % per check.
enum ModField : int {
    kMChance = 0, kMEnrage, kMFastW, kMFastPct, kMSlowW, kMSlowPct, kMOdW, kMOdPct, kMOdSec, kMTempoW,
    kMHpPct, kMDmgPct, kMMomDmg, kMMomSpd, kMRecovery, kModCount
};
struct ModSpec { const char* key; const char* label; int lo, hi, step, def; const char* unit; };
inline const ModSpec& ModInfo(int f) {
    static const ModSpec k[kModCount] = {
        {"chance", "Event chance per check", 0, 100, 5, 0, "%"},
        {"enrage", "Enrage under 40% HP: extra chance", 0, 50, 5, 0, "%"},
        {"fast_w", "Faster: weight", 0, 100, 5, 0, ""},
        {"fast_pct", "Faster: speed", 100, 150, 5, 100, "%"},
        {"slow_w", "Slower: weight", 0, 100, 5, 0, ""},
        {"slow_pct", "Slower: speed", 50, 100, 5, 100, "%"},
        {"od_w", "Overdrive: weight", 0, 100, 5, 0, ""},
        {"od_pct", "Overdrive: speed", 100, 150, 5, 100, "%"},
        {"od_sec", "Overdrive: up to (s)", 2, 15, 1, 6, " s"},
        {"tempo_w", "Tempo shift: weight (slow dip, then fast)", 0, 100, 5, 0, ""},
        {"hp_pct", "Boss health", 100, 150, 5, 100, "%"},
        {"dmg_pct", "Boss damage", 50, 250, 10, 100, "%"},
        {"mom_dmg", "Momentum: boss damage per later boss", 0, 10, 1, 0, "%"},
        {"mom_spd", "Momentum: boss speed per later boss", 0, 5, 1, 0, "%"},
        {"recovery", "Move cancelling (decide frame; lower = sooner)", 30, 100, 5, 100, "%"},
    };
    return k[f >= 0 && f < kModCount ? f : 0];
}
struct Mods { int v[kModCount]; };
inline int ClampMod(int f, int x) { const ModSpec& m = ModInfo(f); return x < m.lo ? m.lo : x > m.hi ? m.hi : x; }
inline Mods ClampMods(Mods m) { for (int f = 0; f < kModCount; ++f) m.v[f] = ClampMod(f, m.v[f]); return m; }
inline Mods DiffMods(int d) {
    //                       chance enrage fastW fast% slowW slow% odW od% odS tempoW  hp%  dmg% momD momS recov
    static const int t[4][kModCount] = {
        /* Default   */ {     0,     0,    0, 100,    0, 100,   0, 100,  6,     0,  100, 100,   0,   0, 100},
        /* Veteran   */ {    15,     0,   50, 120,   35,  85,   0, 100,  6,    15,  105, 120,   0,   0,  85},
        /* Demon     */ {    30,    15,   45, 130,   25,  75,  12, 125,  6,    18,  110, 140,   2,   0,  70},
        /* Nightmare */ {    45,    15,   40, 135,   25,  70,  15, 135,  8,    20,  120, 160,   3,   1,  50},
    };
    Mods m{};
    const int i = d >= 0 && d < 4 ? d : 0;
    for (int f = 0; f < kModCount; ++f) m.v[f] = t[i][f];
    return ClampMods(m);
}
inline bool ModsStock(const Mods& m) {
    const Mods d = DiffMods(kDiffDefault);
    return m.v[kMChance] == 0 && (m.v[kMEnrage] == 0) && m.v[kMHpPct] == 100 && m.v[kMDmgPct] == 100 && m.v[kMMomDmg] == 0 && m.v[kMMomSpd] == 0 &&
           m.v[kMRecovery] == d.v[kMRecovery];
}
inline std::string ModsText(const Mods& m) {
    std::string t;
    for (int f = 0; f < kModCount; ++f) { if (f) t += ','; t += std::to_string(m.v[f]); }
    return t;
}
// "a,b,c..." -> mods (missing / bad numbers keep the given defaults, every value clamped)
inline Mods ModsParse(const std::string& text, Mods def) {
    size_t at = 0;
    for (int f = 0; f < kModCount && at <= text.size(); ++f) {
        const size_t end = text.find(',', at);
        const std::string tok = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        char* stop = nullptr;
        const long v = tok.empty() ? 0 : std::strtol(tok.c_str(), &stop, 10);
        if (!tok.empty() && stop && *stop == 0) def.v[f] = (int)v;
        if (end == std::string::npos) break;
        at = end + 1;
    }
    return ClampMods(def);
}
// The Training config for the k-th boss of the run (0-based): momentum adds k steps of damage and speed. on = 0 when it changes nothing.
inline N3RushCfg BuildRushCfg(const Mods& in, int k, uint32_t seed) {
    const Mods m = ClampMods(in);
    if (k < 0) k = 0;
    N3RushCfg c;
    std::memset(&c, 0, sizeof c);
    c.size = (int)sizeof c; c.version = N3RUSH_VERSION;
    c.basePct = N3RushClampSpeed(100 + k * m.v[kMMomSpd]);
    c.chancePct = m.v[kMChance];
    c.enrageHpPct = m.v[kMEnrage] ? 40 : 0; c.enrageAddPct = m.v[kMEnrage];
    c.fastW = m.v[kMFastW]; c.fastPct = m.v[kMFastPct]; c.fastMinMs = 1500; c.fastMaxMs = 3000;
    c.slowW = m.v[kMSlowW]; c.slowPct = m.v[kMSlowPct]; c.slowMinMs = 1500; c.slowMaxMs = 3000;
    c.odW = m.v[kMOdW]; c.odPct = m.v[kMOdPct]; c.odMaxMs = m.v[kMOdSec] * 1000; c.odMinMs = c.odMaxMs * 2 / 3; c.odCoolMs = 10000;
    c.tempoW = m.v[kMTempoW]; c.tempoSlowPct = 70; c.tempoSlowMs = 400; c.tempoFastPct = 140; c.tempoFastMs = 800;
    c.hpPct = m.v[kMHpPct];
    c.dmgPct = m.v[kMDmgPct] + k * m.v[kMMomDmg];
    c.recoveryPct = m.v[kMRecovery];
    c.seed = seed;
    c.on = 1;
    N3RushSanitize(&c);
    c.on = !(ModsStock(m) && c.basePct == 100) ? 1 : 0;
    return c;
}

// ---- persisted settings (Nioh3BossRematch_bossrush.txt beside the ini) ----
// A death always ends the run (no setting): an "on_death=" line left by v1 is read and ignored.
struct Settings {
    std::vector<std::string> custom;
    int preset = kStory;
    int difficulty = kDiffDefault;
    Mods mods = DiffMods(kDiffDefault);  // the slider values (a preset's own values unless Custom)
    bool overlay = true;
};
inline std::string SaveText(const Settings& s) {
    std::string t = "# Nioh3BossRematch Boss Rush (written by the mod menu)\n";
    t += "preset="; t += PresetKey(s.preset); t += "\n";
    t += "overlay="; t += s.overlay ? "1" : "0"; t += "\n";
    t += "difficulty="; t += DiffKey(s.difficulty); t += "\n";
    t += "mods="; t += ModsText(s.mods); t += "\n";
    t += "custom="; t += JoinList(s.custom); t += "\n";
    return t;
}
// unknown keys and bad values keep the defaults; true when at least one key was read
inline bool LoadText(const std::string& text, Settings& s) {
    bool any = false;
    for (const auto& line : rcore::Lines(text)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
        while (!v.empty() && (v[0] == ' ' || v[0] == '\t')) v.erase(0, 1);
        if (k == "preset") {
            for (int p = 0; p < kPresetCount; ++p) if (v == PresetKey(p)) { s.preset = p; any = true; }
        } else if (k == "overlay") {
            if (v == "0" || v == "1") { s.overlay = v == "1"; any = true; }
        } else if (k == "custom") {
            s.custom = ParseList(v); any = true;
        } else if (k == "difficulty") {
            for (int d = 0; d < kDiffCount; ++d) if (v == DiffKey(d)) { s.difficulty = d; any = true; }
        } else if (k == "mods") {
            s.mods = ModsParse(v, s.mods); any = true;
        }
    }
    if (s.difficulty != kDiffCustom) s.mods = DiffMods(s.difficulty);  // a preset always means its own values
    else s.mods = ClampMods(s.mods);
    return any;
}

// ---- time text: "m:ss.t" under an hour, else "h:mm:ss" ----
inline const char* TimeText(uint64_t ms, char* buf, size_t n) {
    const uint64_t t = ms / 100, s = ms / 1000;
    if (s >= 3600) snprintf(buf, n, "%llu:%02llu:%02llu", (unsigned long long)(s / 3600), (unsigned long long)(s / 60 % 60), (unsigned long long)(s % 60));
    else snprintf(buf, n, "%llu:%02llu.%llu", (unsigned long long)(s / 60), (unsigned long long)(s % 60), (unsigned long long)(t % 10));
    return buf;
}

// ---- the run ----
enum Phase : int { kIdle = 0, kQueued = 1, kStarting = 2, kFighting = 3, kDone = 4 };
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

}  // namespace brush
