// ef_rows_preset_test.cpp - what the game starts with after a player leaves a preset that stands in the ini. The rows' real section and
// the real perf/extraperf.cpp; every game is a process of its own, and the ini it leaves is read as the next start reads it. No game.
// Run: py -I tests/run_ef_rows_preset_test.py
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <process.h>
#include <atomic>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include "../../perf/fwarp.h"
#include "../../perf/vrs_config.h"
#include "../src/ef_fgstate.h"
#include "../src/ef_rows.h"
#define PERF_STUB_REAL_EXTRAPERF
#include "max_latency_fake.h"
#include "perf_stub.h"

static volatile LONG g_taken = 0;  // the FrameWarp of the last file Mod Forge wrote and the rows took over
namespace fgstate { Status Read(const uint8_t*) { return {}; } }
namespace fwarp {
int Mode() { return 0; }
void SetMode(int v) { InterlockedExchange(&g_taken, v); }
bool IsFgActive() { return false; }
bool Failed() { return false; }
}
static std::wstring g_ini;
static volatile LONG g_rounds = 0;  // saves of the rows' own keys that were started
static void CountLog(const char* fmt, ...) { if (strstr(fmt, "save: writing")) InterlockedIncrement(&g_rounds); }
static std::string Slurp(const std::wstring& f) { std::ifstream s(f.c_str(), std::ios::binary); std::stringstream o; o << s.rdbuf(); return o.str(); }
static void Spit(const std::wstring& f, const std::string& t) { std::ofstream(f.c_str(), std::ios::binary) << t; }

