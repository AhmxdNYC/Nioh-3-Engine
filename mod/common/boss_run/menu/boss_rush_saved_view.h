// boss_rush_saved_view.h - a run of bosses as it goes into a code (saved_runs_calc.h): the one that is picked now, what is in one and what is missing to fight it here, and
// how it becomes the picked one. Boss Rush's saved runs (bossrush/saved_menu.h) and Roguelike's setup codes (roguelike/rl_share.h). Worker only.
// Included by the mod's .cpp inside namespace bossrush, after boss_rush_menu.h.
#pragma once
// the run as it is picked now; own = the player's own list, whatever is picked
saved::Run SvNow(bool own) {
    saved::Run r;
    const int preset = own ? (int)brush::kCustom : g_rushCfg.preset;
    snprintf(r.name, sizeof r.name, "%s", preset == brush::kCustom ? "My run" : brush::PresetName(preset));
    r.ids = own ? g_rushCfg.custom : RushListIds(preset);  // a random run: the bosses it has drawn now
    if ((int)r.ids.size() > brush::kMaxEntries) r.ids.resize(brush::kMaxEntries);
    r.difficulty = g_rushCfg.difficulty; r.mode = g_rushCfg.mode; r.arena = g_rushCfg.arenaBoss; r.mods = g_rushCfg.mods;
    const fightopt::Set s = RushFightSet();
    for (int i = 0; i < saved::kRuleN; ++i) {
        const saved::RuleSpec& q = saved::kRules[i];
        const int v = fightopt::Can(s, q.rule) ? fightopt::Get(s, q.rule) : -1;
        r.rule[i] = v < 0 ? -1 : v < q.lo ? q.lo : v > q.hi ? q.hi : v / q.step * q.step;
    }
    return r;
}
const char* SvRuleText(int i, int v, char* b, size_t n) {
    const fightopt::Row* row = fightopt::Find(fightopt::kItem + saved::kRules[i].rule);
    if (row && row->kind == fightopt::kPercent) snprintf(b, n, "%d %%", v);
    else if (row && row->kind == fightopt::kMs) snprintf(b, n, "%d.%d s", v / 1000, v % 1000 / 100);
    else snprintf(b, n, "%s", v ? "ON" : "OFF");
    return b;
}
struct SvLine { const char* group; std::string text; uint32_t color; };
// What is in a run, and what is missing to fight it here
std::vector<SvLine> SvLines(const saved::Run& r) {
    std::vector<SvLine> l;
    char b[160], v[24];
    int cannot = 0;
    for (const std::string& id : r.ids) cannot += RushIdWhy(id) != nullptr;
    const char* const run = "The run";
    if (cannot) { snprintf(b, sizeof b, "%d of its bosses cannot start here now, they are skipped", cannot); l.push_back({run, b, cOrange}); }
    l.push_back({run, std::string("Difficulty: ") + brush::DiffName(r.difficulty), cGray});
    l.push_back({run, std::string("Modifiers: ") + brush::ModeName(r.mode), cGray});
    l.push_back({run, "The arena: " + (r.arena.empty() ? std::string(BR_CARDS ? "a new one for each boss" : "the first one you can reach") : r.arena == brush::kArenaFirstBoss ? std::string("the first boss's")
                      : RushRowById(r.arena) < 0 ? "one your version does not know (" + r.arena + ")" : std::string(RushNameOf(r.arena)) + "'s"), !r.arena.empty() && r.arena != brush::kArenaFirstBoss && RushArenaPickWhy(RushRowById(r.arena)) ? cOrange : cGray});
    if (r.difficulty == brush::kDiffCustom)
        for (int i = 0; i < brush::kModRows; ++i) {
            const int f = brush::ModPageOrder(i);
            if (r.mods.v[f] != brush::ModInfo(f).def) l.push_back({"Difficulty values that are not the plain game's", std::string(brush::ModInfo(f).label) + ": " + brush::ModText(r.mods, f), cGray});
        }
    const fightopt::Set s = RushFightSet();
    const size_t before = l.size();
    for (int i = 0; i < saved::kRuleN; ++i) {
        const fightopt::Row* row = fightopt::Find(fightopt::kItem + saved::kRules[i].rule);
        const int now = fightopt::Can(s, saved::kRules[i].rule) ? fightopt::Get(s, saved::kRules[i].rule) : -1;
        if (!row || r.rule[i] < 0 || r.rule[i] == (now >= 0 ? now : row->def)) continue;
        if ((row->rule == N3_BR_COMBO_MS && r.rule[1] != 1) || (row->rule == N3_BR_FINAL_BLOW_MS && r.rule[3] != 1)) continue;  // a time that does not count in this run
        snprintf(b, sizeof b, "%s: %s%s", row->label, SvRuleText(i, r.rule[i], v, sizeof v), now < 0 ? "   (turn on Training for it)" : "");
        l.push_back({"Fight options that change", b, now < 0 ? cOrange : cYellow});
    }
    if (l.size() == before) l.push_back({"Fight options that change", "none", cDim});
    for (size_t i = 0; i < r.ids.size(); ++i) {
        const char* why = RushIdWhy(r.ids[i]);
        const bool known = RushRowById(r.ids[i]) >= 0;
        snprintf(b, sizeof b, "%2d. %-40.40s %.60s", (int)i + 1, known ? RushNameOf(r.ids[i]) : "a boss your version does not know", why ? known ? why : "" : "");
        l.push_back({"Bosses", b, why ? cOrange : cGray});
    }
    return l;
}
// It becomes the picked run (the player's own list). Returns how many Fight options could not be set
int SvTake(const saved::Run& r) {
    g_rushCfg.preset = brush::kCustom; g_rushCfg.custom = r.ids; g_rushCfg.arenaBoss = r.arena;
    g_rushCfg.difficulty = r.difficulty; g_rushCfg.mods = r.difficulty == brush::kDiffCustom ? r.mods : brush::DiffMods(r.difficulty); g_rushCfg.mode = r.mode;
    const fightopt::Set s = RushFightSet();
    int no = 0;
    for (int i = 0; i < saved::kRuleN; ++i) {
        if (r.rule[i] < 0) continue;
        const int rule = saved::kRules[i].rule;
        if (fightopt::Can(s, rule)) { if (fightopt::Get(s, rule) != r.rule[i] && s.tool->rule_set(rule, r.rule[i], 0) < 0) ++no; continue; }
        const fightopt::Row* row = fightopt::Find(fightopt::kItem + rule);
        no += row && r.rule[i] != row->def;
    }
    return no;
}
