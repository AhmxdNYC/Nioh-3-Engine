// fp_rows_test.cpp - Frame Pacing's settings rows: the TR / RTP switch rows (texts, values, presses) and the catalog rows over a
// real ini. No game. argv[1] = the mod folder (the shipped Nioh3FramePacing.ini).
#include "../../common/catsec.h"
#include "../fp_catalog_gen.h"
#include "../fp_rows_calc.h"
#include "../fo_live.h"
#include <cstdio>
#include <string>

static int bad = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++bad; } } while (0)

static std::string Val(const fprows::State& s, const char* saved, const char* launch, uint32_t* color = nullptr) {
    char b[96];
    uint32_t c = 0;
    fprows::Value(s, saved, launch, b, sizeof b, c);
    if (color) *color = c;
    return b;
}

static void Switches() {
    using namespace fprows;
    CHECK(Find("Patches", "TR") && Find("Patches", "RTP") && !Find("Patches", "PollFix") && !Find("Tuning", "TR"));
    State live{true, true, true, true}, off{true, true, false, true}, none{true, false, false, true}, early{}, unknown{true, false, false, false};
    uint32_t c = 0;
    // installed: the row shows the running switch, a press flips it and the saved value keeps it installed (2 = installed, off)
    CHECK(Val(live, "1", "1", &c) == "ON" && c == kGreen && !strcmp(Pressed(live, "1"), "2"));
    CHECK(Val(off, "2", "1", &c) == "OFF" && c == kGray && !strcmp(Pressed(off, "2"), "1"));
    // not installed (shipped 0): a press is for the next start and says so; pressing back clears the note
    CHECK(Val(none, "0", "0") == "OFF  (ini)" && !strcmp(Pressed(none, "0"), "1"));
    CHECK(Val(none, "1", "0", &c) == "ON  * restart" && c == kYellow && !strcmp(Pressed(none, "1"), "0"));
    CHECK(Val(early, "1", "1") == "ON  (ini)");  // the features have not started yet
    CHECK(Val(none, "1", "1") == "failed - see the log");
    CHECK(Val(unknown, "1", "1") == "not found on this game version - see the log");
    CHECK(Wanted("1") && !Wanted("0") && !Wanted("2"));

    N3SectionRow r;
    memset(&r, 0x55, sizeof r);
    Fill(*Find("Patches", "TR"), 5, live, "1", "1", &r, sizeof r);
    CHECK(r.key == 5 && r.flags == N3SEC_ROW_RESET && !strcmp(r.label, "Steady timer resolution") && !strcmp(r.tech, "(TR)") &&
          !strcmp(r.anchor, "Patches.TR") && !strcmp(r.value, "ON"));
    Fill(*Find("Patches", "RTP"), 6, live, "1", "1", &r, sizeof r);
    CHECK(!strcmp(r.label, "Render threads first") && !strcmp(r.anchor, "Patches.RTP") && strstr(r.effect, "Applies now"));
    memset(&r, 0x55, sizeof r);
    Fill(*Find("Patches", "TR"), 5, live, "1", "1", &r, N3SECTIONS_ROW_V1_SIZE);  // an older menu: nothing past its row
    for (size_t i = N3SECTIONS_ROW_V1_SIZE; i < sizeof r; ++i) CHECK(reinterpret_cast<unsigned char*>(&r)[i] == 0x55);
}

static std::string RowValue(catsec::Section& s, const char* section, const char* key, uint32_t* id) {
    uint32_t n = 0;
    CHECK(s.Count(&n) == N3SEC_OK);
    for (uint32_t i = 0; i < n; ++i) {
        N3SectionRow r{};
        CHECK(s.Row(i, &r, sizeof r) == N3SEC_OK);
        if (std::string(section) + "." + key == r.anchor) {
            *id = r.key;
            return r.value;
        }
    }
    CHECK(!"row not found");
    return {};
}

