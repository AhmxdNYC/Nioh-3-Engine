// bossrush_records_calc.h - Boss Rush saved best records (modelled on the Style Meter's best scores, style_meter/style_scores.h, and
// sharing its file helpers, shared/tsv_store.h). Pure, no game access: bossrush/tests/rush_records_test.cpp. Glue: bossrush_records.h.
//
// One record per rush: the run (a preset, or the exact custom list), the difficulty (Custom: its exact slider values) and the run's arena:
//   key = "<rush>|<difficulty>|<arena id>", e.g. "story-1A2B3C4D|demon|R15FF", "random5-n5|default|R7B35", "custom-0F00BA12|custom-9E3779B9|R15FF".
//   A fixed preset / the custom list carries a hash of its boss ids (a list that changed - a DLC added, a boss not ready - is another
//   rush); a random preset carries only its boss count (each draw differs; the record is the preset's).
// Kept: best clear time (and its deaths, date), the furthest boss reached (bosses beaten, the time of the last kill; for runs that did
// not clear), clears, attempts, the date of the last attempt.
// Assisted runs (infinite health / can't die, practice assists, a frozen fight, the difficulty or arena changed mid-run: AssistMask) are
// a separate record of the same key (assisted = 1): they never touch the normal record and are shown apart.
// A run that the mod could not carry on (kFailed: no trip / summon) is not an attempt and is not recorded.
//
// File (Nioh3BossRematch_rush_records.tsv beside the ini): '#' comments, then one line per record:
//   R1 key assisted name bestMs bestDeaths bestDate reach total reachMs clears attempts lastDate   (tab separated)
// Fields are only ever appended (a later build's extra fields are ignored here). A line with a bad tag, too few fields or a value out of
// range is skipped (counted bad: the glue keeps a copy of such a file, .bad); the same record twice is merged (the best of both).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "bossrush_ident.h"
#include "bossrush_list_calc.h"
#include "../assist_calc.h"
#include "../bossrush_difficulty_calc.h"
#include "bossrush_run_calc.h"  // TimeText
#include "../../shared/tsv_store.h"

