// Mod manifests (TASK #197309, human #197307): each Mods/<Folder>/manifest.ini describes one mod for the loader and
// the in-game menu. Pure C++17 (no Windows calls) so tests/manifest_test.cpp checks it offline.
//
// Format (one [Mod] block, then any number of [Row] blocks, in menu order; ';' or '#' starts a comment line):
//   [Mod]
//   Name=StyleMeter            required. Letters, digits, '_' (max 32). Also the [Mods] / [MenuNames] key in Nioh3Engine.ini.
//   Version=1.0                optional, shown on the Mods tab
//   Dll=Nioh3StyleMeter.dll    required. A file name in the same folder (no path, ends in .dll)
//   DisplayName=Style Meter    optional name people see (Mods tab row, notes; max 32, default = Tab, else Name; TASK #197409)
//   Tab=Style Meter            optional menu tab title (default = Name). The user can rename it: [MenuNames] Name=Title
//   Ini=Nioh3Training.ini      optional settings file the rows read and write (default = <Name>.ini)
//   IniIn=root                 'root' = Ini is in the game folder, 'mod' (default) = in this mod's folder
//   Requires=Training          optional, comma list of other mods' Names this mod needs loaded (it does nothing without them).
//                              The one place a dependency is declared (report #304): the loader warns, Mod Forge and the
//                              in-game Mods page turn the required mod on with it. Mods without a manifest: n3requires.h.
//   Order=60                   optional load position, 0..9999, low first (default = after every mod that has one, folders by name).
//                              A mod whose Init must run before another's gets the lower number.
//   LiveToggle=1               optional: the mod may be loaded while its [Mods] switch is off and stays idle until the switch turns
//                              on (it reads its Core flag, mod_flag). Without it, off = not loaded, and turning it on needs a restart.
//   LoadWhenOff=1              optional: a mod that is off is still loaded at the start, so its Init can put back what it changed on
//                              disk. It must read its Core flag and do nothing else; turning it on still needs a restart, and to
//                              other mods (Requires=, Combo=) it counts as off.
//   DefaultOn=0                optional: off until the player turns it on (default 1 = on). The loader writes [Mods] <Name>=0 once,
//                              when the key is missing. Mod Forge's pack switches never turn such a mod on.
//   BeforeGame=1               optional: the game's main waits (10 s at most) until this mod or tool says it is ready (loader_ctx.h
//                              N3CTX_LOADER_READY): for hooks that must be there before the game creates its device or sizes its pools
//   Overlay=1                  optional: the mod replaces game files through the ASI loader while it is on (overlay_list_calc.h);
//                              the list and the files are in its folder, overlay\overlay.txt. Switching it needs a restart.
//   Category=Overlays          optional: the heading the Mods page and Mod Forge show the mod under. Which mods make up a pack is Mod
//                              Forge's own list (launcher/forge-core/default_packs.ini) and the player's choice, never the mod's.
//                              Pack= / SubPack= of older mods by others are accepted and not used here.
//   Groups=Overlays,My Tools,Combat & Gameplay  optional: the order of those headings (Category= names), in the in-game menu and in Mod Forge.
//                              The Menu tool's manifest has the whole list: '*' in it is the place of every heading that is in nobody's list,
//                              and 'heading|name' gives its tab in the menu another name. Another mod's list only puts a new heading after
//                              the one before it.
//   TextGroups=...             optional (the Menu tool): the same list for the plain text menu, which has its own order
//   OldGroups=HUD & Meters>Overlays,...  optional: headings and tabs that have another name now (old>new). Manifests and the player's saved
//                              tab order that still say the old one are read as the new one.
//   OldTabs=Training>Modes,... optional: the same for tabs of the menu only (the player's saved tab order)
//   HudParts=Style Meter,...   optional (the Menu tool): the names of the parts in a HUD layout code, by number from 1. Append only
//   Codes=BR|Boss Rush|Boss Rush > A run > Saved runs and codes  optional: a kind of share code (codes_abi.h) that belongs to this mod: its two
//                              letters, its name, where it is pasted. More than one: separated by ';'. So that a code pasted in the
//                              wrong place is named, in Mod Forge too
//   ResetKeeps=Sec.Key,...      optional: ini Section.Key pairs left alone by "Reset this mod" / "Reset all mods" (e.g. a mod's own
//                              enable switch, saved codes or author name). [Feature] switches are always kept too.
//   ConfigGroups=Sec|Label,... optional (the Menu tool): the plain-text "Configuration by ini section" list and plain labels for sections.
//   Card=Bosses                optional: installed mods with the same Card= are shown as one mod of that name (max 32, plain ASCII) with
//                              one switch for all of them and one for each inside, in Mod Forge and on the Mods page. Only how they are
//                              shown: each keeps its own [Mods] key, DLL and settings, and none needs another.
//   SettingsHeading=Camera & Look  optional: the heading Mod Forge lists the mod's settings page under (max 40 characters; default =
//                              Installed Mods). A new one is fine: Mod Forge makes it. Only a heading: it groups no mods and is no pack.
//   ReportArea=meters          optional: the report group its log lines and settings go to (core, stream, fps, meters, rush, training,
//                              outfit, load, update; default = core for ours, 'thirdparty' when nothing says so)
//   IniPollMs=1000             optional: the mod re-reads its own ini about this often, so Mod Forge says a change needs no restart
//   Log=Nioh3Weather.log       optional: its log file (default = the Dll name with .log; 'none' = it writes no log of its own)
//   LogIn=root                 'root' = the log is in the engine folder, 'mod' (default) = in this mod's folder
//   ReportFile=Nioh3PlayerLog.txt  optional: one more text file in the engine folder whose newest part goes in a report (.txt or .log)
//   ReportLogLines=40          optional: how many of its newest log lines a report should carry, 1..100 (default = the usual few)
//   ReportIni=1                optional: a report carries its settings file. All of these only count for our own mods (Core's
//                              "modules" service, shared/abi/modules_abi.h); of anybody else's mod a report has the name and version
//   ProfileGroup=gameplay|performance   optional: Mod Forge's quick profiles switch the mod with that group
//   ShowsOnly=1                optional: the mod only shows things: nothing in a run depends on its settings, so "reset to defaults" may
//                              set them back while one goes
//   Tool=1                     optional: this is a hidden tool (Mods\Tools\<Folder>\manifest.ini), loaded first and always
//   LoadFirst=1                a tool that has to be there before anything else runs (Reports): loaded right after Core, before the
//                              plugins and the other tools. The modules table is not complete at its Init. Ignored without Tool=1.
//   Tell=The mod menu cannot start.  optional (tools): the first line of a Windows message box the loader shows once per start when the
//                              tool is installed but its DLL is missing, does not load or cannot start (Init faults or returns 0)
//   TellWhen=Menu.Enabled,Overlay.FpsCounter  optional, up to 4 Section.Key of the tool's Ini=: no box while every one of them is 0
//                              (absent = 1): the player has switched off all that is missing
//   Uses=Combat,Summon         optional, comma list of tools this mod uses when present (it falls back without them)
//   Combo=BossRush|final style score and rank on the Boss Rush clear card
//                              optional, repeatable (max 4): a bonus this mod gives when another mod is on too. Not a need
//                              (that is Requires=): both mods work alone. Partner Name, '|', a short line (max 64 characters).
//                              Mod Forge and the in-game Mods page show it lit / dim / hidden (n3combo_calc.h). A bad Combo=
//                              line is dropped, never a reason to skip the mod. Mods without a manifest: n3combo_calc.h Builtin().
//   [Row]
//   Type=toggle|slider|list|key|color|text|copy|page
//                              page: not a setting but a page the mod draws itself, or (without Key=) the page of its rows: how it is
//                              called and where it stands. Without any such row the mod's rows are one page, named Tab=, in the group Category=.
//                                Key=page.BossRush.Home  its Page Provider (pages_abi.h). Section= is not needed. menu.X: a page the menu tool
//                                                        draws; section.X: the mod's rows on such a page (sections_abi.h), In= that page
//                                Label=, Short=          its name, and a shorter one for the tab (default = Label)
//                                Note=, Help=            a few words and a line or two about it (max 64 / 240 characters)
//                                Category=               its heading when that is not the mod's own
//                                Order=                  its place under that heading, 0..999, low first (default 500)
//                                Fold=Training           on a front page (menu.Front) it is listed inside a part of that name
//                                In=page.X               it is a part of that page and no tab of its own: B there goes back to that page
//                                When=saves.page         it is there only while this Core value (ctx) is 1
//                                Always=1                its heading's tab is there also when every mod under it is off
//                                Else=                   the heading it stands under while its own one is not there
//                                Session=1|2             the page of a boss fight (1) or a practice (2): the menu opens on it while one runs
//                                Home=1                  its mod may open it by itself and draws the cover over a loading screen; only one
//                              text: a line the player types or pastes in the menu's input box (max 800 characters, the ini value is the
//                              text itself); copy: shown only, A copies its first word (a code) to the clipboard
//   Label=Show meter           required, max 48 characters
//   Section=StyleMeter         required ini section
//   Key=ShowMeter              required ini key
//   Default=1                  required, inside the row's range (not for text and copy: there it is the text, usually left out)
//   Min=0 / Max=100 / Step=5   slider only (Step default 1)
//   Items=Off,Small,Large      list only: 2..16 names, the stored value is the index
//                              color: the mod's own choices in front of the shared colours (common/color_calc.h), 1..16, first = what is
//                              drawn without a pick (default "The mod's own"). The stored value is the index in both together.
//   Hue=45                     color only: where the hue slider of "My own colour" stands at first (default 200)
//                              A color row is one row with a swatch; A opens its three sliders. They are saved in the same section as Hue,
//                              Saturation, Brightness when Key is Preset or Color, else as <Key>Hue, <Key>Saturation, <Key>Brightness.
//   Sets=all                   color only: a row for every color row of the mod at once. Its first choice leaves them alone, its other own choices
//                              turn them all to their first one, a colour goes into each of them (Together below)
//   ForCombo=StyleMeter        toggle, slider and list only: the row belongs to this mod's combo with that partner (a Combo= line above). It is
//                              shown on the Mod Combos page, under that combo, and nowhere else; the value stays in this mod's own Ini.
//                              The first toggle of a combo is the combo's own switch there (so Default=0 is a combo that starts off).
//   When=ComboTrials.Mode      optional Section.Key of another row of this manifest: while that is 0 (off, the first choice) this row does nothing.
//                              The menu greys it and says which setting it needs; the value can still be changed
//   Help=One line of help      optional
//   OffWhile=AiMaster.Enable   optional Section.Key in the same ini: while that value is not 0 the row is greyed out, shows its Default and
//                              takes no input. The saved value stays. The mod itself must ignore the setting then
//   [Hotkey]                   2.0.28 (audit #8): a shortcut the mod reads from its ini, listed on the mod menu's Hotkeys page (no tab row).
//   Kind=key|pad|padmask       key: a key combo in Section/Key ("F7", "120", "Ctrl+F10"); padmask: an XInput button mask number;
//                              pad: a fixed controller gesture, the Pad= text (Section/Key not needed)
//   Label=Boss Rematch overlay required, max 48 characters
//   Section=Menu / Key=Hotkey  the ini value (key / padmask)          Default=F7   the value when the key is absent
//   Pad=Back + D-Up            pad only: the text shown
//   When=Menu.Overlay,Menu.PadGesture  optional, up to 4 Section.Key: listed only while each ini value is not 0 (absent = 1)
//   Shift=Practice.BossHotkeysShift  optional Section.Key: the combo needs Shift while that value is not 0 (absent = 1)
//   WhenOff=act|on|self|Section.Key optional: what the key does while the mod is switched off (it always switches a LiveToggle=1 mod on, menu/modkeys.h).
//                              act: then the shortcut itself, once. on: nothing more (a key that turns something on and off must say so, or
//                              the press would turn it off again). Section.Key: as on, and that setting goes to 1. self: the mod
//                              switches itself with this key, nobody else does anything. Absent: on, and a note says press again
//   Help=One line of help      optional
// A bad [Hotkey] block is dropped (listed in ignored), never a reason to skip the mod.
// A bad manifest is reported with a reason and skipped by the caller; nothing here throws on bad input. Bad is only what leaves the mod
// itself unclear (Name, Dll, Ini, Requires ...). A slip elsewhere costs that one thing: a line that is no key=value is ignored, a bad
// [Row] or [Feature] block is dropped, a tab or other control character counts as a space; each is listed in Manifest::ignored.
// Forward compatible: an unknown key, or a whole unknown [Block], is ignored and listed in Manifest::ignored (the loader and the
// menu log it), never a reason to skip the mod, so a key a newer release adds can never hide an older menu's tab.
// A new key: add it to Mod Forge's lists too (launcher/shrine/Library.cs, linux/shrine_lib.py); guard:manifest_keys fails until then.
#pragma once
#include <cctype>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>
#include "../common/color_calc.h"

