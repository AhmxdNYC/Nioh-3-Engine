// The mod menu's Hotkeys page against hotkey_cases.txt: the menu's own code (menu/modtabs.h Load, menu/hotkeys.h Refresh, shared/n3manifest.h)
// reads each made-up game folder. Mod Forge's core test asks its own code the same. Run: run_hotkeys_cases_test.py (argument: the case file).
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
#include "../../../shared/abi/n3svc.h"
#include "../../../shared/abi/modules_abi.h"
#include "../../../shared/n3modules.h"
#include "../../../overlay/menu_style.h"
#include "../../../overlay/padviz.h"
#include "../menu.h"

// The rest of the menu, as far as the two files name it: no overlay, no log, and the menu's own keys off.
#define MLOG(...) (void)snprintf(nullptr, 0, __VA_ARGS__)
namespace menu {
namespace {
constexpr int kHotkeyRowMax = 96, kModItemMax = 160, kModTabMax = 48, kModsOnMax = 40;  // as in menu_pages.h, which needs every row of the menu
int CoreFlag(const char*) { return -1; }  // no Core here
constexpr const char* kOwnName = "Menu";
namespace reversemods { std::wstring GameDir() { return L""; } }
struct { int vk = 0, ovVk = 0, ovPad = 0, holdMask = 0, gesture = 0, holdMs = 0, escDik = 0; char keyName[24] = "", ovKeyName[24] = "", holdName[24] = ""; } g_cfg;
#include "../menu/modtabs.h"
namespace modtabs { inline void PlacePages() {} }  // no pages here
#include "../menu/hotkeys.h"
}
}

namespace {
using Lines = std::vector<std::string>;
struct Case { std::string name; std::vector<std::pair<std::string, std::string>> files; Lines shows; };

std::vector<Case> Read(const char* path) {
    std::vector<Case> all;
    std::ifstream in(path);
    std::string line;
    bool shows = false;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.rfind("=== ", 0) == 0) { all.push_back({line.substr(4), {}, {}}); shows = false; }
        else if (all.empty()) continue;
        else if (line == "--- shows") shows = true;
        else if (line.rfind("--- ", 0) == 0) { all.back().files.push_back({line.substr(4), ""}); shows = false; }
        else if (shows) { if (!line.empty()) all.back().shows.push_back(line); }
        else if (!all.back().files.empty()) all.back().files.back().second += line + "\r\n";
    }
    return all;
}

bool Put(std::string path, const std::string& text) {
    std::replace(path.begin(), path.end(), '/', '\\');
    for (size_t at = path.find('\\', 3); at != std::string::npos; at = path.find('\\', at + 1)) CreateDirectoryA(path.substr(0, at).c_str(), nullptr);
    std::ofstream out(path, std::ios::binary);
    out << text;
    return out.good();
}

std::string Page() {
    std::string all;
    Lines rows;
    menu::hotkeys::Refresh();
    for (const auto& e : menu::hotkeys::g_entries) {
        if (e.canon.empty() && e.modRow >= 0) continue;  // no key: the row is there to give it one
        std::string row = e.mod + " | " + e.action + " | " + (e.conflict ? "!" : "") + e.key + " |" + (e.help.empty() ? "" : " " + e.help);
        rows.push_back(row);
    }
    std::sort(rows.begin(), rows.end());
    for (const auto& r : rows) all += "    " + r + "\n";
    return all;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) { puts("FAIL: which case file?"); return 1; }
    char temp[MAX_PATH];
    GetTempPathA(MAX_PATH, temp);
    int n = 0, bad = 0;
    for (Case& c : Read(argv[1])) {
        const std::string dir = std::string(temp) + "hotkeys-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(++n) + "\\";
        for (const auto& f : c.files) if (!Put(dir + f.first, f.second)) { printf("FAIL: cannot write %s\n", f.first.c_str()); return 1; }
        menu::modtabs::g_dirOverride = menu::modtabs::W(dir);
        menu::modtabs::g_loaded = false;
        std::sort(c.shows.begin(), c.shows.end());
        std::string want;
        for (const auto& s : c.shows) want += "    " + s + "\n";
        const std::string got = Page();
        if (got == want) continue;
        ++bad;
        printf("FAIL: %s\n  hotkey_cases.txt:\n%s  the mod menu:\n%s", c.name.c_str(), want.c_str(), got.c_str());
    }
    if (n < 5) { printf("FAIL: only %d cases in %s\n", n, argv[1]); return 1; }
    if (!bad) printf("PASS: the mod menu's Hotkeys page shows what hotkey_cases.txt says, %d cases\n", n);
    return bad ? 1 : 0;
}