namespace brush {

constexpr int kRecMax = 1000;           // records kept (each rush x difficulty x arena x assisted); a new one past this is not saved
constexpr int kRecLine = 1024;
constexpr uint32_t kRecMaxMs = 360000000u;  // 100 h: anything above is not a time

// ---- assists: common/assist_calc.h ----
using namespace n3assist;

// ---- the key ----
inline uint32_t RecHash(const std::string& s) {  // FNV-1a 32
    uint32_t h = 2166136261u;
    for (unsigned char c : s) { h ^= c; h *= 16777619u; }
    return h;
}
inline std::string RecHex(uint32_t v) { char b[12]; snprintf(b, sizeof b, "%08X", v); return b; }
// ids: the run's bosses (after the not-ready ones were skipped), in order
inline std::string RecRushPart(int preset, const std::vector<std::string>& ids) {
    if (PresetRandom(preset)) return std::string(PresetKey(preset)) + "-n" + std::to_string(ids.size());
    return std::string(preset == kCustom ? "custom" : PresetKey(preset)) + "-" + RecHex(RecHash(JoinList(ids)));
}
// 2.0.16-test11: boss health became the base game's real max HP (x 100 / 102 / 104 / 106 %), speed in held phases: a run is not the
// same as before, so both parts carry the rules tag (older records keep their old keys and stay in the file, unmatched). 'h3': boss damage
// 102 / 104 / 106 % and no momentum damage (user 02:20 / 02:24). 'h4': health up to 115 %, damage up to 130 %; 'h5' / 'h6': up to 145 % / 190 %; 'h7': 145 % / 150 % and call and answer; 'h8': pressure in waves (2026-12-24); 'h9': waves go on after a stagger, blows on the beat, a last stand; 'h10': the cancel lock at 35 % / 7 s again, one speed per wave; 'h11': Veteran is what Nightmare was,
// Demon and Nightmare go up from there (2026-12-25); 'h12': later bosses and the speed cards count in every speed; 'h13': base-game health in every tier (a boss made too strong by a foreign arena had up to 1.55 times that, so his times are not the same). The tag also says which tier has that feel (kFeelTier), so the two ways never share a record.
// 'h14': health 85 %, Ki 160 / 200 / 250 % (27 December).
#define N3_RUSH_REC_RULES "h14"
#define N3_RUSH_REC_DEFAULT "h10"   // Default is the plain game as before: its records go on
inline std::string RecRules(int feel = kFeelTier) { return feel == kDiffVeteran ? N3_RUSH_REC_RULES : N3_RUSH_REC_RULES "f" + std::to_string(feel); }
// test11 Modifiers (user 02:22): a mode other than Mixed is its own record ("-fast", "-cancels", ...); Mixed keeps the plain key.
inline std::string RecDiffPart(int diff, const Mods& m, int mode = kModeMixed) {
    const std::string mk = mode > kModeMixed && mode < kModeCount ? std::string("-") + ModeKey(mode) : std::string();
    if (diff == kDiffCustom) return "custom" N3_RUSH_REC_RULES "-" + RecHex(RecHash(ModsText(m))) + mk;
    return DiffKey(diff) + std::string("-") + (diff == kDiffDefault ? std::string(N3_RUSH_REC_DEFAULT) : RecRules()) + mk;
}
// a record from before this version's rules: kept, shown, never compared with
inline bool RecOld(const std::string& key) {
    const size_t a = key.find('|'), b = a == std::string::npos ? a : key.find('|', a + 1);
    if (b == std::string::npos) return true;
    const std::string d = key.substr(a + 1, b - a - 1) + "-";
    const std::string now = d.rfind("custom", 0) == 0 ? "custom" N3_RUSH_REC_RULES "-" : d.rfind("default-", 0) == 0 ? "default-" N3_RUSH_REC_DEFAULT "-" : d.substr(0, d.find('-') + 1) + RecRules() + "-";
    return d.rfind(now, 0) != 0;
}
inline std::string RecKey(const std::string& rush, const std::string& diff, const std::string& arenaId) {
    return rush + "|" + diff + "|" + (ValidId(arenaId) ? arenaId : std::string("-"));
}
// One boss of Boss Rush (bossrush/one_boss_calc.h) keeps its records in the same file
inline bool RecIsOne(const std::string& key) { return key.rfind("one-", 0) == 0; }
// shown in the menu: "Main story, Demon, Yoshitsune's arena"
inline std::string RecName(int preset, int nBosses, int diff, const std::string& arenaName) {
    std::string s = preset == kCustom ? "Custom (" + std::to_string(nBosses) + (nBosses == 1 ? " boss)" : " bosses)") : std::string(PresetName(preset));
    s += ", "; s += DiffName(diff);
    if (!arenaName.empty()) { s += ", "; s += arenaName; }
    return s;
}
// A run without the boss rhythm has this in its key and records of its own; one from before there was a choice had it
constexpr const char* kRecSteady = "-steady";
inline bool RecRhythm(const std::string& key) { return key.find(kRecSteady) == std::string::npos && key.find("|default-") == std::string::npos; }
// Boss Rush had runs with cards until they became Roguelike's boss run: those records have this tag in their name and are shown as what they are now
constexpr const char* kRecPicksTag = ", run picks";
inline std::string RecShown(const std::string& name) {
    const size_t n = strlen(kRecPicksTag);
    return name.size() > n && !name.compare(name.size() - n, n, kRecPicksTag) ? name.substr(0, name.size() - n) + ", Roguelike" : name;
}
inline bool RecKeyOk(const char* k) {
    if (!k || !*k || strlen(k) > 120) return false;
    int bars = 0;
    for (const char* p = k; *p; ++p) {
        const char c = *p;
        bars += c == '|';
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '|')) return false;
    }
    return bars == 2;
}

// ---- records ----
struct RushRec {
    std::string key, name;
    bool assisted = false;
    uint32_t bestMs = 0;     // best clear time; 0 = never cleared
    int bestDeaths = 0;      // deaths in that clear
    std::string bestDate;
    int reach = 0, total = 0;  // furthest: bosses beaten of total
    uint32_t reachMs = 0;    // the run time at that last kill
    int clears = 0, attempts = 0;
    std::string lastDate;
};
// one finished run
struct RushResult {
    std::string key, name, date;
    bool assisted = false;
    bool cleared = false;
    int beaten = 0, total = 0, deaths = 0;
    uint32_t runMs = 0;      // the whole run (a clear's time)
    uint32_t reachMs = 0;    // start -> the last kill
};
enum RecNew : int { kRecNone = 0, kRecTime = 1, kRecReach = 2, kRecFirst = 4 };
// furthest progress: more bosses beaten, or as many sooner
inline bool ReachBetter(int reach, uint32_t ms, int oldReach, uint32_t oldMs) { return reach > oldReach || (reach == oldReach && reach > 0 && ms && (!oldMs || ms < oldMs)); }
// a clear: faster, or as fast with fewer deaths
inline bool ClearBetter(uint32_t ms, int deaths, uint32_t oldMs, int oldDeaths) { return ms && (!oldMs || ms < oldMs || (ms == oldMs && deaths < oldDeaths)); }

