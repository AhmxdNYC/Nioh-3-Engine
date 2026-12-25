// retired_test.cpp - Boss Match is part of Boss Rush now: its switch and its Style Meter line go into the new mod's, once (src/retired.h). Temp files only.
#include "../src/retired.h"
#include <cstdio>
#include <fstream>

static int g_bad = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace n3retired;

static std::wstring g_dir;
static std::wstring File(const wchar_t* name, const char* text) {
    const std::wstring p = g_dir + name;
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, p.c_str());  // Windows' own copy of the last case's file
    std::ofstream(p, std::ios::binary) << text;
    return p;
}
static n3m::Found F(const char* text) {
    n3m::Found f; std::string e;
    CHECK(n3m::Parse(text, f.m, e));
    return f;
}
struct Out { bool folded, on; std::wstring rush, old, moved, pair, oldPair, card; };
static Out Run(const char* engine, bool left, const char* combos, const char* meter) {
    static const std::vector<n3m::Found> found = {F("[Mod]\nName=BossRush\nDll=r.dll\nCombo=Weather|weather\n"), F("[Mod]\nName=Weather\nDll=w.dll\n"),
        F("[Mod]\nName=StyleMeter\nDll=s.dll\nIni=s.ini\nCombo=BossRush|card, score\n[Row]\nType=list\nItems=Off,On\nLabel=Card\nSection=StyleMeter\nKey=ResultCard\nDefault=1\nForCombo=BossRush\n")};
    const std::wstring ini = File(L"engine.ini", engine), mc = File(L"combos.ini", combos), sm = File(L"meter.ini", meter);
    Out o;
    o.folded = Fold(kList[0], ini, left, found, mc, [&](const n3m::Found&) { return sm; }, &o.on);
    o.rush = Value(ini, L"Mods", L"BossRush"); o.old = Value(ini, L"Mods", L"BossRematch"); o.moved = Value(ini, L"Moved", L"BossRematch");
    o.pair = Value(mc, L"Combos", L"BossRush+StyleMeter"); o.oldPair = Value(mc, L"Combos", L"BossRematch+StyleMeter"); o.card = Value(sm, L"StyleMeter", L"ResultCard");
    CHECK(o.old.empty());
    return o;
}
int main() {
    wchar_t t[MAX_PATH];
    GetTempPathW(MAX_PATH, t);
    g_dir = std::wstring(t) + L"n3retired_" + std::to_wstring(GetCurrentProcessId()) + L"\\";
    CreateDirectoryW(g_dir.c_str(), nullptr);
    CHECK(Find("bossrematch") && !Find("BossRush") && !Find(""));
    CHECK(ComboKey("StyleMeter", "BossRush") == L"BossRush+StyleMeter" && ComboKey("BossRematch", "StyleMeter") == L"BossRematch+StyleMeter");
    Out o = Run("", false, "", "");  // a new player
    CHECK(!o.folded && !o.on && o.moved.empty());
    // the switch: both off stays off, one on is on
    o = Run("[Mods]\nBossRematch=0\nBossRush=0\n", true, "", "");  CHECK(o.folded && !o.on && o.rush == L"0" && o.moved == L"1");
    o = Run("[Mods]\nBossRematch=1\nBossRush=0\n", true, "", "");  CHECK(o.folded && o.on && o.rush == L"1");
    o = Run("[Mods]\nBossRush=0\n", true, "", "");                 CHECK(o.folded && o.on && o.rush == L"1");  // no key = it was on
    o = Run("[Mods]\nBossRematch=0\nBossRush=1\n", true, "", "");  CHECK(o.folded && !o.on && o.rush == L"1");
    o = Run("[Mods]\nBossRematch=0\n", false, "", "");             CHECK(o.folded && !o.on && o.rush.empty());
    // once: switched off later, it stays off, though an old Mod Forge writes the old key again or the old files are still there
    o = Run("[Mods]\nBossRematch=1\nBossRush=0\n[Moved]\nBossRematch=1\n", true, "", "");  CHECK(!o.folded && !o.on && o.rush == L"0");
    // the Style Meter's bonus: on when either of its two old lines was on
    const char* both = "[Mods]\nBossRematch=1\n";
    o = Run(both, true, "[Combos]\nBossRush+StyleMeter=0\nBossRush+Weather=0\n", "[StyleMeter]\nResultCard=1\n");  CHECK(o.pair.empty() && o.card == L"1");
    CHECK(Value(g_dir + L"combos.ini", L"Combos", L"BossRush+Weather") == L"0");  // the other bonuses are left alone
    o = Run(both, true, "[Combos]\nBossRush+StyleMeter=0\n", "");                               CHECK(o.pair.empty());
    o = Run(both, true, "[Combos]\nBossRush+StyleMeter=0\n", "[StyleMeter]\nResultCard=0\n");   CHECK(o.pair == L"0" && o.card == L"0");  // both were off
    o = Run(both, true, "[Combos]\nBossRush+StyleMeter=1\n", "[StyleMeter]\nResultCard=0\n");   CHECK(o.pair == L"1" && o.card == L"0");  // no card, the score stays
    o = Run(both, true, "[Combos]\nBossRematch+StyleMeter=0\n", "");                            CHECK(o.pair.empty() && o.card == L"0" && o.oldPair.empty());
    o = Run(both, true, "[Combos]\nBossRematch+StyleMeter=0\nBossRush+StyleMeter=0\n", "");     CHECK(o.pair == L"0" && o.card == L"0");
    o = Run("[Mods]\nBossRematch=1\n[Moved]\nBossRematch=1\n", true, "[Combos]\nBossRush+StyleMeter=0\n", "");  CHECK(o.pair == L"0");  // once, too
    for (const wchar_t* f : {L"engine.ini", L"combos.ini", L"meter.ini"}) DeleteFileW((g_dir + f).c_str());
    RemoveDirectoryW(g_dir.c_str());
    printf("retired_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
