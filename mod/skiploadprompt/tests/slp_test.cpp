// slp_test.cpp - Skip Load Prompt as a whole, with a stand-in Core and Trips tool: the shipped ini, the menu row, what the tool is asked
// and when, and every way a partner can be missing. Not a game test. Built and run by ../build.bat (from mod/skiploadprompt).
#include "../skiploadprompt.cpp"
#include <cstdlib>
#include <string>

static int g_fail = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

// ---- the stand-in Trips tool
static int g_tipState = N3TRIPS_TIP_PENDING, g_skip = -1, g_calls = 0, g_answered = 0;
static N3TripsApi g_trips = {};
static bool g_haveTrips = false;
static const N3SectionProvider* g_page = nullptr;
static const void* FakeGet(const char* name, uint32_t minv, uint32_t* size) {
    if (size) *size = g_trips.hdr.size;
    return g_haveTrips && !strcmp(name, "trips") && g_trips.hdr.version >= minv ? &g_trips : nullptr;
}
static int FakePublish(const char* name, uint32_t version, const void* t, uint32_t size, const char* owner) {
    CHECK(!strcmp(name, "section.EngineFix.Game.SkipLoadPrompt") && version == N3_SECTIONS_VERSION && size == sizeof(N3SectionProvider) && !strcmp(owner, "SkipLoadPrompt"));
    g_page = static_cast<const N3SectionProvider*>(t);
    return 1;
}
static volatile long g_on = 1, g_scans = 0;
static volatile long* FakeFlag(const char* name) { CHECK(!strcmp(name, "SkipLoadPrompt")); return &g_on; }

static uintptr_t FakeScan(const char*) { InterlockedIncrement(&g_scans); return 0x1000; }
static N3SectionRowV3 Row(uint32_t i = 0) {
    N3SectionRowV3 r = {};
    CHECK(g_page->row(i, &r.v2, sizeof r) == N3SEC_OK);
    return r;
}
static bool Shows(const char* value, uint32_t color, bool disabled) {
    const N3SectionRowV3 r = Row();
    const bool ok = !strcmp(r.v2.value, value) && r.v2.value_color == color && ((r.v2.flags & N3SEC_ROW_DISABLED) != 0) == disabled &&
                    ((r.v2.flags & N3SEC_ROW_DIM) != 0) == disabled && (r.v2.flags & N3SEC_ROW_RESET) && !(r.v2.flags & (N3SEC_ROW_RESTART | N3SEC_ROW_CHANGED));
    if (!ok) std::printf("  the row shows '%s' %06X flags %u\n", r.v2.value, r.v2.value_color, r.v2.flags);
    return ok;
}
template <class F>
static bool Within(int ms, F&& f) {
    for (int t = 0; t < ms; t += 20, Sleep(20))
        if (f()) return true;
    return f();
}