struct RecTable {
    std::vector<RushRec> r;
    int Find(const std::string& key, bool assisted) const {
        for (size_t i = 0; i < r.size(); ++i) if (r[i].assisted == assisted && r[i].key == key) return (int)i;
        return -1;
    }
};
// keeps the menu order: name A-Z, then the normal record before the assisted one
inline bool RecBefore(const RushRec& a, const RushRec& b) {
    const int c = N3TsvNameCmp(a.name.c_str(), b.name.c_str());
    if (c) return c < 0;
    if (a.key != b.key) return a.key < b.key;
    return !a.assisted && b.assisted;
}
inline int RecPlace(RecTable& t, RushRec rec) {
    if ((int)t.r.size() >= kRecMax) return -1;
    size_t at = 0;
    while (at < t.r.size() && !RecBefore(rec, t.r[at])) ++at;
    t.r.insert(t.r.begin() + (std::ptrdiff_t)at, std::move(rec));
    return (int)at;
}
// Adds a finished run. Returns kRecNone or kRecTime / kRecReach (a new best: the card's "New best!"), | kRecFirst for a new record.
// *idx (optional) = the record's index (-1 = not kept: the table is full).
inline int RecApply(RecTable& t, const RushResult& x, int* idx = nullptr) {
    if (idx) *idx = -1;
    if (!RecKeyOk(x.key.c_str()) || x.total <= 0) return kRecNone;
    int i = t.Find(x.key, x.assisted), flags = 0;
    if (i < 0) {
        RushRec n;
        n.key = x.key; n.assisted = x.assisted; n.name = x.name;
        i = RecPlace(t, n);
        if (i < 0) return kRecNone;
        flags |= kRecFirst;
    }
    RushRec& r = t.r[(size_t)i];
    if (!x.name.empty() && r.name != x.name) {  // a renamed arena / preset: keep the list in order
        RushRec moved = r; moved.name = x.name;
        t.r.erase(t.r.begin() + i);
        i = RecPlace(t, moved);
    }
    RushRec& q = t.r[(size_t)i];
    if (idx) *idx = i;
    const int beaten = x.beaten < 0 ? 0 : x.beaten > x.total ? x.total : x.beaten;
    ++q.attempts;
    q.lastDate = x.date;
    q.total = x.total;
    if (x.cleared && x.runMs) {
        ++q.clears;
        if (ClearBetter(x.runMs, x.deaths, q.bestMs, q.bestDeaths)) {
            q.bestMs = x.runMs; q.bestDeaths = x.deaths; q.bestDate = x.date;
            flags |= kRecTime;
        }
    }
    const uint32_t rms = x.cleared ? x.runMs : x.reachMs;
    if (ReachBetter(beaten, rms, q.reach, q.reachMs)) {
        if (beaten > q.reach && !x.cleared && !q.clears) flags |= kRecReach;  // further than ever (a clear says it with its time)
        q.reach = beaten; q.reachMs = rms;
    }
    return flags;
}
// the card's line: "" = nothing new
inline const char* RecNoteText(int flags, bool assisted) {
    if (!(flags & (kRecTime | kRecReach))) return "";
    return assisted ? "New best! (assisted)" : "New best!";
}

