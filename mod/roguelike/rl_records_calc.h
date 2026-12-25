// rl_records_calc.h - Roguelike: the best run of each class (and of "My build", which stands apart) and difficulty: the most rooms, then the shorter time. A run with help (common/assist_calc.h) has a
// record of its own and never touches the other one, and so has one with the boss rhythm (common/boss_rhythm.h). Pure; tests: tests/rl_page_test.cpp. The file: rl_records.h.
//   one line each: L1 class tier assisted rooms bosses ms code runs date rhythm      (tab separated; more fields may follow later; without the last one: from before there was a choice, with the rhythm)
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "rl_classes_calc.h"
#include "../shared/tsv_store.h"

namespace rl {

constexpr int kTiers = 4, kRecords = kWho * kTiers * 2 * 2;  // My build is behind the classes
constexpr int64_t kMostMs = 360000000;  // 100 hours
struct Record { int cls = 0, tier = 0, assisted = 0, rooms = 0, bosses = 0; int64_t ms = 0; int code = 0, runs = 0; char date[20] = ""; int rhythm = 0; };  // runs = 0: none yet
struct Records {
    Record r[kRecords];
    Records() { for (int i = 0; i < kRecords; ++i) { const int k = i % (kRecords / 2); r[i].cls = k / 2 / kTiers; r[i].tier = k / 2 % kTiers; r[i].assisted = k % 2; r[i].rhythm = i != k; } }  // the second half: with the rhythm
    int Count() const { int n = 0; for (const Record& x : r) n += x.runs > 0; return n; }
};
inline int RecordAt(int cls, int tier, bool assisted, bool rhythm) { return cls >= 0 && cls < kWho && tier >= 0 && tier < kTiers ? (cls * kTiers + tier) * 2 + assisted + (rhythm ? kRecords / 2 : 0) : -1; }
inline bool Beats(const Record& a, const Record& b) { return a.rooms != b.rooms ? a.rooms > b.rooms : a.rooms > 0 && a.ms < b.ms; }
// One run more. true = it is the best of its kind now (the first one with a cleared room is, too).
inline bool RecordRun(Records& t, const Record& run) {
    const int i = RecordAt(run.cls, run.tier, run.assisted != 0, run.rhythm != 0);
    if (i < 0) return false;
    Record& r = t.r[i]; const int runs = r.runs + 1;
    const bool best = Beats(run, r) || (!r.runs && run.rooms > 0);
    if (best || !r.runs) r = run;
    r.runs = runs;
    return best;
}
inline int RecordLine(const Record& r, char* out, int cap) {
    return snprintf(out, (size_t)cap, "L1\t%d\t%d\t%d\t%d\t%d\t%lld\t%d\t%d\t%s\t%d\n", r.cls, r.tier, r.assisted, r.rooms, r.bosses, (long long)r.ms, r.code, r.runs, r.date, r.rhythm);
}
inline bool RecordParse(const char* line, Record* out) {
    char b[256]; char* f[12]; const int n = N3TsvSplit(line, b, (int)sizeof b, f, 12);
    if (n < 10 || std::strcmp(f[0], "L1")) return false;
    long long v[8];
    for (int i = 0; i < 8; ++i) { char* e = nullptr; v[i] = std::strtoll(f[i + 1], &e, 10); if (e == f[i + 1] || *e || v[i] < 0 || v[i] > kMostMs) return false; }
    if (v[0] >= kWho || v[1] >= kTiers || v[2] > 1 || v[6] > kCodeMax || !v[7]) return false;
    Record r; r.cls = (int)v[0]; r.tier = (int)v[1]; r.assisted = (int)v[2]; r.rooms = (int)v[3]; r.bosses = (int)v[4]; r.ms = v[5]; r.code = (int)v[6]; r.runs = (int)v[7];
    N3TsvClean(r.date, (int)sizeof r.date, f[9]);
    r.rhythm = n < 11 || f[10][0] != '0';
    *out = r;
    return true;
}
inline bool RecordPut(Records& t, const Record& r) {  // from the file; the same one twice: the better one
    Record& x = t.r[RecordAt(r.cls, r.tier, r.assisted != 0, r.rhythm != 0)]; const int runs = r.runs > x.runs ? r.runs : x.runs;
    if (!x.runs || Beats(r, x)) x = r;
    x.runs = runs;
    return true;
}

}  // namespace rl