namespace n3m {

enum RowType { kToggle = 0, kSlider = 1, kList = 2, kKey = 3, kColor = 4, kText = 5, kCopy = 6 };
constexpr int kPageOrder = 500;     // a page without Order=
struct Page {  // Type=page
    std::string svc, label, shortName, note, help, category, fold, in, when, other;  // other: Else=
    int order = kPageOrder, session = 0;
    bool home = false, always = false;
};
struct Code { std::string id, name, where; };
constexpr int kMaxTextValue = 800;  // characters in a text row's ini value

struct Row {
    RowType type = kToggle;
    std::string label, section, key, help;
    int def = 0, lo = 0, hi = 1, step = 1;
    std::vector<std::string> items;  // list and color rows
    int front = 0;                   // color: how many of the items are the mod's own
    int parent = -1;                 // a slider of a color row: the index of that row, which stands before its three sliders
    bool all = false;                // a color row that sets all others (Sets=all)
    std::string forCombo;            // ForCombo=: the partner's Name. Only in Manifest::comboRows
    std::string offSection, offKey;  // OffWhile=
    std::string defText;             // text and copy rows: Default=
    bool Texty() const { return type == kText || type == kCopy; }  // its ini value is text, not a number
    int when = -1;                   // When=: the index of the row this one needs (not 0), -1 = none
};

struct Feature {
    std::string id, display, desc, category, section, key, ini;
    std::string onValue = "1", offValue = "0";
    bool iniRoot = false;
    bool def = false;
    bool live = false;
};

enum HotkeyKind { kHkKey = 0, kHkPad = 1, kHkPadMask = 2 };
struct Hotkey {
    HotkeyKind kind = kHkKey;
    std::string label, section, key, def, pad, shiftSection, shiftKey, help, whenOff;
    std::vector<std::pair<std::string, std::string>> when;  // Section, Key
};

struct ComboDecl {
    std::string partner;  // the other mod's Name
    std::string text;     // what the two do together, e.g. "final style score and rank on the Boss Rush clear card"
};

struct Manifest {
    std::string name, display, desc, version, dll, tab, ini, category, card, icon;
    bool iniRoot = false;
    bool internal = false;  // Mod Forge internal helper flag (hidden from main Mods list)
    bool showsOnly = false; // ShowsOnly=1: its settings can go back to their defaults while a run goes
    bool tool = false;      // Tool=1: a hidden tool in Mods\Tools\<Folder>\ (tools/README-tools.md): always loaded, no [Mods] key
    bool loadFirst = false; // LoadFirst=1 (tools only)
    int order = -1;           // Order=, -1 = not given (LoadOrder below)
    bool loadWhenOff = false;  // LoadWhenOff=1: loaded switched off too, only to undo what it changed on disk
    bool liveToggle = false;  // LiveToggle=1: may be loaded switched off, then turned on live
    bool beforeGame = false;  // BeforeGame=1: the game waits until it says it is ready (n3engine/src/startgate.h)
    std::string tell;         // Tell= (tools only), "" = the loader only logs a tool that cannot run
    std::vector<std::pair<std::string, std::string>> tellWhen;  // TellWhen=: Section, Key
    bool overlay = false;     // Overlay=1: <mod folder>\overlay\overlay.txt names game files it replaces
    bool defaultOn = true;    // DefaultOn=0: a missing [Mods] key means off
    std::string reportArea;   // ReportArea=, lower case ("" = not given)
    bool iniNamed = false;    // Ini= given (else ini is only the default name)
    std::string log;          // Log=, "" = it has none
    bool logRoot = false;     // LogIn=root
    std::string reportFile;   // ReportFile=, "" = none
    int reportLogLines = 0;   // ReportLogLines=, 0 = the usual few
    bool reportIni = false;   // ReportIni=1
    int iniPollMs = 0;        // IniPollMs=, 0 = the mod reads its ini at start only
    std::string profileGroup; // ProfileGroup=, lower case: "gameplay", "performance" or ""
    std::vector<std::string> needs;  // Requires= names (report #304), validated, no duplicates
    std::vector<std::string> uses;   // Uses= tool names (optional needs: the mod falls back when a tool is absent)
    std::vector<ComboDecl> combos;   // Combo= lines: optional bonuses with another mod (valid ones only, max kMaxCombos)
    std::vector<std::string> ignored;  // "line 12: [Mod] Color" - unknown keys / blocks skipped (max kMaxIgnored kept)
    std::vector<Row> rows;
    std::vector<Row> comboRows;     // the rows with ForCombo=: on the Mod Combos page only (n3combo_calc.h Settings)
    std::vector<Page> pages;        // the rows with Type=page
    std::vector<std::string> groups, textGroups, hudParts, configGroups;  // Groups=, TextGroups=, HudParts=, ConfigGroups=
    std::vector<std::pair<std::string, std::string>> oldGroups, oldTabs, groupIcons;  // OldGroups=, OldTabs=: old, new; GroupIcons=: heading, icon
    std::vector<std::pair<std::string, std::string>> resetKeeps;          // ResetKeeps=: Section, Key
    std::vector<Code> codes;        // Codes=
    std::vector<Feature> features;  // Built-in toggleable features hosted inside this module
    std::vector<Hotkey> hotkeys;    // [Hotkey] blocks (valid ones only, max kMaxHotkeys)
    std::string folder;  // set by the caller: the Mods/<Folder> it came from
};

constexpr size_t kMaxRows = 80;
constexpr size_t kMaxShownRows = 160;  // with the sliders of the color rows
constexpr size_t kMaxFeatures = 48;
constexpr size_t kMaxText = 16384;  // bytes per manifest file read by callers
constexpr size_t kMaxLabel = 48;
constexpr size_t kMaxName = 32;
constexpr size_t kMaxItems = 16;
constexpr size_t kMaxCombos = 4;
constexpr size_t kMaxIgnored = 16;
constexpr size_t kMaxComboText = 64;
constexpr size_t kMaxHotkeys = 32;
constexpr int kMaxOrder = 9999;
constexpr int kNoOrder = kMaxOrder + 1;  // a mod without Order= loads after every mod that has one

inline std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') ++a;
    while (b > a && (unsigned char)s[b - 1] <= ' ') --b;
    return s.substr(a, b - a);
}
inline std::string Lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
inline bool ParseInt(const std::string& s, int& out) {
    if (s.empty() || s.size() > 11) return false;
    char* e = nullptr;
    const long v = std::strtol(s.c_str(), &e, 10);
    if (!e || *e || v < -1000000000L || v > 1000000000L) return false;
    out = (int)v;
    return true;
}
inline bool ValidName(const std::string& s) {
    if (s.empty() || s.size() > kMaxName) return false;
    for (char c : s)
        if (!std::isalnum((unsigned char)c) && c != '_') return false;
    return true;
}
inline bool ValidFile(const std::string& s, const char* ext) {  // a plain file name: no folders, no '..', given extension
    if (s.empty() || s.size() > 64 || s.find_first_of("\\/:*?\"<>|") != std::string::npos || s.find("..") != std::string::npos) return false;
    const std::string e = ext;
    return s.size() > e.size() && Lower(s.substr(s.size() - e.size())) == e;
}
inline bool PrintableLine(const std::string& s) {
    for (char c : s)
        if ((unsigned char)c < ' ') return false;
    return true;
}
inline std::vector<std::string> SplitItems(const std::string& s) {
    std::vector<std::string> v;
    size_t a = 0;
    for (;;) {
        const size_t c = s.find(',', a);
        v.push_back(Trim(s.substr(a, c == std::string::npos ? std::string::npos : c - a)));
        if (c == std::string::npos) break;
        a = c + 1;
    }
    return v;
}

