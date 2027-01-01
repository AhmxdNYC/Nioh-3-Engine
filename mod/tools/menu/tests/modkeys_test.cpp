// Switching mods with keys (menu/modkeys.h): the menu's own manifests, switch rules and Hotkeys page in a made-up game folder, with a stand-in
// Input tool and live flags. Run: run_modkeys_test.py
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <string>
#include <vector>
#include "../../../common/coremod.h"
#define N3_SWITCH_NOTE_TEXT_ONLY
#include "../../../common/switch_note.h"
#include "../../../shared/abi/n3svc.h"
#include "../../../shared/abi/modules_abi.h"
#include "../../../shared/abi/input_abi.h"
#include "../../../shared/n3modules.h"
#include "../../../overlay/menu_style.h"
#include "../../../overlay/padviz.h"
#include "../menu.h"

#define MLOG(...) (void)snprintf(nullptr, 0, __VA_ARGS__)
static std::map<std::string, int> g_flags;
static std::string g_said;
static int g_says, g_notes;
namespace menu {
void SetCoverNoticeEx(const char* text, uint32_t, int) { g_said = text; ++g_says; }
namespace {
constexpr int kHotkeyRowMax = 96, kModItemMax = 160, kModTabMax = 48, kModsOnMax = 40;  // as in menu_pages.h
int CoreFlag(const char* n) { auto f = g_flags.find(n); return f == g_flags.end() ? -1 : f->second; }
constexpr const char* kOwnName = "Menu";
volatile LONG g_open = 0;
namespace reversemods { std::wstring GameDir() { return L""; } }
struct { int vk = 0, ovVk = 0, ovPad = 0, holdMask = 0, gesture = 0, holdMs = 0, escDik = 0; char keyName[24] = "", ovKeyName[24] = "", holdName[24] = ""; } g_cfg;
#include "../menu/modtabs.h"
namespace modtabs { inline void PlacePages() {} }
#include "../menu/hotkeys.h"
modtabs::Toggled ModsRowToggle(int i, int dir) {  // as in menu/items.h; Core's part: the flags follow the file
    const modtabs::Toggled t = modtabs::ToggleOn(i, dir);
    for (auto& f : g_flags) f.second = (int)GetPrivateProfileIntW(L"Mods", modtabs::W(f.first).c_str(), 1, modtabs::EngineIni().c_str());
    modtabs::ToggleNote(i, t);
    ++g_notes;
    return t;
}
#include "../menu/modkeys.h"
}
}
using namespace menu;

static int g_fail, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s  (said: %s)\n", __LINE__, #c, g_said.c_str()); ++g_fail; } } while (0)
// the Input tool
static std::vector<std::string> g_ids{""};
static std::map<int32_t, uint32_t> g_count;
static std::vector<std::string> g_given;
static int32_t TWatch(const char* m, const char* s, const char* k) { g_ids.push_back(std::string(m) + "/" + (s ? s : "") + "/" + (k ? k : "")); return (int32_t)g_ids.size() - 1; }
static uint32_t TPressed(int32_t i) { return g_count[i]; }
static int32_t TGive(int32_t i) { g_given.push_back(g_ids[(size_t)i]); return 1; }
static const N3InputApi g_in = {N3_SVC_HDR(N3InputApi, N3_INPUT_VERSION), nullptr, nullptr, TPressed, nullptr, nullptr, TWatch, TGive};
static std::string g_dir;
static void Put(const std::string& name, const std::string& text) {
    std::string p = g_dir + name;
    for (size_t at = p.find('\\', 3); at != std::string::npos; at = p.find('\\', at + 1)) CreateDirectoryA(p.substr(0, at).c_str(), nullptr);
    SetFileAttributesA(p.c_str(), FILE_ATTRIBUTE_NORMAL);
    std::ofstream(p, std::ios::binary) << text;
}
static std::string Ini(const char* file, const char* sec, const char* key) { char b[64]; GetPrivateProfileStringA(sec, key, "-", b, 64, (g_dir + file).c_str()); return b; }
static std::string On(const char* mod) { return Ini("Nioh3Engine.ini", "Mods", mod); }
// loaded = its DLL name is one that is in this process
static modkeys::Mod AMod(const std::string& name, const char* dll, bool live, const std::string& more) {
    const std::string text = "[Mod]\nName=" + name + "\nDisplayName=The " + name + "\nDll=" + dll + "\nIni=" + name + ".ini\nIniIn=mod\n" + (live ? "LiveToggle=1\n" : "") + more;
    Put("Mods\\" + name + "\\manifest.ini", text);
    Put("Mods\\" + name + "\\" + dll, "DLL");
    n3m::Manifest mf;
    std::string err;
    CHECK(n3m::Parse(text, mf, err));
    modkeys::Mod o;
    o.name = name; o.live = live;
    if (live) { modkeys::Watched w; w.ask.mod = name; w.modKey = true; o.keys.push_back(w); }
    for (const auto& h : mf.hotkeys) if (h.whenOff != "self") { modkeys::Watched w; w.ask = {name, h.section, h.key, 0}; o.keys.push_back(w); }
    return o;
}
static std::string Key(const char* key, const char* def, const char* more = "") { return std::string("[Hotkey]\nKind=key\nLabel=L\nSection=S\nKey=") + key + "\nDefault=" + def + "\n" + more; }

