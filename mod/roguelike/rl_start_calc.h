// rl_start_calc.h - Roguelike: what a new character starts with, in words. Read from the orders the kit gets (RunStart), so it says what is really handed out. For the class page and
// the last look before a run. Pure; included at the end of rl_driver_calc.h. Tests: tests/rl_driver_calc_test.cpp.
#pragma once
#include "rl_driver_calc.h"

namespace rl {

constexpr int kStartLines = 18, kStartWide = 104;  // so many lines; so many letters in one
struct StartText { int n = 0; char line[kStartLines][kStartWide] = {}; };
inline const char* RangedType(uint16_t gameId) { return gameId == 0x10C9 ? "Matchlock" : gameId == 0x1A69 ? "Hand Cannon" : "Bow"; }
inline char* StartAdd(StartText& t) { return t.line[t.n < kStartLines ? t.n++ : kStartLines - 1]; }
inline void StartMore(char* line, const char* s) { const size_t n = std::strlen(line); snprintf(line + n, kStartWide - n, "%s", s); }
// weapons: the two that were picked. false = the class page: which ones he can pick
inline void StartLines(const Run& r, const Orders& o, bool weapons, StartText& t) {
    t = StartText{}; const ClassRow& c = ClassAt(r.cls); char s[120];
    int elixirs = 0, gauge = 0, ammo = 0, uses = 0; const Item *ranged = nullptr;
    for (int i = 0; i < o.n; ++i) { const Item& q = o.o[i].item; if (q.kind == kItSupply) (q.supply == kSupElixir ? elixirs : q.supply == kSupGauge ? gauge : ammo) += q.amount; if (q.kind == kItRanged) ranged = &q; }
    for (int style = 0; style < 2; ++style) {
        const char* const who = style ? "Ninja" : "Samurai"; const Item& w = r.weapon[style];
        if (!weapons) { snprintf(StartAdd(t), kStartWide, "%s weapon, you choose: %s, %s, %s or any other", who, WeaponName(c.pick[style][0]), WeaponName(c.pick[style][1]), WeaponName(c.pick[style][2])); continue; }
        snprintf(StartAdd(t), kStartWide, "%s weapon: %s (%s), level %d", who, WeaponName(w.weapon), w.name, (int)w.level);
        char* const l = StartAdd(t); int n = 0; snprintf(l, kStartWide, "   Martial Arts: ");
        for (int i = 0; i < o.n; ++i) if (o.o[i].item.kind == kItArt && o.o[i].item.weapon == w.weapon) { StartMore(l, n++ ? ", " : ""); StartMore(l, o.o[i].item.name); }
    }
    if (!weapons) snprintf(StartAdd(t), kStartWide, "Each weapon with its %d Martial Arts", kArtsEach);
    snprintf(StartAdd(t), kStartWide, "Armour: %s set, %d pieces, level %d", ArmourAt(c.armour).set, (int)kSlots, (int)r.armour[0].level);
    if (ranged) snprintf(StartAdd(t), kStartWide, "%s: %s, %d shots", RangedType(ranged->gameId), ranged->name, ammo);
    for (int i = 0; i < o.n; ++i) {
        const Item& q = o.o[i].item;
        if (q.kind == kItAccessory) snprintf(StartAdd(t), kStartWide, "Accessory: %s. %s", q.name, q.text);
        if (q.kind == kItCore) snprintf(StartAdd(t), kStartWide, "Soul Core: %s", q.name);
    }
    for (int kind : {(int)kItTool, (int)kItTalisman}) {
        char* l = nullptr; uses = 0;
        for (int i = 0; i < o.n; ++i) { const Item& q = o.o[i].item; if (q.kind != kind) continue; if (!l) { l = StartAdd(t); snprintf(l, kStartWide, "%s: ", kind == kItTool ? "Ninjutsu" : "Talismans"); } snprintf(s, sizeof s, "%s%s (%d uses)", uses++ ? ", " : "", q.name, (int)q.amount); StartMore(l, s); }
    }
    snprintf(StartAdd(t), kStartWide, "Elixirs: %d", elixirs);
    snprintf(StartAdd(t), kStartWide, "Stats: %s %d, %s %d, all others %d", StatName(c.stat[0]), r.stat[c.stat[0]], StatName(c.stat[1]), r.stat[c.stat[1]], kStatOther);
    char* const l = StartAdd(t); int n = 0; snprintf(l, kStartWide, "Skills: ");
    for (int i = 0; i < o.n; ++i) if (o.o[i].item.kind == kItSkill) { StartMore(l, n++ ? ", " : ""); StartMore(l, o.o[i].item.name); }
    snprintf(StartAdd(t), kStartWide, "Guardian Spirit: %s", SpiritAt(r.spirit).name);
    if (gauge) snprintf(StartAdd(t), kStartWide, "Spirit and Amrita gauge: %d%% filled", gauge);
    snprintf(StartAdd(t), kStartWide, "Class bonus: %s", c.text);
}
inline void StartOf(int cls, int sam, int nin, int spirit, int code, const MetaBonus& meta, StartText& t, Run& r, Orders& o) {  // sam, nin: -1 = not picked yet. r, o: room to work in, the caller's
    const bool picked = sam >= 0 && nin >= 0;
    if (!RunStart(r, code > 0 ? code : 1, cls, picked ? sam : 0, picked ? nin : 0, o, 0, spirit, meta)) { t = StartText{}; return; }
    StartLines(r, o, picked, t);
    if (code <= 0 && meta.pouch) for (int i = 0; i < t.n; ++i) {  // which one it is depends on the run code: not known yet
        if (!std::strncmp(t.line[i], "Soul Core: ", 11)) snprintf(t.line[i], kStartWide, "Soul Core: one, from the run code");
        else if (!std::strncmp(t.line[i], "Accessory: ", 11) && std::strncmp(t.line[i] + 11, ClassAt(cls).accessory, std::strlen(ClassAt(cls).accessory))) snprintf(t.line[i], kStartWide, "Accessory: a second one, from the run code");
    }
}
inline n3run::PickFace StartFace(int i) {  // the last look: start, or pick again
    n3run::PickFace f; f.kind = i ? n3run::kPkPlain : n3run::kPkBuff; f.icon = i ? n3run::kIcSword : n3run::kIcGate;
    snprintf(f.name, sizeof f.name, "%s", i ? "Choose the weapons again" : "Start the run");
    return f;
}
inline void ArtLines(int weapon, const Combos& c, char* out, int cap) {  // the three arts of a weapon, one a line, with their buttons
    int n = 0; if (cap > 0) out[0] = 0;
    for (int i = 0; i < kArtsEach && n >= 0 && n < cap; ++i) { const struct ArtRow& a = ArtAt(weapon, i); const char* const k = ComboOf(c, a.skill); n += snprintf(out + n, (size_t)(cap - n), "%s%s%s%s", i ? "\n" : "", a.name, k[0] ? ": " : "", k); }
}

}  // namespace rl
