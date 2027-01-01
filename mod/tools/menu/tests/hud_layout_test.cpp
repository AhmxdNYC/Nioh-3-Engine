// hud_layout_test.cpp - the HUD layout (hud_layout.h) as the menu shows it: parts of made-up mods with a file or with functions, copy, paste, look, use, undo, a part whose mod is
// missing, codes that must stay readable for ever, broken ones. The clipboard, the menu's settings and the overlay are stand-ins. Built and run by ../build.bat.
#include <windows.h>
#pragma comment(lib, "user32.lib")
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>
#include "../../../common/tests/codes_fake.h"
namespace osd {
struct OverlaySettings { int fpsCounter = 1, pos = 0, offX = 0, offY = 0; bool offUser = false; float scale = 1.f; } g_o;
OverlaySettings& Overlay() { return g_o; }
int OffsetX() { return g_o.offUser ? g_o.offX : 0; }
int OffsetY() { return g_o.offUser ? g_o.offY : 0; }
}  // namespace osd
namespace padviz { int g_on, g_size100 = 100, g_posX, g_posY, g_opacity100 = 80; }
namespace inputhist { constexpr int kMinRows = 4, kMaxRows = 32; int g_on, g_side, g_rows = 20; }
namespace menu {
using LogFn = void (*)(const char*, ...);
LogFn g_log = nullptr;
std::wstring g_menuIni;
bool g_dirty = false;
struct Def { const char* key; };
const Def kConfigSettings[] = {{"X"}, {"ControllerDisplay"}, {"ControllerDisplaySize"}, {"ControllerDisplayX"}, {"ControllerDisplayY"}, {"ControllerDisplayOpacity"}, {"InputDisplay"}, {"InputDisplaySide"}, {"InputDisplayRows"}};
constexpr int kConfigN = 9;
struct Value { std::string text; bool exists; };
struct { Value values[kConfigN]; int editSeq[kConfigN] = {}; } g_configValues;
bool ApplyConfigValue(int i) {
    const std::string& v = g_configValues.values[i].text; const double d = atof(v.c_str());
    if (i == 1) padviz::g_on = (int)d; if (i == 2) padviz::g_size100 = (int)std::lround(d * 100); if (i == 3) padviz::g_posX = (int)d; if (i == 4) padviz::g_posY = (int)d; if (i == 5) padviz::g_opacity100 = (int)std::lround(d * 100);
    if (i == 6) inputhist::g_on = (int)d; if (i == 7) inputhist::g_side = v == "Right"; if (i == 8) inputhist::g_rows = (int)d;
    return true;
}
const std::vector<std::string>& HudPartNames() { static const std::vector<std::string> v = {"Style Meter", "B", "C", "D", "E", "F", "Input display"}; return v; }  // HudParts= of the manifest
}  // namespace menu
static HWND NoWindow() { return nullptr; }  // the screen is 1920 x 1080 here, whatever is open on this PC
#define GetForegroundWindow NoWindow
#include "../hud_layout.h"
#undef GetForegroundWindow
using namespace hudlay;
static int g_fail, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
static uint32_t g_seed = 3;
static uint32_t Rnd(uint32_t n) { g_seed ^= g_seed << 13; g_seed ^= g_seed >> 17; g_seed ^= g_seed << 5; return g_seed % n; }
static uint64_t g_ses; static N3PageSnapshotV4 g_s;
static int g_out; static int Pub(const char* name, uint32_t, const void* t, uint32_t n, const char* owner) { g_out += t && n && !strcmp(owner, "Menu") && (!strcmp(name, N3_HUDPARTS_SVC) || !strcmp(name, "page.HudLayout")); return 1; }
static N3PageSnapshot& Look() { N3PageSnapshot& s = *(N3PageSnapshot*)&g_s; memset(&g_s, 0, sizeof g_s); s.size = sizeof g_s; s.version = N3PAGES_SNAPSHOT_VERSION_TALL; CHECK(HudLayPage_copy(g_ses, &s, sizeof g_s) == N3PG_OK); CHECK(strlen(s.footer) < 239); return s; }
static bool Has(const char* t) {
    static N3PageLine l[200]; uint32_t n = 0; const N3PageSnapshot& s = Look(); HudLayPage_lines(g_ses, s.generation, 0, 200, l, sizeof l[0], &n);
    for (uint32_t i = 0; i < n && i < 200; ++i) if (strstr(l[i].row.text, t)) return true;
    return false;
}
static void Do(uint32_t a) { const uint64_t g = Look().generation; CHECK(Post(g_ses, g, a) == N3PG_OK); }
static bool Press(int id) { for (int i = 0; i < 20; ++i) { Look(); if (g_kit.sel[g_kit.depth - 1] == id) { Do(N3PG_ACCEPT); return true; } Do(N3PG_DOWN); } return false; }
static int32_t g_v[2] = {1, 500}; static int g_sets;
static const N3HudField kFile[] = {{"Show it", "On", N3HUD_ONOFF, 0, 1, 1, 0}, {"Left-right", "X", N3HUD_PLACE, 0, 950, 830, 0}, {"Size", "Size", N3HUD_PERCENT, 50, 300, 100, 0}, {"Up-down", "Y", N3HUD_AUTO, -1, 90, -1, 0}};
static const N3HudField kFn[] = {{"HUD in a fight", 0, N3HUD_ONOFF, 0, 1, 1, 0}, {"Left-right", 0, N3HUD_PLACE, 0, 1000, 990, 0}};
static std::string g_iniA;
static int IniGet(const char* k) { return (int)GetPrivateProfileIntA("DpsMeter", k, -7, g_iniA.c_str()); }
static int32_t FnGet(int32_t i) { return g_v[i]; }
static int32_t FnSet(const int32_t* v, int32_t n) { ++g_sets; memcpy(g_v, v, sizeof(int32_t) * (size_t)n); return 1; }
static std::string Clip() { std::string s; for (const wchar_t* w = fakeclip::Code(); *w; ++w) s += (char)*w; return s; }
#define GOLDEN "N3HU1-0c3hp1C5X1c4WG994M8Io9zLEHzBQtM4o4k0Vwz6"