static void Catalog(const std::wstring& shipped) {
    catsec::Section s;
    s.Init(ownercat::kRows, ownercat::kRowN, shipped.c_str());
    static_assert(ownercat::kRowN == 17);
    for (const auto& d : ownercat::kRows) {  // a player starts with the values the menu calls default
        CHECK(s.Value(d.section, d.key) == d.initial);
        CHECK(d.label[0] && d.help[0]);
    }

    wchar_t dir[MAX_PATH], ini[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    GetTempFileNameW(dir, L"fpr", 0, ini);
    CopyFileW(shipped.c_str(), ini, FALSE);
    SetFileAttributesW(ini, FILE_ATTRIBUTE_NORMAL);
    catsec::Section t;
    t.Init(ownercat::kRows, ownercat::kRowN, ini);
    uint32_t id = 0;
    char note[256];
    const std::string before = RowValue(t, "General", "FullRate120", &id);
    CHECK(t.Change(id, 1, note, sizeof note) == N3SEC_OK && !note[0]);
    CHECK(GetPrivateProfileIntW(L"General", L"FullRate120", -9, ini) == 1 && t.Value("General", "FullRate120") == "1");
    CHECK(t.Launch("General", "FullRate120") == "0");
    CHECK(RowValue(t, "General", "FullRate120", &id) != before);
    // the switch rows' own value
    RowValue(t, "Patches", "TR", &id);
    CHECK(t.Set(id, "2", note, sizeof note) == N3SEC_OK && GetPrivateProfileIntW(L"Patches", L"TR", -9, ini) == 2);
    CHECK(t.Set(id, nullptr, note, sizeof note) == N3SEC_BAD_ARG && t.Set(9999, "1", note, sizeof note) == N3SEC_NO_ROW);
    // Mod Forge writes the file while the game runs: the next poll has it
    Sleep(600);
    WritePrivateProfileStringW(L"Tuning", L"FO_Pct", L"40", ini);
    t.Poll();
    CHECK(t.Value("Tuning", "FO_Pct") == "40" && t.Value("Patches", "TR") == "2");
    // read-only file: said, not pretended
    SetFileAttributesW(ini, FILE_ATTRIBUTE_READONLY);
    CHECK(t.Set(id, "1", note, sizeof note) == N3SEC_OK && note[0] && t.Value("Patches", "TR") == "2");
    SetFileAttributesW(ini, FILE_ATTRIBUTE_NORMAL);
    CHECK(t.Reset(note, sizeof note) == N3SEC_OK);
    for (const auto& d : ownercat::kRows) CHECK(t.Value(d.section, d.key) == d.initial);
    DeleteFileW(ini);
}

// Frame overlap's keys without a row: an edit of the file while the game runs reaches SetTuning, the launch values do not
static void FoLive(const std::wstring& shipped) {
    wchar_t dir[MAX_PATH], ini[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    GetTempFileNameW(dir, L"fpl", 0, ini);
    CopyFileW(shipped.c_str(), ini, FALSE);
    SetFileAttributesW(ini, FILE_ATTRIBUTE_NORMAL);
    auto set = [&](const wchar_t* k, const wchar_t* v) { Sleep(20); WritePrivateProfileStringW(L"Tuning", k, v, ini); };
    std::string got;
    auto sink = [&](const char* k, const char* v) { got += std::string(k) + "=" + v + " "; };
    WritePrivateProfileStringW(L"GpuOpt", L"FrameOverlap", L"2", ini);
    folive::Watcher w;
    w.Begin(ini);
    w.Poll(sink);
    CHECK(got.empty());
    set(L"FO", L"1");
    w.Poll(sink), w.Poll(sink);
    CHECK(got == "FO=1 ");
    got.clear(), set(L"FO", L"-1");  // FrameOverlap = 2 started with the switch off
    w.Poll(sink);
    CHECK(got == "FO=0 ");
    got.clear(), set(L"FO_Pct", L"40");  // a row: catsec's
    w.Poll(sink);
    CHECK(got.empty());
    set(L"FO_Test", L"100"), set(L"FO_PPWait", L"1"), set(L"FO_ReplayDelayUs", L"300");
    w.Poll(sink);
    CHECK(got == "FO_PPWait=1 FO_ReplayDelayUs=300 FO_Test=100 ");
    DeleteFileW(ini);
    got.clear(), w.Poll(sink);  // the file is gone: nothing changes
    CHECK(got.empty());
}

int wmain(int argc, wchar_t** argv) {
    const std::wstring shipped = std::wstring(argc > 1 ? argv[1] : L".") + L"\\Nioh3FramePacing.ini";
    CHECK(GetFileAttributesW(shipped.c_str()) != INVALID_FILE_ATTRIBUTES);
    Switches();
    Catalog(shipped);
    FoLive(shipped);
    printf(bad ? "fp_rows_test: FAILED\n" : "fp_rows_test: PASS\n");
    return bad ? 1 : 0;
}
