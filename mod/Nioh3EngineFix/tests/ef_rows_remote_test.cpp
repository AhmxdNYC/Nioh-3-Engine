// ef_rows_remote_test.cpp - "menu set" on Engine Fix's rows through the real menu and the rows' real section (ef_rows_remote.h). No game.
// Run: py -I tests/run_ef_rows_test.py
#include <algorithm>
#include <fstream>
#include <sstream>
#define main original_main
#include "menu_harness.cpp"
#undef main
using namespace menu;
#include "ef_rows_remote.h"
#include "ef_rows_remote_gpu.h"
namespace efrows { const RowHost& Host(); }

static uint32_t g_vrr = 1, g_vrrUser = 1, g_hitStop = 1;
static long g_online = 0;
struct Moved {
    int Run(const RemoteCmd& c, std::string& reply) {
        RemoteReq q{};
        snprintf(q.key, sizeof q.key, "%s", c.key.c_str());
        q.set = c.set;
        q.value = c.value;
        if (!RemotePlace(q)) RunRemote(q);  // what ProcessRemote does
        reply = q.reply;
        return q.rc;
    }
    void Save() {
        StartSave();
        for (const ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 5000 && (SaveState() == 1 || secs::SaveNow() == N3SEC_SAVE_UNSAVED);) {
            secs::Frame(false);  // what every frame does
            SwitchToThread();  // thousands of saves: Sleep(1) can be 15 ms
        }
        if (SaveState() != 2) { printf("save failed: menu %ld (error %ld), rows %u\n", (long)SaveState(), (long)g_saveErr, secs::SaveNow()); exit(1); }
        uint32_t n = 0;
        while (secs::Table(secs::SlotWith("item", "FgQueue"))->count(&n) == N3SEC_BUSY) SwitchToThread();  // the save thread lets go of the rows after it said "saved"
    }
    void Refresh() { secs::RefreshAll(); }
    void Gone() {
        auto& h = const_cast<efrows::RowHost&>(efrows::Host());
        h.vrrEnable = nullptr;
        h.hitStopOn = nullptr;
        h.w3Enable = h.w3UseSleep = h.l1Enable = nullptr;
        h.r1Timeout = h.wkEnable = nullptr;
        h.fgEnable = nullptr;
        GpuGone();
    }
};
static void Same(const std::string& file, const std::string& got) {
    std::ifstream f(file, std::ios::binary);
    std::stringstream want, a(got);
    want << f.rdbuf();
    std::string x, y;
    for (int n = 1;; ++n) {
        const bool more = (bool)std::getline(a, x), wantMore = (bool)std::getline(want, y);
        if (!y.empty() && y.back() == '\r') y.pop_back();
        if (!more && !wantMore) break;
        if (more == wantMore && x == y) continue;
        printf("%s line %d\n  want %s\n  got  %s\n", file.c_str(), n, wantMore ? y.c_str() : "(end)", more ? x.c_str() : "(end)");
        exit(1);
    }
}
// Mod Forge saved one of Engine Fix's settings and one of the menu's while the game runs: each is applied once, by its owner.
static int g_klDiv = 0, g_otherTuning = 0;
static bool CountTuning(const char* key, const char* value, char* reply, size_t n) {
    ++(!strcmp(key, "KL_Div") && !strcmp(value, "4") ? g_klDiv : g_otherTuning);
    snprintf(reply, n, "ok");
    return true;
}
static int ReloadPage(const std::wstring& dir) {
    const std::wstring efDir = dir + L"\\reload_ef", menuDir = dir + L"\\reload_menu";
    CreateDirectoryW(efDir.c_str(), nullptr);
    CreateDirectoryW(menuDir.c_str(), nullptr);
    const std::wstring ef = efDir + L"\\Nioh3EngineFix.ini", mine = menuDir + L"\\Nioh3Menu.ini";
    const auto put = [](const std::wstring& f, const char* text) { std::ofstream(f.c_str(), std::ios::binary) << text; };
    DeleteFileW(shrine_live::TriggerPathForIni(ef).c_str());
    DeleteFileW(shrine_live::TriggerPathForIni(mine).c_str());
    put(ef, "[Tuning]\nKL_Div = 0\n");
    put(mine, "[Menu]\nInputDisplay = 0\n");
    CHECK(host_fixture::Core());
    g_rowHost.iniPath = ef.c_str();
    g_rowHost.tuning = CountTuning;
    g_menuIni = mine;
    g_configValues.Load(kConfigSettings, mine.c_str());
    CHECK(EngineFixRowsUp());
    ShrineReadSnapshot(mine, g_shrineLast);
    inputhist::g_on = 0;
    put(ef, "[Tuning]\nKL_Div = 4\n");
    put(mine, "[Menu]\nInputDisplay = 1\n[Tuning]\nKL_Div = 4\n");  // a stray line of another mod's in the menu's ini is nobody's
    put(shrine_live::TriggerPathForIni(ef), "1");
    ShrineWatcherCallback(mine, nullptr);
    for (int i = 0; i < 40; ++i, Sleep(50)) ProcessShrineReload();  // longer than Engine Fix's look at the file (500 ms)
    CHECK(inputhist::g_on == 1 && !g_dirty);
    CHECK(g_klDiv == 1 && g_otherTuning == 0);
    puts("ef_rows_remote reload: ALL PASSED");
    return 0;
}
int main(int argc, char** argv) {
    if (argc < 4) return 2;  // <golden folder> <scratch folder> game|cpu_live|cpu_boot|fg_live|fg_boot|gpu
    const std::string gold = argv[1], tmp = argv[2], page = argv[3];
    if (page == "reload") return ReloadPage(std::wstring(tmp.begin(), tmp.end()));
    const std::wstring ini = std::wstring(tmp.begin(), tmp.end()) + L"\\" + std::wstring(page.begin(), page.end()) + L".ini";
    static CpuGame cpu;
    if (page == "game") std::ofstream(ini.c_str(), std::ios::binary) << kRemoteIni;
    else if (page == "gpu") std::ofstream(ini.c_str(), std::ios::binary) << kRemoteIni << kGpuIni;
    else cpu.Start(g_rowHost, ini, page.find("live") != std::string::npos);
    CHECK(host_fixture::Core());
    g_host.base = g_rowHost.base;
    g_host.knownBuild = g_rowHost.wine = true;
    GpuMachine();
    g_rowHost.vrrEnable = &g_vrr;
    g_rowHost.vrrUserEnable = &g_vrrUser;
    g_rowHost.vrrOnlineState = &g_online;
    g_rowHost.hitStopOn = &g_hitStop;
    g_rowHost.iniPath = ini.c_str();
    maxlatency::SetIni(-1);
    CHECK(EngineFixRowsUp());
    g_configValues.Load(kConfigSettings, ini.c_str());
    SaveBaseCapture();
    Moved m;
    std::string got;  // one step after the other: each goes on where the last one stopped
    const auto run = [&](const RemoteRow* rows, size_t shown, size_t n) {
        if (shown) got += RowsPage(m, ini, rows, shown);
        got += RemotePage(m, ini, rows, n);
    };
    if (page == "game") run(kRemoteGame, 0, std::size(kRemoteGame));
    else if (page == "gpu") run(kRemoteGpu, 0, std::size(kRemoteGpu));
    else if (page[0] == 'c') run(kRemoteCpu, std::size(kRemoteCpu), std::size(kRemoteCpu));
    else got = FgReadouts(m), run(kRemoteFg, 3, std::size(kRemoteFg));
    if (argc > 4) std::ofstream(argv[4], std::ios::binary) << got;
    Same(gold + "/ef_rows_remote_" + page + ".txt", got);
    printf("ef_rows_remote %s: ALL PASSED\n", page.c_str());
    return 0;
}
