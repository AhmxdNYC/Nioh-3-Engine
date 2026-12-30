// ef_rows_gpu_test.cpp - Engine Fix's rows of the GPU page (src/ef_rows_gpu.cpp, ef_rows_vrs.cpp) against what the menu showed, did and
// saved before they moved (tests/golden/ef_rows_gpu.txt), plus what is written to the file and unsaved presses. No game.
// Run: py -I tests/run_ef_rows_test.py
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <fstream>
#include <sstream>
#include "../../perf/fwarp.h"
#include "../src/ef_fgstate.h"
#include "../src/ef_rows.h"
#include "../../perf/vrs_menu.h"
#include "ef_rows_gpu_scenario.h"
#include "max_latency_fake.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
static volatile LONG g_taken = 0;  // the FrameWarp of the last file that was applied (File below)
namespace fgstate { Status Read(const uint8_t*) { return {}; } }
namespace fwarp {
int Mode() { return 0; }
void SetMode(int v) { InterlockedExchange(&g_taken, v); }
bool IsFgActive() { return false; }
bool Failed() { return false; }
}
static std::wstring g_ini, g_trigger;
static std::string Narrow(const std::wstring& w) { std::string s; for (wchar_t c : w) s += (char)c; return s; }
static std::string Ini(const char* sec, const char* key) {
    GetPrivateProfileStringA(nullptr, nullptr, nullptr, nullptr, 0, Narrow(g_ini).c_str());
    char b[64];
    GetPrivateProfileStringA(sec, key, "(none)", b, sizeof b, Narrow(g_ini).c_str());
    return b;
}

struct Provider {
    const N3SectionProvider* t = efrows::Table();
    N3SectionRowV3 Item(const char* id) {
        const std::string anchor = std::string("item.") + id;
        N3SectionRowV3 r{};
        uint32_t n = 0;
        while (t->count(&n) == N3SEC_BUSY) Sleep(0);
        for (uint32_t i = 0; i < n; ++i) {
            int res;
            while ((res = t->row(i, &r.v2, sizeof r)) == N3SEC_BUSY) Sleep(0);
            if (res == N3SEC_OK && anchor == r.v2.anchor) return r;
        }
        return {};
    }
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
    void Press(const char* id, int dir) { t->change(Item(id).v2.key, dir, nullptr, 0); }
    void Reset(const char* id) { Press(id, N3SEC_DIR_RESET); }
    void Remote(const char* id, int v) { t->set(Item(id).v2.key, std::to_string(v).c_str(), nullptr, 0); }
    void Save() {
        N3SectionStatus s{};
        while (t->commit() == N3SEC_BUSY) Sleep(1);
        do { Sleep(1); t->status(&s, sizeof s); } while (s.save == N3SEC_SAVE_RUNNING);
        CHECK(s.save != N3SEC_SAVE_FAILED);
    }
    std::string Saved() {
        std::vector<std::string> lines;
        for (const efrows::Page& p : {efrows::GpuRows(), efrows::VrsRows()})
            for (int i = 0; i < p.n; ++i) {
                const auto& r = p.rows[i];
                if (!r.key_only && !r.saved_unusable && r.missing && r.missing(r, false)) continue;
                efrows::Sink s;
                r.save(r, s);
                for (size_t k = 0; k < s.size(); k += 3) lines.push_back("[" + Narrow(s[k]) + "] " + Narrow(s[k + 1]) + " = " + Narrow(s[k + 2]) + "\n");
            }
        std::sort(lines.begin(), lines.end());
        std::string o = "== saved\n";
        for (const auto& l : lines) o += l;
        return o;
    }
    // Mod Forge writes the file while the game runs. Everything is saved before: an unsaved press would win.
    void File(const std::string& text) {
        static bool first = true;
        if (first) {
            Save();
            Take(kGpuIni);
        }
        first = false;
        Take(text);
    }
    void Take(const std::string& text) {  // waits until the watch thread has applied it: FrameWarp is another page's row, new each time
        static int n = 0;
        const int mark = ++n % 2 + 1;
        std::ofstream(g_ini.c_str(), std::ios::binary) << text << "[Latency]\r\nFrameWarp=" << mark << "\r\n";
        std::ofstream(g_trigger.c_str(), std::ios::binary) << std::string((size_t)n, 'x');
        for (int i = 0; i < 2000 && g_taken != mark; ++i) Sleep(5);
        CHECK(g_taken == mark);
        uint32_t rows = 0;
        while (t->count(&rows) == N3SEC_BUSY) Sleep(0);
    }
};