int main() {
    char dir[MAX_PATH], tmp[MAX_PATH]; GetTempPathA(MAX_PATH, dir); GetTempFileNameA(dir, "hud", 0, tmp); g_iniA = tmp;
    menu::g_menuIni = std::wstring(g_iniA.begin(), g_iniA.end()) + L".ini"; DeleteFileW(BeforePath().c_str());
    Nioh3CoreApi core{}; core.svc_publish = Pub; Publish(&core); CHECK(g_out == 2 && g_parts == 3 && g_kind > 0);
    CHECK(N3HudPartAdd(&kApi, N3HUD_P_DPS, "DPS Meter", g_iniA.c_str(), "DpsMeter", kFile, 4) == 1);
    { N3HudPart p{}; p.size = sizeof p; p.number = N3HUD_P_RUSH; p.name = "Boss Rush HUD"; p.field = kFn; p.fields = 2; p.get = FnGet; p.set = FnSet; CHECK(kApi.add(&p) == 1 && kApi.add(&p) == 1 && g_parts == 5);
      p.number = 0; CHECK(!kApi.add(&p)); p.number = 20; p.fields = 13; CHECK(!kApi.add(&p)); p.fields = 2; p.get = nullptr; CHECK(!kApi.add(&p) && !kApi.add(nullptr) && g_parts == 5); }
    CHECK(HudLayPage_attach(1, &g_ses) == N3PG_OK); Do(N3PG_OPEN);
    CHECK(Has("HUD layout") && Has("DPS Meter: on, usual place and size") && Has("Boss Rush HUD: on, left-right 50.0 %") && Has("FPS counter: on, usual place and size") && !Has("Undo"));

    { char b[48]; CHECK(!strcmp(Text(kFile[1], -5, b, sizeof b), "-0.5 %") && !strcmp(Text(kFile[1], -125, b, sizeof b), "-12.5 %") && !strcmp(Text(kFile[1], 5, b, sizeof b), "0.5 %")); }
    // a friend's screen, as a code
    WritePrivateProfileStringA("DpsMeter", "X", "120", g_iniA.c_str()); WritePrivateProfileStringA("DpsMeter", "Y", "40", g_iniA.c_str()); WritePrivateProfileStringA("DpsMeter", "Size", "150", g_iniA.c_str());
    g_v[0] = 0; g_v[1] = 20; padviz::g_on = 1; padviz::g_size100 = 150; padviz::g_opacity100 = 60; inputhist::g_side = 1; osd::g_o.pos = 3; osd::g_o.offUser = true; osd::g_o.offX = 192; osd::g_o.offY = 108; osd::g_o.scale = 1.5f;
    CHECK(Press(kRwCopy)); const std::string code = Clip(); CHECK(code.rfind("N3HU1-", 0) == 0 && code.size() < 120 && Has("Copied. Paste it to a friend.")); printf("5 parts: %d characters %s\n", (int)code.size(), code.c_str());
    CHECK(code == GOLDEN); printf("%ls\n", fakeclip::g_clip);
    CHECK(std::wstring(fakeclip::g_clip) == L"Nioh 3 HUD layout\r\nTo use it, copy this whole message, then in the game's mod menu open HUD layout and choose Paste.\r\n\r\n" + std::wstring(code.begin(), code.end()));
    // mine: nothing changes before "Use", then all of it, then all of it back
    const auto mine = [] { DeleteFileA(g_iniA.c_str()); WritePrivateProfileStringA("DpsMeter", "X", "700", g_iniA.c_str()); WritePrivateProfileStringA("DpsMeter", "Other", "5", g_iniA.c_str()); g_v[0] = 1; g_v[1] = 990;
        padviz::g_on = 0; padviz::g_size100 = 100; padviz::g_opacity100 = 80; inputhist::g_side = 0; osd::g_o = {}; g_sets = 0; menu::g_dirty = false; };
    mine(); CHECK(Press(kRwPaste)); CHECK(Has("Pasted HUD layout") && Has("Left-right: 70.0 % -> 12.0 %") && Has("Up-down: automatic -> 40 %") && Has("HUD in a fight: on -> off") && Has("Corner: Top left -> Bottom right") && !Has("Skipped"));
    CHECK(IniGet("X") == 700 && !g_sets && !menu::g_dirty); CHECK(Press(kRwCancel)); CHECK(IniGet("X") == 700 && Has("Copy code") && !Has("Undo"));
    CHECK(Press(kRwPaste) && Press(kRwUse)); CHECK(IniGet("X") == 120 && IniGet("Y") == 40 && IniGet("Size") == 150 && IniGet("On") == -7 && IniGet("Other") == 5 && !g_v[0] && g_v[1] == 20 && g_sets == 1);
    CHECK(padviz::g_on == 1 && padviz::g_size100 == 150 && padviz::g_opacity100 == 60 && inputhist::g_side == 1 && osd::g_o.pos == 3 && osd::g_o.offX == 192 && osd::g_o.offY == 108 && std::lround(osd::g_o.scale * 100) == 150 && menu::g_dirty);
    CHECK(Has("Undo: the layout") && Press(kRwPaste) && Has("your screen looks like this already") && Press(kRwCancel));
    Do(N3PG_CLOSE); Do(N3PG_OPEN); CHECK(Press(kRwUndo)); CHECK(IniGet("X") == 700 && IniGet("Y") == -1 && IniGet("Size") == 100 && g_v[0] && g_v[1] == 990 && !padviz::g_on && padviz::g_opacity100 == 80 && !osd::g_o.pos && !osd::OffsetX() && !Has("Undo"));

    // a part without its mod, one nobody here knows, more values than the mod has, a value past the edge
    { Layout l; l.n = 3; l.p[0].number = N3HUD_P_STYLE; l.p[0].n = 1; l.p[0].usual[0] = true; l.p[1].number = 60; l.p[1].n = 2; l.p[1].v[1] = 65535; l.p[2].number = N3HUD_P_RUSH; l.p[2].n = 4; l.p[2].usual[0] = true; l.p[2].v[1] = 40000; l.p[2].usual[2] = l.p[2].usual[3] = true;
      char t[N3CODE_TEXT]; CHECK(codesvc::kCodes.write(g_kind, LayoutWalk, &l, t, sizeof t)); fakeclip::Put(t); g_v[1] = 300; CHECK(Press(kRwPaste)); CHECK(Has("Skipped: its mod is not here") && Has("Style Meter") && Has("does not know") && Has("30.0 % -> 100.0 %")); CHECK(Press(kRwUse) && g_v[1] == 1000 && Press(kRwUndo) && g_v[1] == 300); }
    fakeclip::Set(L"N3BR1-0e"); CHECK(Press(kRwPaste) && Has("Copy code") && !g_good && g_say[0]);
    // any layout there and back; broken ones never get through with something that is not allowed
    size_t most = 0; Layout r; char t[N3CODE_TEXT], why[200];
    for (int i = 0; i < 20000; ++i) {
        Layout l; l.n = 1 + (int)Rnd(11);
        for (int k = 0; k < l.n; ++k) { Part& p = l.p[k]; p.number = k + 1; p.n = 1 + (int)Rnd(6); for (int f = 0; f < p.n; ++f) { p.usual[f] = Rnd(2) != 0; p.v[f] = p.usual[f] ? 0 : (int32_t)Rnd(2000); } }
        CHECK(codesvc::kCodes.write(g_kind, LayoutWalk, &l, t, sizeof t)); std::string c = t; most = c.size() > most ? c.size() : most;
        const auto read = [&](const std::string& s) { const std::wstring w(s.begin(), s.end()); return codesvc::kCodes.read(g_kind, w.c_str(), LayoutWalk, &r, why, sizeof why) == 1; };
        CHECK(read(c) && !memcmp(&r, &l, sizeof l));
        for (int k = 1 + (int)Rnd(3); k; --k) c[Rnd((uint32_t)c.size())] = (char)(1 + Rnd(126));
        if (read(c)) CHECK(r.n >= 1 && r.n <= kParts && r.p[0].n <= N3HUD_FIELDS);
    }
    printf("longest of 11 parts: %d\n", (int)most);
    DeleteFileA(g_iniA.c_str()); DeleteFileW(BeforePath().c_str());
    printf(g_fail ? "hud_layout_test: %d FAILED\n" : "hud_layout_test: %d checks\n", g_fail ? g_fail : g_checks);
    return g_fail != 0;
}