inline std::vector<std::string> Names(const std::string& v, size_t most) {  // a comma list; an empty or longer one is left out
    std::vector<std::string> out;
    for (const auto& s : v.empty() ? std::vector<std::string>() : SplitItems(v)) if (!s.empty() && s.size() <= most) out.push_back(s);
    return out;
}
inline std::vector<std::string> Fields(const std::string& v) {  // a|b|c, trimmed
    std::vector<std::string> out;
    for (size_t a = 0; a <= v.size();) {
        const size_t e = v.find('|', a) == std::string::npos ? v.size() : v.find('|', a);
        out.push_back(Trim(v.substr(a, e - a)));
        a = e + 1;
    }
    return out;
}
// One Combo= value: "Partner|text". false = not a valid combo (the caller drops the line). Same rule in Mod Forge
// (ModDeps.ParseCombo) and linux/shrine_lib.py (parse_combo).
inline bool ParseCombo(const std::string& v, ComboDecl& c) {
    const size_t bar = v.find('|');
    if (bar == std::string::npos) return false;
    c.partner = Trim(v.substr(0, bar));
    c.text = Trim(v.substr(bar + 1));
    if (!ValidName(c.partner) || c.text.empty() || c.text.size() > kMaxComboText) return false;
    for (char ch : c.text)  // plain ASCII: the in-game menu font draws nothing else
        if ((unsigned char)ch < ' ' || (unsigned char)ch > '~' || ch == '|') return false;
    return true;
}

