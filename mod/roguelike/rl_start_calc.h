// rl_start_calc.h - Roguelike: what a new character starts with, in words. Read from the orders the kit gets (RunStart), so it says what is really handed out. For the class page and
// the last look before a run. Pure; included at the end of rl_driver_calc.h. Tests: tests/rl_driver_calc_test.cpp.
#pragma once
#include "rl_driver_calc.h"

namespace rl {

constexpr int kStartLines = 18, kStartRow = 36, kStartWide = 104;  // so many lines; so many letters in one
struct StartText { int n = 0; char line[kStartLines][kStartWide] = {}; };
inline const char* RangedType(uint16_t gameId) { return gameId == 0x10C9 ? "Matchlock" : gameId == 0x1A69 ? "Hand Cannon" : "Bow"; }
inline char* StartAdd(StartText& t) { return t.line[t.n < kStartLines ? t.n++ : kStartLines - 1]; }
inline void StartMore(char* line, const char* s) { const size_t n = std::strlen(line); snprintf(line + n, kStartWide - n, "%s", s); }
inline void PowerLines(const Run& r, StartText& t) {  // the starting power
    if (r.power < 0) { snprintf(StartAdd(t), kStartWide, "Starting power: you choose one of three"); return; }
    char s[96]; PowerText(r.power, 1, r.kiPct, s, sizeof s); snprintf(StartAdd(t), kStartWide, "%s: %.80s", PowerAt(r.power).name, s);
}
// weapons: the two that were picked. false = the class page: which ones he can pick, and everything so short that no row of the menu cuts it off (kStartRow)
inline void StartLines(const Run& r, const Orders& o, bool weapons, StartText& t) {
    t = StartText{}; const ClassRow& c = ClassAt(r.cls); char s[120];
    int elixirs = 0, gauge = 0, ammo = 0, uses = 0; const Item *ranged = nullptr;
    for (int i = 0; i < o.n; ++i) { const Item& q = o.o[i].item; if (q.kind == kItSupply) (q.supply == kSupElixir ? elixirs : q.supply == kSupGauge ? gauge : ammo) += q.amount; if (q.kind == kItRanged) ranged = &q; }
    for (int style = 0; style < 2; ++style) {
        const char* const who = style ? "Ninja" : "Samurai"; const Item& w = r.weapon[style];
        const auto bare = [&](int i) { const char* const x = WeaponName(c.pick[style][i]); return style && !std::strncmp(x, "Ninja ", 6) ? x + 6 : x; };  // the row says Ninja already
        if (!weapons) { snprintf(StartAdd(t), kStartWide, "%s weapon (or any other): %s, %s, %s", who, bare(0), bare(1), bare(2)); continue; }
        snprintf(StartAdd(t), kStartWide, "%s weapon: %s (%s), level %d", who, WeaponName(w.weapon), w.name, (int)w.level);
    }
    snprintf(StartAdd(t), kStartWide, "%s", weapons ? "Martial Arts: all of every weapon you hold, with every level and follow-up" : "Martial Arts: all of both weapons, every level");
    snprintf(StartAdd(t), kStartWide, "Armour: %s set, %s, level %d", ArmourAt(c.armour).set, ArmourAt(c.armour).heavy ? "heavy" : "light", (int)r.armour[0].level);
    for (int kind : {(int)kItTool, (int)kItTalisman}) {
        char* l = nullptr; uses = 0;
        for (int i = 0; i < o.n; ++i) { const Item& q = o.o[i].item; if (q.kind != kind) continue; if (!l) { l = StartAdd(t); snprintf(l, kStartWide, "%s: ", kind == kItTool ? "Ninjutsu" : "Talismans"); } snprintf(s, sizeof s, weapons ? "%s%s (%d uses)" : "%s%s", uses++ ? ", " : "", q.name, (int)q.amount); if (char* const tail = weapons ? nullptr : std::strstr(s, " Talisman")) *tail = 0; StartMore(l, s); }
    }
    snprintf(StartAdd(t), kStartWide, "Main stats: %s %d, %s %d (all others %d)", StatName(c.stat[0]), r.stat[c.stat[0]], StatName(c.stat[1]), r.stat[c.stat[1]], kStatOther);
    if (!weapons) if (char* const tail = std::strstr(t.line[t.n - 1], " (all")) *tail = 0;
    if (weapons) { snprintf(s, sizeof s, ", most Ki %d %% of normal", KiNow(r)); StartMore(t.line[t.n - 1], s); } else snprintf(StartAdd(t), kStartWide, "Most Ki: %d %% of normal", KiNow(r));
    if (weapons) snprintf(StartAdd(t), kStartWide, "Class bonus: %s", c.text);  // the class page has it in the text of the row
    if (ranged) snprintf(StartAdd(t), kStartWide, "%s: %s, %d shots", RangedType(ranged->gameId), ranged->name, ammo);
    for (int i = 0; i < o.n; ++i) {
        const Item& q = o.o[i].item;
        if (q.kind == kItAccessory) snprintf(StartAdd(t), kStartWide, weapons ? "Accessory: %s. %s" : "Accessory: %s", q.name, q.text);
        if (q.kind == kItCore) snprintf(StartAdd(t), kStartWide, "Soul Core: %s", q.name);
    }
    snprintf(StartAdd(t), kStartWide, "Elixirs: %d", elixirs);
    char* const l = StartAdd(t); int n = 0; snprintf(l, kStartWide, "Skills: ");
    for (int i = 0; i < o.n; ++i) if (o.o[i].item.kind == kItSkill && (weapons || o.o[i].item.def >= 0)) { StartMore(l, n++ ? ", " : ""); StartMore(l, o.o[i].item.name); }
    snprintf(StartAdd(t), kStartWide, "Guardian Spirit: %s", SpiritAt(r.spirit).name);
    if (gauge) snprintf(StartAdd(t), kStartWide, "Spirit and Amrita gauge: %d%% filled", gauge);
    PowerLines(r, t);
}
inline void StartOf(int cls, int sam, int nin, int spirit, int code, const MetaBonus& meta, StartText& t, Run& r, Orders& o, int power = -1) {  // sam, nin: -1 = not picked yet. r, o: room to work in, the caller's
    const bool picked = sam >= 0 && nin >= 0;
    if (!RunStart(r, code > 0 ? code : 1, cls, picked ? sam : 0, picked ? nin : 0, o, 0, spirit, meta, power)) { t = StartText{}; return; }
    StartLines(r, o, picked, t);
    if (code <= 0 && meta.pouch) for (int i = 0; i < t.n; ++i) {  // which one it is depends on the run code: not known yet
        if (!std::strncmp(t.line[i], "Soul Core: ", 11)) snprintf(t.line[i], kStartWide, "Soul Core: one, from the run code");
        else if (!std::strncmp(t.line[i], "Accessory: ", 11) && std::strncmp(t.line[i] + 11, ClassAt(cls).accessory, std::strlen(ClassAt(cls).accessory))) snprintf(t.line[i], kStartWide, "Accessory: a second one, from the run code");
    }
}
inline n3run::PickFace PowerFace(int code, int i, int ki) {  // one of the three starting powers. ki: his most Ki
    n3run::PickFace f; const int p = PowerOf(code, i); f.kind = n3run::kPkDeal; f.icon = PowerAt(p).icon;
    snprintf(f.tag, sizeof f.tag, "Starting power"); snprintf(f.name, sizeof f.name, "%s", PowerAt(p).name); snprintf(f.say, sizeof f.say, "%s", PowerAt(p).say); PowerText(p, 1, ki, f.text, sizeof f.text);
    return f;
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
