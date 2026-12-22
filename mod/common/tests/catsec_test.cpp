// catsec_test.cpp - catalog rows as a page section (common/catsec.h) as a provider: 300 rows, the v3 callbacks, saving when the menu
// closes, and a menu built before v3. Not a game test. Run: py -I mod/common/tests/run_catsec_test.py
#include <cstdio>
#include <cstring>
#include <string>
#include "../catsec.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

namespace {
using setting_ui::Apply;
using setting_ui::Def;
using setting_ui::Kind;
constexpr int kN = 300;
char g_key[kN][16];
char g_long[701];
Def g_defs[kN];
catsec::Section g_sec, g_late;
N3CATSEC_PROVIDER_T(Big, g_sec, "BigMod", "EngineFix.Cpu", "Big mod")
N3CATSEC_PROVIDER(Late, g_late, "LateMod", "EngineFix.Game")

void Defs() {
    std::memset(g_long, 'h', 700);
    for (int i = 0; i < kN; ++i) {
        std::snprintf(g_key[i], sizeof g_key[i], "K%d", i);
        g_defs[i] = {"Big", g_key[i], "Row", "0", Kind::Choice, 0, 0, 0, "0|1", Apply::NextLaunch, "", -1, 0, false, "help"};
    }
    g_defs[1] = {"Big", g_key[1], "Number", "1.0", Kind::Number, 0.5, 6, 0.05, "", Apply::MenuLive, "", -1, 0, false, g_long};
    g_defs[2] = {"Big", g_key[2], "List", "TopLeft", Kind::Choice, 0, 0, 0, "TopLeft|TopRight|Bottom", Apply::MenuLive, "", -1, 0, false, "h"};
    g_defs[3] = {"Big", g_key[3], "Path", "a\\b", Kind::Manual, 0, 0, 0, "", Apply::NextLaunch, "", -1, 0, false, "h"};
}
std::string Ini(const wchar_t* file, const wchar_t* key) {
    wchar_t b[64];
    GetPrivateProfileStringW(L"Big", key, L"-", b, 64, file);
    std::string s;
    for (const wchar_t* p = b; *p; ++p) s += (char)*p;
    return s;
}
uint32_t WaitSaved(const N3SectionProvider& p, uint32_t* err = nullptr) {
    N3SectionStatus s{};
    for (int i = 0; i < 500; ++i) {
        if (p.status(&s, sizeof s) == N3SEC_OK && s.save != N3SEC_SAVE_RUNNING) break;
        Sleep(10);
    }
    if (err) *err = s.save_error;
    return s.save;
}
}  // namespace

