// ef_rows_test.cpp - Engine Fix's own rows as a page section (src/ef_rows.cpp, ef_rows_<page>.cpp) against the texts, presses and saved
// keys the menu had before they moved (tests/golden/ef_rows_<page>.txt), plus saving on close and Mod Forge edits. No game.
// Run: py -I tests/run_ef_rows_test.py
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <fstream>
#include <sstream>
#include "../../perf/fwarp.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/gamerva.h"
#include "../src/ef_fgstate.h"
#include "../src/ef_rows.h"
#include "../src/menu_shipped_defaults.h"
#include "ef_rows_scenario.h"
#include "max_latency_fake.h"
#include "perf_stub.h"

static Machine g_m;
static int g_warp = 0, g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

namespace fgstate { Status Read(const uint8_t*) { return {}; } }
namespace fwarp {
int Mode() { return g_warp; }
void SetMode(int m) { g_warp = m < 0 ? 0 : m > 2 ? 2 : m; }
bool IsFgActive() { return g_m.warpFg; }
bool Failed() { return g_m.warpFailed; }
}

static std::wstring g_ini;
static std::string g_log;
static void LogTo(const char* fmt, ...) {
    char b[512];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    g_log += std::string(b) + "\n";
}
static std::string Narrow(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s += (char)c;
    return s;
}
static std::string Ini(const char* sec, const char* key) {
    char b[64];
    const std::string f = Narrow(g_ini);
    GetPrivateProfileStringA(nullptr, nullptr, nullptr, nullptr, 0, f.c_str());
    GetPrivateProfileStringA(sec, key, "(none)", b, sizeof b, f.c_str());
    return b;
}

struct Provider {
    const N3SectionProvider* t = efrows::Table();
    Machine& M() { return g_m; }
    N3SectionRowV3 Get(const std::string& anchor) {
        N3SectionRowV3 r{};
        uint32_t n = 0;
        // the watch thread has the lock while it takes the file over: ask again, as the menu does
        const auto ask = [](auto call) { int got = call(); for (int k = 0; k < 2000 && got == N3SEC_BUSY; ++k) { Sleep(1); got = call(); } return got; };
        ask([&] { return t->count(&n); });
        for (uint32_t i = 0; i < n; ++i)
            if (ask([&] { return t->row(i, &r.v2, sizeof r); }) == N3SEC_OK && anchor == r.v2.anchor) return r;
        r = {};
        return r;
    }
    N3SectionRowV3 Item(const char* id) { return Get(std::string("item.") + id); }
    std::string Show(const char* id) {
        const auto r = Item(id);
        if (!r.v2.key) return std::string(id) + ": no row";
        char b[1024];
        snprintf(b, sizeof b, "%s|%s|%s|%06X|%s%s%s|%s", r.v2.label, r.v2.tech, r.v2.value, r.v2.value_color,
                 r.v2.flags & N3SEC_ROW_STEPPER ? "S" : "", r.v2.flags & N3SEC_ROW_RESET ? "R" : "", r.v2.flags & N3SEC_ROW_DIM ? "D" : "", r.raw);
        return b;
    }
    std::string Help(const char* id) {
        N3SectionHelp h{};
        t->help(Item(id).v2.key, &h, sizeof h);
        return std::string(h.what) + "|" + h.effect;
    }
    bool Press(const char* id, int dir) { return t->change(Item(id).v2.key, dir, nullptr, 0) == N3SEC_OK; }
    void Reset(const char* id) { Press(id, N3SEC_DIR_RESET); }
    void Remote(const char* id, int v) { t->set(Item(id).v2.key, std::to_string(v).c_str(), nullptr, 0); }
    uint32_t Save() {
        N3SectionStatus s{};
        while (t->commit() == N3SEC_BUSY) Sleep(1);
        do { Sleep(1); t->status(&s, sizeof s); } while (s.save == N3SEC_SAVE_RUNNING);
        return s.save;
    }
    std::string Saved() {  // every key of the page as a save would write it
        static const char* const kKeys[][2] = {{"Patches", "VRR"}, {"VRR", "HitStopFix"}, {"Latency", "MaxFrameLatency"}, {"Latency", "FrameWarp"}, {"Patches", "WorkerCap"}, {"Patches", "P12"}};
        efrows::Sink all;
        for (int i = 0; i < efrows::GameRows().n; ++i) efrows::GameRows().rows[i].save(efrows::GameRows().rows[i], all);
        std::string out;
        for (const auto& k : kKeys)
            for (size_t i = 0; i < all.size(); i += 3)
                if (all[i] == std::wstring(k[0], k[0] + strlen(k[0])) && all[i + 1] == std::wstring(k[1], k[1] + strlen(k[1])))
                    out += std::string("[") + k[0] + "] " + k[1] + " = " + Narrow(all[i + 2]) + "\n";
        return out;
    }
};

