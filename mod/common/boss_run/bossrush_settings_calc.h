// bossrush_settings_calc.h - Boss Rush saved settings: Nioh3BossRush_lists.txt beside the ini (preset, HUD, custom list, difficulty,
// arena, slider values). Unknown keys and bad values keep the defaults; a v1 on_death line is ignored. Pure: tests/boss_rush_test.cpp.
#pragma once
#include <string>
#include <vector>
#include "bossrush_ident.h"
#include "bossrush_list_calc.h"
#include "../bossrush_difficulty_calc.h"
#include "bossrush_arena_calc.h"
#include "bossrush_hud_calc.h"

namespace brush {

// Move cancelling ([BossRush] MoveCancel, 1 = default): what Boss Rush publishes as N3CTX_RUSH_MOVE_CANCEL (shared/abi/bossrush_abi.h):
// its ini switch while [Mods] BossRush is on, else 0.
inline int MoveCancelPub(bool on, int ini) { return on && ini != 0 ? 1 : 0; }

// ---- persisted settings (Nioh3BossRush_lists.txt beside the ini) ----
// A death always ends the run (no setting): an "on_death=" line left by v1 is read and ignored.
struct Settings {
    std::vector<std::string> custom;
    int preset = kStory;
    int difficulty = kDiffDefault;
    std::string arenaBoss;  // the run's arena: this boss's arena; "" = the default arena; kArenaFirstBoss = the run's first boss's
    Mods mods = DiffMods(kDiffDefault);  // the slider values (a preset's own values unless Custom)
    bool hud = true;              // the Boss Rush HUD (the overlay, bossrush_hud_calc.h); v1/v2 files: overlay=
    int hudPos = N3HUD_POS_LEFT;  // hud_pos=left|right|top
    int mode = kModeMixed;        // test11 Modifiers: mode=mixed|fast|slow|od|cancels|none
    int oldWeather = -1;          // random_weather=0|1 of an older file: it goes to the ini once (bossrush_state.h); -1 = the file has none
    bool picks = false;           // picks=0|1: a card between two fights (bossrush_picks_calc.h)
    int pickCode = 0;             // pick_code=0..99999: the run code, 0 = a new one for every run
    int kiColors = -1;            // B8: ki_colors=0|1, the boss Ki bar colours (Boss Rush's own setting); -1 = never set here (take Training's once)
};
inline std::string SaveText(const Settings& s) {
    std::string t = "# Nioh3BossRematch " BR_NAME " (written by the mod menu)\n";
    t += "preset="; t += PresetKey(s.preset); t += "\n";
    t += "hud="; t += s.hud ? "1" : "0"; t += "\n";
    t += "hud_pos="; t += HudPosKey(s.hudPos); t += "\n";
    t += "difficulty="; t += DiffKey(s.difficulty); t += "\n";
    t += "arena_boss="; t += s.arenaBoss; t += "\n";
    t += "mods="; t += ModsText(s.mods); t += "\n";
    t += "mods_rules="; t += std::to_string(kModsRules); t += "\n";
    t += "mode="; t += ModeKey(s.mode); t += "\n";
    if (s.oldWeather >= 0) { t += "random_weather="; t += s.oldWeather ? "1" : "0"; t += "\n"; }  // not carried over yet
    t += "picks="; t += s.picks ? "1" : "0"; t += "\n";
    t += "pick_code="; t += std::to_string(s.pickCode); t += "\n";
    if (s.kiColors >= 0) { t += "ki_colors="; t += s.kiColors ? "1" : "0"; t += "\n"; }
    t += "custom="; t += JoinList(s.custom); t += "\n";
    return t;
}
// unknown keys and bad values keep the defaults; true when at least one key was read
inline bool LoadText(const std::string& text, Settings& s) {
    bool any = false, mods = false; int rules = 0;
    for (const auto& line : rcore::Lines(text)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
        while (!v.empty() && (v[0] == ' ' || v[0] == '\t')) v.erase(0, 1);
        if (k == "preset") {
            for (int p = 0; p < kPresetCount; ++p) if (v == PresetKey(p)) { s.preset = p; any = true; }
        } else if (k == "hud" || k == "overlay") {  // overlay= : the v1/v2 progress overlay switch, now the HUD's
            if (v == "0" || v == "1") { s.hud = v == "1"; any = true; }
        } else if (k == "hud_pos") {
            s.hudPos = HudPosParse(v, s.hudPos); any = true;
        } else if (k == "custom") {
            s.custom = ParseList(v); any = true;
        } else if (k == "difficulty") {
            for (int d = 0; d < kDiffCount; ++d) if (v == DiffKey(d)) { s.difficulty = d; any = true; }
        } else if (k == "arena") {
            any = true;  // v2 arena=own|here|first|one: there is only the picked arena now (arena_boss)
        } else if (k == "arena_boss") {
            if (v.empty() || ValidId(v)) { s.arenaBoss = v; any = true; }
        } else if (k == "mode") {
            s.mode = ModeParse(v, s.mode); any = true;
        } else if (k == "mods") {
            s.mods = ModsParse(v, s.mods); any = mods = true;
        } else if (k == "mods_rules") {
            rules = std::atoi(v.c_str());
        } else if (k == "random_weather") {
            if (v == "0" || v == "1") { s.oldWeather = v == "1"; any = true; }
        } else if (k == "picks") {
            if (v == "0" || v == "1") { s.picks = v == "1"; any = true; }
        } else if (k == "pick_code") {
            if (!v.empty() && v.size() <= 5 && v.find_first_not_of("0123456789") == std::string::npos) { s.pickCode = std::stoi(v); any = true; }
        } else if (k == "ki_colors") {
            if (v == "0" || v == "1") { s.kiColors = v == "1"; any = true; }
        }
    }
    if (s.difficulty != kDiffCustom) s.mods = DiffMods(s.difficulty);  // a preset always means its own values
    else s.mods = ClampMods(mods && rules < kModsRules ? ModsFromOld(s.mods) : s.mods);
    return any;
}

}  // namespace brush