int main(int argc, char** argv) {
    if (argc < 3) return 2;  // <golden folder> <scratch folder> [write the page here]
    const std::string gold = argv[1], tmp = argv[2];
    const std::wstring dir(tmp.begin(), tmp.end());
    g_ini = dir + L"\\gpu.ini";
    g_trigger = dir + L"\\.shrine-reload";
    std::ofstream(g_ini.c_str(), std::ios::binary) << kGpuIni;
    GpuMachine();
    efrows::RowHost h;
    h.iniPath = g_ini.c_str();
    h.knownBuild = h.wine = true;
    efrows::Start(h);
    Provider p;
    const std::string got = GpuPage(p);
    if (argc > 3) std::ofstream(argv[3], std::ios::binary) << got;
    std::ifstream f(gold + "/ef_rows_gpu.txt", std::ios::binary);
    std::stringstream a(got), b;
    b << f.rdbuf();
    std::string x, y;
    for (int n = 1, bad = 0; bad < 12; ++n) {
        const bool m = (bool)std::getline(a, x), w = (bool)std::getline(b, y);
        if (!y.empty() && y.back() == '\r') y.pop_back();
        if (!m && !w) break;
        if (m == w && x == y) continue;
        printf("golden line %d\n  want %s\n  got  %s\n", n, w ? y.c_str() : "(end)", m ? x.c_str() : "(end)");
        ++g_fail;
        ++bad;
        if (m != w) break;
    }

    // ---- barriers off Proton, and while the hooks are not there
    auto& host = const_cast<efrows::RowHost&>(efrows::Host());
    gpuopt::g_rewriteStub[0] = false;
    gpuopt::g_stateStub = gpuopt::State::Waiting;
    CHECK(p.Show("R2a") == "Relaxed GPU barriers A (Linux/Proton)||off|7A848A|RD|0" && p.Help("R2a") == "waiting for the renderer|");
    gpuopt::g_stateStub = gpuopt::State::Standby;
    CHECK(p.Help("R2a") == "GPU hook is off in the settings file|" && p.Item("Barriers").v2.flags == N3SEC_ROW_RESET);
    host.wine = false;
    CHECK(!p.Item("R2a").v2.key && p.Item("Barriers").v2.key);
    gpuopt::g_stateStub = gpuopt::State::Off;
    CHECK(!p.Item("Barriers").v2.key);

    // ---- one level pressed: its key, and with it Preset and the half rate; nothing else reaches the file, unless this ends a preset
    // that stands in it (ef_rows_preset_test.cpp)
    GpuMachine();
    p.Save();
    std::ofstream(g_ini.c_str(), std::ios::binary) << "[ExtraPerf]\r\nPreset=0\r\n";
    p.Press("XCLD", 1);
    p.Save();
    CHECK(Ini("ExtraPerf", "XCLD") != "(none)" && Ini("ExtraPerf", "Preset") == "0" && Ini("ExtraPerf", "XHALF") == "0");
    CHECK(Ini("ExtraPerf", "XFOG") == "(none)" && Ini("ExtraPerf", "RenderDistance") == "(none)" && Ini("Perf", "VrsCeiling") == "(none)");
    std::ofstream(g_ini.c_str(), std::ios::binary) << "[ExtraPerf]\r\nPreset=6\r\n";
    p.Press("XCLD", 1);
    p.Save();
    CHECK(Ini("ExtraPerf", "Preset") == "0" && Ini("ExtraPerf", "XFOG") != "(none)" && Ini("ExtraPerf", "RenderDistance") == "1.00" && Ini("ExtraPerf", "XSHARP") == "(none)");
    std::ofstream(g_ini.c_str(), std::ios::binary) << "";
    p.Press("RenderDistance", -1);
    p.Save();
    CHECK(Ini("ExtraPerf", "RenderDistance") == "0.95" && Ini("ExtraPerf", "Preset") == "(none)");

    // ---- World shading: A turns it off and brings the same strength back, from a press and from "menu set"; Off outlives a restart and
    // the strength before it too, as far as the ini tells (vrsmenu::StrengthBeforeOff)
    const auto strength = [&] { return std::string(p.Item("VRS").v2.value).substr(0, 3); };
    const auto restart = [&](const std::string& ini) {
        if (!ini.empty()) std::ofstream(g_ini.c_str(), std::ios::binary) << ini;
        GetPrivateProfileStringA(nullptr, nullptr, nullptr, nullptr, 0, Narrow(g_ini).c_str());
        efrows::VrsStart();
    };
    const char* const want[] = {"Off", "1 S", "2 S", "3 2", "4 2", "5 4", "6 4"}, * const after[] = {"", "2 S", "2 S", "3 2", "4 2", "3 2", "4 2"};
    for (int remote = 0; remote < 2; ++remote) {
        const auto off = [&] { remote ? p.Remote("VRS", 0) : p.Press("VRS", 0); };
        const auto on = [&] { remote ? p.Remote("VRS", 1) : p.Press("VRS", 0); };
        restart(kGpuIni);  // off at the start, never on: the shipped default
        CHECK(strength() == "Off");
        on();
        CHECK(strength() == "2 S");
        for (int s = 1; s <= vrsmenu::kStrengthTop; ++s) {
            for (int k = 0; k < 7; ++k) p.Press("VRS", -1);
            for (int k = 0; k < s; ++k) p.Press("VRS", 1);
            off();
            CHECK(strength() == "Off");
            on();
            CHECK(strength() == want[s]);
            off();
            p.Save();
            CHECK(Ini("Perf", "VrsCeiling") == "0");
            restart("");
            CHECK(strength() == "Off");
            on();
            CHECK(strength() == after[s]);
            p.Save();
            restart("");
            CHECK(strength() == after[s]);  // every key of it was saved
        }
        for (int k = 0; k < 7; ++k) p.Press("VRS", -1);  // Left past 1 is Off too
        on();
        CHECK(strength() == "1 S");
    }
    restart(kGpuIni);  // a Handheld preset shades with its own 4: left again, A still gives the player's
    p.Press("VRS", 0);
    p.Press("VRS", 0);
    efrows::VrsForPreset(extraperf::kPresetHandheldBalanced);
    CHECK(strength() == "4 2");
    efrows::VrsForPreset(0);
    CHECK(strength() == "Off");
    p.Save();
    restart("");
    p.Press("VRS", 0);
    CHECK(strength() == "2 S");
    // what a three-step row of a test build saved (Off, "Normal" = 2, "Strong" = 4): the same keys, so the same strength here
    for (int s : {0, 2, 4}) {
        const vrsmenu::Values v = vrsmenu::StrengthValues(s);
        char ini[256];
        snprintf(ini, sizeof ini, "[Perf]\r\nVrsLayouts=%d\r\nVrsRate=%d\r\nVrsKeepCharacters=%d\r\nVrsSkipSkinned=%d\r\nVrsWideExclude=%d\r\nVrsCeiling=%d\r\n",
                 v.layouts, v.rate, v.keep, v.skip, v.wide, v.mode);
        restart(ini);
        CHECK(strength() == want[s]);
    }
    CHECK(!p.Item("VrsStrength").v2.key);  // the setting has one row
    // Lighter effects: one press sets the three levers, the next takes them back; on a handheld the clouds too
    p.Press("Lighter", 0);
    p.Save();
    CHECK(p.Item("Lighter").v2.value[0] && Ini("ExtraPerf", "XGI") == "3" && Ini("ExtraPerf", "XFOG") == "1" && Ini("ExtraPerf", "XAO") == "1");
    p.Press("Lighter", 0);
    p.Save();
    CHECK(Ini("ExtraPerf", "XGI") == "0" && Ini("ExtraPerf", "XFOG") == "0" && Ini("ExtraPerf", "XAO") == "0");
    printf(g_fail ? "FAILED %d\n" : "ef_rows_gpu: ALL PASSED\n", g_fail);
    return g_fail != 0;
}