int main() {
    Defs();
    wchar_t dir[MAX_PATH], ini[MAX_PATH], ini2[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    GetTempFileNameW(dir, L"cat", 0, ini);
    GetTempFileNameW(dir, L"cat", 0, ini2);
    g_sec.Init(g_defs, kN, ini);
    const N3SectionProvider& p = Big_section;

    // all 300 rows, each with its anchor and its value as data
    uint32_t n = 0;
    CHECK(p.count(&n) == N3SEC_OK && n == (uint32_t)kN && (p.caps & N3SEC_CAP_LARGE) && !strcmp(p.title, "Big mod") && !Late_section.title);
    N3SectionRowV3 r;
    CHECK(p.row(299, &r.v2, sizeof r) == N3SEC_OK && r.v2.key == 300 && !strcmp(r.v2.anchor, "Big.K299") && r.kind == N3SEC_KIND_SWITCH && !strcmp(r.raw, "0"));
    CHECK(p.row(300, &r.v2, sizeof r) == N3SEC_NO_ROW);
    CHECK(p.row(1, &r.v2, sizeof r) == N3SEC_OK && r.kind == N3SEC_KIND_NUMBER && r.lo == 0.5 && r.hi == 6 && r.step == 0.05);
    CHECK(p.row(2, &r.v2, sizeof r) == N3SEC_OK && r.kind == N3SEC_KIND_CHOICE && r.choice_n == 3 && r.choice == 0);
    CHECK(p.row(3, &r.v2, sizeof r) == N3SEC_OK && r.kind == N3SEC_KIND_MANUAL && !(r.v2.flags & N3SEC_ROW_RESET));

    // the whole help text, the list entries
    static N3SectionHelp h;
    CHECK(p.help(2, &h, sizeof h) == N3SEC_OK && std::strlen(h.what) == 700 + std::strlen("[Big] K1: ") && !strcmp(h.effect, "Applies live when active."));
    CHECK(p.help(0, &h, sizeof h) == N3SEC_NO_ROW && p.help(301, &h, sizeof h) == N3SEC_NO_ROW && p.help(1, &h, 8) == N3SEC_BAD_ARG);
    char raw[32], shown[32], note[160];
    CHECK(p.choice(3, 1, raw, sizeof raw, shown, sizeof shown) == N3SEC_OK && !strcmp(raw, "TopRight") && !strcmp(shown, "TopRight"));
    CHECK(p.choice(3, 3, raw, sizeof raw, shown, sizeof shown) == N3SEC_BAD_ARG && p.choice(1, 0, raw, sizeof raw, shown, sizeof shown) == N3SEC_BAD_ARG);

    // set: only values the row can have; a number stays in range; the revision moves only with a value
    uint64_t r0 = 0, r1 = 0;
    CHECK(p.revision(&r0) == N3SEC_OK);
    CHECK(p.set(3, "Middle", note, sizeof note) == N3SEC_BAD_ARG && p.set(4, "c", note, sizeof note) == N3SEC_BAD_ARG &&
          p.set(2, "abc", note, sizeof note) == N3SEC_BAD_ARG && p.set(999, "1", note, sizeof note) == N3SEC_NO_ROW);
    CHECK(p.set(3, "TopLeft", note, sizeof note) == N3SEC_OK);  // the value it has
    CHECK(p.revision(&r1) == N3SEC_OK && r1 == r0);
    CHECK(p.set(3, "Bottom", note, sizeof note) == N3SEC_OK && Ini(ini, L"K2") == "Bottom" && p.revision(&r1) == N3SEC_OK && r1 != r0);
    CHECK(p.set(2, "0.85", note, sizeof note) == N3SEC_OK && Ini(ini, L"K1") == "0.85");
    CHECK(p.set(2, "99", note, sizeof note) == N3SEC_OK && Ini(ini, L"K1") == "6");
    CHECK(p.change(1, 0, note, sizeof note) == N3SEC_OK && Ini(ini, L"K0") == "1");  // the default: every press is saved at once
    CHECK(p.row(0, &r.v2, sizeof r) == N3SEC_OK && !strcmp(r.v2.value, "ON  * restart to apply") &&
          (r.v2.flags & N3SEC_ROW_CHANGED) && (r.v2.flags & N3SEC_ROW_RESTART));
    CHECK(p.row(2, &r.v2, sizeof r) == N3SEC_OK && (r.v2.flags & N3SEC_ROW_CHANGED) && !(r.v2.flags & N3SEC_ROW_RESTART) && r.choice == 2);
    CHECK(p.commit() == N3SEC_OK && WaitSaved(p) == N3SEC_SAVE_IDLE);  // nothing is late

    // a menu built before v3: 752-byte rows, 48 of them; nothing past its row is written and the anchor is there
    struct { N3SectionRow row; unsigned char guard[256]; } old;
    std::memset(&old, 0xCC, sizeof old);
    CHECK(p.hdr.size >= offsetof(N3SectionProvider, revision) && p.row(47, &old.row, (uint32_t)sizeof(N3SectionRow)) == N3SEC_OK);
    bool clean = true;
    for (unsigned char g : old.guard) clean &= g == 0xCC;
    CHECK(clean && !strcmp(old.row.anchor, "Big.K47") && !strcmp(old.row.value, "OFF"));
    std::memset(&old, 0xCC, sizeof old);
    CHECK(p.row(0, &old.row, N3SECTIONS_ROW_V1_SIZE) == N3SEC_OK && (unsigned char)old.row.anchor[0] == 0xCC);  // v1: no anchor

    // saving when the menu closes
    g_late.SaveOnClose(true);
    g_late.Init(g_defs, kN, ini2);
    const N3SectionProvider& l = Late_section;
    CHECK(l.change(1, 1, note, sizeof note) == N3SEC_OK && l.set(2, "2.5", note, sizeof note) == N3SEC_OK);
    CHECK(Ini(ini2, L"K0") == "-" && Ini(ini2, L"K1") == "-" && WaitSaved(l) == N3SEC_SAVE_UNSAVED);
    CHECK(g_late.Value("Big", "K1") == "2.5");  // it counts at once, only the file waits
    WritePrivateProfileStringW(L"Big", L"K2", L"Bottom", ini2);  // Mod Forge meanwhile: another row, and one pressed here
    WritePrivateProfileStringW(L"Big", L"K1", L"3", ini2);
    Sleep(600);
    g_late.Poll();
    CHECK(g_late.Value("Big", "K2") == "Bottom" && g_late.Value("Big", "K1") == "2.5");
    CHECK(l.commit() == N3SEC_OK && WaitSaved(l) == N3SEC_SAVE_OK);
    CHECK(Ini(ini2, L"K0") == "1" && Ini(ini2, L"K1") == "2.5" && Ini(ini2, L"K2") == "Bottom" && Ini(ini2, L"K5") == "-");  // only the pressed rows
    WritePrivateProfileStringW(L"Big", L"K0", L"0", ini2);
    CHECK(l.commit() == N3SEC_OK && WaitSaved(l) == N3SEC_SAVE_OK && Ini(ini2, L"K0") == "0");  // saved once: a later edit of the file stays
    CHECK(l.change(6, 1, note, sizeof note) == N3SEC_OK);
    SetFileAttributesW(ini2, FILE_ATTRIBUTE_READONLY);
    uint32_t err = 0;
    CHECK(l.commit() == N3SEC_OK && WaitSaved(l, &err) == N3SEC_SAVE_FAILED && err != 0 && g_late.Value("Big", "K5") == "1");
    SetFileAttributesW(ini2, FILE_ATTRIBUTE_NORMAL);
    CHECK(l.commit() == N3SEC_OK && WaitSaved(l) == N3SEC_SAVE_OK && Ini(ini2, L"K5") == "1");  // kept, saved the next time

    DeleteFileW(ini);
    DeleteFileW(ini2);
    std::printf(g_fail ? "catsec_test: %d FAILED\n" : "catsec_test: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
