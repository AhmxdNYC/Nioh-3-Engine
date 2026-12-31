// fight_options.h - the page "Fight options": one page with the same values in Boss Practice, Boss Rush (A run and One boss) and Roguelike's boss run. Each of
// them has one row that opens it. The values: the Bosses tool (shared/abi/bosses_abi.h v6: the rules are the tool's, the rest Training's own, passed on),
// "Keep my items and gear" the Trips tool's. A row nobody carries out now is dim and says what to turn on. What only helps testing stays in Practice.
// Here: rows, texts, steps, defaults. The mode's menu draws them as its own. Copy and paste them as a code: fight_code.h. Test: common/tests/fight_options_test.cpp.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include "../shared/abi/bosses_abi.h"
#include "../shared/abi/reset_abi.h"
namespace fightopt {
constexpr int kPage = 1100, kItem = 0x7E0000;  // rows: kItem + N3_BR_*
constexpr int kItOpen = kItem + 80, kItGear = kItem + 81;
constexpr const char* kTitle = "Fight options";
constexpr const char* kOpenHelp = "Shared combat rules across Boss Practice and Boss Rush: boss finishes, loot, damage scaling, and player assists. Applies immediately.";

struct Set {  // what the mode gives the page
    const N3BossesApi* tool;    // NULL = no Bosses tool
    int gear;                   // Trips' "Keep my items and gear in arenas": 0 / 1, -1 = no such row
    bool (*gearSet)(int on);
    bool run;                   // a run with records: help with your health or damage marks it
    bool practice;              // the boss's speed is his row only in practice: a run and a match have their own
};
inline bool Has(const Set& s) { return N3_SVC_HAS(s.tool, N3BossesApi, rules_fix); }
inline uint64_t Ready(const Set& s) { return Has(s) ? s.tool->rules_ready() : 0; }
inline bool Can(const Set& s, int r) { return (Ready(s) & N3_BR_BIT(r)) != 0; }
inline int Get(const Set& s, int r) { return Has(s) ? s.tool->rule(r) : -1; }

enum Kind { kSwitch, kPercent, kMs, kHealth };
struct Row { int rule; Kind kind; int def; const char* group; const char* label; const char* help; };
constexpr const char *kRules = "Rules", *kYou = "You", *kBoss = "Boss";
constexpr Row kRows[] = {  // the order on the page
    {N3_BR_FINAL_BLOW, kSwitch, 1, kRules, "Require final blow", "When ON, bosses at 0 HP must be finished with a Final Blow. When OFF, they die immediately."},
    {N3_BR_NO_GRAPPLE, kSwitch, 0, kRules, "Skip Ki-Break Grapple", "Disables grappling during Ki breaks so you can keep comboing (turns the boss Ki bar gold). Bosses at 0 HP die after the finish delay."},
    {N3_BR_COMBO_MS, kMs, 1000, kRules, "No-Grapple Finish Delay", "With Skip Ki-Break Grapple ON, how long after your last hit a 0 HP boss dies."},
    {N3_BR_LOOT, kSwitch, 0, kRules, "Boss loot", "Bosses drop real loot and Amrita after a Final Blow (no first-clear rewards). Pick items up before leaving the arena."},
    {N3_BR_DEATH_ANIM, kSwitch, 0, kRules, "Boss death animation", "Plays the boss's full death animation after a Final Blow without story cutscenes. Requires Require final blow ON."},
    {N3_BR_FINAL_BLOW_MS, kMs, 6000, kRules, "Final Blow Timeout", "Maximum wait time before the boss dies when Boss loot or Boss death animation is ON."},
    {N3_BR_INF_HEALTH, kHealth, 0, kYou, "Infinite health", "ON blocks all damage. Can't die lets you take hits without ever dying."},
    {N3_BR_INF_KI, kSwitch, 0, kYou, "Infinite Ki", "Keeps your Ki bar permanently full."},
    {N3_BR_DAMAGE, kPercent, 100, kYou, "Your damage", "Scales your HP and Ki damage against bosses. 100% is normal game damage."},
    {N3_BR_BOSS_DAMAGE, kPercent, 100, kYou, "Boss damage", "Scales HP and Ki damage dealt by bosses. 100% is normal; Boss Rush difficulty stacks on top."},
    {N3_BR_BOSS_INF, kSwitch, 0, kBoss, "Boss infinite health", "Keeps bosses alive by refilling their HP bar while allowing normal hits and Ki breaks. Marks the run assisted."},
    {N3_BR_BOSS_SPEED, kPercent, 100, kBoss, "Boss speed", "Scales boss movement and attack speed in Boss Practice. 100% is normal speed."},
    {N3_BR_NUMBERS, kSwitch, 0, kBoss, "HP / Ki numbers", "Displays exact HP and Ki numbers next to boss bars in all modes and missions."},
    {N3_BR_DARK_REALM, kSwitch, 0, kBoss, "Permanent Dark Realm", "Keeps Dark Realm active for the entire fight on bosses that have one."},
    {N3_BR_INSTANT_RESET, kSwitch, 0, kBoss, "Instant Retry on Death", "In offline field or mission boss fights, lethal hits instantly restart the fight and refill consumables. Disabled in Carnage and Depths."},
    {N3_BR_NORMAL_DEATH, kSwitch, 0, kBoss, "Normal death in boss fights", "OFF: dying in Boss Practice starts the round again in the arena, and Instant Retry works. ON: you die as in the game and wake at the shrine. Boss Rush keeps its own rule."},
};
constexpr int kRowN = (int)(sizeof kRows / sizeof kRows[0]);
inline const Row* Find(int item) { for (const Row& r : kRows) if (item == kItem + r.rule) return &r; return nullptr; }
inline const char* Value(const Row& r, int v, char* out, size_t n) {
    if (v < 0) snprintf(out, n, r.kind == kSwitch || r.kind == kHealth ? "OFF" : "-");
    else if (r.kind == kSwitch) snprintf(out, n, "%s", v ? "ON" : "OFF");
    else if (r.kind == kHealth) snprintf(out, n, "%s", v == 2 ? "Can't die" : v ? "On" : "Off");
    else if (r.kind == kPercent) snprintf(out, n, "%d%%", v);
    else snprintf(out, n, "%d.%d s", v / 1000, v % 1000 / 100);
    return out;
}
}  // namespace fightopt
#include "fight_code.h"
namespace fightopt {
inline bool Is(int item) { return item == kItGear || Find(item) != nullptr || code::Is(item); }

// Is the row on the page now? The two times only while what they belong to is on.
inline bool Listed(const Set& s, const Row& r) {
    const bool grapple = Get(s, N3_BR_NO_GRAPPLE) > 0;
    switch (r.rule) {
    case N3_BR_COMBO_MS: return grapple;
    case N3_BR_FINAL_BLOW_MS: return !grapple && Get(s, N3_BR_FINAL_BLOW) > 0 && (Get(s, N3_BR_LOOT) > 0 || Get(s, N3_BR_DEATH_ANIM) > 0);
    case N3_BR_BOSS_SPEED: return s.practice;
    case N3_BR_BOSS_INF: return !s.practice && (Can(s, r.rule) || !Ready(s));  // in practice each boss has his own; not in every Training
    case N3_BR_NORMAL_DEATH:
    case N3_BR_INSTANT_RESET: return Can(s, r.rule);  // not in every Training
    default: return true;
    }
}
template <class Add> void Rows(const Set& s, Add&& add) {
    if (code::Look(s, add)) return;        // a pasted code: what it changes, then use it or not
    bool gear = s.gear < 0;
    for (const Row& r : kRows) {
        if (!gear && r.group == kBoss) { add(kItGear); gear = true; }  // the last of "You"
        if (Listed(s, r)) add(kItem + r.rule);
    }
    code::Rows(s, add);
}
inline const char* Group(const Set& s, int item) {
    if (const char* c = code::Group(item)) return c;
    const char* g = item == kItGear ? kYou : Find(item) ? Find(item)->group : nullptr;
    return g == kYou && s.run ? "Player Assists (marks run assisted)" : g;
}
// Why a row does nothing now, "" = it counts
inline const char* Why(const Set& s, const Row& r) {
    if (!Has(s)) return "needs the Bosses tool";
    if (!Can(s, r.rule)) return "turn on Training";
    const bool grapple = Get(s, N3_BR_NO_GRAPPLE) > 0;
    if ((r.rule == N3_BR_FINAL_BLOW || r.rule == N3_BR_DEATH_ANIM) && grapple) return "No grapple is on";
    if (r.rule == N3_BR_DEATH_ANIM && Get(s, N3_BR_FINAL_BLOW) == 0) return "final blow is off";
    return "";
}
// "> Boss loot: ON". dim = it does nothing now
inline bool Text(const Set& s, int item, const char* mark, char* out, size_t n, bool* dim) {
    *dim = false;
    if (item == kItOpen) { snprintf(out, n, "%s %s   >", mark, kTitle); return true; }
    if (item == kItGear) { snprintf(out, n, "%s Keep Gear in Dojo Arenas: %s", mark, s.gear > 0 ? "ON" : "OFF"); return true; }
    if (code::Text(s, item, mark, out, n, dim)) return true;
    const Row* r = Find(item);
    if (!r) return false;
    const int v = Get(s, r->rule);
    const char* why = Why(s, *r);
    char val[24], tail[48] = "";
    const bool step = r->kind == kPercent || r->kind == kMs || (r->kind == kHealth && v >= 0);
    Value(*r, v, val, sizeof val);
    if (*why) snprintf(tail, sizeof tail, "   (%s)", why);
    snprintf(out, n, step ? "%s %s: < %s >%s" : "%s %s: %s%s", mark, r->label, val, tail);
    *dim = *why != 0;
    return true;
}
inline const char* Help(int item) {
    if (item == kItOpen) return kOpenHelp;
    if (item == kItGear) return "Prevents tutorial and Dojo arenas from stripping your gear and items. Takes effect after restarting the game.";
    const Row* r = Find(item);
    return r ? r->help : code::Help(item);
}
// Left / Right (dir -1 / 1) or A (0: a switch flips, health goes on, a number goes back to its default). msg = what to tell the player, "" = nothing
inline bool Change(const Set& s, int item, int dir, char* msg, size_t n) {
    if (n) msg[0] = 0;
    if (code::Change(s, item, dir, msg, n)) return true;
    if (item == kItGear) {
        const int want = dir ? dir > 0 : !s.gear;
        if (s.gear >= 0 && want != s.gear && s.gearSet && !s.gearSet(want)) snprintf(msg, n, "Not changed: the Trips tool could not save it.");
        return true;
    }
    const Row* r = Find(item);
    if (!r) return false;
    const int v = Get(s, r->rule);
    if (!Has(s) || !Can(s, r->rule) || v < 0) { snprintf(msg, n, "%s: %s.", r->label, !Has(s) ? "needs the Bosses tool" : "turn on Training first"); return true; }
    const int now = dir ? s.tool->rule_set(r->rule, 0, dir) : r->kind == kHealth ? s.tool->rule_set(r->rule, 0, 1) : s.tool->rule_set(r->rule, r->kind == kSwitch ? !v : r->def, 0);
    if (now < 0) snprintf(msg, n, "%s cannot be changed now.", r->label);
    return true;
}
// "Reset this page" (shared/abi/reset_abi.h): the page's rows that can be set now. -1 = none.
template <class F> void Resets(const Set& s, F&& f) {
    for (const Row& r : kRows) if (Can(s, r.rule) && (r.rule != N3_BR_BOSS_SPEED || s.practice)) f(r);
}
inline int Differ(const Set& s) { int n = 0, k = 0; Resets(s, [&](const Row& r) { ++n; k += Get(s, r.rule) != r.def; }); return n ? k + (s.gear == 0) : -1; }
inline int Reset(const Set& s) {  // how many could not be set
    code::Close();  // a pasted code that is only looked at
    int no = 0;
    Resets(s, [&](const Row& r) { if (Get(s, r.rule) != r.def && s.tool->rule_set(r.rule, r.def, 0) < 0) ++no; });
    if (s.gear == 0 && s.gearSet && !s.gearSet(1)) ++no;  // the Trips tool keeps it
    return no;
}
// The same values in every mode: one owner of their own, added by each mode that has the page, so "Reset all mods" counts them once. FightSet: the mode's Set.
template <Set (*FightSet)()> inline Set All() { Set s = FightSet(); s.practice = true; return s; }
template <Set (*FightSet)()> inline constexpr N3ResetOwner kOwner = {
    sizeof(N3ResetOwner), 0, "FightOptions", kTitle, nullptr, [](int32_t) -> int32_t { return Differ(All<FightSet>()); }, [](int32_t) -> int32_t { return Reset(All<FightSet>()); }, nullptr};
constexpr const char* kKeeps = "Fight options stay: several modes share them. Reset them on their own page.";
}  // namespace fightopt
