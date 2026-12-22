// ef_rows_gpu_scenario.h - one fixed run over the rows of the GPU page (Preset, World shading, levels, barriers), as text. Like
// ef_rows_scenario.h: ef_rows_gpu_test.cpp compares the provider with tests/golden/ef_rows_gpu.txt, written by the same run over the
// menu's own rows before they moved (2026-12-22). The levers are perf_stub.h on both sides. D = who holds the rows:
//   std::string Show(id)  std::string Help(id)  void Press(id, dir)  void Reset(id)  void Remote(id, v)  std::string Saved()
//   void File(text)  (Mod Forge writes this ini while the game runs)
#pragma once
#include <string>
#include "perf_stub.h"
inline void GpuMachine() {  // Proton with every hook found
    extraperf::g_testHooks = true;
    gpuopt::g_vrsSupportStub = 1;
    gpuopt::g_stateStub = gpuopt::State::Paused;
}
inline void GpuGone() {
    extraperf::g_testHooks = false;
    gpuopt::g_vrsSupportStub = -1;
    gpuopt::g_stateStub = gpuopt::State::Failed;
}

static const char* const kGpuIds[] = {"XPRE", "VRS", "XCLD", "XFOG", "XGI", "XSHD", "XSHF", "XLOD", "XTER", "XPRT", "XAO", "XFOGS", "XSSR", "RenderDistance",
                                      "ParticleVisibility", "ParticleSize", "XSHARP", "Barriers", "R2a", "R2b", "R1gpu"};
static const char kGpuIni[] =  // the file both runs start with
    "[ExtraPerf]\r\nPreset=0\r\nXCLD=0\r\nXFOG=0\r\nXGI=0\r\nXSHD=0\r\nXSHF=0\r\nXLOD=0\r\nXTER=0\r\nXPRT=0\r\nXAO=0\r\nXFOGS=0\r\nXSSR=0\r\n"
    "XSHARP=0\r\nXHALF=1\r\nXRES=0\r\nRenderDistance=1.00\r\nParticleAmount=100\r\nParticleVisibility=100\r\nParticleSize=100\r\nSkipRenewFilter=0\r\n"
    "[Perf]\r\nVrsCeiling=0\r\nVrsLayouts=7\r\nVrsRate=0\r\nVrsSkipSkinned=1\r\nVrsKeepCharacters=1\r\nVrsWideExclude=0\r\n"
    "[GpuOpt]\r\nBarriers=0\r\nR2a=0\r\nR2b=0\r\nR1=0\r\n";
inline std::string With(std::string text, const std::string& key, const std::string& v) {  // the same file with one other value
    const size_t a = text.find("\n" + key + "=") + key.size() + 2;
    return text.replace(a, text.find('\r', a) - a, v);
}

template <class D>
std::string GpuPage(D& d) {
    using namespace gpuopt;
    using namespace extraperf;
    std::string out;
    auto say = [&](const std::string& s) { out += s + "\n"; };
    auto live = [&] {
        const auto& v = g_vrsLiveStub;
        char b[160];
        snprintf(b, sizeof b, "live vrs %d %d %d %d %d %d calls %d", v.mode, v.layouts, v.rate, v.skip, v.keep, v.wide, g_vrsLiveCalls);
        say(b);
    };
    auto all = [&](const std::string& when) { say("== " + when); for (const char* id : kGpuIds) say(d.Show(id)); live(); };
    all("start");
    say("== help");
    for (const char* id : kGpuIds) say(d.Help(id));
    for (const char* id : kGpuIds) {
        say(std::string("== press ") + id);
        for (int dir : {0, 0, 1, 1, 1, 1, 1, 1, 1, -1, -1, -1, 0, 1, 1, 0, -1}) {
            d.Press(id, dir);
            say(std::to_string(dir) + ": " + d.Show(id));
        }
        live();
        say(d.Saved());
    }
    say("== presets");
    for (int i = 0; i < kNumPresets + 1; ++i) { d.Press("XPRE", 1); all("preset"); say(d.Saved()); }
    d.Press("XCLD", 1);
    say(d.Show("XPRE"));
    d.Press("VRS", 0);  // World shading by hand, then away from a handheld preset
    d.Press("VRS", 0);
    d.Press("XPRE", 1);
    d.Press("XPRE", -1);
    all("by hand");
    say(d.Saved());
    say("== remote");
    for (const char* id : kGpuIds)
        for (int v : {0, 1, 2, 5, 12, 40, 62, 77, 100, -1}) {
            d.Remote(id, v);
            say(std::to_string(v) + ": " + d.Show(id));
        }
    say(d.Saved());
    for (const char* id : kGpuIds) d.Reset(id);
    all("reset");
    say(d.Saved());
    for (int boot : {0, 1, 3}) {
        g_vrsBootStub = boot;
        for (int track = 0; track < 2; ++track) {
            g_vrsTrackStub = track != 0;
            for (g_vrs4x4Stub = 0; g_vrs4x4Stub < 2; ++g_vrs4x4Stub)
                for (int k = 0; k < 7; ++k) { d.Press("VRS", k ? 1 : -1); say(d.Show("VRS")); }
            for (int k = 0; k < 7; ++k) d.Press("VRS", -1);
        }
    }
    g_vrs4x4Stub = 1;
    g_testRestart = true;
    say(d.Show("XPRE"));
    g_testRestart = false;
    psotool::g_ptclStub = true;
    d.Press("ParticleSize", -1);
    say(d.Show("ParticleSize"));
    psotool::g_ptclStub = false;
    say(d.Show("ParticleSize"));
    d.Reset("ParticleSize");  // memory and file agree again
    say("== Mod Forge");
    std::string f = kGpuIni;
    for (const auto& e : {std::pair<const char*, const char*>{"Preset", "7"}, {"Preset", "0"}, {"XGI", "4"}, {"XPRT", "9"}, {"RenderDistance", "0.72"}, {"RenderDistance", "x"},
                          {"ParticleAmount", "50"}, {"ParticleVisibility", "20"}, {"ParticleSize", "61"}, {"SkipRenewFilter", "1"}, {"XSHARP", "3"}, {"Barriers", "1"}, {"Barriers", "2"},
                          {"R2b", "1"}, {"VrsCeiling", "3"}, {"VrsLayouts", "5"}, {"VrsRate", "2"}, {"VrsKeepCharacters", "0"}, {"VrsWideExclude", "70"}, {"VrsCeiling", "9"}}) {
        f = With(f, e.first, e.second);
        d.File(f);
        g_vrsLiveCalls = 0;
        all(std::string(e.first) + "=" + e.second);
    }
    d.File(kGpuIni);  // all back at once
    g_vrsLiveCalls = 0;
    all("back");
    say(d.Saved());
    say("== not usable");
    g_testHooks = false;
    for (int s : {0, -1}) {
        g_vrsSupportStub = s;
        g_stateStub = s ? State::Failed : State::Waiting;
        for (int i = 0; i < 18; ++i) say(d.Show(kGpuIds[i]) + "|" + d.Help(kGpuIds[i]));
    }
    say(d.Saved());
    return out;
}
