// menu_rules_calc.h - One boss menu rules from the 2.0.26 audit (batch B8). Pure: no game, no Windows calls.
// Tests: mod/bossrush/tests/menu_rules_test.cpp (also checks every key named here against the generated settings catalogue).
//  - RemovedSwitch: One boss's own extra on/off switches are gone (M20). The in-game Mods page entry ([Mods] BossRush in
//    Nioh3Engine.ini, the same key Mod Forge writes) is the only on/off. Their rows are never listed and the code no longer reads them.
//  - LiveOf: plain flags that are read where they are used (no hook depends on them), so a menu edit applies at once (M27).
#pragma once
#include <cstring>

namespace brmenu {

inline bool KeyIs(const char* s, const char* k, const char* S, const char* K) { return s && k && !std::strcmp(s, S) && !std::strcmp(k, K); }

inline bool RemovedSwitch(const char* section, const char* key) {
    if (KeyIs(section, key, "General", "Enabled") || KeyIs(section, key, "Rematch", "Enable") || KeyIs(section, key, "Menu", "Overlay")) return true;
    // no row either: for the ini file only (menu audit 2026-12-25). The code still reads these
    for (const char* k : {"FightNow", "FightNowWarp", "FightNowSpawn", "ShowUnverified"}) if (KeyIs(section, key, "Rematch", k)) return true;
    return KeyIs(section, key, "General", "DecryptWaitSeconds");
}

enum LiveKey { kLiveNone = -1, kDirectStart, kHiddenDuels, kShowAll, kShowUnverified, kFightNow, kFightNowWarp, kFightNowSpawn, kArenaCapture, kLiveN };
struct LiveName { const char *section, *key; };
inline const LiveName& LiveNameOf(int i) {
    static const LiveName k[kLiveN] = {{"Rematch", "DirectStart"}, {"Rematch", "HiddenDuels"}, {"Rematch", "ShowAll"}, {"Rematch", "ShowUnverified"},
                                       {"Rematch", "FightNow"}, {"Rematch", "FightNowWarp"}, {"Rematch", "FightNowSpawn"}, {"Rematch", "ArenaCapture"}};
    return k[i < 0 || i >= kLiveN ? 0 : i];
}
inline int LiveOf(const char* section, const char* key) {
    for (int i = 0; i < kLiveN; ++i)
        if (KeyIs(section, key, LiveNameOf(i).section, LiveNameOf(i).key)) return i;
    return kLiveNone;
}
// the help text a live row shows instead of the catalogue's "restart the game to apply"
inline const char* LiveHelp() { return "Saved and applied at once (no restart)."; }

// 0/1 flag text of a Choice row ("0" / "1"); anything else = the default
inline bool FlagOf(const char* text, bool def) { return text && text[0] && !text[1] && (text[0] == '0' || text[0] == '1') ? text[0] == '1' : def; }

}  // namespace brmenu
