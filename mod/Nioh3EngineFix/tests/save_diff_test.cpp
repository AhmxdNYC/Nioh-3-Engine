// B4 save discipline (audit M1): the in-game save writes only the keys the player changed (src/menu/save_diff_calc.h).
// Offline, no game. Scenario names follow the audit: Mod Forge edits key X while the game runs, the player then changes
// key Y in game and closes the menu; X must keep Forge's value.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "../src/menu/save_diff_calc.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

using L = std::vector<std::wstring>;
static void Add(L& l, const wchar_t* s, const wchar_t* k, const wchar_t* v) { l.push_back(s); l.push_back(k); l.push_back(v); }
static bool Has(const L& l, const wchar_t* s, const wchar_t* k, const wchar_t* v = nullptr) {
    const long i = savediff::Find(l, s, k);
    return i >= 0 && (!v || l[(size_t)i + 2] == v);
}

static const wchar_t* const kLv[] = {L"XCLD", L"XPRT", nullptr};
static const wchar_t* const kComp[] = {L"Preset", L"XHALF", nullptr};
static const savediff::Group kGroups[] = {{L"ExtraPerf", kLv, kComp}};
static const size_t kNG = 1;

// The menu's in-memory list, as StartSave builds it (boot-time WorkerCap 4, overlay FPS counter off, ...).
static L Mem(const wchar_t* workerCap, const wchar_t* fps, const wchar_t* xprt = L"0", const wchar_t* xhalf = L"0") {
    L l;
    Add(l, L"Patches", L"WorkerCap", workerCap);
    Add(l, L"Patches", L"W6", L"1");
    Add(l, L"Overlay", L"FpsCounter", fps);
    Add(l, L"ExtraPerf", L"XCLD", L"0");
    Add(l, L"ExtraPerf", L"XPRT", xprt);
    Add(l, L"ExtraPerf", L"XHALF", xhalf);
    Add(l, L"ExtraPerf", L"Preset", L"0");
    Add(l, L"ExtraPerf", L"RenderDistance", L"1.00");
    return l;
}

static std::wstring Read(const std::wstring& ini, const wchar_t* s, const wchar_t* k) {
    wchar_t b[256];
    GetPrivateProfileStringW(s, k, L"<none>", b, 256, ini.c_str());
    return b;
}