// Another program has the file open and lets nobody else in: for ms, or until Release().
struct Hold {
    HANDLE f, t = nullptr;
    explicit Hold(const wchar_t* path, DWORD ms = 0) : f(CreateFileW(path, GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr)) {
        if (ms) t = CreateThread(nullptr, 0, [](void* p) -> DWORD { Hold* h = static_cast<Hold*>(p); Sleep(h->ms_); CloseHandle(h->f); return 0; }, (ms_ = ms, this), 0, nullptr);
    }
    void Release() {
        if (t) { WaitForSingleObject(t, INFINITE); CloseHandle(t); }
        else CloseHandle(f);
        t = nullptr;
    }
    bool Held() const { return f != INVALID_HANDLE_VALUE; }
    DWORD ms_ = 0;
};
// ---- every other key of the ini (ef_rows_catalog.cpp)
static std::string g_tuned;  // what reached the live setter
static bool Tuning(const char* k, const char* v, char* reply, size_t n) {
    g_tuned += std::string(k) + "=" + v + ";";
    snprintf(reply, n, "%s = %s", k, v);
    return strcmp(k, "KL_Div") != 0;
}
static void Touch(const wchar_t* path, const char* text) { std::ofstream(path, std::ios::binary) << text; }

int main(int argc, char** argv) {
    if (argc < 3) return 2;  // <golden folder> <scratch folder>
    const std::string gold = argv[1], tmp = argv[2];
    g_ini = std::wstring(tmp.begin(), tmp.end()) + L"\\rows.ini";
    Touch(g_ini.c_str(), "[Patches]\r\nVRR=1\r\nWorkerCap=0\r\nP12=0\r\n[Latency]\r\nMaxFrameLatency=-1\r\n[General]\r\nHoldKeyGap=3\r\n");
    efrows::RowHost h;
    h.log = LogTo;
    h.iniPath = g_ini.c_str();
    h.knownBuild = true;
    h.tuning = Tuning;
    h.vrrEnable = &g_m.vrr;
    h.vrrUserEnable = &g_m.vrrUser;
    h.vrrOnlineState = &g_m.online;
    h.hitStopOn = &g_m.hitStop;
    maxlatency::SetIni(-1);
    maxlatency::g_fakeNow = [] { return maxlatency::Status{g_m.latWant, g_m.latGame, 0, g_m.latState}; };
    efrows::Start(h);
    Provider p;

    const std::string got = GamePage(p);
    if (argc > 3) std::ofstream(argv[3], std::ios::binary) << got;
    std::ifstream f(gold + "/ef_rows_game.txt", std::ios::binary);
    std::stringstream want;
    want << f.rdbuf();
    std::string w = want.str();
    w.erase(std::remove(w.begin(), w.end(), '\r'), w.end());
    if (got != w) {
        std::stringstream a(got), b(w);
        std::string x, y;
        for (int n = 1; n < 1000; ++n) {
            if (!std::getline(a, x)) x = "(end)";
            if (!std::getline(b, y)) y = "(end)";
            if (x != y) { printf("golden line %d\n  want %s\n  got  %s\n", n, y.c_str(), x.c_str()); break; }
        }
        ++g_fail;
    }

    // ---- saving: nothing pressed = nothing written; a press writes its key only, when the menu closes
    p.Save();
    Touch(g_ini.c_str(), "[Patches]\r\nWorkerCap=0\r\n[Other]\r\nX=1\r\n");
    p.Save();
    CHECK(Ini("Patches", "P12") == "(none)");
    p.Press("P12", 0);
    CHECK(Ini("Patches", "P12") == "(none)" && (p.Item("P12").v2.flags & N3SEC_ROW_RESTART));
    N3SectionStatus s{};
    CHECK(p.t->status(&s, sizeof s) == N3SEC_OK && s.save == N3SEC_SAVE_UNSAVED);
    CHECK(p.Save() == N3SEC_SAVE_OK && Ini("Patches", "P12") == "1" && Ini("Patches", "VRR") == "(none)" && Ini("Other", "X") == "1");
    CHECK(g_log.find("MENU: Three more worker threads (P12) -> ON  * restart") != std::string::npos);
    {   // another program holds the ini while the menu saves: the save waits for it
        p.Press("P12", 0);
        Hold h1(g_ini.c_str(), 600);
        CHECK(h1.Held() && p.Save() == N3SEC_SAVE_OK);
        h1.Release();
        CHECK(Ini("Patches", "P12") == "0" && Ini("Other", "X") == "1");
        // longer than a save tries: it says so, and the next close writes it with no new press
        p.Press("P12", 0);
        Hold h2(g_ini.c_str());
        CHECK(h2.Held() && p.Save() == N3SEC_SAVE_FAILED);
        h2.Release();
        CHECK(Ini("Patches", "P12") == "0");
        CHECK(p.Save() == N3SEC_SAVE_OK && Ini("Patches", "P12") == "1" && Ini("Other", "X") == "1");
    }
    p.Press("P12", 0);  // and back again without a save in between: nothing to write
    p.Press("P12", 0);
    Touch(g_ini.c_str(), "");
    p.Save();
    CHECK(Ini("Patches", "P12") == "(none)");

    // ---- the catalog row of the page
    auto r = p.Get("General.HoldKeyGap");
    CHECK(r.v2.key && !strcmp(r.v2.label, "Held attack fix") && !strcmp(r.v2.value, "3") && (r.v2.flags & N3SEC_ROW_STEPPER));
    CHECK(p.t->change(r.v2.key, -1, nullptr, 0) == N3SEC_OK && !strcmp(p.Get("General.HoldKeyGap").v2.value, "0  * restart to apply"));
    p.Save();
    CHECK(Ini("General", "HoldKeyGap") == "0");
    N3SectionHelp help;
    CHECK(p.t->help(r.v2.key, &help, sizeof help) == N3SEC_OK && strstr(help.what, "[General] HoldKeyGap: "));
    CHECK(p.t->help(p.Item("VRR").v2.key, &help, sizeof help) == N3SEC_OK && !strncmp(help.what, "When the PC cannot reach the frame cap", 38));

    // ---- the other catalog rows: live ones reach their fix at once, a row of ours for the same setting moves along
    {
        char note[256];
        const auto key = [&](const char* a) { return p.Get(a).v2.key; };
        const auto val = [&](const char* a) { return std::string(p.Get(a).v2.value); };
        const auto set = [&](const char* a, const char* v) { return p.t->set(key(a), v, note, sizeof note) == N3SEC_OK; };
        CHECK(set("Patches.CBS", "1") && g_tuned == "CBS=1;" && !strcmp(note, "CBS = 1") && val("Patches.CBS") == "1  * changed");
        CHECK(set("Patches.CBS", "2") && g_tuned == "CBS=1;CBS=0;");  // 2 = off now, not installed from the next start
        CHECK(set("Tuning.KL_Div", "3") && !strcmp(note, "Live setter unavailable; save for the next launch."));
        CHECK(set("Tuning.SKYR_V", "4.5") && g_tuned.find("SKYR_V=4.5;") != std::string::npos && Ini("Tuning", "SKYR_V") == "(none)");
        CHECK(set("Tuning.TG_Floor", "32") && !strcmp(note, "Next launch: save to ini, then restart the game.") && (p.Get("Tuning.TG_Floor").v2.flags & N3SEC_ROW_RESTART));
        CHECK(!set("Patches.CBS", "7") && p.t->change(key("Debug.SkipFx"), 1, nullptr, 0) == N3SEC_BAD_ARG);  // no such value; ini only
        const uint32_t hs = g_m.hitStop;
        CHECK(set("VRR.HitStopFix", hs ? "0" : "1") && g_m.hitStop == !hs && std::string(note) == (hs ? "Move slow-mo fix off now. Save to keep it." : "Move slow-mo fix on now. Save to keep it."));
        CHECK(val("VRR.HitStopFix") == (hs ? "OFF" : "ON") && !strcmp(p.Item("HitStopFix").raw, hs ? "0" : "1"));
        p.Press("HitStopFix", 0);
        CHECK(val("VRR.HitStopFix") == (hs ? "ON" : "OFF"));
        if (p.Item("P12").raw[0] == '1') p.Press("P12", 0);
        CHECK(set("Patches.P12", "1") && !strcmp(p.Item("P12").raw, "0"));  // the last press counts: here the catalog's row
        CHECK(p.Save() == N3SEC_SAVE_OK && Ini("Patches", "CBS") == "2" && Ini("Tuning", "SKYR_V") == "4.5" && Ini("Tuning", "TG_Floor") == "32" && Ini("Patches", "P12") == "1");
        CHECK(set("Patches.P12", "0") && p.Press("P12", 0) && val("Patches.P12") == "ON" && p.Save() == N3SEC_SAVE_OK && Ini("Patches", "P12") == "1");  // here ours
        p.Press("P12", 0);
        // the shipped ini's default
        CHECK(set("Patches.E1", "1") && p.t->change(key("Patches.E1"), N3SEC_DIR_RESET, nullptr, 0) == N3SEC_OK && val("Patches.E1").substr(0, 3) == "OFF");
        p.Save();
        // an edit of the file while the game runs: shown, marked for a restart, a live one applied once
        g_tuned.clear();
        Touch(g_ini.c_str(), "[Tuning]\r\nSKYR_V=6\r\nTG_Floor=40\r\n[Patches]\r\nWorkerCap=9\r\n");
        Touch((std::wstring(tmp.begin(), tmp.end()) + L"\\.shrine-reload").c_str(), "first");
        for (int i = 0; i < 200 && g_tuned.find("SKYR_V") == std::string::npos; ++i) Sleep(20);
        CHECK(g_tuned.find("SKYR_V=6;") != std::string::npos && g_tuned.find("SKYR_V", g_tuned.find("SKYR_V") + 1) == std::string::npos);
        // the live row is told in the middle of taking the file over: until the watch thread is through, a reader still gets the old text
        for (int i = 0; i < 100 && val("Tuning.SKYR_V") != "6  * changed"; ++i) Sleep(20);
        CHECK(val("Tuning.TG_Floor") == "40  * restart to apply" && val("Patches.WorkerCap") == "9  * restart to apply" && val("Tuning.SKYR_V") == "6  * changed");
        Sleep(600);  // the watch thread is done with it
    }

    // ---- Mod Forge writes the file while the game runs
    const std::wstring dir = std::wstring(tmp.begin(), tmp.end());
    p.Remote("VRR", 1);
    p.Remote("WorkerCap", 0);
    p.Save();
    p.Press("HitStopFix", 0);  // unsaved: the player's value stays
    const uint32_t hs = g_m.hitStop;
    Touch(g_ini.c_str(), hs ? "[Patches]\r\nVRR=0\r\nWorkerCap=9\r\n[VRR]\r\nHitStopFix=0\r\n[Latency]\r\nMaxFrameLatency=2\r\n"
                            : "[Patches]\r\nVRR=0\r\nWorkerCap=9\r\n[VRR]\r\nHitStopFix=1\r\n[Latency]\r\nMaxFrameLatency=2\r\n");
    Touch((dir + L"\\.shrine-reload").c_str(), "1");
    for (int i = 0; i < 200 && g_m.vrrUser; ++i) Sleep(20);
    CHECK(!g_m.vrrUser && !g_m.vrr && maxlatency::Want() == 2);
    CHECK(g_m.hitStop == hs && !strcmp(p.Item("WorkerCap").raw, "0"));  // the press wins; a next-launch row waits for the next launch
    p.Save();
    CHECK(Ini("VRR", "HitStopFix") == std::to_string(hs) && Ini("Patches", "VRR") == "0" && Ini("Patches", "WorkerCap") == "9" && Ini("Latency", "MaxFrameLatency") == "2");

    // ---- the live numbers under the page
    {
        auto& h2 = const_cast<efrows::RowHost&>(efrows::Host());
        const auto lines = [&] {
            N3SectionStatus st{};
            std::string out;
            while (p.t->status(&st, sizeof st) == N3SEC_BUSY) Sleep(1);
            for (uint32_t i = 0; i < st.line_n; ++i) out += std::string(st.line[i].text) + "|";
            return out;
        };
        for (int i = 0; i < 200 && lines() == "Stats/s: measuring...|"; ++i) Sleep(20);
        CHECK(lines() == "Stats/s: W3 0  L1 0  F1 0  WK kept 0 skipped 0|");
        h2.exp[efrows::kExpGF].applied = true;
        h2.gpuStatus = [](char* b, size_t n) -> const char* { snprintf(b, n, "ok"); return b; };
        h2.gpStatus = [](char* b, size_t n) -> const char* { snprintf(b, n, "%s", ""); return b; };
        CHECK(lines() == "Stats/s: W3 0  L1 0  F1 0  WK kept 0 skipped 0|Exp/s: W6 0 x 0us  GF 0 x 0us  PP skip 0  FPC hit -  M1 0  X1 0  E1 0  WG skip 0  DS 0|GPU: ok|");
        h2.gpStatus = [](char* b, size_t n) -> const char* { snprintf(b, n, "8 ms"); return b; };
        CHECK(lines().find("|GPU: ok|GP: 8 ms|") != std::string::npos);
        h2.exp[efrows::kExpGF].applied = false;
        h2.gpuStatus = h2.gpStatus = nullptr;
    }

    // ---- not on this game: dim, the reason as the value, no press
    auto& host = const_cast<efrows::RowHost&>(efrows::Host());
    host.vrrEnable = nullptr;
    host.hitStopOn = nullptr;
    CHECK(p.Show("VRR") == "Real speed below the frame cap||hook was not found - see the log|7A848A|RD|0");
    CHECK(p.Show("HitStopFix") == "Normal length of slow moments in moves||move slow-mo patch (P11) not installed: needs VRR - see the log|7A848A|RD|0");
    CHECK(p.Help("VRR") == "hook was not found - see the log|" && !strcmp(p.Item("VRR").v2.what, "hook was not found - see the log") && !p.Item("VRR").v2.effect[0]);
    CHECK(p.t->change(1, 0, nullptr, 0) == N3SEC_UNAVAILABLE && p.t->set(1, "1", nullptr, 0) == N3SEC_UNAVAILABLE);
    CHECK(p.Press("VRR", N3SEC_DIR_RESET) && p.Save() == N3SEC_SAVE_OK && Ini("Patches", "VRR") == "1");  // the reset still reaches the ini
    // ---- frame generation as measured: on any game version whose addresses were found, never pressed
    const auto shown = [&] { efrows::FgStart(g_ini.c_str()); return p.Item("FrameGenState").v2.key && p.Item("Upscaler").v2.key; };
    static int s_missing = 0;
    gamerva::g_sitesMissing = [](const char* f, uint32_t*) { return s_missing && !strcmp(f, "ef_fgstate.cpp") ? 1 : 0; };
    host.knownBuild = true;
    CHECK(!shown());  // no game image
    host.base = reinterpret_cast<decltype(host.base)>(&g_m);
    CHECK(shown());
    host.knownBuild = false;
    CHECK(shown() && g_log.find("frame generation / upscaler rows: game addresses found by pattern") != std::string::npos);  // before 3.00.01: the addresses decide, not the age
    s_missing = 1;
    CHECK(!shown() && g_log.find("frame generation / upscaler rows off on this game build - 1 game address(es) not found by byte pattern") != std::string::npos);
    s_missing = 0;
    gamerva::g_isDlc2 = true;
    CHECK(shown() && g_log.find("frame generation / upscaler rows: game addresses found by pattern") != std::string::npos);
    s_missing = 1;
    CHECK(!shown());
    s_missing = 0;
    CHECK(shown() && !p.Item("FWP").v2.key);
    // ---- the game's own options: a press asks for the next kind this PC can do, and nothing of it goes to our ini
    using namespace gameopt;
    CHECK(!p.Item("FrameGen").v2.key && !p.Item("VSync").v2.key);  // not known: no row
    g_shown[kFrameGen] = g_shown[kVsync] = 0;
    g_shown[kFpsCap] = 2;
    CHECK(p.Show("FrameGen").find("Off  (game's Options)") != std::string::npos && (p.Item("FrameGen").v2.flags & N3SEC_ROW_DISABLED));
    CHECK(p.Show("FpsCap").find("120 fps  (game's Options)") != std::string::npos && !p.Item("FrameGenMulti").v2.key);
    g_can = true;
    g_values = 1u << 0 | 1u << 2;  // Off and FSR
    CHECK(p.Press("FrameGen", 1) && g_wanted[kFrameGen] == 2 && p.Show("FrameGen").find("FSR  switching...") != std::string::npos);
    CHECK(p.Press("FrameGen", -1) && g_wanted[kFrameGen] == 0);
    CHECK(!p.Press("FrameGen", N3SEC_DIR_RESET));  // the game's own choice: "Reset to defaults" leaves it
    g_values = 0xF;
    CHECK(p.Press("VSync", 0) && g_wanted[kVsync] == 1);
    g_wanted[kFrameGen] = 1;
    g_values = 0xF;
    CHECK(p.Item("FrameGenMulti").v2.key == 0);  // its value is not known here
    g_shown[kMulti] = 0;
    CHECK(p.Press("FrameGenMulti", 1) && g_wanted[kMulti] == 1 && p.Show("VSync").find("off with DLSS frame generation") != std::string::npos);
    CHECK(p.Save() == N3SEC_SAVE_OK);
    {
        std::ifstream ini(g_ini.c_str());
        std::stringstream text;
        text << ini.rdbuf();
        CHECK(text.str().find("FrameGen") == std::string::npos && text.str().find("VSync") == std::string::npos);
    }

    host.knownBuild = false;
    CHECK(p.Show("VRR").find("not found on this game version - see the log") != std::string::npos);
    CHECK(p.t->change(9999, 0, nullptr, 0) == N3SEC_NO_ROW && p.t->set(5, "x", nullptr, 0) == N3SEC_BAD_ARG);
    printf(g_fail ? "FAILED %d\n" : "ef_rows: ALL PASSED\n", g_fail);
    return g_fail != 0;
}