// ---- file ----
inline std::string RecFmtLine(const RushRec& r) {
    char nm[96], bd[24], ld[24], b[kRecLine];
    N3TsvClean(nm, sizeof nm, r.name.c_str()); N3TsvClean(bd, sizeof bd, r.bestDate.c_str()); N3TsvClean(ld, sizeof ld, r.lastDate.c_str());
    snprintf(b, sizeof b, "R1\t%s\t%d\t%s\t%u\t%d\t%s\t%d\t%d\t%u\t%d\t%d\t%s\n", r.key.c_str(), r.assisted ? 1 : 0, nm, r.bestMs, r.bestDeaths,
             bd[0] ? bd : "-", r.reach, r.total, r.reachMs, r.clears, r.attempts, ld[0] ? ld : "-");
    return b;
}
inline std::string RecHeader() {
    return "# Nioh3BossRematch " BR_NAME " records (local only; the mod menu " BR_NAME " > Records shows them). Assisted runs are kept apart.\n"
           "# R1\tkey (run|difficulty|arena)\tassisted\tname\tbest clear ms\tits deaths\tits date\tfurthest bosses\tof\tms at that kill\tclears\tattempts\tlast attempt\n";
}
inline bool RecNum(const char* s, long long lo, long long hi, long long* out) {
    if (!s || !*s) return false;
    char* e = nullptr;
    const long long v = strtoll(s, &e, 10);
    if (!e || *e || v < lo || v > hi) return false;
    *out = v;
    return true;
}
// one line -> a record (false = a comment, blank or bad line)
inline bool RecParseLine(const char* line, RushRec& r) {
    static thread_local char buf[kRecLine];
    char* f[13];
    const int n = N3TsvSplit(line, buf, (int)sizeof buf, f, 13);
    if (n < 13 || f[0][0] != 'R' || atoi(f[0] + 1) < 1 || !RecKeyOk(f[1])) return false;
    long long as, bms, bde, rea, tot, rms, clr, att;
    if (!RecNum(f[2], 0, 1, &as) || !RecNum(f[4], 0, kRecMaxMs, &bms) || !RecNum(f[5], 0, 100000, &bde) || !RecNum(f[7], 0, kMaxEntries, &rea) ||
        !RecNum(f[8], 1, kMaxEntries, &tot) || !RecNum(f[9], 0, kRecMaxMs, &rms) || !RecNum(f[10], 0, 100000000, &clr) || !RecNum(f[11], 0, 100000000, &att))
        return false;
    if (rea > tot || clr > att || (bms && !clr) || (clr && !bms)) return false;
    r = RushRec{};
    r.key = f[1]; r.assisted = as != 0; r.name = f[3];
    r.bestMs = (uint32_t)bms; r.bestDeaths = (int)bde; r.bestDate = strcmp(f[6], "-") ? f[6] : "";
    r.reach = (int)rea; r.total = (int)tot; r.reachMs = (uint32_t)rms;
    r.clears = (int)clr; r.attempts = (int)att; r.lastDate = strcmp(f[12], "-") ? f[12] : "";
    return true;
}
// a parsed record into the table: new, or merged with the same key (the best of both, the counts added)
inline bool RecAdd(RecTable& t, const RushRec& x) {
    const int i = t.Find(x.key, x.assisted);
    if (i < 0) return RecPlace(t, x) >= 0;
    RushRec& r = t.r[(size_t)i];
    if (ClearBetter(x.bestMs, x.bestDeaths, r.bestMs, r.bestDeaths)) { r.bestMs = x.bestMs; r.bestDeaths = x.bestDeaths; r.bestDate = x.bestDate; }
    if (ReachBetter(x.reach, x.reachMs, r.reach, r.reachMs)) { r.reach = x.reach; r.reachMs = x.reachMs; }
    r.clears += x.clears; r.attempts += x.attempts;
    if (x.total > r.total) r.total = x.total;
    if (x.lastDate > r.lastDate) r.lastDate = x.lastDate;  // "YYYY-MM-DD hh:mm" sorts as text
    return true;
}
struct RecLoad { int records = 0, bad = 0; };
// the whole file's text -> the table (cleared first)
inline RecLoad RecParse(const std::string& text, RecTable& t) {
    t.r.clear();
    RecLoad o;
    size_t a = 0;
    while (a < text.size()) {
        size_t e = text.find('\n', a);
        if (e == std::string::npos) e = text.size();
        const std::string line = text.substr(a, e - a);
        a = e + 1;
        RushRec r;
        if (RecParseLine(line.c_str(), r)) { if (RecAdd(t, r)) ++o.records; }
        else {
            size_t k = 0;
            while (k < line.size() && (line[k] == ' ' || line[k] == '\t' || line[k] == '\r')) ++k;
            if (k < line.size() && line[k] != '#') ++o.bad;
        }
    }
    return o;
}
inline std::string RecSerialize(const RecTable& t) {
    std::string s = RecHeader();
    for (const auto& r : t.r) s += RecFmtLine(r);
    return s;
}

// ---- menu text ----
// "best 12:34.5" / "furthest 7/12" / "3 clears of 10 runs"
inline std::string RecSummary(const RushRec& r) {
    char a[24], b[160];
    if (r.clears) snprintf(b, sizeof b, "best %s   %d clear%s of %d run%s", TimeText(r.bestMs, a, sizeof a), r.clears, r.clears == 1 ? "" : "s", r.attempts, r.attempts == 1 ? "" : "s");
    else snprintf(b, sizeof b, "furthest %d/%d%s%s   %d run%s, no clear yet", r.reach, r.total, r.reach ? " in " : "", r.reach ? TimeText(r.reachMs, a, sizeof a) : "",
                  r.attempts, r.attempts == 1 ? "" : "s");
    return b;
}

}  // namespace brush
