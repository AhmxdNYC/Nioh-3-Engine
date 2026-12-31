// retired_test.cpp - Boss Match is part of Boss Rush now: its switch and its Style Meter line go into the new mod's, once (src/retired.h). Temp files only.
#include "../src/retired.h"
#include <cstdio>
#include <filesystem>
#include <fstream>

static int g_bad = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace n3retired;

static std::wstring g_dir;
static std::wstring File(const wchar_t* name, const char* text) {
    const std::wstring p = g_dir + name;
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, p.c_str());  // Windows' own copy of the last case's file
    std::ofstream(std::filesystem::path(p), std::ios::binary) << text;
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
    o.folded = Fold(*Find("BossRematch"), ini, left, found, mc, [&](const n3m::Found&) { return sm; }, &o.on);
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
    {   // Extra Weapons and Cancel became Combat Flow, a mod nobody had before
        const n3retired::Mod *ew = Find("ExtraWeapons"), *cn = Find("Cancel");
        CHECK(ew && cn && ew->fresh && cn->fresh && !Find("CombatFlow"));
        n3m::Found theirs = F("[Mod]\nName=Cancel\nDll=SomebodysCancel.dll\n"), ours = F("[Mod]\nName=Cancel\nDll=Nioh3Cancel.dll\n");
        CHECK(!Find(theirs.m) && Find(ours.m) == cn);  // somebody else's mod of that name still loads
        struct { const char* engine; bool ewLeft, cnLeft; const wchar_t *flow, *ewMoved, *cnMoved; } k[] = {
            {"", false, false, L"", L"", L""},                                              // a new player: nothing is written
            {"[Mods]\nExtraWeapons=1\n", true, false, L"1", L"1", L""},                     // 2.0.29: Extra Weapons only
            {"", true, false, L"1", L"1", L""},                                             // the same without a key
            {"[Mods]\nExtraWeapons=0\n", true, false, L"0", L"off", L""},
            {"[Mods]\nExtraWeapons=0\nCancel=0\n", true, true, L"0", L"off", L"off"},       // both off stays off
            {"[Mods]\nExtraWeapons=0\nCancel=1\n", true, true, L"1", L"off", L"1"},
            {"[Mods]\nExtraWeapons=1\nCancel=0\n", true, true, L"1", L"1", L"off"},
            {"[Mods]\nExtraWeapons=1\nCombatFlow=0\n[Moved]\nExtraWeapons=1\n", true, false, L"0", L"1", L""}};  // turned off later: stays off
        for (const auto& c : k) {
            const std::wstring ini = File(L"engine.ini", c.engine);
            bool on;
            Fold(*ew, ini, c.ewLeft, {}, L"", [](const n3m::Found&) { return std::wstring(); }, &on);
            Fold(*cn, ini, c.cnLeft, {}, L"", [](const n3m::Found&) { return std::wstring(); }, &on);
            CHECK(Value(ini, L"Mods", L"CombatFlow") == c.flow && Value(ini, L"Moved", L"ExtraWeapons") == c.ewMoved && Value(ini, L"Moved", L"Cancel") == c.cnMoved);
            CHECK(Value(ini, L"Mods", L"ExtraWeapons").empty() && Value(ini, L"Mods", L"Cancel").empty());
        }
    }
    {   // what ship.ini Replaces= says about every one of them
        for (const Mod& m : kList) {
            n3m::Found f = F(("[Mod]\nName=" + Ascii(m.was) + "\nDll=" + Ascii(m.dll) + ".dll\n").c_str());
            CHECK(Find(f.m) == &m && Find(Ascii(m.was)) == &m && !Find(Ascii(m.now)));
        }
        CHECK(Find("DarkRealm")->settings == Settings::none && Find("BossRematch")->settings == Settings::own && !Find("BossRematch")->fresh);
    }
    {   // an update from 2.0.29: the settings of Extra Weapons and Cancel come into Combat Flow once, the old files are kept
        const Mod &ew = *Find("ExtraWeapons"), &cn = *Find("Cancel");
        std::wstring top, own, ini, ewDir, cnDir, eng;
        int nth = 0;
        const auto put = [](const std::wstring& p, const char* text) { WritePrivateProfileStringW(nullptr, nullptr, nullptr, p.c_str()); std::ofstream(std::filesystem::path(p), std::ios::binary) << text; };
        const auto fresh = [&](const char* engine) {
            top = g_dir + std::to_wstring(++nth) + L"\\"; own = top + L"CombatFlow\\"; ewDir = top + L"ExtraWeapons\\"; cnDir = top + L"Cancel\\";
            for (const auto& d : {top, own, ewDir, cnDir}) CreateDirectoryW(d.c_str(), nullptr);
            ini = own + L"Nioh3CombatFlow.ini"; eng = top + L"Nioh3Engine.ini";
            put(ini, "; shipped\r\n[Cancel]\r\nDodge = 1\r\nMist = 1\r\nBlock = 0\r\nHotkey = F1\r\n[ExtraWeapons]\r\nEnabled = 0\r\nControl = 0\r\nHudOverlay = 1\r\n");
            put(eng, engine);
        };
        const auto carry = [&](const Mod& m, const std::wstring& dir) { return Carry(m, eng, ini, own, {own, dir, top}); };
        const auto is = [&](const wchar_t* s, const wchar_t* k, const wchar_t* want) { wchar_t v[128]; GetPrivateProfileStringW(s, k, L"(none)", v, 128, ini.c_str()); return !wcscmp(v, want); };
        fresh("");
        put(ewDir + L"Nioh3ExtraWeapons.ini", "; mine\r\n[ExtraWeapons]\r\n; note = x\r\nEnabled=1\r\nControl = 1\r\nSamurai3=1204:77:3\r\nNinja3=88:12:1\r\nRestoreSamurai=1\r\nSettleMs=1500\r\n");
        put(cnDir + L"Nioh3Cancel.ini", "[Cancel]\r\nDodge = 0\r\nBlock=1\r\nHotkey = Ctrl+F2\r\n");
        Carried r = carry(ew, ewDir); CHECK(r.keys == 6 && r.kept == 1 && !r.failed && !r.off);
        r = carry(cn, cnDir); CHECK(r.keys == 3 && r.kept == 1);
        CHECK(is(L"ExtraWeapons", L"Enabled", L"1") && is(L"ExtraWeapons", L"Control", L"1") && is(L"ExtraWeapons", L"Samurai3", L"1204:77:3") && is(L"ExtraWeapons", L"Ninja3", L"88:12:1"));
        CHECK(is(L"ExtraWeapons", L"RestoreSamurai", L"1") && is(L"ExtraWeapons", L"SettleMs", L"1500") && is(L"ExtraWeapons", L"HudOverlay", L"1"));
        CHECK(is(L"Cancel", L"Dodge", L"0") && is(L"Cancel", L"Mist", L"1") && is(L"Cancel", L"Block", L"1") && is(L"Cancel", L"Hotkey", L"Ctrl+F2"));
        CHECK(There(own + L"Old settings\\Nioh3ExtraWeapons.ini") && There(own + L"Old settings\\Nioh3Cancel.ini") && !There(cnDir + L"Nioh3Cancel.ini"));
        // changed in the new mod: an old file that comes back does not undo it
        WritePrivateProfileStringW(L"Cancel", L"Dodge", L"1", ini.c_str());
        put(cnDir + L"Nioh3Cancel.ini", "[Cancel]\r\nDodge=0\r\n");
        r = carry(cn, cnDir); CHECK(!r.keys && r.kept == 1 && is(L"Cancel", L"Dodge", L"1") && There(own + L"Old settings\\2 Nioh3Cancel.ini"));
        fresh("");  // a new player: nothing happens
        r = carry(ew, ewDir); CHECK(!r.keys && !r.kept && !r.off && is(L"Moved", L"ExtraWeapons", L"(none)") && !There(own + L"Old settings"));
        fresh("[Moved]\r\nExtraWeapons=1\r\nCancel=off\r\n");  // the ini in the engine's folder; Cancel was off on the Mods page
        put(top + L"Nioh3ExtraWeapons.ini", "[ExtraWeapons]\r\nEnabled=1\r\n");
        r = carry(ew, ewDir); CHECK(r.keys == 1 && r.kept == 1 && !r.off);
        r = carry(cn, cnDir); CHECK(r.off && is(L"Cancel", L"Dodge", L"0") && is(L"Cancel", L"Mist", L"0") && is(L"Cancel", L"Block", L"0") && is(L"ExtraWeapons", L"Enabled", L"1"));
        WritePrivateProfileStringW(L"Cancel", L"Dodge", L"1", ini.c_str());
        r = carry(cn, cnDir); CHECK(!r.off && is(L"Cancel", L"Dodge", L"1"));  // once
        fresh("[Moved]\r\nExtraWeapons=off\r\nCancel=off\r\n");  // both off: Combat Flow is off itself, their settings stay
        r = carry(ew, ewDir); CHECK(!r.off); r = carry(cn, cnDir); CHECK(!r.off && is(L"Cancel", L"Dodge", L"1"));
        fresh("");  // the old file is held open: taken over now, moved away later, not copied again
        put(ewDir + L"Nioh3ExtraWeapons.ini", "[ExtraWeapons]\r\nControl=1\r\n");
        HANDLE h = CreateFileW((ewDir + L"Nioh3ExtraWeapons.ini").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        r = carry(ew, ewDir); CHECK(r.keys == 1 && !r.kept && is(L"ExtraWeapons", L"Control", L"1"));
        CloseHandle(h); WritePrivateProfileStringW(L"ExtraWeapons", L"Control", L"0", ini.c_str());
        r = carry(ew, ewDir); CHECK(!r.keys && r.kept == 1 && is(L"ExtraWeapons", L"Control", L"0"));
    }
    for (const wchar_t* f : {L"engine.ini", L"combos.ini", L"meter.ini"}) DeleteFileW((g_dir + f).c_str());
    RemoveDirectoryW(g_dir.c_str());
    printf("retired_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