static void Levers() {  // what dllmain does at the start; every hook found
    static float sim, draw;
    extraperf::StartInfo si;
    si.iniPath = g_ini.c_str();
    extraperf::Configure(si);
    extraperf::SetRcoInstalled();
    extraperf::SetGiInstalled(1);
    extraperf::SetLodInstalled(1);
    extraperf::SetFxInstalled(&sim, &draw);
    extraperf::SetRdDraw(1);
    gpuopt::g_vrsSupportStub = 1;
    gpuopt::g_stateStub = gpuopt::State::Standby;
}
static std::string Next() {  // everything a preset decides, as a start with this ini has it
    Levers();
    std::string o;
    for (int i = 0; i < extraperf::kNumOpts; ++i)
        if (extraperf::Key(i)[0]) o += std::string(extraperf::Key(i)) + "=" + std::to_string(extraperf::Level(i)) + " ";
    o += "XRES=" + std::to_string(extraperf::PendingRes()) + " Renew=" + std::to_string(extraperf::SkipRenewFilterLevel()) + " Distance=" + std::to_string(extraperf::RdPct());
    const vrscfg::Ini v = vrscfg::Read(g_ini.c_str());  // vrs_ceiling.cpp Start
    const bool preset = vrscfg::PresetTurnsOn(v);
    const int mode = preset ? vrscfg::kPresetMode : vrscfg::Mode(v.mode);
    return o + " VRS=" + std::to_string(mode) + "/" + std::to_string(mode == 1 || mode == 2 ? preset ? vrscfg::kPresetWide : v.wide : 0);
}
static uint32_t Key(const char* id) {  // a row of ours, or "<Section>.<Key>" = the "All config" pages' row
    const auto* t = efrows::Table();
    const std::string anchor = strchr(id, '.') ? id : std::string("item.") + id;
    uint32_t n = 0;
    while (t->count(&n) == N3SEC_BUSY) Sleep(0);
    for (uint32_t i = 0; i < n; ++i) {
        N3SectionRowV3 r{};
        while (t->row(i, &r.v2, sizeof r) == N3SEC_BUSY) Sleep(0);
        if (anchor == r.v2.anchor) return r.v2.key;
    }
    printf("no row %s\n", id);
    exit(1);
}
static void Press(const char* id, int dir) { while (efrows::Table()->change(Key(id), dir, nullptr, 0) == N3SEC_BUSY) Sleep(0); }
static void Type(const char* id, const char* v) {
    int e = N3SEC_BUSY;
    while (e == N3SEC_BUSY) e = efrows::Table()->set(Key(id), v, nullptr, 0);
    if (e != N3SEC_OK) { printf("%s does not take %s\n", id, v); exit(1); }
}
static void Pick(int preset) { for (int i = 0; i < 20 && extraperf::MatchPreset() != preset; ++i) Press("XPRE", 1); }
static void Save() {
    N3SectionStatus s{};
    int asked = 0;
    while (efrows::Table()->commit() == N3SEC_BUSY) {
        if (++asked > 3000) { puts("the save never ends"); exit(1); }
        Sleep(1);
    }
    do { Sleep(1); efrows::Table()->status(&s, sizeof s); } while (s.save == N3SEC_SAVE_RUNNING || s.save == N3SEC_SAVE_UNSAVED);
    if (s.save == N3SEC_SAVE_FAILED && !(GetFileAttributesW(g_ini.c_str()) & FILE_ATTRIBUTE_READONLY)) { puts("save failed"); exit(1); }
}
static std::string With(std::string text, const std::string& key, int v) {
    const size_t a = text.find("\n" + key + "=") + key.size() + 2;
    return text.replace(a, text.find('\r', a) - a, std::to_string(v));
}
// One game: level | shading (A: on / off) | shading+ | shading- | far | near (render distance) | other (a row of another kind) | pick <preset> | forge <preset>
// | config far / level / preset / both / filter / locked / both locked (locked = the ini cannot be written: the save fails once and ends): typed on the "All config" pages (both = and World shading on its own page)
static int Game(const std::string& act, int preset) {
    Levers();
    efrows::RowHost h;
    h.iniPath = g_ini.c_str();
    h.knownBuild = true;
    h.log = CountLog;
    efrows::Start(h);
    if (act == "forge") {  // Mod Forge picks a preset while the game runs, then the player changes a level
        Spit(g_ini, With(With(Slurp(g_ini), "Preset", preset), "FrameWarp", 1));
        for (int i = 1; i < 40 && !g_taken; ++i) {  // again: the first may be older than the watch thread's first look
            Spit(g_ini.substr(0, g_ini.rfind(L'\\')) + L"\\.shrine-reload", std::string((size_t)i, 'x'));
            Sleep(600);
        }
        if (!g_taken) return 1;
    }
    if (act == "pick") Pick(preset);
    else if (act == "other") Press("Barriers", 0);
    else if (act.rfind("shading", 0) == 0) Press("VRS", act.back() == '+' ? 1 : act.back() == '-' ? -1 : 0);
    else if (act == "config far" || act == "config locked" || act.rfind("config both", 0) == 0) Type("ExtraPerf.RenderDistance", "0.90");
    else if (act == "config filter") Type("ExtraPerf.SkipRenewFilter", "0");
    else if (act == "config level") Type("ExtraPerf.XSHD", "1");
    else if (act == "config preset") {  // the preset the player types there stays, also with a level typed along
        Type("ExtraPerf.XSHD", "1");
        Type("ExtraPerf.Preset", std::to_string(preset).c_str());
    } else if (act == "far" || act == "near") Press("RenderDistance", act == "far" ? 1 : -1);
    else Press("XSHD", extraperf::Level(extraperf::kShadowDist) ? -1 : 1);
    if (act.rfind("config both", 0) == 0) Press("VRS", 0);
    const bool locked = act.find("locked") != std::string::npos;
    if (locked) SetFileAttributesW(g_ini.c_str(), FILE_ATTRIBUTE_READONLY);
    Save();
    SetFileAttributesW(g_ini.c_str(), FILE_ATTRIBUTE_NORMAL);
    if (!locked) return 0;
    N3SectionStatus s{};
    while (efrows::Table()->status(&s, sizeof s) == N3SEC_BUSY) Sleep(0);
    if (s.save != N3SEC_SAVE_FAILED || !s.save_error || g_rounds > 1) {
        printf("a locked ini: save state %u, error %u, %ld rounds\n", s.save, s.save_error, g_rounds);
        return 1;
    }
    if (act == "config both locked") Save();  // the menu closes again and the file can be written: nothing was lost
    return 0;
}
static std::string OtherShadow(std::string p) {  // the picture after one press on Shadow distance
    char& c = p[p.find("XSHD=") + 5];
    c = c == '0' ? '1' : (char)(c - 1);
    return p;
}
static std::string OtherShading(std::string p, const char* act) {  // ... on World shading: off is 0/0, the presets' own is strength 4
    const size_t at = p.find("VRS=") + 4;
    vrsmenu::Values v = p.substr(at) == "0/0" ? vrsmenu::Values{} : vrsmenu::StrengthValues(4);
    if (!strcmp(act, "shading")) v = v.mode ? vrsmenu::Values{} : vrsmenu::StrengthValues(vrsmenu::kDefaultStrength);  // nothing on before
    else vrsmenu::Step(v, vrsmenu::kRowStrength, strchr(act, '+') ? 1 : -1);
    return p.substr(0, at) + std::to_string(v.mode) + "/" + std::to_string(v.mode == 1 || v.mode == 2 ? v.wide : 0);
}
static std::string OtherDistance(const std::string& p, int by) {
    const size_t at = p.find("Distance=") + 9;
    return p.substr(0, at) + std::to_string(std::min(100, atoi(p.c_str() + at) + by)) + p.substr(p.find(' ', at));
}