// Key rows: the keys a row can step through (Windows virtual-key codes). 0 = off.
struct KeyName { int vk; const char* name; };
inline const KeyName* Keys(int* n) {
    static const KeyName k[] = {
        {0, "Off"}, {0x70, "F1"}, {0x71, "F2"}, {0x72, "F3"}, {0x73, "F4"}, {0x74, "F5"}, {0x75, "F6"}, {0x76, "F7"}, {0x77, "F8"},
        {0x78, "F9"}, {0x79, "F10"}, {0x7A, "F11"}, {0x7B, "F12"}, {0x30, "0"}, {0x31, "1"}, {0x32, "2"}, {0x33, "3"}, {0x34, "4"},
        {0x35, "5"}, {0x36, "6"}, {0x37, "7"}, {0x38, "8"}, {0x39, "9"}, {0x2D, "Insert"}, {0x2E, "Delete"}, {0x24, "Home"},
        {0x23, "End"}, {0x21, "Page Up"}, {0x22, "Page Down"}};
    *n = (int)(sizeof k / sizeof k[0]);
    return k;
}
inline int KeyIndex(int vk) {
    int n = 0; const KeyName* k = Keys(&n);
    for (int i = 0; i < n; ++i) if (k[i].vk == vk) return i;
    return -1;
}
inline const char* KeyLabel(int vk) {
    int n = 0; const KeyName* k = Keys(&n);
    const int i = KeyIndex(vk);
    return i >= 0 ? k[i].name : "?";
}

// One step of a row's value: dir -1 / +1 = Left / Right, 0 = A. Toggle: A flips, Right = 1, Left = 0. Slider: +-Step clamped,
// A = default. List: +-1 wrapping, A = default. Key: next / previous key in Keys(), A = default.
inline int Step(const Row& r, int v, int dir) {
    switch (r.type) {
        case kToggle: return dir > 0 ? 1 : dir < 0 ? 0 : (v ? 0 : 1);
        case kSlider: {
            if (!dir) return r.def;
            long nv = (long)v + (long)dir * r.step;
            return nv < r.lo ? r.lo : nv > r.hi ? r.hi : (int)nv;
        }
        case kList:
        case kColor: {
            if (!dir) return r.def;
            const int n = (int)r.items.size();
            return n ? ((v + dir) % n + n) % n : 0;
        }
        case kKey: {
            if (!dir) return r.def;
            int n = 0; Keys(&n);
            int i = KeyIndex(v);
            if (i < 0) i = 0;
            i = ((i + dir) % n + n) % n;
            return Keys(&n)[i].vk;
        }
        case kText: case kCopy: break;  // the menu's input box / clipboard
    }
    return v;
}
// A value read from the ini, forced into the row's range (a hand-edited ini never shows an impossible value).
inline int Clamp(const Row& r, int v) {
    switch (r.type) {
        case kToggle: return v ? 1 : 0;
        case kSlider: return v < r.lo ? r.lo : v > r.hi ? r.hi : v;
        case kList:
        case kColor: return v >= 0 && v < (int)r.items.size() ? v : r.def;
        case kKey: return KeyIndex(v) >= 0 ? v : r.def;
        case kText: case kCopy: return 0;
    }
    return v;
}

// The values of all rows after `row` went to now[row] (was = before that). A slider that moved picks "My own colour"; the row for all colours
// (Sets=all) and the single ones follow each other. singles = the caller's: what the single ones were, so that "each its own" brings them back.
inline std::vector<int> Together(const Manifest& m, int row, const std::vector<int>& was, std::vector<int> now, std::vector<int>& singles) {
    const auto& rows = m.rows;
    const int pick = rows[row].parent >= 0 ? rows[row].parent : row, n = (int)rows.size();
    if (rows[pick].type != kColor) return now;
    const Row& p = rows[pick];
    if (pick != row) now[pick] = ColorOwnPick(p.front);
    if (!p.all) {
        for (int i = 0; i < n; ++i) if (rows[i].all && now[i]) { now[i] = 0; singles.clear(); }
        return now;
    }
    if (!was[pick] && now[pick]) singles = was;
    for (int i = 0; i < n; ++i) {
        if (rows[i].type != kColor || i == pick) continue;
        if (!now[pick]) {
            if (singles.size() == now.size()) for (int k = 0; k < 4; ++k) now[i + k] = singles[i + k];
            continue;
        }
        now[i] = now[pick] < p.front ? 0 : rows[i].front + now[pick] - p.front;
        if (now[pick] == ColorOwnPick(p.front)) for (int k = 1; k < 4; ++k) now[i + k] = now[pick + k];
    }
    return now;
}

// What a row with When= needs, for the menu: "Trial mode: One by one", "Turn on: ON". "" = nothing, or it has it (vals = the values of all rows).
inline std::string Lacks(const Manifest& m, int row, const std::vector<int>& vals) {
    const int w = row >= 0 && row < (int)m.rows.size() ? m.rows[row].when : -1;
    if (w < 0 || w >= (int)vals.size() || vals[w]) return "";
    const Row& n = m.rows[w];
    return n.label + ": " + (n.type == kToggle ? "ON" : n.type == kList && n.items.size() == 2 ? n.items[1] : "not " + (n.type == kList ? n.items[0] : std::string("0")));
}