int main(int argc, char** argv) {
    wchar_t dir[MAX_PATH], ini[MAX_PATH], log[MAX_PATH], prev[MAX_PATH], man[MAX_PATH], skipped[MAX_PATH];
    GetModuleFileNameW(nullptr, dir, MAX_PATH);
    *(wcsrchr(dir, L'\\') + 1) = 0;
    swprintf_s(ini, L"%lsNioh3SkipLoadPrompt.ini", dir);
    swprintf_s(log, L"%lsNioh3SkipLoadPrompt.log", dir);
    swprintf_s(prev, L"%lsNioh3SkipLoadPrompt-prev.log", dir);
    swprintf_s(skipped, L"%lsslp_test.skipped.txt", dir);
    swprintf_s(man, L"%lsmanifest.ini", dir);  // the start line takes the mod's name and version from it
    if (argc < 2) {  // each case is a process of its own: the mod starts once
        int bad = 0;
        for (const char* c : {"normal", "savedon", "missing", "older", "late", "off", "nocore", "code", "codeoff"}) {
            const std::string cmd = std::string("\"\"") + argv[0] + "\" " + c + "\"";
            bad += std::system(cmd.c_str()) != 0;
        }
        DeleteFileW(ini);
        DeleteFileW(log);
        CHECK(DeleteFileW(prev));  // the log of the session before was kept
        DeleteFileW(man);
        DeleteFileW(skipped);
        bad += g_fail != 0;
        std::printf(bad ? "slp_test: %d case(s) FAILED\n" : "slp_test: OK\n", bad);
        return bad ? 1 : 0;
    }
    const std::string c = argv[1];
    CHECK(CopyFileW(L"manifest.ini", man, FALSE));
    SetFileAttributesW(ini, FILE_ATTRIBUTE_NORMAL);
    CHECK(CopyFileW(L"Nioh3SkipLoadPrompt.ini", ini, FALSE));
    SetFileAttributesW(ini, FILE_ATTRIBUTE_NORMAL);
    const auto file = [&] { return (int)GetPrivateProfileIntW(L"General", L"AutoContinueLoad", -9, ini); };
    const auto text = [&](const wchar_t* key) { return (int)GetPrivateProfileIntW(L"General", key, -9, ini); };
    CHECK(file() == 0 && text(L"SkipStartLogos") == 0 && text(L"ShortDeath") == 0 && ownercat::kRowN == 3);  // all off as shipped
    CHECK(!strcmp(ownercat::kRows[kAutoRow].key, kKey));
    for (const auto& r : ownercat::kRows) CHECK(!strcmp(r.initial, "0") && !strcmp(r.section, "General"));
    const auto logged = [&](const char* what) {
        static char t[8192];
        memset(t, 0, sizeof t);
        if (HANDLE f = CreateFileW(log, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); f != INVALID_HANDLE_VALUE) {
            DWORD n = 0;
            ReadFile(f, t, sizeof t - 1, &n, nullptr);
            CloseHandle(f);
        }
        return strstr(t, what) != nullptr;
    };

    g_trips.hdr = N3_SVC_HDR(N3TripsApi, 10);
    g_trips.tip_state = [] { return g_tipState; };
    g_trips.tip_skip = [](int on) { g_skip = on; ++g_calls; return 1; };
    g_trips.tip_count = [] { return g_answered; };
    g_haveTrips = c != "missing" && c != "late" && c != "nocore";
    if (c == "older") {  // version 9: the gear guards and their setting, no tip page
        g_trips.gear_refusal = [](uint32_t, int) -> const char* { return nullptr; };
        g_trips.set_setting = [](int, int) { return 0; };
        g_trips.hdr = {(uint32_t)offsetof(N3TripsApi, tip_state), 9};
        CHECK(N3_SVC_HAS(&g_trips, N3TripsApi, set_setting) && !N3_SVC_HAS(&g_trips, N3TripsApi, tip_state));
    }
    if (c == "savedon") WritePrivateProfileStringW(L"General", L"AutoContinueLoad", L"1", ini);
    if (c == "off") { g_on = 0; WritePrivateProfileStringW(L"General", L"AutoContinueLoad", L"1", ini); }
    if (c == "codeoff") g_on = 0;
    if (c == "code" || c == "codeoff")
        for (const wchar_t* k : {L"SkipStartLogos", L"ShortDeath"}) WritePrivateProfileStringW(L"General", k, L"1", ini);
    static Nioh3CoreApi core;
    core.sig_scan = FakeScan;
    core.version = 4;
    core.size = sizeof core;
    core.svc_get = FakeGet;
    core.svc_publish = FakePublish;
    core.mod_flag = FakeFlag;
    CHECK(Nioh3Mod_Init(c == "nocore" ? nullptr : &core) == 7);
    char note[96];

    if (c == "nocore") {
        Sleep(700);
        CHECK(!g_page && g_calls == 0);
    } else if (c == "normal") {
        CHECK(g_skip == 0);  // the tool knows the switch at once, before its hook is there
        CHECK(Shows("OFF", slprow::kGray, false));
        const N3SectionRowV3 r = Row();
        CHECK(!strcmp(r.v2.label, "Skip load tip screen") && !strcmp(r.v2.anchor, "General.AutoContinueLoad") && r.kind == N3SEC_KIND_SWITCH && !strcmp(r.raw, "0"));
        CHECK(!strcmp(r.v2.what, "Presses Continue for you on the tip page when a load finishes. Tips still show while the game is loading.") &&
              !strcmp(r.v2.effect, "Off by default. Applies now; saved to the ini at once."));
        CHECK(!strcmp(g_page->mod, "SkipLoadPrompt") && !strcmp(g_page->host, "EngineFix.Game"));
        g_tipState = N3TRIPS_TIP_READY;
        g_answered = 3;  // answered by a trip's cover with the switch off: not "used"
        CHECK(g_page->change(1, 0, note, sizeof note) == N3SEC_OK && g_skip == 1 && file() == 1);  // at once: the tool and the ini
        CHECK(Shows("ON", slprow::kGreen, false) && !strcmp(Row().raw, "1"));
        g_answered = 4;
        CHECK(Shows("ON  (used)", slprow::kGreen, false));
        CHECK(g_page->change(1, 1, note, sizeof note) == N3SEC_OK && g_skip == 0 && file() == 0 && Shows("OFF", slprow::kGray, false));
        CHECK(g_page->set(1, "1", note, sizeof note) == N3SEC_OK && g_skip == 1 && file() == 1 && Shows("ON", slprow::kGreen, false));
        CHECK(g_page->set(1, "5", note, sizeof note) == N3SEC_BAD_ARG && g_skip == 1);
        // the two others: plain rows of their own keys, for the next start of the game; the load prompt does not follow them
        uint32_t rows = 0;
        CHECK(g_page->count(&rows) == N3SEC_OK && rows == 3 && g_scans == 0);  // and off = the game's code is not even looked at
        const struct { uint32_t key; const wchar_t* ini; const char *anchor, *label; } kTwo[] = {
            {2, L"SkipStartLogos", "General.SkipStartLogos", "Skip start logos"}, {3, L"ShortDeath", "General.ShortDeath", "Shorter defeat screen"}};
        for (const auto& t : kTwo) {
            const N3SectionRowV3 o = Row(t.key - 1);
            CHECK(o.v2.key == t.key && !strcmp(o.v2.label, t.label) && !strcmp(o.v2.anchor, t.anchor) && !strcmp(o.raw, "0") && !(o.v2.flags & N3SEC_ROW_DISABLED));
            CHECK(g_page->change(t.key, 1, note, sizeof note) == N3SEC_OK && text(t.ini) == 1 && (Row(t.key - 1).v2.flags & N3SEC_ROW_RESTART));
            CHECK(g_page->set(t.key, "0", note, sizeof note) == N3SEC_OK && text(t.ini) == 0 && g_page->set(t.key, "1", note, sizeof note) == N3SEC_OK && text(t.ini) == 1);
            N3SectionHelp h;
            CHECK(g_page->help(t.key, &h, sizeof h) == N3SEC_OK && !strstr(h.what, "Presses Continue"));
            CHECK(file() == 1 && g_skip == 1);
        }
        CHECK(g_page->reset(note, sizeof note) == N3SEC_OK && g_skip == 0 && file() == 0 && text(L"SkipStartLogos") == 0 && text(L"ShortDeath") == 0);
        const int calls = g_calls;
        Sleep(1200);
        CHECK(g_calls == calls);  // only a change is sent
        // Mod Forge writes the ini while the game runs
        WritePrivateProfileStringW(L"General", L"AutoContinueLoad", L"1", ini);
        CHECK(Within(3000, [] { return g_skip == 1; }) && Shows("ON", slprow::kGreen, false));
        // the Mods page's switch: off = the plain game, the saved choice stays; on = back
        g_on = 0;
        Nioh3Mod_SetEnabled(0);
        CHECK(g_skip == 0 && file() == 1);
        g_on = 1;
        Nioh3Mod_SetEnabled(1);
        CHECK(g_skip == 1);
        N3SectionHelp h;
        CHECK(g_page->help(1, &h, sizeof h) == N3SEC_OK && strstr(h.what, "Presses Continue") && strstr(h.effect, "Applies now"));
        // the game's tip page was not found: dim, says so, takes no press, a reset still works
        g_tipState = N3TRIPS_TIP_NONE;
        CHECK(Shows("tip-page hook was not found - see the log", slprow::kDim, true));
        CHECK(g_page->change(1, 0, note, sizeof note) == N3SEC_UNAVAILABLE && file() == 1);
        CHECK(g_page->change(1, N3SEC_DIR_RESET, note, sizeof note) == N3SEC_OK && file() == 0);
    } else if (c == "savedon") {
        CHECK(g_skip == 1 && Shows("ON", slprow::kGreen, false));
    } else if (c == "missing" || c == "older") {
        CHECK(Shows("needs the Trips tool - see the log", slprow::kDim, true) && strstr(Row().v2.what, "Trips tool"));
        CHECK(g_page->change(3, 1, note, sizeof note) == N3SEC_OK && text(L"ShortDeath") == 1);  // the two others need no Trips tool
        CHECK(g_page->change(1, 0, note, sizeof note) == N3SEC_UNAVAILABLE && g_page->set(1, "1", note, sizeof note) == N3SEC_UNAVAILABLE && file() == 0);
        Nioh3Mod_SetEnabled(0);
        Nioh3Mod_SetEnabled(1);
        Sleep(700);
        CHECK(g_calls == 0);
        CHECK(logged("SkipLoadPrompt 1.0 started, on"));
        CHECK(logged("the Trips tool (Mods\\Tools\\Trips) is missing or older than this mod"));
    } else if (c == "late") {
        WritePrivateProfileStringW(L"General", L"AutoContinueLoad", L"1", ini);
        g_haveTrips = true;
        CHECK(Within(3000, [] { return g_skip == 1; }) && Shows("ON", slprow::kGreen, false));
    } else if (c == "code") {  // this process is not the game: both look, find nothing and say so; no other mod is there to help
        CHECK(Within(20000, [&] { return logged("ShortDeath: not installed"); }) && logged("SkipStartLogos: not installed") && g_scans > 0);
    } else if (c == "codeoff") {  // loaded asleep: the game's code is not looked at, also not when the mod is turned on later
        Nioh3Mod_SetEnabled(0);
        g_on = 1;
        Nioh3Mod_SetEnabled(1);
        Sleep(700);
        CHECK(g_scans == 0 && logged("count from the next start of the game") && !logged("not installed"));
    } else if (c == "off") {  // loaded asleep: the prompt stays although the ini says 1, until the Mods page turns the mod on
        Sleep(700);
        CHECK(g_skip == 0);
        g_on = 1;
        Nioh3Mod_SetEnabled(1);
        CHECK(g_skip == 1);
    }
    std::printf("slp_test %s: %d checks, %d failed\n", c.c_str(), g_checks, g_fail);
    fflush(stdout);
    ExitProcess(g_fail ? 1 : 0);
}