int main() {
    // 1. Forge edits WorkerCap 4 -> 8 in the file while the game runs (memory keeps the boot value 4), then the player
    //    turns the FPS counter on in game. Only FpsCounter is written; WorkerCap keeps Forge's 8.
    {
        const L base = Mem(L"4", L"0");
        const L now = Mem(L"4", L"1");
        const L out = savediff::Pick(base, true, now, kGroups, kNG);
        CHECK(out.size() == 3);
        CHECK(Has(out, L"Overlay", L"FpsCounter", L"1"));
        CHECK(!Has(out, L"Patches", L"WorkerCap"));
        CHECK(!Has(out, L"Patches", L"W6"));
        CHECK(!Has(out, L"ExtraPerf", L"Preset"));

        // The same through a real ini file, the way SaveThread writes (re-read, skip equal, write the rest).
        wchar_t dir[MAX_PATH];
        GetTempPathW(MAX_PATH, dir);
        const std::wstring ini = std::wstring(dir) + L"n3_save_diff_test.ini";
        DeleteFileW(ini.c_str());
        WritePrivateProfileStringW(L"Patches", L"WorkerCap", L"4", ini.c_str());
        WritePrivateProfileStringW(L"Overlay", L"FpsCounter", L"0", ini.c_str());
        WritePrivateProfileStringW(L"Patches", L"WorkerCap", L"8", ini.c_str());  // Mod Forge, game running
        for (size_t i = 0; i + 2 < out.size(); i += 3)
            if (Read(ini, out[i].c_str(), out[i + 1].c_str()) != out[i + 2])
                WritePrivateProfileStringW(out[i].c_str(), out[i + 1].c_str(), out[i + 2].c_str(), ini.c_str());
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini.c_str());
        CHECK(Read(ini, L"Patches", L"WorkerCap") == L"8");   // X preserved
        CHECK(Read(ini, L"Overlay", L"FpsCounter") == L"1");  // Y saved
        DeleteFileW(ini.c_str());
    }
    // 2. The player changes WorkerCap in game: it is written (the player's own change always wins for that key).
    {
        const L out = savediff::Pick(Mem(L"4", L"0"), true, Mem(L"6", L"0"), kGroups, kNG);
        CHECK(out.size() == 3 && Has(out, L"Patches", L"WorkerCap", L"6"));
    }
    // 3. Nothing changed: nothing is written.
    CHECK(savediff::Pick(Mem(L"4", L"0"), true, Mem(L"4", L"0"), kGroups, kNG).empty());
    // 4. ExtraPerf level changed: Preset = 0 and XHALF ride along (else the file's preset overrides the levels).
    {
        const L out = savediff::Pick(Mem(L"4", L"0"), true, Mem(L"4", L"0", L"2"), kGroups, kNG);
        CHECK(Has(out, L"ExtraPerf", L"XPRT", L"2") && Has(out, L"ExtraPerf", L"Preset", L"0") && Has(out, L"ExtraPerf", L"XHALF"));
        CHECK(!Has(out, L"ExtraPerf", L"XCLD") && !Has(out, L"ExtraPerf", L"RenderDistance") && !Has(out, L"Patches", L"WorkerCap"));
    }
    // 5. A companion alone never triggers: XHALF differs (the baseline skips its ini read) but no level moved.
    CHECK(savediff::Pick(Mem(L"4", L"0"), true, Mem(L"4", L"0", L"0", L"2"), kGroups, kNG).empty());
    // 6. A non-level ExtraPerf key does not drag the companions along.
    {
        L now = Mem(L"4", L"0");
        now[savediff::Find(now, L"ExtraPerf", L"RenderDistance") + 2] = L"0.75";
        const L out = savediff::Pick(Mem(L"4", L"0"), true, now, kGroups, kNG);
        CHECK(out.size() == 3 && Has(out, L"ExtraPerf", L"RenderDistance", L"0.75"));
    }
    // 7. A key that only appears once touched (Overlay OffsetX) is new: written.
    {
        L now = Mem(L"4", L"0");
        Add(now, L"Overlay", L"OffsetX", L"40");
        const L out = savediff::Pick(Mem(L"4", L"0"), true, now, kGroups, kNG);
        CHECK(out.size() == 3 && Has(out, L"Overlay", L"OffsetX", L"40"));
    }
    // 8. No baseline yet (never happens in game: the Present tick takes one before the menu can open): old behaviour.
    CHECK(savediff::Pick(L(), false, Mem(L"4", L"1"), kGroups, kNG).size() == Mem(L"4", L"1").size());
    // 9. Forge's live reload moves FpsCounter 0 -> 1 in memory. Absorb takes it into the baseline, so the next save does
    //    not write it back; the player's own unsaved WorkerCap change made before the reload is still written.
    {
        L base = Mem(L"4", L"0");
        const L before = Mem(L"6", L"0");  // player already set WorkerCap 6 in the open menu
        const L after = Mem(L"6", L"1");   // Forge reload turned the FPS counter on
        savediff::Absorb(base, before, after);
        CHECK(Has(base, L"Overlay", L"FpsCounter", L"1") && Has(base, L"Patches", L"WorkerCap", L"4"));
        const L out = savediff::Pick(base, true, after, kGroups, kNG);
        CHECK(out.size() == 3 && Has(out, L"Patches", L"WorkerCap", L"6"));
    }
    // 10. Keys are case-insensitive, as in an ini file.
    {
        L now = Mem(L"4", L"0");
        now[savediff::Find(now, L"overlay", L"fpscounter") + 2] = L"1";
        CHECK(savediff::Pick(Mem(L"4", L"0"), true, now, kGroups, kNG).size() == 3);
    }
    if (g_fail) { std::printf("save_diff_test: %d failure(s)\n", g_fail); return 1; }
    std::printf("save_diff_test: PASS (only player-changed keys are written; Forge edits kept)\n");
    return 0;
}