namespace detail {
struct RowDraft {
    std::string type, label, section, key, help, items, def, lo, hi, step, hue, sets, forCombo, offWhile, when, shortName, note, category, order, fold, in, session, home, always, other;
    int line = 0;
};
inline bool Fail(std::string& err, int line, const std::string& what) {
    err = (line ? "line " + std::to_string(line) + ": " : std::string()) + what;
    return false;
}
inline bool BuildPage(const RowDraft& d, Page& p, std::string& err) {
    if (d.label.empty() || d.label.size() > kMaxLabel || d.shortName.size() > 24) return Fail(err, d.line, "page Label missing or longer than 48 characters, or Short longer than 24");
    if (d.key.size() > 47 || d.in.size() > 47 || d.key.find_first_of("[]=; ") != std::string::npos) return Fail(err, d.line, "page Key must be the name of a Page Provider");
    p.label = d.label; p.shortName = d.shortName.empty() ? d.label.substr(0, 24) : d.shortName; p.svc = d.key;
    p.note = d.note.substr(0, 64); p.help = d.help.substr(0, 240); p.category = d.category.substr(0, 48); p.fold = d.fold.substr(0, 24); p.in = d.in; p.when = d.when; p.other = d.other.substr(0, 48);
    if (!d.order.empty() && (!ParseInt(d.order, p.order) || p.order < 0 || p.order > 999)) return Fail(err, d.line, "page Order must be 0..999");
    if (!d.session.empty() && (!ParseInt(d.session, p.session) || p.session < 1 || p.session > 2)) return Fail(err, d.line, "page Session must be 1 or 2");
    p.home = d.home == "1"; p.always = d.always == "1";
    return true;
}
inline bool BuildRow(const RowDraft& d, Row& r, std::string& err) {
    const std::string t = Lower(d.type);
    if (t == "toggle") r.type = kToggle;
    else if (t == "slider") r.type = kSlider;
    else if (t == "list") r.type = kList;
    else if (t == "key") r.type = kKey;
    else if (t == "color") r.type = kColor;
    else if (t == "text") r.type = kText;
    else if (t == "copy") r.type = kCopy;
    else return Fail(err, d.line, "row Type must be toggle, slider, list, key, color, text, copy or page");
    if (d.label.empty() || d.label.size() > kMaxLabel) return Fail(err, d.line, "row Label missing or longer than 48 characters");
    if (d.section.empty() || d.key.empty() || d.section.size() > 64 || d.key.size() > 64 ||
        d.section.find_first_of("[]=") != std::string::npos || d.key.find_first_of("[]=;") != std::string::npos)
        return Fail(err, d.line, "row Section and Key are required (no [ ] = ;)");
    r.label = d.label; r.section = d.section; r.key = d.key; r.help = d.help.substr(0, 200);
    if (!d.offWhile.empty()) {
        const size_t dot = d.offWhile.find('.');
        if (dot == std::string::npos || dot == 0 || dot + 1 >= d.offWhile.size() || d.offWhile.size() > 96 || d.offWhile.find_first_of("[]=;") != std::string::npos)
            return Fail(err, d.line, "row OffWhile must be Section.Key");
        r.offSection = d.offWhile.substr(0, dot); r.offKey = d.offWhile.substr(dot + 1);
    }
    if (r.Texty()) { r.defText = d.def.substr(0, kMaxTextValue); return true; }
    if (!ParseInt(d.def, r.def)) return Fail(err, d.line, "row Default must be a whole number");
    switch (r.type) {
        case kToggle: r.lo = 0; r.hi = 1; break;
        case kSlider:
            if (!ParseInt(d.lo, r.lo) || !ParseInt(d.hi, r.hi) || r.lo >= r.hi) return Fail(err, d.line, "slider needs whole-number Min < Max");
            r.step = 1;
            if (!d.step.empty() && (!ParseInt(d.step, r.step) || r.step < 1 || r.step > r.hi - r.lo)) return Fail(err, d.line, "slider Step must be 1..(Max-Min)");
            break;
        case kList:
            r.items = SplitItems(d.items);
            if (d.items.empty() || r.items.size() < 2 || r.items.size() > kMaxItems) return Fail(err, d.line, "list needs 2..16 Items");
            for (auto& s : r.items) if (s.empty() || s.size() > 24) return Fail(err, d.line, "list item empty or longer than 24 characters");
            r.lo = 0; r.hi = (int)r.items.size() - 1;
            break;
        case kColor: {
            int hue = COLOR_HUE;
            if (!d.hue.empty() && (!ParseInt(d.hue, hue) || hue < 0 || hue > 359)) return Fail(err, d.line, "color Hue must be 0..359");
            r.items = d.items.empty() ? std::vector<std::string>{"The mod's own"} : SplitItems(d.items);
            if (r.items.size() > kMaxItems) return Fail(err, d.line, "color takes at most 16 Items of its own");
            for (auto& s : r.items) if (s.empty() || s.size() > 24) return Fail(err, d.line, "color item empty or longer than 24 characters");
            r.front = (int)r.items.size();
            r.all = Lower(d.sets) == "all";
            for (int i = 0; i < COLOR_COUNT; ++i) r.items.push_back(k_color[i].name);
            r.lo = 0; r.hi = (int)r.items.size() - 1; r.step = hue;  // step: only on its way to ColorSliders
            break;
        }
        case kKey:
            if (KeyIndex(r.def) < 0) return Fail(err, d.line, "key Default must be a key code from the key list (0 = off)");
            r.lo = 0; r.hi = 255;
            return true;
        case kText: case kCopy: break;
    }
    if (r.def < r.lo || r.def > r.hi) return Fail(err, d.line, "row Default is outside the row's range");
    return true;
}
// The three sliders of the color row at the end of rows.
inline void ColorSliders(std::vector<Row>& rows) {
    static const struct { const char *name, *help; int hi, step; } k[3] = {
        {"Hue", "0 red, 60 yellow, 120 green, 180 cyan, 240 blue, 300 pink. Moving it picks My own colour.", 355, 5},
        {"Saturation", "0 white, 100 the full colour. Moving it picks My own colour.", 100, 5},
        {"Brightness", "100 = as bright as usual, 0 = black. Moving it picks My own colour.", 100, 5}};
    const int parent = (int)rows.size() - 1, def[3] = {rows.back().step, COLOR_SAT, COLOR_BRI};
    const std::string section = rows.back().section, stem = ColorKeyStem(rows.back().key.c_str());
    rows.back().step = 1;
    for (int i = 0; i < 3; ++i) {
        Row r;
        r.type = kSlider; r.parent = parent;
        r.label = k[i].name; r.help = k[i].help; r.section = section; r.key = stem + k[i].name;
        r.def = def[i]; r.lo = 0; r.hi = k[i].hi; r.step = k[i].step;
        rows.push_back(r);
    }
}
struct FeatureDraft {
    std::string id, display, desc, category, section, key, def, live, ini, iniIn, onVal, offVal;
    int line = 0;
};
inline bool BuildFeature(const FeatureDraft& d, Feature& f, std::string& err) {
    if (!ValidName(d.id)) return Fail(err, d.line, "feature Id missing or invalid (letters/digits/_, max 32)");
    if (d.section.empty() || d.key.empty() || d.section.size() > 64 || d.key.size() > 64 ||
        d.section.find_first_of("[]=") != std::string::npos || d.key.find_first_of("[]=;") != std::string::npos)
        return Fail(err, d.line, "feature Section and Key are required (no [ ] = ;)");
    f.id = d.id;
    f.display = d.display.empty() ? d.id : d.display.substr(0, 64);
    f.desc = d.desc.substr(0, 200);
    f.category = d.category.substr(0, 48);
    f.section = d.section;
    f.key = d.key;
    if (!d.ini.empty()) {
        if (!ValidFile(d.ini, ".ini")) return Fail(err, d.line, "feature Ini must be a .ini file name (no folders)");
        f.ini = d.ini;
    }
    const std::string in = Lower(d.iniIn);
    if (!in.empty() && in != "mod" && in != "root") return Fail(err, d.line, "feature IniIn must be root or mod");
    f.iniRoot = (in == "root");
    f.onValue = d.onVal.empty() ? "1" : d.onVal.substr(0, 32);
    f.offValue = d.offVal.empty() ? "0" : d.offVal.substr(0, 32);
    f.def = (d.def == "1" || Lower(d.def) == "true" || (!d.onVal.empty() && d.def == f.onValue));
    f.live = (d.live == "1" || Lower(d.live) == "true");
    return true;
}
}  // namespace detail