static std::vector<modkeys::Mod> g_mods;
static std::vector<std::pair<bool, std::string>> g_read;
static void Look(bool read = true) { modkeys::Look(&g_in, g_mods, g_read, read, g_open != 0); }
static ULONGLONG g_t = 100000;
// Every watched shortcut named here gets a press, as the tool counts it; then one look and one picture.
static void Press(std::initializer_list<const char*> which) {
    g_said.clear(); g_says = 0; g_notes = 0;
    Look();
    for (const char* w : which) for (size_t i = 1; i < g_ids.size(); ++i) if (g_ids[i] == w) ++g_count[(int32_t)i];
    Look(false);
    modkeys::Tick(g_t += 100);
}
static void Engine(const std::string& text) { Put("Nioh3Engine.ini", text); for (auto& f : g_flags) f.second = (int)GetPrivateProfileIntA("Mods", f.first.c_str(), 1, (g_dir + "Nioh3Engine.ini").c_str()); }

int main() {
    char temp[MAX_PATH];
    GetTempPathA(MAX_PATH, temp);
    g_dir = std::string(temp) + "modkeys-" + std::to_string(GetCurrentProcessId()) + "\\";
    for (const char* dll : {"version.dll", "winmm.dll", "dbghelp.dll", "psapi.dll", "wininet.dll", "winhttp.dll"}) LoadLibraryA(dll);
    g_mods.push_back(AMod("Meter", "version.dll", true, ""));
    g_mods.push_back(AMod("Names", "winmm.dll", true, Key("Show", "O", "Shift=S.Need\nWhenOff=S.On\n")));
    g_mods.push_back(AMod("Record", "dbghelp.dll", true, Key("Rec", "K", "WhenOff=act\n") + Key("None", "0")));
    g_mods.push_back(AMod("Plain", "psapi.dll", true, Key("Do", "F1")));
    g_mods.push_back(AMod("Second", "wininet.dll", true, Key("Do", "F1", "WhenOff=on\n")));
    g_mods.push_back(AMod("Slow", "not_loaded.dll", false, Key("Go", "F8")));
    g_mods.push_back(AMod("Selfy", "winhttp.dll", true, Key("Me", "L", "WhenOff=self\n")));
    for (const char* n : {"Selfy", "Meter", "Names", "Record", "Plain", "Second"}) g_flags[n] = 1;
    modtabs::g_dirOverride = modtabs::W(g_dir);
    modkeys::Tool = []() -> const N3InputApi* { return &g_in; };
    const std::string off = "[Mods]\nMeter=1\nNames=0\nRecord=0\nPlain=0\nSecond=0\nSlow=0\n";
    Engine(off);

    // no key set: nothing is even asked for
    Look();
    CHECK(std::none_of(g_ids.begin(), g_ids.end(), [](const std::string& s) { return s == "Meter//"; }));
    Press({"Meter//"}); CHECK(On("Meter") == "1" && !g_says);
    // the on / off key: both ways, saved, said
    Engine(off + "[ModKeys]\nMeter=F5\n"); Look();
    Press({"Meter//"}); CHECK(On("Meter") == "0" && g_flags["Meter"] == 0 && g_said == "The Meter: off" && g_says == 1 && g_notes == 1 && !modtabs::g_note[0]);
    Press({"Meter//"}); CHECK(On("Meter") == "1" && g_flags["Meter"] == 1 && g_said == "The Meter: on");
    Press({}); CHECK(!g_says);
    // the menu is open: gone, also later
    g_open = 1; Press({"Meter//", "Names/S/Show"}); g_open = 0; Press({}); CHECK(On("Meter") == "1" && On("Names") == "0" && !g_says);
    // the file refuses
    SetFileAttributesA((g_dir + "Nioh3Engine.ini").c_str(), FILE_ATTRIBUTE_READONLY);
    Press({"Meter//"}); CHECK(On("Meter") == "1" && g_said == "The Meter: on\nNioh3Engine.ini could not be written.");
    SetFileAttributesA((g_dir + "Nioh3Engine.ini").c_str(), FILE_ATTRIBUTE_NORMAL);

    // a shortcut of a mod that is off. It flips a setting: on, with the setting, and no second press
    Press({"Names/S/Show"}); CHECK(On("Names") == "1" && Ini("Mods\\Names\\Names.ini", "S", "On") == "1" && g_said == "The Names: on" && g_given.empty());
    // the mod is on: it reads the key itself, nothing is switched
    Press({"Names/S/Show"}); CHECK(On("Names") == "1" && !g_says && g_given.empty());
    // act: on, and the action once
    Press({"Record/S/Rec"}); CHECK(On("Record") == "1" && g_said == "The Record: on" && g_given == std::vector<std::string>{"Record/S/Rec"});
    Press({}); Press({"Record/S/Rec"}); CHECK(On("Record") == "1" && g_given.size() == 1 && !g_says);
    // ... not before the mod runs, and not when it never does
    Engine(off); g_given.clear(); modkeys::g_give = {"Record", "S", "Rec", 1}; modkeys::g_giveUntil = g_t + 5000;
    Press({}); CHECK(g_given.empty()); g_t += 6000; Press({}); g_flags["Record"] = 1; Press({}); CHECK(g_given.empty());
    Engine(off);
    // no key given to a shortcut: nothing
    Press({"Record/S/None"}); CHECK(On("Record") == "0" && !g_says);
    // one key of two mods that are off: one of them, and the note says how to go on
    Press({"Plain/S/Do", "Second/S/Do"}); CHECK(On("Plain") == "1" && On("Second") == "0" && g_said == "The Plain: on\nPress F1 again to use it." && g_says == 1);
    // one of the two is on: that one has the key
    Press({"Second/S/Do"}); CHECK(On("Second") == "0" && !g_says);
    // the key is also an on / off key: only that
    Engine(off + "[ModKeys]\nMeter=F1\n"); Press({"Plain/S/Do", "Second/S/Do", "Meter//"}); CHECK(On("Plain") == "0" && On("Second") == "0" && On("Meter") == "0" && g_says == 1);
    // a mod whose key is its own switch: nobody else turns it, whatever reaches this file, also with the same key as its on / off key
    Engine(off + "Selfy=0\n"); Press({}); CHECK(std::none_of(g_ids.begin(), g_ids.end(), [](const std::string& s) { return s == "Selfy/S/Me"; }));
    modkeys::Push({"Selfy", "S", "Me", 1}); Press({}); CHECK(On("Selfy") == "0" && !g_says);
    Engine(off + "Selfy=0\n[ModKeys]\nSelfy=L\n"); Press({"Selfy//"}); CHECK(On("Selfy") == "0" && !g_says);
    Engine(off + "Selfy=0\n[ModKeys]\nSelfy=F9\n"); Press({"Selfy//"}); CHECK(On("Selfy") == "1" && g_says == 1);
    // a mod that needs a restart: a note and nothing else, not with every press
    Engine(off); Press({"Slow/S/Go"}); CHECK(On("Slow") == "0" && g_said == "The Slow: off\nTurn it on on the Mods page and restart the game." && g_given.empty());
    Press({"Slow/S/Go"}); CHECK(!g_says); g_t += 31000; Press({"Slow/S/Go"}); CHECK(g_says == 1 && On("Slow") == "0");

    // the Hotkeys page: a row for each, empty ones too; choosing, clearing, the clash
    const auto row = [](const char* mod) { hotkeys::Refresh(); for (const auto& e : hotkeys::g_entries) if (e.modRow >= 0 && modtabs::g_names[e.modRow] == mod) return e; return hotkeys::Entry{}; };
    CHECK(row("Meter").key == "Off" && row("Meter").action == "The Meter" && row("Slow").modRow == -1);
    const int meter = row("Meter").modRow;
    CHECK(hotkeys::ChangeModKey(meter, 1) && row("Meter").key == "F1" && row("Meter").conflict);
    CHECK(hotkeys::ChangeModKey(meter, 1) && row("Meter").key == "F2" && !row("Meter").conflict && Ini("Nioh3Engine.ini", "ModKeys", "Meter") == "F2");
    CHECK(hotkeys::ChangeModKey(meter, -1) && hotkeys::ChangeModKey(meter, -1) && row("Meter").key == "Off");
    CHECK(hotkeys::ChangeModKey(meter, -1) && row("Meter").key == "Page Down");
    int n = 0; n3m::Keys(&n);
    for (int i = 0; i < n; ++i) { hotkeys::ChangeModKey(meter, 1); const std::string k = row("Meter").key; CHECK(k != "VK 0x00" && !k.empty()); }
    CHECK(row("Meter").key == "Page Down");  // once around
    Engine(off + "[ModKeys]\nMeter=Ctrl+Shift+F5\n"); CHECK(hotkeys::ChangeModKey(meter, 1) && row("Meter").key == "Ctrl+Shift+F6");
    CHECK(hotkeys::ChangeModKey(meter, 0) && row("Meter").key == "Off" && Ini("Nioh3Engine.ini", "ModKeys", "Meter") == "-" && On("Meter") == "1");
    printf("modkeys_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
