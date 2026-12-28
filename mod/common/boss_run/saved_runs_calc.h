// saved_runs_calc.h - a run of bosses as the player saves and shares it: the bosses in order, arena, difficulty, modifiers and the Fight options that change the fight. As a code
// (N3BR1-..., the Menu tool's service "codes": shared/abi/codes_abi.h) and as one line of Nioh3BossRush_saved.txt, which is the same code. Not in it: what only helps the
// player (infinite health and Ki, his damage), loot, records, favorites, the HUD. Pure: bossrush/tests/saved_runs_test.cpp.
// CODES ARE OUT THERE: another order or size in SrWalk, or another k_sr_prime, makes the old ones unreadable. Then the kind's version goes up and SrWalk still reads version 1.
#pragma once
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "bossrush_settings_calc.h"
#include "../../shared/abi/bosses_abi.h"
#include "../../shared/abi/codes_abi.h"

namespace saved {
constexpr int kName = 25;                  // with its end
constexpr int kMax = 64;                   // saved runs
static const char k_sr_prime[] = "My run\0Boss Rush\0Boss run\0Story bosses\0Yokai run\0Human bosses\0Short run\0Hard run\0Nightmare run\0My run 2\0";
static const N3CodeKind kKind = {(uint32_t)sizeof(N3CodeKind), 1, "BR", "Boss Rush", "Boss Rush > A run > Saved runs and codes", k_sr_prime, nullptr};
// The Fight options in a code. New ones go last. usual: is written shorter; it stays as it is, whatever the tool's default is one day
struct RuleSpec { int rule, lo, hi, step, usual; };
constexpr RuleSpec kRules[] = {{N3_BR_FINAL_BLOW, 0, 1, 1, 1}, {N3_BR_NO_GRAPPLE, 0, 1, 1, 0}, {N3_BR_COMBO_MS, 200, 5000, 100, 1000}, {N3_BR_DEATH_ANIM, 0, 1, 1, 0}, {N3_BR_FINAL_BLOW_MS, 500, 30000, 100, 6000},
                               {N3_BR_BOSS_DAMAGE, 0, 1000, 1, 100}, {N3_BR_DARK_REALM, 0, 1, 1, 0}};
// What a custom value in a code is written against: Veteran's numbers when the codes came out. Never changes, whatever Veteran is one day; a new value gets its own usual one at the end
constexpr int kCodeLike[] = {60, 25, 60, 135, 55, 70, 80, 160, 9, 40, 100, 150, 0, 2, 35, 100, 100, 3500, 150, 100, 100, 100, 100, 0, 0};
static_assert(sizeof kCodeLike / sizeof kCodeLike[0] == brush::kModCount, "a new value needs its number here");
constexpr int kRuleN = (int)(sizeof kRules / sizeof kRules[0]);
struct Run {
    char name[kName] = "";
    std::vector<std::string> ids;
    int difficulty = brush::kDiffDefault, mode = brush::kModeMixed;
    std::string arena;                     // as Settings::arenaBoss
    brush::Mods mods = brush::DiffMods(brush::kDiffDefault);
    int rule[kRuleN];                      // -1 = not in it (it could not be read when the run was saved)
    Run() { for (int& r : rule) r = -1; }
};
inline bool Same(const Run& a, const Run& b) {  // the same run, whatever its name
    if (a.ids != b.ids || a.difficulty != b.difficulty || a.mode != b.mode || a.arena != b.arena || memcmp(a.mods.v, b.mods.v, sizeof a.mods.v)) return false;
    for (int i = 0; i < kRuleN; ++i) if (a.rule[i] != b.rule[i] && a.rule[i] >= 0 && b.rule[i] >= 0) return false;
    return true;
}
inline int Hex4(const char* s) { int v = 0; for (int i = 0; i < 4; ++i) { const char c = s[i]; const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; if (d < 0) return -1; v = v * 16 + d; } return s[4] ? -1 : v; }
enum { F_COUNT = 1, F_ROUTE, F_DIFF, F_MODE, F_ARENA, F_MODN, F_MOD, F_RULEN, F_HAS, F_RULE, F_ID = 20, F_WIDE = 80 };  // word() uses field and field + 32
inline void WalkId(N3Coder* c, std::string& id, std::string& was) {  // R1CBC: a letter and 16 bits; any other id as text
    static const char kRoute[] = "RHD";
    const char* at = id.empty() ? nullptr : strchr(kRoute, id[0]);
    int route = at && id.size() == 5 && Hex4(id.c_str() + 1) >= 0 ? (int)(at - kRoute) : 3;
    route = c->num(c, F_ROUTE, route, 2, was.empty() ? 4u : (uint32_t)was[0], 0);
    if (route == 3) {
        char t[brush::kIdMax + 1];
        snprintf(t, sizeof t, "%s", id.c_str());
        c->text(c, t, sizeof t);
        if (!c->bad) id = t;
    } else {
        const uint32_t v = c->word(c, F_ID, c->reading ? 0 : (uint32_t)Hex4(id.c_str() + 1), was.size() == 5 && Hex4(was.c_str() + 1) >= 0 ? (uint32_t)Hex4(was.c_str() + 1) : 0, (uint32_t)route);
        char t[8];
        snprintf(t, sizeof t, "%c%04X", kRoute[route], v & 0xFFFF);
        id = t;
    }
    was = id;
}
inline int32_t WalkRun(N3Coder* c, Run& r);  // all but its name: also in Roguelike's setup codes (roguelike/rl_share_calc.h), where the same warning counts
inline int32_t Walk(N3Coder* c, void* data) {
    Run& r = *static_cast<Run*>(data);
    if (c->reading) r = Run();
    c->text(c, r.name, kName);
    return WalkRun(c, r);
}
inline int32_t WalkRun(N3Coder* c, Run& r) {
    int n = c->num(c, F_COUNT, (int)r.ids.size(), 7, 0, 0);
    if (c->bad || n < 1 || n > brush::kMaxEntries) return 0;
    r.ids.resize((size_t)n);
    std::string was;
    for (std::string& id : r.ids) {
        WalkId(c, id, was);
        if (c->bad || !brush::ValidId(id)) return 0;
    }
    for (size_t i = 0; i < r.ids.size(); ++i) for (size_t k = 0; k < i; ++k) if (r.ids[i] == r.ids[k]) return 0;  // the list never holds one twice
    int arena = c->num(c, F_ARENA, r.arena.empty() ? 0 : r.arena == brush::kArenaFirstBoss ? 1 : 2, 2, 0, 0);
    if (arena == 1) r.arena = brush::kArenaFirstBoss;
    else if (arena == 2) { std::string none; WalkId(c, r.arena, none); if (c->bad || !brush::ValidId(r.arena)) return 0; }
    else if (arena) return 0;
    r.mode = c->num(c, F_MODE, r.mode, 3, 0, 0);
    r.difficulty = c->num(c, F_DIFF, r.difficulty, 3, 0, 0);
    if (r.mode >= brush::kModeCount || r.difficulty >= brush::kDiffCount) return 0;
    if (r.difficulty == brush::kDiffCustom) {  // its own values; those of a named difficulty are the player's own version's
        const int mods = c->num(c, F_MODN, brush::kModCount, 6, 0, 0);
        for (int f = 0; f < mods; ++f) {
            const int v = (int)c->word(c, F_MOD + F_WIDE * (uint32_t)(f + 1), f < brush::kModCount ? (uint32_t)r.mods.v[f] : 0, f < brush::kModCount ? (uint32_t)kCodeLike[f] : 0, 0);
            if (f < brush::kModCount) r.mods.v[f] = v;
        }
        r.mods = brush::ClampMods(r.mods);
    } else r.mods = brush::DiffMods(r.difficulty);
    const int rules = c->num(c, F_RULEN, kRuleN, 4, 0, 0);
    for (int i = 0; i < rules; ++i) {
        const bool known = i < kRuleN;
        const int how = c->num(c, F_HAS, !known || r.rule[i] < 0 ? 0 : r.rule[i] == kRules[i].usual ? 1 : 2, 2, 0, 0);  // not in it, the usual value, another one
        if (how > 2) return 0;
        if (how < 2) { if (known) r.rule[i] = how ? kRules[i].usual : -1; continue; }
        const int step = known ? kRules[i].step : 1;
        const int v = (int)c->word(c, F_RULE + F_WIDE * 32u * (uint32_t)(i + 1), known ? (uint32_t)(r.rule[i] / step) : 0, 0, 0) * step;
        if (!known) continue;
        if (c->reading && (v < kRules[i].lo || v > kRules[i].hi)) return 0;
        r.rule[i] = v;
    }
    return !c->bad;
}
// ---- the file: one code per line. A line nobody can read (a newer version's) stays as it is
struct Line { std::string text; bool ok = false; Run run; };
struct Book { std::vector<Line> l; };
inline int Count(const Book& b) { int n = 0; for (const Line& x : b.l) n += x.ok; return n; }
inline Line* At(Book& b, int i) { for (Line& x : b.l) if (x.ok && !i--) return &x; return nullptr; }
inline bool HasName(const Book& b, const std::string& name) {
    for (const Line& x : b.l) if (x.ok && !_stricmp(x.run.name, name.c_str())) return true;
    return false;
}
inline std::string FreeName(const Book& b, const std::string& want) {  // "My run", then "My run (2)" ...
    std::string s = want.substr(0, kName - 1);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    if (s.empty()) s = "My run";
    if (!HasName(b, s)) return s;
    for (int i = 2;; ++i) {
        const std::string tail = " (" + std::to_string(i) + ")", t = s.substr(0, kName - 1 - tail.size()) + tail;
        if (!HasName(b, t)) return t;
    }
}
inline int Find(const Book& b, const Run& r) { int n = 0; for (const Line& x : b.l) if (x.ok) { if (Same(x.run, r)) return n; ++n; } return -1; }
inline std::string FileText(const Book& b) {
    std::string t = "# Boss Rush: saved runs, one code per line (written by the mod menu)\n";
    for (const Line& x : b.l) t += x.text + "\n";
    return t;
}
template <class Read> void FileParse(const std::string& text, Book& b, Read&& read) {  // read(line, run): 1 = it is a run
    b.l.clear();
    size_t at = 0;
    while (at < text.size()) {
        size_t e = text.find('\n', at);
        if (e == std::string::npos) e = text.size();
        Line x;
        x.text = text.substr(at, e - at);
        at = e + 1;
        while (!x.text.empty() && (unsigned char)x.text.back() <= ' ') x.text.pop_back();
        if (x.text.empty() || x.text[0] == '#') continue;
        x.ok = x.text.size() < N3CODE_TEXT && Count(b) < kMax && read(x.text, x.run);
        b.l.push_back(x);
    }
}
}  // namespace saved