// Parses one manifest. false = skip this mod; err says why (with the line number).
inline bool Parse(const std::string& text, Manifest& m, std::string& err) {
    m = Manifest{};
    if (text.size() > kMaxText) return detail::Fail(err, 0, "file larger than 16384 bytes");
    if (text.find('\0') != std::string::npos) return detail::Fail(err, 0, "binary file");
    enum { kNone, kModSec, kRowSec, kFeatSec, kHotSec, kOtherSec } sec = kNone;
    struct HkDraft { std::string kind, label, section, key, def, pad, when, shift, help, whenOff; int line = 0; };
    std::vector<HkDraft> hkDrafts;
    auto ignore = [&](int at, const std::string& what) {
        if (m.ignored.size() < kMaxIgnored) m.ignored.push_back("line " + std::to_string(at) + ": " + what);
    };
    bool sawMod = false;
    std::vector<detail::RowDraft> drafts;
    std::vector<detail::FeatureDraft> featDrafts;
    std::string iniIn;
    size_t a = 0;
    int line = 0;
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) a = 3;  // UTF-8 BOM
    while (a <= text.size()) {
        size_t e = text.find('\n', a);
        if (e == std::string::npos) e = text.size();
        ++line;
        std::string ln = text.substr(a, e - a);
        if (!ln.empty() && ln.back() == '\r') ln.pop_back();
        a = e + 1;
        ln = Trim(ln);
        if (ln.empty() || ln[0] == ';' || ln[0] == '#') { if (e == text.size()) break; continue; }
        if (!PrintableLine(ln)) {
            for (char& c : ln) if ((unsigned char)c < ' ') c = ' ';
            ignore(line, "control character, taken as a space");
        }
        if (ln[0] == '[') {
            const std::string s = Lower(ln);
            if (s == "[mod]") {
                if (sawMod) return detail::Fail(err, line, "second [Mod] block");
                sawMod = true; sec = kModSec;
            } else if (s == "[row]") {
                if (drafts.size() >= kMaxRows) { ignore(line, "more than 80 rows"); sec = kOtherSec; }
                else { drafts.push_back({}); drafts.back().line = line; sec = kRowSec; }
            } else if (s == "[feature]") {
                if (featDrafts.size() >= kMaxFeatures) { ignore(line, "more than 48 features"); sec = kOtherSec; }
                else { featDrafts.push_back({}); featDrafts.back().line = line; sec = kFeatSec; }
            } else if (s == "[hotkey]") {
                if (hkDrafts.size() >= kMaxHotkeys) { ignore(line, "more than 32 hotkeys"); sec = kOtherSec; }
                else { hkDrafts.push_back({}); hkDrafts.back().line = line; sec = kHotSec; }
            } else { ignore(line, "unknown block " + ln); sec = kOtherSec; }  // its keys are skipped too
            if (e == text.size()) break;
            continue;
        }
        if (sec == kOtherSec) { if (e == text.size()) break; continue; }  // inside an unknown block: skipped whole
        const size_t eq = ln.find('=');
        if (eq == std::string::npos || sec == kNone) {
            ignore(line, "expected key=value inside [Mod], [Row] or [Feature]");
            if (e == text.size()) break;
            continue;
        }
        const std::string k = Lower(Trim(ln.substr(0, eq))), v = Trim(ln.substr(eq + 1));
        if (sec == kModSec) {
            if (k == "name") m.name = v;
            else if (k == "version") m.version = v.substr(0, 24);
            else if (k == "dll") m.dll = v;
            else if (k == "displayname") m.display = v.substr(0, 64);
            else if (k == "description") m.desc = v.substr(0, 200);
            else if (k == "tab") m.tab = v.substr(0, 24);
            else if (k == "ini") m.ini = v;
            else if (k == "iniin") iniIn = Lower(v);
            else if (k == "internal") m.internal = (v == "1" || Lower(v) == "true");
            else if (k == "category") m.category = v.substr(0, 48);
            else if (k == "card") {
                bool plain = !v.empty() && v.size() <= 32;
                for (char c : v) plain = plain && c >= ' ' && c <= '~';
                if (plain) m.card = v; else ignore(line, "bad Card");
            }
            else if (k == "icon") { if (ValidName(v)) m.icon = Lower(v); else ignore(line, "bad Icon"); }
            else if (k == "groupicons") {
                for (const auto& s : Names(v, 80)) {
                    const auto f = Fields(s);
                    if (f.size() == 2 && !f[0].empty() && ValidName(f[1])) m.groupIcons.push_back({f[0], Lower(f[1])});
                    else ignore(line, "bad GroupIcons");
                }
            }
            else if (k == "groups") m.groups = Names(v, 48);
            else if (const bool tabs = k == "oldtabs"; tabs || k == "oldgroups") {
                for (const auto& s : Names(v, 100)) {
                    const size_t gt = s.find('>');
                    if (gt == std::string::npos || Trim(s.substr(0, gt)).empty() || Trim(s.substr(gt + 1)).empty()) ignore(line, "bad " + k);
                    else (tabs ? m.oldTabs : m.oldGroups).push_back({Trim(s.substr(0, gt)), Trim(s.substr(gt + 1))});
                }
            }
            else if (k == "textgroups") m.textGroups = Names(v, 48);
            else if (k == "hudparts") m.hudParts = Names(v, 48);
            else if (k == "configgroups") m.configGroups = Names(v, 80);
            else if (k == "resetkeeps") {
                for (const auto& w : v.empty() ? std::vector<std::string>() : SplitItems(v)) {
                    const size_t dot = w.find('.');
                    if (dot == std::string::npos || !dot || dot + 1 == w.size() || w.size() > 128) ignore(line, "bad ResetKeep");
                    else m.resetKeeps.push_back({w.substr(0, dot), w.substr(dot + 1)});
                }
            }
            else if (k == "codes") {
                for (size_t from = 0; from <= v.size();) {
                    const size_t to = (std::min)(v.size(), v.find(';', from));
                    const std::vector<std::string> f = Fields(v.substr(from, to - from));
                    if (f.size() == 3 && f[0].size() == 2 && !f[1].empty() && f[1].size() < 40 && !f[2].empty() && f[2].size() < 96) m.codes.push_back({f[0], f[1], f[2]});
                    else ignore(line, "bad Codes");
                    from = to + 1;
                }
            }
            else if (k == "pack" || k == "subpack") {}
            else if (k == "showsonly") m.showsOnly = v == "1";
            else if (k == "tool") m.tool = (v == "1" || Lower(v) == "true");
            else if (k == "loadfirst") m.loadFirst = (v == "1" || Lower(v) == "true");
            // a bad value of these is ignored like an unknown key, never a reason to skip the mod
            else if (k == "order") { int n = 0; if (ParseInt(v, n) && n >= 0 && n <= kMaxOrder) m.order = n; else ignore(line, "bad Order"); }
            else if (k == "loadwhenoff") m.loadWhenOff = (v == "1" || Lower(v) == "true");
            else if (k == "livetoggle") m.liveToggle = (v == "1" || Lower(v) == "true");
            else if (k == "beforegame") m.beforeGame = (v == "1" || Lower(v) == "true");
            else if (k == "tell") m.tell = v.substr(0, 200);
            else if (k == "tellwhen") {
                m.tellWhen.clear();
                for (const auto& w : v.empty() ? std::vector<std::string>() : SplitItems(v)) {
                    const size_t dot = w.find('.');
                    if (dot == std::string::npos || !dot || dot + 1 == w.size() || w.size() > 128 || m.tellWhen.size() == 4) { m.tellWhen.clear(); ignore(line, "bad TellWhen"); break; }
                    m.tellWhen.push_back({w.substr(0, dot), w.substr(dot + 1)});
                }
            }
            else if (k == "overlay") m.overlay = (v == "1" || Lower(v) == "true");
            else if (k == "defaulton") m.defaultOn = !(v == "0" || Lower(v) == "false");
            else if (k == "reportarea") { if (ValidName(v)) m.reportArea = Lower(v); else ignore(line, "bad ReportArea"); }
            else if (k == "settingsheading") { if (v.empty() || v.size() > 40) ignore(line, "bad SettingsHeading"); }  // only Mod Forge uses it
            else if (k == "inipollms") { int n = 0; if (ParseInt(v, n) && n >= 0 && n <= 60000) m.iniPollMs = n; else ignore(line, "bad IniPollMs"); }
            else if (k == "log") { if (Lower(v) == "none" || ValidFile(v, ".log")) m.log = v; else ignore(line, "bad Log"); }
            else if (k == "login") { if (Lower(v) == "root" || Lower(v) == "mod") m.logRoot = Lower(v) == "root"; else ignore(line, "bad LogIn"); }
            else if (k == "reportfile") { if (ValidFile(v, ".txt") || ValidFile(v, ".log")) m.reportFile = v; else ignore(line, "bad ReportFile"); }
            else if (k == "reportloglines") { int n = 0; if (ParseInt(v, n) && n >= 1 && n <= 100) m.reportLogLines = n; else ignore(line, "bad ReportLogLines"); }
            else if (k == "reportini") m.reportIni = (v == "1" || Lower(v) == "true");
            else if (k == "profilegroup") {
                if (Lower(v) == "gameplay" || Lower(v) == "performance") m.profileGroup = Lower(v); else ignore(line, "bad ProfileGroup");
            }
            else if (k == "uses") {
                for (const auto& n : v.empty() ? std::vector<std::string>() : SplitItems(v)) {
                    if (!ValidName(n)) return detail::Fail(err, line, "Uses must be a comma list of tool Names (letters/digits/_)");
                    bool dup = false;
                    for (const auto& h : m.uses) dup = dup || Lower(h) == Lower(n);
                    if (!dup) m.uses.push_back(n);
                }
                if (m.uses.size() > 16) return detail::Fail(err, line, "Uses lists more than 16 tools");
            }
            else if (k == "requires") {
                for (const auto& n : v.empty() ? std::vector<std::string>() : SplitItems(v)) {
                    if (!ValidName(n)) return detail::Fail(err, line, "Requires must be a comma list of mod Names (letters/digits/_)");
                    bool dup = false;
                    for (const auto& h : m.needs) dup = dup || Lower(h) == Lower(n);
                    if (!dup) m.needs.push_back(n);
                }
                if (m.needs.size() > 8) return detail::Fail(err, line, "Requires lists more than 8 mods");
            }
            else if (k == "combo") {
                ComboDecl c;
                if (m.combos.size() < kMaxCombos && ParseCombo(v, c)) m.combos.push_back(c);
            }
            else ignore(line, "unknown [Mod] key " + k);
        } else if (sec == kRowSec) {
            auto& d = drafts.back();
            if (k == "type") d.type = v;
            else if (k == "label") d.label = v;
            else if (k == "section") d.section = v;
            else if (k == "key") d.key = v;
            else if (k == "default") d.def = v;
            else if (k == "min") d.lo = v;
            else if (k == "max") d.hi = v;
            else if (k == "step") d.step = v;
            else if (k == "items") d.items = v;
            else if (k == "hue") d.hue = v;
            else if (k == "sets") d.sets = v;
            else if (k == "forcombo") d.forCombo = v;
            else if (k == "when") d.when = v;
            else if (k == "help") d.help = v;
            else if (k == "offwhile") d.offWhile = v;
            else if (k == "short") d.shortName = v;
            else if (k == "note") d.note = v;
            else if (k == "category") d.category = v;
            else if (k == "order") d.order = v;
            else if (k == "fold") d.fold = v;
            else if (k == "in") d.in = v;
            else if (k == "session") d.session = v;
            else if (k == "home") d.home = v;
            else if (k == "always") d.always = v;
            else if (k == "else") d.other = v;
            else ignore(line, "unknown [Row] key " + k);
        } else if (sec == kHotSec) {
            auto& d = hkDrafts.back();
            if (k == "kind") d.kind = Lower(v);
            else if (k == "label") d.label = v;
            else if (k == "section") d.section = v;
            else if (k == "key") d.key = v;
            else if (k == "default") d.def = v;
            else if (k == "pad") d.pad = v;
            else if (k == "when") d.when = v;
            else if (k == "shift") d.shift = v;
            else if (k == "help") d.help = v;
            else if (k == "whenoff") d.whenOff = v;
            else ignore(line, "unknown [Hotkey] key " + k);
        } else {
            auto& d = featDrafts.back();
            if (k == "id") d.id = v;
            else if (k == "displayname") d.display = v;
            else if (k == "description") d.desc = v;
            else if (k == "category") d.category = v;
            else if (k == "pack" || k == "subpack") {}
            else if (k == "section") d.section = v;
            else if (k == "key") d.key = v;
            else if (k == "default") d.def = v;
            else if (k == "onvalue") d.onVal = v;
            else if (k == "offvalue") d.offVal = v;
            else if (k == "live") d.live = v;
            else if (k == "ini") d.ini = v;
            else if (k == "iniin") d.iniIn = v;
            else ignore(line, "unknown [Feature] key " + k);
        }
        if (e == text.size()) break;
    }
    if (!sawMod) return detail::Fail(err, 0, "no [Mod] block");
    m.loadFirst = m.loadFirst && m.tool;
    if (!m.tool) m.tell.clear();
    if (!ValidName(m.name)) return detail::Fail(err, 0, "Name missing or not letters/digits/_ (max 32)");
    if (!ValidFile(m.dll, ".dll")) return detail::Fail(err, 0, "Dll must be a .dll file name in the mod's folder");
    for (const auto& n : m.needs)
        if (Lower(n) == Lower(m.name)) return detail::Fail(err, 0, "Requires names the mod itself");
    for (size_t i = m.combos.size(); i-- > 0;)  // a combo with itself means nothing: drop it
        if (Lower(m.combos[i].partner) == Lower(m.name)) m.combos.erase(m.combos.begin() + (std::ptrdiff_t)i);
    m.iniNamed = !m.ini.empty();
    if (m.ini.empty()) m.ini = m.name + ".ini";
    if (Lower(m.log) == "none") m.log.clear();
    else if (m.log.empty()) m.log = m.dll.substr(0, m.dll.size() - 4) + ".log";
    if (!ValidFile(m.ini, ".ini")) return detail::Fail(err, 0, "Ini must be a .ini file name (no folders)");
    if (iniIn.empty() || iniIn == "mod") m.iniRoot = false;
    else if (iniIn == "root") m.iniRoot = true;
    else return detail::Fail(err, 0, "IniIn must be root or mod");
    if (m.display.empty()) m.display = m.tab.empty() ? m.name : m.tab;
    if (m.tab.empty()) m.tab = m.name;
    auto drop = [&](const char* block, const std::string& why) {  // why starts with "line N: "
        if (m.ignored.size() < kMaxIgnored) m.ignored.push_back(why + ": this [" + block + "] is left out");
    };
    std::vector<std::pair<size_t, const detail::RowDraft*>> whens;
    for (const auto& d : drafts) {
        Row r;
        std::string why;
        if (Lower(d.type) == "page") {
            Page p;
            if (detail::BuildPage(d, p, why)) m.pages.push_back(p); else drop("Row", why);
            continue;
        }
        if (!detail::BuildRow(d, r, why)) { drop("Row", why); continue; }
        if (!d.forCombo.empty()) {  // of a combo: never among the mod's own rows, also when it is wrong
            const ComboDecl* c = nullptr;
            for (const auto& x : m.combos) if (Lower(x.partner) == Lower(d.forCombo)) c = &x;
            if (!c || r.type == kKey || r.type == kColor) { drop("Row", "line " + std::to_string(d.line) + (c ? ": ForCombo takes a toggle, slider or list" : ": ForCombo names no Combo= of this mod")); continue; }
            r.forCombo = c->partner;
            m.comboRows.push_back(r);
            continue;
        }
        if (m.rows.size() + (r.type == kColor ? 4 : 1) > kMaxShownRows) { drop("Row", "line " + std::to_string(d.line) + ": too many rows"); continue; }
        if (!d.when.empty()) whens.push_back({m.rows.size(), &d});
        m.rows.push_back(r);
        if (r.type == kColor) detail::ColorSliders(m.rows);
    }
    for (const auto& w : whens) {  // only the line is dropped: the row still works
        for (size_t i = 0; i < m.rows.size(); ++i)
            if (i != w.first && Lower(m.rows[i].section + "." + m.rows[i].key) == Lower(w.second->when)) m.rows[w.first].when = (int)i;
        if (m.rows[w.first].when < 0) ignore(w.second->line, "[Row] When names no other row of this manifest");
    }
    for (const auto& d : featDrafts) {
        Feature f;
        std::string why;
        if (!detail::BuildFeature(d, f, why)) { drop("Feature", why); continue; }
        if (f.ini.empty()) { f.ini = m.ini; f.iniRoot = m.iniRoot; }
        m.features.push_back(f);
    }
    auto split = [](const std::string& sk, std::string& sec, std::string& key) {  // "Section.Key"; "" = none
        sec.clear(); key.clear();
        if (sk.empty()) return true;
        const size_t dot = sk.find('.');
        if (dot == std::string::npos || dot == 0 || dot + 1 >= sk.size() || sk.size() > 96) return false;
        sec = sk.substr(0, dot); key = sk.substr(dot + 1);
        return true;
    };
    for (const auto& d : hkDrafts) {
        Hotkey h;
        h.kind = d.kind == "pad" ? kHkPad : d.kind == "padmask" ? kHkPadMask : kHkKey;
        h.label = d.label; h.section = d.section; h.key = d.key; h.def = d.def; h.pad = d.pad; h.help = d.help;
        {   // a wrong one costs only itself
            std::string s, k;
            const std::string w = Lower(d.whenOff);
            if (w == "act" || w == "on" || w == "self") h.whenOff = w;
            else if (split(d.whenOff, s, k) && !s.empty()) h.whenOff = d.whenOff;
            else if (!w.empty()) ignore(d.line, "[Hotkey] WhenOff must be act, on, self or Section.Key");
        }
        const bool okKind = d.kind.empty() || d.kind == "key" || d.kind == "pad" || d.kind == "padmask";
        const bool okIni = h.kind == kHkPad ? !h.pad.empty() && h.pad.size() <= kMaxLabel
                                            : !h.section.empty() && !h.key.empty() && h.section.size() <= 64 && h.key.size() <= 64;
        if (!okKind || h.label.empty() || h.label.size() > kMaxLabel || !okIni || h.def.size() > 32 || h.help.size() > 200 ||
            !split(d.shift, h.shiftSection, h.shiftKey) || ![&] {
                if (d.when.empty()) return true;
                const std::vector<std::string> parts = SplitItems(d.when);
                if (parts.empty() || parts.size() > 4) return false;
                for (const auto& w : parts) {
                    std::string s, k;
                    if (!split(w, s, k) || s.empty()) return false;
                    h.when.push_back({s, k});
                }
                return true;
            }()) {
            ignore(d.line, "bad [Hotkey] block (Kind, Label, Section/Key or Pad, When / Shift = Section.Key)");
            continue;
        }
        m.hotkeys.push_back(h);
    }
    return true;
}

