// match_carry_test.cpp - the old Boss Match mod's settings and data move into Boss Rush once, with a backup (match_carry.h). Temp folders only.
#include "../match_carry.h"
#include <cstdio>

static int g_bad = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static std::wstring g_top;
static std::wstring Dir(const wchar_t* d) { const std::wstring p = g_top + d; CreateDirectoryW(p.c_str(), nullptr); return p; }
static void Put(const std::wstring& p, const char* t) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD w;
    WriteFile(h, t, (DWORD)strlen(t), &w, nullptr);
    CloseHandle(h);
}
static std::string Get(const std::wstring& p) {
    char b[4096]; DWORD n = 0;
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "(none)";
    ReadFile(h, b, sizeof b, &n, nullptr);
    CloseHandle(h);
    return std::string(b, n);
}
static std::wstring Val(const std::wstring& ini, const wchar_t* s, const wchar_t* k) {
    wchar_t v[256];
    GetPrivateProfileStringW(s, k, L"(none)", v, 256, ini.c_str());
    return v;
}
static std::wstring Game(const wchar_t* name) {  // <name>\Mods\BossRush, + BossRematch
    Dir(name); Dir((std::wstring(name) + L"\\Mods").c_str()); Dir((std::wstring(name) + L"\\Mods\\BossRush").c_str());
    return g_top + name + L"\\";
}
int main() {
    wchar_t t[MAX_PATH];
    GetTempPathW(MAX_PATH, t);
    g_top = std::wstring(t) + L"n3carry_" + std::to_wstring(GetCurrentProcessId()) + L"\\";
    CreateDirectoryW(g_top.c_str(), nullptr);
    {   // the usual update: the old mod's folder beside ours; our ini has settings of its own and the shipped defaults
        const std::wstring g = Game(L"a"), own = g + L"Mods\\BossRush\\", ini = own + L"Nioh3BossRush.ini", old = Dir(L"a\\Mods\\BossRematch") + L"\\";
        Put(ini, "[BossRush]\r\nHudX=700\r\n[Rematch]\r\nLevelSync=0\r\nNewKey=5\r\n");
        Put(old + L"Nioh3BossRematch.ini", "; mine\r\n[General]\r\nDecryptWaitSeconds = 90\r\n[Rematch]\r\nLevelSync = 1\r\nSelfTest =\r\nCatalog = C:\\x y\\b.tsv\r\n[BossRush]\r\nHudX=1\r\n[IniDefaults]\r\nRev=7\r\n");
        Put(old + L"Nioh3BossRematch_arenas.tsv", "captures");
        Put(old + L"Nioh3BossRematch_verified.tsv", "old");
        Put(own + L"Nioh3BossRematch_verified.tsv", "own");
        const auto r = matchcarry::Run(own, g, ini);
        CHECK(r.done && r.found && r.keys == 5 && r.files == 1 && r.kept == 3);
        CHECK(Val(ini, L"Rematch", L"LevelSync") == L"1" && Val(ini, L"General", L"DecryptWaitSeconds") == L"90" && Val(ini, L"Rematch", L"Catalog") == L"C:\\x y\\b.tsv");
        CHECK(Val(ini, L"BossRush", L"HudX") == L"700" && Val(ini, L"Rematch", L"NewKey") == L"5" && Val(ini, L"IniDefaults", L"Rev") == L"7");
        CHECK(Get(own + L"Nioh3BossRematch_arenas.tsv") == "captures" && Get(own + L"Nioh3BossRematch_verified.tsv") == "own");
        CHECK(Get(own + L"Old Boss Match\\Nioh3BossRematch.ini").find("; mine") == 0 && Get(own + L"Old Boss Match\\Nioh3BossRematch_verified.tsv") == "old");
        CHECK(!matchcarry::There(old.substr(0, old.size() - 1)));  // empty: gone
        const auto again = matchcarry::Run(own, g, ini);  // nothing old left: done, our data files stay
        CHECK(again.done && again.kept == 0 && again.keys == 0 && Get(own + L"Nioh3BossRematch_arenas.tsv") == "captures");
    }
    {   // the old DLL is still there: its folder stays, the DLL too
        const std::wstring g = Game(L"b"), own = g + L"Mods\\BossRush\\", ini = own + L"Nioh3BossRush.ini", old = Dir(L"b\\Mods\\BossRematch") + L"\\";
        Put(old + L"Nioh3BossRematch.dll", "MZ");
        Put(old + L"Nioh3BossRematch.ini", "[Rematch]\r\nFightAgainDirect=1\r\n");
        const auto r = matchcarry::Run(own, g, ini);
        CHECK(r.done && r.keys == 1 && Val(ini, L"Rematch", L"FightAgainDirect") == L"1" && Get(old + L"Nioh3BossRematch.dll") == "MZ" && !matchcarry::There(old + L"Nioh3BossRematch.ini"));
    }
    {   // 2.0.27 and older: beside the game
        const std::wstring g = Game(L"c"), own = g + L"Mods\\BossRush\\", ini = own + L"Nioh3BossRush.ini";
        Put(g + L"Nioh3BossRematch.ini", "[Rematch]\r\nLevelSync=1\r\n");
        const auto r = matchcarry::Run(own, g, ini);
        CHECK(r.done && r.from == g && Val(ini, L"Rematch", L"LevelSync") == L"1" && Get(own + L"Old Boss Match\\Nioh3BossRematch.ini") != "(none)");
    }
    {   // nothing there; and a file somebody holds open: not done, the old one is still in place, the next start does it
        const std::wstring g = Game(L"d"), own = g + L"Mods\\BossRush\\", ini = own + L"Nioh3BossRush.ini";
        auto r = matchcarry::Run(own, g, ini);
        CHECK(r.done && !r.found && !matchcarry::There(own + L"Old Boss Match") && !matchcarry::There(ini));
        const std::wstring old = Dir(L"d\\Mods\\BossRematch") + L"\\";
        Put(old + L"Nioh3BossRematch.ini", "[Rematch]\r\nLevelSync=1\r\n");
        HANDLE h = CreateFileW((old + L"Nioh3BossRematch.ini").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        r = matchcarry::Run(own, g, ini);
        CHECK(!r.done && Val(ini, L"Rematch", L"LevelSync") == L"1" && matchcarry::There(old + L"Nioh3BossRematch.ini"));
        CloseHandle(h);
        CHECK(matchcarry::Run(own, g, ini).done && !matchcarry::There(old));
    }
    std::wstring cmd = L"cmd /c rd /s /q \"" + g_top.substr(0, g_top.size() - 1) + L"\"";
    _wsystem(cmd.c_str() + 7);
    printf("match_carry_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
