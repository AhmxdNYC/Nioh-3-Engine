// bossrush_settings_calc.h - Boss Rush saved settings: Nioh3BossRematch_bossrush.txt beside the ini (preset, overlay, custom list, difficulty,
// arena, slider values). Unknown keys and bad values keep the defaults; a v1 on_death line is ignored. Pure: tests/boss_rush_test.cpp.
#pragma once
#include <string>
#include <vector>
#include "bossrush_list_calc.h"
#include "bossrush_difficulty_calc.h"
#include "bossrush_arena_calc.h"

namespace brush {

// ---- persisted settings (Nioh3BossRematch_bossrush.txt beside the ini) ----
// A death always ends the run (no setting): an "on_death=" line left by v1 is read and ignored.
struct Settings {
    std::vector<std::string> custom;
    int preset = kStory;
    int difficulty = kDiffDefault;
    int arena = kArenaOwn;
    std::string arenaBoss;  // One arena: the boss id whose arena the run uses; empty = the run's first boss
    Mods mods = DiffMods(kDiffDefault);  // the slider values (a preset's own values unless Custom)
    bool overlay = true;
};
inline std::string SaveText(const Settings& s) {
    std::string t = "# Nioh3BossRematch Boss Rush (written by the mod menu)\n";
    t += "preset="; t += PresetKey(s.preset); t += "\n";
    t += "overlay="; t += s.overlay ? "1" : "0"; t += "\n";
    t += "difficulty="; t += DiffKey(s.difficulty); t += "\n";
    t += "arena="; t += ArenaKey(s.arena); t += "\n";
    t += "arena_boss="; t += s.arenaBoss; t += "\n";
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
        } else if (k == "arena") {
            if (const int a = ArenaParse(v); a >= 0) { s.arena = a; any = true; }
        } else if (k == "arena_boss") {
            if (v.empty() || ValidId(v)) { s.arenaBoss = v; any = true; }
        } else if (k == "mods") {
            s.mods = ModsParse(v, s.mods); any = true;
        }
    }
    if (s.difficulty != kDiffCustom) s.mods = DiffMods(s.difficulty);  // a preset always means its own values
    else s.mods = ClampMods(s.mods);
    return any;
}

}  // namespace brush