// Load order for manifest mods (pure): folders sorted case-insensitively, a name the built-in list already has is left
// to the built-in entry (its manifest only adds menu rows), a repeated name loads once (first folder wins).
struct Found { std::string folder; Manifest m; std::string base = "Mods\\"; };  // base: "Mods\\" or "Performance\\"
enum Fate { kLoad, kBuiltin, kDuplicate };
inline std::vector<std::pair<size_t, Fate>> Plan(const std::vector<Found>& found, const std::vector<std::string>& builtin) {
    std::vector<size_t> idx(found.size());
    for (size_t i = 0; i < idx.size(); ++i) idx[i] = i;
    for (size_t i = 1; i < idx.size(); ++i)  // insertion sort: a handful of folders, stable, no <algorithm> needed
        for (size_t j = i; j > 0 && Lower(found[idx[j]].folder) < Lower(found[idx[j - 1]].folder); --j) { size_t t = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = t; }
    std::vector<std::pair<size_t, Fate>> out;
    std::vector<std::string> seen;
    for (size_t i : idx) {
        const std::string n = Lower(found[i].m.name);
        bool b = false, d = false;
        for (auto& s : builtin) b = b || Lower(s) == n;
        for (auto& s : seen) d = d || s == n;
        out.push_back({i, b ? kBuiltin : d ? kDuplicate : kLoad});
        if (!b && !d) seen.push_back(n);
    }
    return out;
}

