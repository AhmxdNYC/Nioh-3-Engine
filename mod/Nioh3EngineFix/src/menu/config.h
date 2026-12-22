// ---- configuration ([Menu]) ------------------------------------------------------------------------------------------
struct KeyDef {
    const char* name;
    UINT vk;
    uint8_t dik;
};
const KeyDef kKeys[] = {
    {"F1", VK_F1, 0x3B},  {"F2", VK_F2, 0x3C},   {"F3", VK_F3, 0x3D},         {"F4", VK_F4, 0x3E},
    {"F5", VK_F5, 0x3F},  {"F6", VK_F6, 0x40},   {"F7", VK_F7, 0x41},         {"F8", VK_F8, 0x42},
    {"F9", VK_F9, 0x43},  {"F10", VK_F10, 0x44}, {"F11", VK_F11, 0x57},       {"F12", VK_F12, 0x58},
    {"Insert", VK_INSERT, 0xD2}, {"Home", VK_HOME, 0xC7}, {"End", VK_END, 0xCF}, {"PageUp", VK_PRIOR, 0xC9},
    {"PageDown", VK_NEXT, 0xD1}, {"Pause", VK_PAUSE, 0xC5}, {"ScrollLock", VK_SCROLL, 0x46},
};

struct Cfg {
    int enabled = 1;
    int layout = 1;  // 1 grouped pages, 0 original flat layout (automation compatibility)
    UINT vk = VK_F10;
    uint8_t dik = 0x44;
    char keyName[16] = "F10";
    uint32_t holdMask = XINPUT_GAMEPAD_START;
    char holdName[48] = "Start";
    int holdMs = 5000;  // 0 = press the button combo (no hold)
    int gesture = 1;    // [Menu] Gesture: 1 TripleTap (default), 0 Hold
    int tapWindowMs = 900;
    int tapGapMs = 300;
    int swallowTaps = 1;
    float scale = 0;    // 0 = auto
    int pauseHint = 2;  // [Menu] PauseHint: 2 always, 1 while a game menu is open, 0 off
    int promptShown = 1;  // [Menu] OverlayPromptShown: 0 = the first-launch 'keep the shortcuts?' popup has not been answered (1 = never ask)
    int pauseHintOn = 2;  // the PauseHint value OverlayKey turns the reminder back on to (the last non-zero one)
    UINT ovVk = 0;        // [Menu] OverlayKey: toggles the top-right reminder (0 = none)
    uint8_t ovDik = 0;
    char ovKeyName[16] = "None";
    int ovPad = 1;        // [Menu] OverlayPad: 1 = hold View / Back + press D-pad Down toggles the reminder like OverlayKey (0 = off)
    int pauseSrc = 2;          // [Menu] PauseHintSource: 0 Menu (the game's own "menu open" signal), 1 StopFlags (G+58B/58C), 2 Both
    int freezeGame = 1;        // [Menu] FreezeGame: request the 58B stop flag (game time stops) while the mod menu is open
    int gmRepeat = 1;          // [Menu] GameMenuRepeat: held D-pad / bumpers repeat, a held left stick pulses the D-pad (#138311; triggers untouched, #137566) in the game's own menus (#137069); the left stick is centred for the game while a time-running game menu is open (#140978)
    int ovMenuHide = 1;        // human #156704 [Menu] HideOverlaysInGameMenus: mod overlays hide while a game menu is open
    int gmRepeatSpeed = 1;     // [Menu] GameMenuRepeatSpeed: 0 Slow, 1 Normal (= mod menu 400 / 90 ms), 2 Fast
    uint8_t escDik = 0x01;     // [Menu] KeyTripleTap = Escape: press Escape 3x to open the menu (0 = off)
    int panelCols = 84;        // [Menu] PanelWidth: 58..104 columns (default 84 = ~8 tabs visible at once, extended left)
    int panelDock = 0;         // [Menu] PanelDock: 0 = Right, 1 = Left, 2 = Center
    int panelPosX = 0;         // [Menu] PanelOffsetX: -100..100 (% of horizontal travel from dock anchor)
    int panelPosY = 0;         // [Menu] PanelOffsetY: 0..100 (% of vertical travel; 0 = top, 50 = middle, 100 = bottom)
    int panelHeightPct = 66;   // [Menu] PanelHeight: 50..90 (% of screen height)
    int rememberPos = 1;       // [Menu] RememberPosition: reopening returns to the last tab / page / row (0 = always the first tab)
    int lookHeightPct = 88;    // [Menu] LookHeight: PanelHeight of the new look, 50..96
    int lookPosY = 50;         // [Menu] LookOffsetY: PanelOffsetY of the new look (50 = middle)
    int look = 0;              // [Menu] Look: 0 = New (the MenuUi tool's picture), 1 = Classic (text menu)
    std::string tabOrder;      // [Menu] TabOrder: top tab labels in the player's order, '|'-separated (empty = default; menu/taborder.h)
    std::string tabHidden;     // [Menu] TabHidden: top tab labels the player hid, '|'-separated ("Menu" can never be hidden)
};
Cfg g_cfg;
Host g_host;
// #anybuild: the menu's own game-address check, one flag per engine feature (AnyBuildCheck in Configure, which runs after
// gamerva::Verify). A flag is on for 3.00.02 and for any other exe with the DLC2 layout whose fixed addresses for THAT feature
// (rvas.json used_in of the named source files) were all found by byte pattern (gamerva::SitesOk); a failed check turns only that
// feature off, with a log line. Every read of game memory is guarded (Rd / __try / titlegate::GuardedRead). Which game screen is up
// comes from the GameState tool (common/game_gate_calc.h), which finds its own code.
struct AnyBuildOk {
    bool freeze = false;       // [Menu] FreezeGame: the frame manager's stop-request counter (freeze.h)
    bool prompt = false;       // first-launch overlay prompt: the game's mode stack (titlegate.h / titlegate_core.h)
    bool xinputIat = false;    // hooks.h: XInputGetState IAT slot when the import walk does not find it
};
AnyBuildOk g_anyb;
std::wstring g_ini;      // Nioh3EngineFix.ini
std::wstring g_menuIni;  // Nioh3Menu.ini: the menu's and overlay's own settings
// The ini a setting is saved in. Every read, save and reload of a setting goes through here or uses g_menuIni for a [Menu] key.
const std::wstring& IniOf(const char* section, const char* key) { return N3Menu_Has(section, key) ? g_menuIni : g_ini; }
std::string Ascii(const std::wstring& w) {  // section and key names are ASCII
    std::string s;
    for (const wchar_t c : w) s.push_back((char)c);
    return s;
}
const wchar_t* IniOfRow(const setting_ui::Def& d) { return IniOf(d.section, d.key).c_str(); }
bool g_configured = false;
volatile LONG g_disabled = 0;
volatile LONG g_shrineResyncBaseline = 0;
