// mode_home.h - tabs that hold several modes, each a mod of its own: "Bosses" (Boss Rush, Roguelike) and "Training" (Boss Practice,
// Combo Trials, Player settings). Their front page picks a mode and has each mode's switch. Which mode is in which tab is the table below; Mod Forge and
// the Mods page read the same grouping from Card= in the manifests (menu_look_test compares them).
// Every mode has its own DLL and pages, so each one works, and shows its options, when the others are off (Player settings is a page of
// Boss Practice's mod, so that one's switch is its switch). A mode that is off says so
// here; one that is not installed is not listed. Included by items.h.
#pragma once

inline bool g_modeSwitchHead = true;  // the header above the first switch of this drawing (draw.h)

namespace modehome {
const char* const kGroups[kModeGroupN] = {"Bosses", "Training"};
struct Mode {
    int group;
    const char* mod;   // [Mods] key
    int row;           // its hosted tab, 0 = the tab of its manifest
    const char* with;  // the mode whose mod it belongs to (no switch of its own), null = a mod of its own
    const char* name;
    const char* note;  // one line under the name
    const char* help;
};
const Mode kModes[kModeN] = {
    {0, "BossRush", kBossRushRow, nullptr, "Boss Rush", "Fight one boss, or a run of bosses",
     "Boss Rush: fight one boss in its own arena, or a run of bosses back to back in the arena you pick."},
    {0, "Roguelike", 0, nullptr, "Roguelike", "Room after room with a new character, until you die",
     "Roguelike: pick a class, choose a door after every room and build your weapons and cards. Or a Boss run: your own character, bosses only."},
    {1, "Training", kPracticeRow, nullptr, "Boss Practice", "Practice a boss: it waits for you",
     "Boss Practice: pick an arena or stay where you are, add bosses and control their moves. You retry in place when you die."},
    {1, "ComboTrials", 0, nullptr, "Combo Trials", "Record a combo and play it back step by step",
     "Combo Trials: record a combo, then play it back step by step. It shows moves that are too early, too late or wrong."},
    {1, "Training", kPlayerRow, "Boss Practice", "Player settings", "Infinite health, Ki, damage and speed",
     "Player settings: infinite health, your Ki, damage and speed, Ki Pulse timing and more."},
};
enum State { kMissing, kOff, kRestart, kOpen };  // kRestart: switched on, starts with the next launch

inline int IndexIn(int id, int first) { return id >= first && id < first + kModeN ? id - first : -1; }
inline int HomeOf(int id) { return id >= kModeHomeFirst && id < kModeHomeFirst + kModeGroupN ? id - kModeHomeFirst : -1; }
// Manifest tab i's mode group, -1 = none. By its Card=, so a mod of another author can join a group too.
inline int GroupOfTab(int i) {
    if (i < 0 || i >= modtabs::TabCount()) return -1;
    for (int g = 0; g < kModeGroupN; ++g) if (!_stricmp(modtabs::g_tabs[i].m.card.c_str(), kGroups[g])) return g;
    return -1;
}
// The tab a mode opens, 0 = none now (off, not installed or not loaded).
inline int Dest(int m) {
    if (kModes[m].row) return HostedModLoaded(kModes[m].row) ? kModes[m].row : 0;
    for (int i = 0; i < modtabs::TabCount() && i < kModTabMax; ++i)
        if (!_stricmp(modtabs::g_tabs[i].m.name.c_str(), kModes[m].mod)) return ModTabOn(i) ? kModTabFirst + i : 0;
    return 0;
}
inline int ModRow(int m) {  // its place in the Mods page list (modtabs::g_names), -1 = none
    for (int i = 0; i < (int)modtabs::g_names.size(); ++i)
        if (!_stricmp(modtabs::g_names[i].c_str(), kModes[m].mod)) return i;
    return -1;
}
inline bool SwitchOn(int m) {
    const int i = ModRow(m);
    return i >= 0 && (i >= (int)modtabs::g_on.size() || modtabs::g_on[i]);
}
inline State Of(int m) {
    if (Dest(m)) return kOpen;
    if (!modtabs::InstalledHere(kModes[m].mod) || ModRow(m) < 0) return kMissing;
    return SwitchOn(m) ? kRestart : kOff;
}
inline bool AnyOpen(int g) {
    for (int m = 0; m < kModeN; ++m) if (kModes[m].group == g && Dest(m)) return true;
    return false;
}
// Every page of a group's tab: the front page, then its modes in the order of the table.
template <class Add>
void AddTabs(int g, Add&& add) {
    add(kModeHomeFirst + g);
    for (int m = 0; m < kModeN; ++m) if (kModes[m].group == g) if (const int d = Dest(m)) add(d);
    for (int i = 0; i < modtabs::TabCount() && i < kModTabMax; ++i) if (GroupOfTab(i) == g && ModTabOn(i)) add(kModTabFirst + i);
}
inline bool NeedsRestart(int m) {  // the switch and what runs now differ, and only a restart brings them together
    const int i = ModRow(m);
    return i >= 0 && Of(m) != kMissing && !modstate::Applies(modtabs::FactsOf(i), SwitchOn(m));
}
// what to do about a mode that is not open
inline std::string NotOpenText(int m, const char* off) {
    if (Of(m) == kRestart) return "It starts with the next launch: restart the game.";
    return kModes[m].with ? std::string("It comes with ") + kModes[m].with + ": turn that on with its switch below." : std::string(off);
}
inline const char* ValueText(int m) {
    const State s = Of(m);
    return s == kOpen ? "A: open" : s == kRestart ? "Restart the game" : "Switched off";
}
template <class Add>
void AddRows(int g, Add&& add) {
    for (int first : {kModeFirst, kModeSwitchFirst})
        for (int i = 0; i < kModeN; ++i) if (kModes[i].group == g && Of(i) != kMissing && !(first == kModeSwitchFirst && kModes[i].with)) add(first + i);
}
inline bool Explain(int id, char (&what)[320], char (&effect)[320]) {
    if (const int g = HomeOf(id); g >= 0) {
        std::string names;
        for (const Mode& m : kModes) if (m.group == g) names += (names.empty() ? "" : ", ") + std::string(m.name);
        snprintf(what, sizeof what, "%s: %s in one place.", kGroups[g], names.c_str());
        snprintf(effect, sizeof effect, "A / Enter opens this page.");
        return true;
    }
    if (const int m = IndexIn(id, kModeFirst); m >= 0) {
        const State s = Of(m);
        snprintf(what, sizeof what, "%s", kModes[m].help);
        snprintf(effect, sizeof effect, "%s", s == kOpen ? "A opens it. B comes back here." : NotOpenText(m, "It is off. Turn it on with its switch below.").c_str());
        return true;
    }
    if (const int m = IndexIn(id, kModeSwitchFirst); m >= 0) {
        snprintf(what, sizeof what, "Turn %s on or off. The other modes stay as they are.", kModes[m].name);
        snprintf(effect, sizeof effect, "%s", modtabs::g_note[0] ? modtabs::g_note
                 : NeedsRestart(m) ? "Restart the game to apply." : modtabs::LiveToggle(ModRow(m)) ? "Applies now, no restart needed." : "Needs a game restart to apply.");
        return true;
    }
    return false;
}
}  // namespace modehome
inline const char* ModeGroupLabel(int g) { return g >= 0 && g < kModeGroupN ? modehome::kGroups[g] : ""; }