// The loader's one list (pure): every mod with a manifest in Mods\ or Performance\, by Order=, then folder name. `known` are the
// modules a release may have shipped without a (readable) manifest, in load order: one that has none still loads, in its old place,
// and one whose manifest has no Order= keeps that place too.
struct Known { std::string name, dir; bool present; };  // dir: "Mods\\X\\"; present: its DLL is on disk
struct LoadItem { std::string name; int found = -1, known = -1; int order = 0; bool duplicate = false; };  // found / known: index, -1 = none
inline std::vector<LoadItem> LoadOrder(const std::vector<Found>& found, const std::vector<Known>& known) {
    std::vector<LoadItem> out;
    auto knownAt = [&](const std::string& lname) {
        for (size_t i = 0; i < known.size(); ++i) if (Lower(known[i].name) == lname) return (int)i;
        return -1;
    };
    // which of two folders with one Name loads: the module's own folder, then the folder called like the mod, then by name
    auto rank = [&](const Found& f, int k) {
        if (k >= 0 && Lower(f.base + f.folder + "\\") == Lower(known[(size_t)k].dir)) return 0;
        return Lower(f.folder) == Lower(f.m.name) ? 1 : 2;
    };
    auto knownOrder = [](int k) { return (k + 1) * 10; };
    std::vector<bool> used(known.size(), false);
    for (size_t i = 0; i < found.size(); ++i) {
        const std::string n = Lower(found[i].m.name);
        LoadItem it;
        it.name = found[i].m.name;
        it.found = (int)i;
        it.known = knownAt(n);
        it.order = found[i].m.order >= 0 ? found[i].m.order : it.known >= 0 ? knownOrder(it.known) : kNoOrder;
        const int r = rank(found[i], it.known);
        for (size_t j = 0; j < found.size() && !it.duplicate; ++j) {
            if (j == i || Lower(found[j].m.name) != n) continue;
            const int rj = rank(found[j], it.known);
            const std::string a = Lower(found[j].folder), b = Lower(found[i].folder);
            it.duplicate = rj != r ? rj < r : a != b ? a < b : j < i;
        }
        // the module's own folder has its DLL but no readable manifest: that copy still wins over a stranger using its name
        if (it.known >= 0 && r != 0 && known[(size_t)it.known].present) it.duplicate = true;
        if (it.known >= 0 && !it.duplicate) used[(size_t)it.known] = true;
        out.push_back(it);
    }
    for (size_t k = 0; k < known.size(); ++k) {
        if (used[k]) continue;
        LoadItem it;
        it.name = known[k].name;
        it.known = (int)k;
        it.order = knownOrder((int)k);
        out.push_back(it);
    }
    auto before = [&](const LoadItem& a, const LoadItem& b) {
        if (a.order != b.order) return a.order < b.order;
        const std::string fa = Lower(a.found >= 0 ? found[(size_t)a.found].folder : a.name), fb = Lower(b.found >= 0 ? found[(size_t)b.found].folder : b.name);
        return fa != fb ? fa < fb : a.duplicate < b.duplicate;
    };
    for (size_t i = 1; i < out.size(); ++i)  // stable insertion sort, as in Plan
        for (size_t j = i; j > 0 && before(out[j], out[j - 1]); --j) std::swap(out[j], out[j - 1]);
    return out;
}

}  // namespace n3m