int wmain(int argc, wchar_t** argv) {
    if (argc == 4) {
        g_ini = argv[1];
        const std::wstring a = argv[2];
        std::string act;
        for (wchar_t c : a) act += (char)c;
        return Game(act, _wtoi(argv[3]));
    }
    if (argc < 2) return 2;  // <scratch folder>
    const std::string shipped = "[ExtraPerf]\r\nEnabled=1\r\nPreset=0\r\nXCLD=0\r\nXFOG=0\r\nXGI=0\r\nXSHD=0\r\nXSHF=0\r\nXLOD=0\r\nXTER=0\r\nXPRT=0\r\nXAO=0\r\nXFOGS=0\r\nXSSR=0\r\n"
        "XSHARP=0\r\nXRES=0\r\nRenderDistance=1.00\r\nParticleAmount=100\r\nSkipRenewFilter=0\r\n[Latency]\r\nFrameWarp=0\r\n"
        "[Perf]\r\nVrsCeiling=0\r\nVrsLayouts=7\r\nVrsRate=0\r\nVrsSkipSkinned=1\r\nVrsKeepCharacters=1\r\nVrsWideExclude=0\r\n";
    const std::string levels = With(With(With(With(shipped, "XGI", 1), "XFOGS", 2), "XRES", 1), "XSHF", 1);  // the player's own from before: the preset hides them
    struct Case {
        std::string name, ini, act;
        int preset;
        std::string want;
        std::wstring file;
        bool ran = false;
    };
    std::vector<Case> cases;
    auto start = [&](const std::string& ini) {
        g_ini = std::wstring(argv[1]) + L"\\start.ini";
        Spit(g_ini, ini);
        return Next();
    };
    for (const std::string& own : {shipped, levels})
        for (int p = 0; p < extraperf::kNumPresets; ++p) {
            const std::string name = std::string("preset ") + std::to_string(p) + (own == levels ? " over own levels" : ""), ini = With(own, "Preset", p), as = start(ini);
            cases.push_back({name + ", one level changed", ini, "level", 0, OtherShadow(as)});
            cases.push_back({name + ", another row changed", ini, "other", 0, as});
            for (const char* a : {"shading", "shading+", "shading-"}) cases.push_back({name + ", World shading changed by hand (" + a + ")", ini, a, 0, OtherShading(as, a)});
            cases.push_back({name + ", render distance raised by hand", ini, "far", 0, OtherDistance(as, 5)});
            cases.push_back({name + ", render distance lowered by hand", ini, "near", 0, OtherDistance(as, -5)});
            const size_t d = as.find("Distance=") + 9, sh = as.find("XSHD=") + 5;
            const std::string at90 = as.substr(0, d) + "90" + as.substr(as.find(' ', d));
            cases.push_back({name + ", render distance typed on All config", ini, "config far", 0, at90});
            cases.push_back({name + ", render distance typed on All config and World shading pressed", ini, "config both", 0, OtherShading(at90, "shading")});
            cases.push_back({name + ", the same with the ini read-only at the first close", ini, "config both locked", 0, OtherShading(at90, "shading")});
            cases.push_back({name + ", a level typed on All config", ini, "config level", 0, as.substr(0, sh) + "1" + as.substr(sh + 1)});
            cases.push_back({name + ", render distance typed on All config, the ini is read-only", ini, "config locked", 0, as});
            const std::string skips = With(ini, "SkipRenewFilter", 1);
            std::string kept = start(skips);
            kept[kept.find("Renew=") + 6] = '0';
            cases.push_back({name + ", the skipped post filter turned off on All config", skips, "config filter", 0, kept});
            const int typed = p == 8 ? 6 : 8;
            cases.push_back({name + ", then another preset typed on All config", ini, "config preset", typed, start(With(With(own, "Preset", typed), "XSHD", 1))});
            if (p == 2 || p == 4 || p == 6 || p == 8) cases.push_back({name + " from Mod Forge while the game runs, one level changed", own, "forge", p, OtherShadow(as)});
            for (int q : {0, (p + 1) % extraperf::kNumPresets, (int)extraperf::kPresetHandheldBalanced})
                if (q != p) cases.push_back({name + ", then preset " + std::to_string(q) + " picked in the menu", ini, "pick", q, start(With(shipped, "Preset", q))});
        }
    std::vector<std::thread> pool;
    std::atomic<size_t> next{0};
    for (int w = 0; w < 6; ++w)
        pool.emplace_back([&] {
            for (size_t i; (i = next++) < cases.size();) {
                Case& c = cases[i];
                const std::wstring dir = std::wstring(argv[1]) + L"\\" + std::to_wstring(i), act(c.act.begin(), c.act.end());
                CreateDirectoryW(dir.c_str(), nullptr);
                c.file = dir + L"\\preset.ini";
                Spit(c.file, c.ini);
                c.ran = _wspawnl(_P_WAIT, argv[0], L"game", (L"\"" + c.file + L"\"").c_str(), (L"\"" + act + L"\"").c_str(), std::to_wstring(c.preset).c_str(), nullptr) == 0;
            }
        });
    for (auto& w : pool) w.join();
    int bad = 0;
    for (const Case& c : cases) {
        g_ini = c.file;
        const std::string got = c.ran ? Next() : "the game ended early";
        if (got == c.want) continue;
        ++bad;
        printf("FAIL %s\n  want %s\n  got  %s\n", c.name.c_str(), c.want.c_str(), got.c_str());
    }
    if (bad) printf("FAILED %d of %d\n", bad, (int)cases.size());
    else puts("ef_rows_preset: ALL PASSED");
    return bad != 0;
}
