// kicklimit_harness.cpp - offline test of ../../perf/kicklimit.cpp (KL, [Tuning] KL_Div) against a fake v2.02 image and GfxDevice.
// Built and run by tests/run_kicklimit_harness.py. Not a game test.
#define NOMINMAX
#include <windows.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "../../perf/diag_site.h"
#include "../../perf/kicklimit.h"
#include "../../shared/gamerva.h"

static std::mutex g_mx;
static std::vector<std::string> g_lines;
static void Log(const char* fmt, ...) {
    char b[2048];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    std::lock_guard<std::mutex> l(g_mx);
    g_lines.push_back(b);
    printf("  log: %s\n", b);
}
static bool Logged(const char* what) {
    std::lock_guard<std::mutex> l(g_mx);
    for (auto& s : g_lines)
        if (s.find(what) != std::string::npos) return true;
    return false;
}
static int fails = 0;
static void Check(bool c, const char* m) {
    if (!c) {
        ++fails;
        printf("FAIL: %s\n", m);
    }
}

int main() {
    uint8_t* img = (uint8_t*)VirtualAlloc(nullptr, 0x4600000, MEM_RESERVE, PAGE_NOACCESS);
    for (uintptr_t rva : {0x418000u, 0x86F000u, 0x45BA000u}) VirtualAlloc(img + rva, 0x1000, MEM_COMMIT, PAGE_READWRITE);
    const uint8_t kEcl[] = {0x4C, 0x8D, 0x81, 0xB0, 0x00, 0x00, 0x00};
    const uint8_t kDrain[] = {0x48, 0x8D, 0x42, 0x28};
    const uint8_t kBusy[] = {0x8B, 0x41, 0x28, 0x39, 0x41, 0x24, 0x74, 0x03, 0xB0, 0x01, 0xC3, 0x83, 0x79, 0x30, 0x00};
    memcpy(img + 0x86F775, kEcl, sizeof kEcl);
    memcpy(img + 0x418F46, kDrain, sizeof kDrain);
    std::vector<uint8_t> gfx(0x7000, 0);
    *(uint8_t**)(img + 0x45BA588) = gfx.data();
    volatile uint32_t& limit = *(volatile uint32_t*)(gfx.data() + 0x3C70);
    limit = 256;
    wchar_t ini[MAX_PATH];
    GetTempPathW(MAX_PATH, ini);
    wcscat_s(ini, L"kicklimit_harness.ini");
    DeleteFileW(ini);
    kicklimit::StartInfo si;
    si.log = &Log;
    si.iniPath = ini;
    si.base = (uintptr_t)img;
    si.waitMs = 0;
    char rep[256];
    int32_t stock = 0, div = 9;
    // default, no live control: silent, and nothing is written
    si.knownBuild = true;
    kicklimit::Start(si);
    Sleep(250);
    kicklimit::Status(stock, div);
    Check(g_lines.empty() && limit == 256 && stock == -1 && div == 0, "KL_Div 0 without live control does nothing");
    // live control on; an exe with a missing address is refused, game 2.02 like 3.00.x (2.02 also while its addresses were not looked up)
    static N3ProbeSink sink = {N3_SVC_HDR(N3ProbeSink, N3_PROBE_SINK_VERSION)};
    sink.live_control = 1;
    diag::g_sink = &sink;
    si.knownBuild = false;
    gamerva::g_isDlc2 = false;
    kicklimit::Start(si);
    Check(Logged("KL not started on this game build - 0 game address(es) not found"), "2.02 without looked-up addresses refused");
    g_lines.clear();
    gamerva::g_sitesMissing = [](const char* f, uint32_t* first) { *first = 0x45BA588; return strcmp(f, "kicklimit.cpp") ? 0 : 1; };
    kicklimit::Start(si);
    Check(Logged("(first: v2.02 RVA 45BA588)") && !Logged("BKS: layout"), "2.02 with a missing address refused");
    g_lines.clear();
    gamerva::g_sitesMissing = [](const char*, uint32_t*) { return 0; };
    kicklimit::Start(si);
    Check(Logged("layout check FAILED"), "2.02 with every address goes on to the byte check");
    g_lines.clear();
    gamerva::g_isDlc2 = true;
    gamerva::g_sitesMissing = [](const char* f, uint32_t* first) { *first = 0x45BA588; return strcmp(f, "kicklimit.cpp") ? 0 : 1; };
    kicklimit::Start(si);
    Check(Logged("(first: v2.02 RVA 45BA588)"), "DLC2 exe with a missing address refused");
    Check(kicklimit::SetTuning("KL_Div", "4", rep, sizeof rep) && strstr(rep, "not applied") && limit == 256, "refused while the gate is closed");
    gamerva::g_sitesMissing = nullptr;
    // other bytes at a checked place: refused, and live control cannot write either
    kicklimit::Start(si);
    Check(Logged("layout check FAILED"), "layout check");
    Check(kicklimit::SetTuning("KL_Div", "4", rep, sizeof rep) && strstr(rep, "not applied") && limit == 256, "refused after a failed layout check");
    memcpy(img + 0x418F90, kBusy, sizeof kBusy);
    kicklimit::Start(si);
    Check(Logged("BKS: KL_Div 0 at boot (live: Tuning.KL_Div)"), "started for live control");
    // stock 256 -> /4 = 64; engine rewrite 300 -> 75 re-asserted; /64 -> clamp 16; 0 -> engine value back
    Check(kicklimit::SetTuning("KL_Div", "4", rep, sizeof rep) && limit == 64, "KL_Div 4 -> 64");
    kicklimit::Status(stock, div);
    Check(stock == 256 && div == 4, "status");
    limit = 300;
    Sleep(400);
    Check(limit == 75 && Logged("BKS: KL: engine set CmdFlushLimit 300 (was stock 256, KL wrote 64)"), "engine rewrite 300 -> 75");
    Check(kicklimit::SetTuning("KL_Div", "64", rep, sizeof rep) && limit == 16, "KL_Div 64 -> clamp 16");
    Check(kicklimit::SetTuning("KL_Div", "0", rep, sizeof rep) && limit == 300, "KL_Div 0 -> engine value 300");
    Check(kicklimit::SetTuning("KL_Div", "99", rep, sizeof rep) && strstr(rep, "must be") && limit == 300, "KL_Div 99 refused");
    Check(!kicklimit::SetTuning("PP_Period", "4", rep, sizeof rep), "other keys not claimed");
    // from the ini, without live control
    sink.live_control = 0;
    WritePrivateProfileStringW(L"Tuning", L"KL_Div", L"2", ini);
    kicklimit::Start(si);
    Sleep(400);
    Check(limit == 150 && Logged("BKS: KL_Div 2 at boot"), "KL_Div 2 from the ini -> 150");
    DeleteFileW(ini);
    printf(fails ? "FAILED (%d)\n" : "ALL PASSED\n", fails);
    return fails ? 1 : 0;
}
