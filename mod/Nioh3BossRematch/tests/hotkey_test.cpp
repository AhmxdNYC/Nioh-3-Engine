// hotkey_test.cpp - Boss Rematch [Menu] Hotkey: None means no key, every key name of shared/key_names.h works, an unknown name is told
// apart (F7 and one log line). It read F1..F24 only before: "None" and "Insert" silently became F7. Offline; build.bat runs it.
#include <fstream>
#include <sstream>
#include <string>
#include "../../boss_rematch/hotkey_calc.h"
#include "../../boss_rematch/menu/settings_catalog.h"
static int g_bad;
#define CHECK(c) do { if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main() {
    using namespace n3key;
    for (const char* s : {"None", "none", "  OFF ", "0", "", "   ", "false", "Disabled", "Unbound"}) CHECK(FromName(s) == kOff);
    CHECK(FromName(nullptr) == kOff);
    CHECK(FromName("F1") == 0x70 && FromName("f7") == 0x76 && FromName(" F10 ") == 0x79 && FromName("F24") == 0x87);
    CHECK(FromName("Insert") == 0x2D && FromName("HOME") == 0x24 && FromName("End") == 0x23 && FromName("Delete") == 0x2E);
    CHECK(FromName("PageUp") == 0x21 && FromName("Page Up") == 0x21 && FromName("PgDn") == 0x22 && FromName("ScrollLock") == 0x91);
    CHECK(FromName("k") == 'K' && FromName("Num 5") == 0x65 && FromName("numpad5") == 0x65 && FromName("Mouse4") == 0x05);
    CHECK(FromName("0x2D") == 0x2D && FromName("45") == 45);
    for (const char* s : {"F0", "F25", "F7x", "F 7", "Shift+F7", "Banana", "0x", "0x1FF", "0xZZ", "300", "12a", "num", "num10", "F7 ; comment", "a very long key name that is not one"})
        CHECK(FromName(s) == kUnknown);
    for (int vk = 0; vk < 256; ++vk) { char b[24]; CHECK(FromName(Label(vk, b, sizeof b)) == vk); }
    int n = 0; const Name* k = Names(&n);
    for (int i = 0; i < n; ++i) CHECK(FromName(k[i].name) == k[i].vk);
    char b[24]; CHECK(!strcmp(Label(0x76, b, sizeof b), "F7") && !strcmp(Label(0x2D, b, sizeof b), "Insert") && !strcmp(Label(0, b, sizeof b), "None"));
    // the setting
    bool unknown = true;
    CHECK(brkey::FromIni(L"None", &unknown) == 0 && !unknown);
    CHECK(brkey::FromIni(L"insert", &unknown) == 0x2D && !unknown && brkey::FromIni(L"F9", &unknown) == 0x78 && !unknown);
    CHECK(brkey::FromIni(L"Banana", &unknown) == 0x76 && unknown && brkey::FromIni(L"\u00c4", &unknown) == 0x76 && unknown);
    char h[128];
    CHECK(!strcmp(brkey::OpenHint(0x76, true, h, sizeof h), "Open / close: F7 or hold View + D-pad Up for 1 second"));
    CHECK(!strcmp(brkey::OpenHint(0x2D, false, h, sizeof h), "Open / close: Insert"));
    CHECK(!strcmp(brkey::OpenHint(0, true, h, sizeof h), "Open / close: hold View + D-pad Up for 1 second"));
    CHECK(!strcmp(brkey::OpenHint(0, false, h, sizeof h), "Open / close: no key set"));
    // the settings page offers None and only names the reader knows
    for (const auto& d : kConfigSettings) {
        if (strcmp(d.section, "Menu") || strcmp(d.key, "Hotkey")) continue;
        std::stringstream all(d.choices); std::string c; int off = 0, count = 0;
        while (std::getline(all, c, '|')) { ++count; const int vk = FromName(c.c_str()); CHECK(vk != kUnknown); off += vk == kOff; }
        CHECK(off == 1 && count > 25);
    }
    std::ifstream f("../boss_rematch/ui.cpp", std::ios::binary); std::stringstream ss; ss << f.rdbuf(); const std::string ui = ss.str();
    CHECK(ui.find("VkFromName") == std::string::npos && ui.find("g_hotkey && KeyEdge((int)g_hotkey)") != std::string::npos);  // 0 is never polled
    CHECK(ui.find("g_hotkey - VK_F1") == std::string::npos);  // no "F<n>" text for another key
    printf(g_bad ? "%d FAILED\n" : "PASS hotkey\n", g_bad);
    return g_bad != 0;
}
