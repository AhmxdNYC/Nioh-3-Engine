// extraperf_harness.cpp - offline tests of src/extraperf.cpp / .asm (1.7.59 Extra performance). Built and run by
// tests/run_extraperf_harness.py; prints ALL PASSED. No game: a fake RenderConfig S, a fake LOD object, fake engine callees.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cmath>
#include <cstdio>
#include <algorithm>
#include <cstring>
#include <vector>

#include "../../perf/extraperf.h"
#include "../../perf/xssr_calc.h"

extern "C" float fxSimProbe(float v);   // extraperf_harness.asm
extern "C" float fxDrawProbe(float v);
// XPRT even thinning probes: 0 kept, 1 skipped (jb target), 2 rax changed
extern "C" int fxKeepProbeA(int flag, int budget, int running, uint64_t remain, uint64_t item);
extern "C" int fxKeepProbeB(int flag, int budget, int running, uint64_t remain, uint64_t item);
extern "C" int fxKeepProbeC(int flag, int budget, int running, uint64_t remain, uint64_t item);
extern "C" int fxKeepProbeD(int flag, int budget, int running, uint64_t remain, uint64_t item);
extern "C" float pamProbe(float count, float dt, float* acc);  // #151195 caveParticleSpawn driver
extern "C" float pamScaled;
extern "C" int pamTick(float count, float dt, float* acc);  // PAM1 + game truncation + PAM2
extern "C" int charLodProbe(float limit, float cam);  // xmm0 limit, xmm1 camera; returns 1 visible, 2 culled
extern "C" float charLodScaled;
extern "C" void* propProbe(void* dst, const void* src, size_t n, uint32_t key);

static int g_fail = 0;
#define CHECK(c, ...)                                  \
    do {                                               \
        if (!(c)) {                                    \
            ++g_fail;                                  \
            printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
        }                                              \
    } while (0)

static std::vector<uint8_t> S(0x2200, 0xCD);
static void setI(uint32_t off, int v) { memcpy(&S[off], &v, 4); }
static void setF(uint32_t off, float v) { memcpy(&S[off], &v, 4); }
static int getI(uint32_t off) { int v; memcpy(&v, &S[off], 4); return v; }
static float getF(uint32_t off) { float v; memcpy(&v, &S[off], 4); return v; }
static bool approx(float a, float b) { return std::fabs(a - b) <= 1e-4f * (1.0f + std::fabs(b)); }

// the engine's per-tick refill (env + ApplyGraphicsSettings at HIGH-ish settings)
static void refill() {
    setI(0x410, 256); setI(0x40C, 32);
    setI(0x13DC, 160); setI(0x13E0, 64); setF(0x1398, 1.0f);
    setF(0xAF4, 50000.0f); setF(0xAF8, 25000.0f); setI(0xB44, 4);
    setF(0x1970, 2000.0f); setF(0x1978, 0.5f);
    setI(0x12F4, 7); setI(0x12F8, 2); setF(0x12D8, 1.75f);
    setI(0x188C, 1); setI(0x1700, 1); setF(0x30, 1.0f);
    setI(0x107C, 24); setF(0x1F58, 0.8f);  // #67772 RLR ray steps (ApplySsrQuality scales it every tick), FSR sharpness
    setF(0x19AC, 1.0f); setF(0x19B0, 0.9f); setF(0x19B4, 0.8f); setF(0x19B8, 1.0f);  // EffectColorScaler (a scene's tint)
    setF(0x16C0, 0.6f);  // RadialBlurAmount
}
static const uint32_t kFields[] = {0x410, 0x40C, 0x13DC, 0x13E0, 0x1398, 0xAF4, 0xAF8, 0xB44, 0x1970, 0x1978,
                                   0x12F4, 0x12F8, 0x12D8, 0x188C, 0x1700, 0x30, 0x107C, 0x1F58,
                                   0x19AC, 0x19B0, 0x19B4, 0x19B8, 0x16C0};
static bool isField(uint32_t o) {
    for (uint32_t f : kFields)
        if (o >= f && o < f + 4) return true;
    return false;
}

// fake engine callees
static const float kGiTable[4] = {0.6f, 0.5f, 0.35f, 0.6f};
static float g_giOverride = -1.0f;
extern "C" float fakeGiLookup(int which) { return g_giOverride >= 0 ? g_giOverride : kGiTable[which & 3]; }
static void* g_lodCtx = nullptr;
static bool g_lodWrite = true;
extern "C" void fakeApplyLod(uint8_t* obj, void* ctx) {
    g_lodCtx = ctx;
    if (!g_lodWrite) return;  // camera node not found: the engine leaves the 8 floats as they were
    const float v[8] = {2, 2, 2, 8, 0, 2, 2, 2};
    memcpy(obj + 0xA108, v, sizeof v);
}

// #67206 fake RenderDimsGet 5AC428: writes {w, h}, returns the out pointer (as the original)
static uint32_t g_dimW = 960, g_dimH = 540;
extern "C" uint64_t* fakeRenderDims(uint64_t* out) {
    *out = ((uint64_t)g_dimH << 32) | g_dimW;
    return out;
}
extern "C" float fakeRdDist() { return 200.0f; }
// #67772 fake RLR parameter-object lookup 2386FC(table, key) and the manager global ([g]+off = table; off from the game's bytes, SsrTableOffset)
static uint8_t g_rlrObj[0x100];
static uint8_t g_mgr[0x600];
static void* g_mgrPtr = g_mgr;
static uint32_t g_lastKey = 0;
static void* g_lastTable = nullptr;
extern "C" void* fakeSsrLookup(void* table, uint32_t key) {
    g_lastKey = key;
    g_lastTable = table;
    return key == 0xEF3D849Du ? g_rlrObj : nullptr;
}
extern "C" void* fakePropCopy(void* dst, const void* src, size_t n) {
    memcpy(dst, src, n);
    return dst;
}

int main() {
    using namespace extraperf;
    // ---- configure from a temp ini
    wchar_t ini[MAX_PATH], dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    GetTempFileNameW(dir, L"xp", 0, ini);
    WritePrivateProfileStringW(L"ExtraPerf", L"Enabled", L"1", ini);
    WritePrivateProfileStringW(L"ExtraPerf", L"RenderDistance", L"0.70", ini);
    WritePrivateProfileStringW(L"ExtraPerf", L"XCLD", L"9", ini);  // out of range -> 0
    WritePrivateProfileStringW(L"ExtraPerf", L"XGI", L"2", ini);
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini);
    StartInfo si;
    si.iniPath = ini;
    si.log = [](const char*, ...) {};
    Configure(si);
    CHECK(Wanted(), "Enabled = 1 not read");
    CHECK(Level(kClouds) == 0 && Level(kGi) == 2, "ini levels: XCLD %d XGI %d", Level(kClouds), Level(kGi));
    // merged Particles: an older ini's ParticleAmount and XPRT -> the stronger level
    {
        struct M { const wchar_t* xprt; const wchar_t* pam; int want; };
        const M ms[] = {{L"0", L"100", 0}, {L"1", L"50", 2}, {L"3", L"75", 3}, {L"0", L"75", 1}, {L"4", L"100", 4}, {L"0", L"60", 2}};
        for (const M& m : ms) {
            WritePrivateProfileStringW(L"ExtraPerf", L"XPRT", m.xprt, ini);
            WritePrivateProfileStringW(L"ExtraPerf", L"ParticleAmount", m.pam, ini);
            WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini);
            Configure(si);
            CHECK(Level(kParticles) == m.want && PamPct() == PamPctForLevel(m.want), "ini XPRT %ls + ParticleAmount %ls -> level %d (want %d)",
                  m.xprt, m.pam, Level(kParticles), m.want);
        }
        WritePrivateProfileStringW(L"ExtraPerf", L"XPRT", nullptr, ini);
        WritePrivateProfileStringW(L"ExtraPerf", L"ParticleAmount", nullptr, ini);
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini);
        Configure(si);
    }
    WritePrivateProfileStringW(L"ExtraPerf", L"Preset", L"2", ini);
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini);
    Configure(si);
    CHECK(MatchPreset() == kPresetPotato, "ini Preset = 2 did not load Potato (%d)", MatchPreset());
    CHECK(RdPct() == 70, "Preset = 2 clobbered RenderDistance (%d)", RdPct());
    // #67772: Preset = 5 loads Extreme HQ (no XRES); XSHARP is read after the preset (Extreme + sharpen arm); XFOGS / XSSR keys
    WritePrivateProfileStringW(L"ExtraPerf", L"Preset", L"5", ini);
    WritePrivateProfileStringW(L"ExtraPerf", L"XSHARP", L"4", ini);
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini);
    Configure(si);
    CHECK(MatchPreset() == kPresetExtremeHQ && ResLevel() == 0, "ini Preset = 5: match %d XRES %d", MatchPreset(), ResLevel());
    CHECK(Level(kGi) == 3 && Level(kClouds) == 2 && Level(kShadowFilter) == 1 && Level(kFogScale) == 1 && Level(kSsr) == 1 &&
              Level(kFog) == 0 && Level(kAO) == 0 && Level(kRetiredPost) == 0 && Level(kGeometry) == 0 && Level(kParticles) == 0,
          "Extreme HQ levels");
    CHECK(SharpLevel() == 4, "XSHARP = 4 with Preset = 5 -> %d", SharpLevel());
    WritePrivateProfileStringW(L"ExtraPerf", L"Preset", L"4", ini);
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini);
    Configure(si);
    CHECK(MatchPreset() == kPresetExtreme && ResLevel() == 3 && SharpLevel() == 4, "Preset = 4 + XSHARP = 4: match %d XRES %d sharp %d",
          MatchPreset(), ResLevel(), SharpLevel());
    // #150301 / #151155 / #897: Preset = 6 Handheld Performance = Extreme levels + XSSR 1 + XRES 3 + VRS 70 + SkipRenewFilter
    WritePrivateProfileStringW(L"ExtraPerf", L"Preset", L"6", ini);
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini);
    Configure(si);
    CHECK(MatchPreset() == kPresetHandheld && ResLevel() == 3, "ini Preset = 6: match %d XRES %d", MatchPreset(), ResLevel());
    CHECK(Level(kSsr) == 1 && Level(kGi) == 4 && Level(kFog) == 2 && Level(kAO) == 1 && Level(kRetiredPost) == 0, "Handheld Performance levels");
    CHECK(SkipRenewFilterLevel() == 1, "Preset 6 SkipRenewFilter should be 1, got %d", SkipRenewFilterLevel());
    CHECK(PresetWantsWorldShading(kPresetHandheld) && !PresetWantsWorldShading(kPresetExtreme), "Handheld World shading flag");
    CHECK(kHandheldVrsWide == 70, "#151155 Handheld VRS must keep glitter guard + chars sharp (70), got %d", kHandheldVrsWide);
    CHECK(strcmp(PresetName(kPresetHandheld), "Handheld Performance") == 0, "preset 6 name");
    // #897: Preset = 7 Handheld Balanced = Optimized + XSSR 1 + VRS 70 + SkipRenewFilter, NO XRES (sharp native res)
    WritePrivateProfileStringW(L"ExtraPerf", L"Preset", L"7", ini);
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini);
    Configure(si);
    CHECK(MatchPreset() == kPresetHandheldBalanced && ResLevel() == 0, "ini Preset = 7: match %d XRES %d", MatchPreset(), ResLevel());
    CHECK(Level(kSsr) == 1 && Level(kGi) == 3 && Level(kRetiredPost) == 0 && SkipRenewFilterLevel() == 1, "Handheld Balanced levels");
    CHECK(PresetWantsWorldShading(kPresetHandheldBalanced), "Handheld Balanced World shading flag");
    CHECK(strcmp(PresetName(kPresetHandheldBalanced), "Handheld Balanced") == 0, "preset 7 name");
    // #897: Preset = 8 Handheld 60 = Handheld Performance + XRES 4 (0.6x) + RenderDistance 0.70 + VRS 70 + SkipRenewFilter
    WritePrivateProfileStringW(L"ExtraPerf", L"RenderDistance", L"1.00", ini);
    WritePrivateProfileStringW(L"ExtraPerf", L"Preset", L"8", ini);
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini);
    Configure(si);
    CHECK(MatchPreset() == kPresetHandheld60 && ResLevel() == 4, "ini Preset = 8: match %d XRES %d", MatchPreset(), ResLevel());
    CHECK(RdPct() == 70 && SkipRenewFilterLevel() == 1, "Preset 8 RD %d SkipRenewFilter %d", RdPct(), SkipRenewFilterLevel());
    CHECK(PresetWantsWorldShading(kPresetHandheld60), "Handheld 60 World shading flag");
    CHECK(strcmp(PresetName(kPresetHandheld60), "Handheld 60 (max fps)") == 0, "preset 8 name");
    ApplyPreset(kPresetExtreme);
    CHECK(MatchPreset() == kPresetExtreme && RdPct() == 100 && SkipRenewFilterLevel() == 0, "Extreme after Handheld 60: match %d RD %d renew %d",
          MatchPreset(), RdPct(), SkipRenewFilterLevel());
    WritePrivateProfileStringW(L"ExtraPerf", L"RenderDistance", L"0.70", ini);
    WritePrivateProfileStringW(L"ExtraPerf", L"Preset", L"0", ini);
    WritePrivateProfileStringW(L"ExtraPerf", L"XSHARP", L"9", ini);  // out of range -> 0
    WritePrivateProfileStringW(L"ExtraPerf", L"XFOGS", L"2", ini);
    WritePrivateProfileStringW(L"ExtraPerf", L"XSSR", L"2", ini);
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini);
    Configure(si);
    CHECK(SharpLevel() == 0 && Level(kFogScale) == 2 && Level(kSsr) == 2, "ini XSHARP 9 / XFOGS 2 / XSSR 2: %d %d %d", SharpLevel(),
          Level(kFogScale), Level(kSsr));
    CHECK(strcmp(PresetName(kPresetExtremeHQ), "Extreme HQ (native res)") == 0, "preset 5 name");
    DeleteFileW(ini);
    for (int o = 0; o < Count(); ++o) {
        CHECK(Key(o)[0] == 'X' || (o == kRetiredPost && !Key(o)[0]), "key %d", o);  // kRetiredPost: CamKi's own since 2.0.28
        for (int l = 0; l < Levels(o); ++l) CHECK(LevelName(o, l)[0] != '?', "%s level %d has no name", Key(o), l);
    }
    ApplyPreset(kPresetGame);
    CHECK(MatchPreset() == kPresetGame, "game preset");
    CHECK(!AnyAvailable(), "nothing installed yet");

    // ---- render-config fields (RCO)
    SetRcoInstalled();
    refill();
    std::vector<uint8_t> before = S;
    ApplyS(S.data());
    CHECK(S == before, "all levels 0 changed S");

    SetLevel(kClouds, 2);
    ApplyS(S.data());
    CHECK(getI(0x410) == 64 && getI(0x40C) == 16, "XCLD 2: %d / %d", getI(0x410), getI(0x40C));
    ApplyS(S.data());  // no refill: must not compound / change
    CHECK(getI(0x410) == 64 && getI(0x40C) == 16, "XCLD 2 again: %d / %d", getI(0x410), getI(0x40C));
    SetLevel(kClouds, 0);
    ApplyS(S.data());
    CHECK(getI(0x410) == 256 && getI(0x40C) == 32, "XCLD off without refill must restore: %d / %d", getI(0x410), getI(0x40C));

    SetLevel(kShadowDist, 1);
    refill();
    ApplyS(S.data());
    CHECK(approx(getF(0xAF4), 30000) && approx(getF(0xAF8), 15000), "XSHD 1: %f / %f", getF(0xAF4), getF(0xAF8));
    ApplyS(S.data());
    ApplyS(S.data());
    CHECK(approx(getF(0xAF4), 30000), "XSHD compounded without refill: %f", getF(0xAF4));
    refill();
    ApplyS(S.data());
    CHECK(approx(getF(0xAF4), 30000), "XSHD after refill: %f", getF(0xAF4));
    refill();  // engine refilled, then switch off: stays the engine's value
    SetLevel(kShadowDist, 0);
    ApplyS(S.data());
    CHECK(approx(getF(0xAF4), 50000), "XSHD off after refill: %f", getF(0xAF4));

    // ParticleVisibility: EffectColorScaler r g b a x pct from the engine's value; no compounding; 100 gives it back
    {
        CHECK(SnapPvis(100) == 100 && SnapPvis(75) == 60 && SnapPvis(50) == 60 && SnapPvis(25) == 35 && SnapPvis(15) == 15 &&
                  SnapPvis(0) == 5, "SnapPvis table");
        SetPvisPct(35);
        refill();
        ApplyS(S.data());
        CHECK(approx(getF(0x19AC), 0.35f) && approx(getF(0x19B0), 0.315f) && approx(getF(0x19B4), 0.28f) && approx(getF(0x19B8), 0.35f),
              "PVIS 35: %f %f %f %f", getF(0x19AC), getF(0x19B0), getF(0x19B4), getF(0x19B8));
        CHECK(approx(getF(0x16C0), 0.21f), "PVIS 35 radial blur: %f", getF(0x16C0));
        ApplyS(S.data());
        ApplyS(S.data());
        CHECK(approx(getF(0x19B8), 0.35f), "PVIS compounded without refill: %f", getF(0x19B8));
        StepPvis(-1);
        StepPvis(-1);
        refill();
        ApplyS(S.data());
        CHECK(PvisPct() == 5 && approx(getF(0x19AC), 0.05f) && approx(getF(0x19B8), 0.05f), "PVIS 5: %f", getF(0x19B8));
        StepPvis(-1);
        CHECK(PvisPct() == 5, "PVIS floor 5: %d", PvisPct());
        StepPvis(+1);
        StepPvis(+1);
        StepPvis(+1);
        CHECK(PvisPct() == 60, "PVIS step up: %d", PvisPct());
        StepPvis(0);
        ApplyS(S.data());  // no refill since the last write: the engine value comes back
        CHECK(PvisPct() == 100 && approx(getF(0x19AC), 1.0f) && approx(getF(0x19B0), 0.9f) && approx(getF(0x19B8), 1.0f) &&
                  approx(getF(0x16C0), 0.6f),
              "PVIS off: %f %f", getF(0x19AC), getF(0x19B0));
        ApplyPreset(kPresetExtreme);
        CHECK(PvisPct() == 100, "a preset moved ParticleVisibility to %d", PvisPct());
        ApplyPreset(kPresetGame);
        // ParticleSize: snapped levels, steps, floor, A = back to 100; no RenderConfig field is touched
        CHECK(SnapPsize(100) == 100 && SnapPsize(85) == 80 && SnapPsize(60) == 60 && SnapPsize(45) == 40 && SnapPsize(0) == 25,
              "SnapPsize table");
        const std::vector<uint8_t> psBefore(S.begin(), S.end());
        SetPsizePct(60);
        ApplyS(S.data());
        CHECK(PsizePct() == 60 && std::equal(psBefore.begin(), psBefore.end(), S.begin()), "PSIZE 60 touched S");
        StepPsize(-1); StepPsize(-1); StepPsize(-1);
        CHECK(PsizePct() == 25, "PSIZE floor 25: %d", PsizePct());
        StepPsize(+1);
        CHECK(PsizePct() == 40, "PSIZE step up: %d", PsizePct());
        PublishParticleLook();  // no Core.dll in the harness: writes nothing, never crashes (audit #2: ctx keys, no export)
        StepPsize(0);
        ApplyPreset(kPresetExtreme);
        CHECK(PsizePct() == 100, "a preset moved ParticleSize to %d", PsizePct());
        ApplyPreset(kPresetGame);
    }

    SetLevel(kFog, 3);
    refill();
    ApplyS(S.data());
    CHECK(getI(0x13DC) == 0 && getI(0x13E0) == 0 && getF(0x1398) == 0.0f, "XFOG 3 (off)");
    SetLevel(kFog, 1);
    ApplyS(S.data());  // no refill: base stays the engine's 160 / 64, scatter restored
    CHECK(getI(0x13DC) == 64 && getI(0x13E0) == 24 && getF(0x1398) == 1.0f, "XFOG 3 -> 1: %d %d %f", getI(0x13DC), getI(0x13E0),
          getF(0x1398));
    setI(0x13DC, 80); setI(0x13E0, 32);  // the game at VOLUMETRIC LIGHT
    ApplyS(S.data());
    CHECK(getI(0x13DC) == 64 && getI(0x13E0) == 24, "XFOG 1 at LIGHT");
    setI(0x13DC, 0); setI(0x13E0, 0);  // the game at LIGHTEST: never raised
    ApplyS(S.data());
    CHECK(getI(0x13DC) == 0 && getI(0x13E0) == 0, "XFOG must never raise the game's value");
    SetLevel(kFog, 0);

    SetLevel(kShadowFilter, 2);
    SetLevel(kTerrain, 3);
    SetLevel(kAO, 1);
    SetLevel(kRetiredPost, 2);  // camera effects off is CamKi's own since 2.0.28: the retired slot never writes
    refill();
    ApplyS(S.data());
    CHECK(getI(0xB44) == 1, "XSHF 2");
    CHECK(approx(getF(0x1970), 400) && approx(getF(0x1978), 0.1f), "XTER 3: %f %f", getF(0x1970), getF(0x1978));
    CHECK(getI(0x12F4) == 0 && getI(0x12F8) == 0 && getF(0x12D8) == 0.0f, "XAO");
    CHECK(Level(kRetiredPost) == 0 && !Available(kRetiredPost) && Key(kRetiredPost)[0] == 0, "retired XPOST slot");
    CHECK(getI(0x188C) == 1 && getI(0x1700) == 1 && getF(0x30) == 1.0f, "EngineFix no longer writes motion blur / DOF / bloom");
    // #67772 XFOGS: proportional grid, XFOG wins, never raised, 0 stays 0, restore
    SetLevel(kFogScale, 1);
    refill();
    ApplyS(S.data());
    CHECK(getI(0x13DC) == 120 && getI(0x13E0) == 48, "XFOGS 1 160x64 -> %dx%d", getI(0x13DC), getI(0x13E0));
    ApplyS(S.data());  // no refill: no compounding
    CHECK(getI(0x13DC) == 120 && getI(0x13E0) == 48, "XFOGS 1 compounded: %dx%d", getI(0x13DC), getI(0x13E0));
    SetLevel(kFogScale, 2);
    refill();
    ApplyS(S.data());
    CHECK(getI(0x13DC) == 80 && getI(0x13E0) == 32 && getF(0x1398) == 1.0f, "XFOGS 2: %dx%d", getI(0x13DC), getI(0x13E0));
    setI(0x13DC, 20); setI(0x13E0, 10);  // tiny grid: floor 16 x 8
    ApplyS(S.data());
    CHECK(getI(0x13DC) == 16 && getI(0x13E0) == 8, "XFOGS floor: %dx%d", getI(0x13DC), getI(0x13E0));
    setI(0x13DC, 0); setI(0x13E0, 0);  // LIGHTEST (fog off) stays off
    ApplyS(S.data());
    CHECK(getI(0x13DC) == 0 && getI(0x13E0) == 0, "XFOGS raised fog-off to %dx%d", getI(0x13DC), getI(0x13E0));
    SetLevel(kFog, 1);
    refill();
    ApplyS(S.data());
    CHECK(getI(0x13DC) == 64 && getI(0x13E0) == 24, "XFOG must win over XFOGS: %dx%d", getI(0x13DC), getI(0x13E0));
    SetLevel(kFog, 0);
    SetLevel(kFogScale, 0);
    ApplyS(S.data());  // no refill: engine value back
    CHECK(getI(0x13DC) == 160 && getI(0x13E0) == 64, "XFOGS off did not restore: %dx%d", getI(0x13DC), getI(0x13E0));
    // #67772 XSSR without the lookup: level 1 changes no S field, level 2 halves the ray steps
    SetLevel(kSsr, 1);
    refill();
    ApplyS(S.data());
    CHECK(getI(0x107C) == 24, "XSSR 1 touched the ray steps: %d", getI(0x107C));
    SetLevel(kSsr, 2);
    refill();
    ApplyS(S.data());
    CHECK(getI(0x107C) == 12, "XSSR 2 steps 24 -> %d", getI(0x107C));
    SetLevel(kSsr, 0);
    ApplyS(S.data());
    CHECK(getI(0x107C) == 24, "XSSR off did not restore the steps: %d", getI(0x107C));
    // #67772 XSHARP: constant sharpness, game value back at 0, engine refill (FsrConfigApply) becomes the base
    for (int l = 0; l < kSharpLevels; ++l) CHECK(SharpName(l)[0] != '?', "XSHARP level %d has no name", l);
    SetSharpLevel(5);
    refill();
    ApplyS(S.data());
    CHECK(getF(0x1F58) == 1.0f, "XSHARP 5 -> %f", getF(0x1F58));
    SetSharpLevel(1);
    ApplyS(S.data());
    CHECK(getF(0x1F58) == 0.0f, "XSHARP 1 -> %f", getF(0x1F58));
    SetSharpLevel(3);
    ApplyS(S.data());
    CHECK(getF(0x1F58) == 0.5f, "XSHARP 3 -> %f", getF(0x1F58));
    SetSharpLevel(0);
    ApplyS(S.data());
    CHECK(getF(0x1F58) == 0.8f, "XSHARP 0 did not give back the game's 0.8: %f", getF(0x1F58));
    SetSharpLevel(99);
    CHECK(SharpLevel() == kSharpLevels - 1, "XSHARP clamp");
    SetSharpLevel(0);
    ApplyS(S.data());
    for (uint32_t o = 0; o < S.size(); ++o)
        if (!isField(o) && S[o] != 0xCD) {
            CHECK(false, "byte S+%X outside the fields was written", o);
            break;
        }
    ApplyPreset(kPresetGame);
    ApplyS(S.data());  // no refill: everything back to the engine values
    std::vector<uint8_t> want = S;
    refill();
    CHECK(S == want, "game preset without refill did not restore every field");

    // ---- #67772 XSSR table offset from ApplySsrQuality's own bytes (first 20 bytes at the site, copied from the dumps:
    // v2.02 6AA7C106 RVA 39B0F7, 3.00.01 6B1FC343 / 3.00.02 6B223E95 RVA 2CA71F)
    {
        const uint8_t v202[20] = {0x48, 0x8B, 0x0D, 0x12, 0xE8, 0x3B, 0x04, 0xBA, 0x9D, 0x84, 0x3D, 0xEF, 0x48, 0x8B, 0x89, 0x30, 0x05, 0x00, 0x00, 0xE8};
        const uint8_t v30001[20] = {0x48, 0x8B, 0x0D, 0xFA, 0x19, 0xBF, 0x04, 0xBA, 0x9D, 0x84, 0x3D, 0xEF, 0x48, 0x8B, 0x89, 0x38, 0x05, 0x00, 0x00, 0xE8};
        const uint8_t v30002[20] = {0x48, 0x8B, 0x0D, 0xFA, 0x29, 0xBF, 0x04, 0xBA, 0x9D, 0x84, 0x3D, 0xEF, 0x48, 0x8B, 0x89, 0x38, 0x05, 0x00, 0x00, 0xE8};
        CHECK(SsrTableOffset(v202) == 0x530, "SsrTableOffset v2.02 = %X", SsrTableOffset(v202));
        CHECK(SsrTableOffset(v30001) == 0x538, "SsrTableOffset 3.00.01 = %X", SsrTableOffset(v30001));
        CHECK(SsrTableOffset(v30002) == 0x538, "SsrTableOffset 3.00.02 = %X", SsrTableOffset(v30002));
        CHECK(SsrTableOffset(nullptr) == 0, "SsrTableOffset(null)");
        uint8_t b[20];
        const int bad[] = {0, 2, 7, 11, 14, 19};  // each byte the check pins
        for (int i : bad) {
            memcpy(b, v30002, sizeof b);
            b[i] ^= 0x01;
            CHECK(SsrTableOffset(b) == 0, "SsrTableOffset accepted a changed byte %d", i);
        }
        const uint32_t odd[] = {0x0, 0x531, 0x534, 0x10000, 0xFFFFFFF8u};  // 0, unaligned, out of range, negative
        for (uint32_t d : odd) {
            memcpy(b, v30002, sizeof b);
            memcpy(b + 15, &d, 4);
            CHECK(SsrTableOffset(b) == 0, "SsrTableOffset accepted disp %X", d);
        }
    }
    SetSsrInstalled(&g_mgrPtr, (uintptr_t)&fakeSsrLookup, 0);
    CHECK(!SsrFlagAvailable(), "SSR flag available with no table offset");
    // the table is read at the offset the game's bytes gave, never at a fixed one: a decoy sits at the other build's offset
    for (uint32_t off : {0x530u, 0x538u}) {
        *reinterpret_cast<void**>(g_mgr + 0x530) = &g_mgr[0x20];
        *reinterpret_cast<void**>(g_mgr + 0x538) = &g_mgr[0x20];
        *reinterpret_cast<void**>(g_mgr + off) = &g_mgr[0x10];
        SetSsrInstalled(&g_mgrPtr, (uintptr_t)&fakeSsrLookup, off);
        memset(g_rlrObj, 0xAB, sizeof g_rlrObj);
        *reinterpret_cast<uint32_t*>(g_rlrObj + 0xB8) = 0;
        g_lastTable = nullptr;
        SetLevel(kSsr, 1);
        refill();
        ApplyS(S.data());
        CHECK(g_lastTable == &g_mgr[0x10], "XSSR +%X: lookup table %p (want %p)", off, g_lastTable, (void*)&g_mgr[0x10]);
        CHECK(*reinterpret_cast<uint32_t*>(g_rlrObj + 0xB8) == 1u, "XSSR +%X: half-size flag not set", off);
        SetLevel(kSsr, 0);
        ApplyS(S.data());
    }

    // ---- #67772 XSSR half-size flag through the (fake) engine lookup (3.00.01 / 3.00.02 layout: table at +0x538)
    *reinterpret_cast<void**>(g_mgr + 0x530) = &g_mgr[0x20];
    *reinterpret_cast<void**>(g_mgr + 0x538) = &g_mgr[0x10];
    SetSsrInstalled(&g_mgrPtr, (uintptr_t)&fakeSsrLookup, 0x538);
    CHECK(SsrFlagAvailable(), "SSR flag not available after SetSsrInstalled");
    memset(g_rlrObj, 0xAB, sizeof g_rlrObj);
    *reinterpret_cast<uint32_t*>(g_rlrObj + 0xB8) = 0;  // the game at SSR HIGH: full size
    SetLevel(kSsr, 1);
    refill();
    ApplyS(S.data());
    CHECK(*reinterpret_cast<uint32_t*>(g_rlrObj + 0xB8) == 1u, "XSSR 1 did not set the half-size flag");
    CHECK(g_lastKey == 0xEF3D849Du && g_lastTable == &g_mgr[0x10], "XSSR lookup args: key %08X table %p", g_lastKey, g_lastTable);
    CHECK(g_rlrObj[0xB7] == 0xAB && g_rlrObj[0xBC] == 0xAB, "XSSR wrote outside +B8");
    CHECK(getI(0x107C) == 24, "XSSR 1 steps");
    *reinterpret_cast<uint32_t*>(g_rlrObj + 0xB8) = 0;  // the engine rewrites it each tick
    SetLevel(kSsr, 0);
    ApplyS(S.data());
    CHECK(*reinterpret_cast<uint32_t*>(g_rlrObj + 0xB8) == 0u, "XSSR 0 still writes the flag");
    g_mgrPtr = nullptr;  // manager not created yet: no lookup, no crash
    SetLevel(kSsr, 1);
    ApplyS(S.data());
    g_mgrPtr = g_mgr;
    SetLevel(kSsr, 0);
    ApplyS(S.data());
    // Extreme HQ through ApplyS: native-res pieces only
    ApplyPreset(kPresetExtremeHQ);
    refill();
    ApplyS(S.data());
    CHECK(getI(0x410) == 64 && getI(0x13DC) == 120 && getI(0x13E0) == 48 && getI(0xB44) == 2 && getI(0x12F4) == 7 &&
              getI(0x188C) == 1 && getF(0x30) == 1.0f && approx(getF(0xAF4), 50000.0f) && getF(0x1398) == 1.0f,
          "Extreme HQ fields: clouds %d fog %dx%d taps %d ao %d mb %d", getI(0x410), getI(0x13DC), getI(0x13E0), getI(0xB44),
          getI(0x12F4), getI(0x188C));
    CHECK(*reinterpret_cast<uint32_t*>(g_rlrObj + 0xB8) == 1u, "Extreme HQ: SSR half-size flag");
    ApplyPreset(kPresetGame);
    ApplyS(S.data());

    // ---- GI cave
    ep_giOrig = (uintptr_t)&fakeGiLookup;
    SetGiInstalled(ep_giOrig);
    auto gi = reinterpret_cast<float (*)(int)>(&caveGiScale);
    for (int w = 0; w < 4; ++w) CHECK(gi(w) == kGiTable[w], "XGI 0 changed scale %d", w);
    SetLevel(kGi, 2);
    for (int w = 0; w < 4; ++w) CHECK(approx(gi(w), kGiTable[w] * 0.5f), "XGI 2 scale %d = %f", w, gi(w));
    SetLevel(kGi, 3);
    g_giOverride = 0.2f;  // GI LIGHTEST IndirectOcn: 0.2 x 0.35 = 0.07 -> floor 0.1
    CHECK(approx(gi(2), 0.1f), "XGI floor: %f", gi(2));
    g_giOverride = -1.0f;
    SetLevel(kGi, 0);
    CHECK(gi(1) == kGiTable[1], "XGI back to 0");

    // ---- #67206 XRES cave (render size)
    ep_resOrig = (uintptr_t)&fakeRenderDims;
    SetResInstalled(ep_resOrig);
    auto rd = reinterpret_cast<uint64_t* (*)(uint64_t*)>(&caveRenderDims);
    uint64_t dims = 0;
    SetResLevel(0);
    CHECK(rd(&dims) == &dims && dims == ((540ull << 32) | 960), "XRES 0 changed the dims or the return value");
    SetResLevel(3);
    CHECK(rd(&dims) == &dims, "caveRenderDims must return the out pointer");
    CHECK((uint32_t)dims == 672 && (uint32_t)(dims >> 32) == 378, "XRES 3 (x0.7) 960x540 -> %ux%u", (uint32_t)dims, (uint32_t)(dims >> 32));
    g_dimW = 1281;
    g_dimH = 721;
    SetResLevel(4);
    rd(&dims);
    CHECK((uint32_t)dims == 768 && (uint32_t)(dims >> 32) == 432, "XRES 4 (x0.6) odd size -> even %ux%u", (uint32_t)dims, (uint32_t)(dims >> 32));
    g_dimW = 100;   // tiny targets are left alone
    g_dimH = 100;
    rd(&dims);
    CHECK((uint32_t)dims == 100, "XRES must not shrink a < 128 px size");
    g_dimW = 960;
    g_dimH = 540;
    rd(&dims);
    const uint64_t held = dims;
    CHECK((uint32_t)dims == 576 && (uint32_t)(dims >> 32) == 324, "XRES 4 on 960x540 -> %ux%u", (uint32_t)dims,
          (uint32_t)(dims >> 32));
    ApplyPreset(kPresetExtreme);
    CHECK(ResLevel() == 4 && PendingRes() == 3 && ResRestartNeeded() && MatchPreset() == kPresetExtreme,
          "Extreme preset must not resize live (running %d pending %d match %d)", ResLevel(), PendingRes(), MatchPreset());
    rd(&dims);
    CHECK(dims == held, "Extreme preset changed the live render size");
    CHECK(RdPct() == 70, "Extreme preset changed RenderDistance to %d", RdPct());
    ApplyPreset(kPresetRisky);
    CHECK(ResLevel() == 4 && PendingRes() == 0 && ResRestartNeeded() && MatchPreset() == kPresetRisky,
          "Risky preset must not resize live (running %d pending %d match %d)", ResLevel(), PendingRes(), MatchPreset());
    rd(&dims);
    CHECK(dims == held, "Risky preset changed the live render size");
    ApplyPreset(kPresetGame);
    rd(&dims);
    CHECK(dims == held && ResLevel() == 4 && PendingRes() == 0, "game preset changed the live render size");
    SetResLevel(0);
    CHECK(ResLevel() == 0 && PendingRes() == 0 && !ResRestartNeeded(), "SetResLevel 0 did not clear the pending scale");
    rd(&dims);
    CHECK(dims == ((540ull << 32) | 960), "SetResLevel 0 left the scale on");

    // ---- meshlet LOD cave
    std::vector<uint8_t> obj(0xA200, 0);
    ep_lodOrig = (uintptr_t)&fakeApplyLod;
    SetLodInstalled(ep_lodOrig);
    auto lod = reinterpret_cast<void (*)(uint8_t*, void*)>(&caveMeshLod);
    auto F = [&](int i) { float v; memcpy(&v, &obj[0xA108 + 4 * i], 4); return v; };
    int ctxTag = 0;
    lod(obj.data(), &ctxTag);
    CHECK(g_lodCtx == &ctxTag, "caveMeshLod did not pass rdx through");
    CHECK(F(0) == 2 && F(3) == 8 && F(4) == 0, "XLOD 0 changed the scales");
    SetLevel(kGeometry, 2);
    lod(obj.data(), &ctxTag);
    CHECK(F(0) == 4 && F(3) == 10 && F(4) == 0 && F(7) == 4, "XLOD 2: %f %f %f %f", F(0), F(3), F(4), F(7));
    g_lodWrite = false;  // engine did not write this tick: no compounding
    lod(obj.data(), &ctxTag);
    CHECK(F(0) == 4 && F(3) == 10, "XLOD compounded: %f %f", F(0), F(3));
    SetLevel(kGeometry, 0);
    lod(obj.data(), &ctxTag);
    CHECK(F(0) == 2 && F(3) == 8, "XLOD off without engine write must restore: %f %f", F(0), F(3));
    g_lodWrite = true;
    float big = 12.0f;
    SetLevel(kGeometry, 1);
    lod(obj.data(), &ctxTag);
    memcpy(&obj[0xA108], &big, 4);  // an engine value above the cap is never lowered
    ExtraPerfLodC(obj.data());
    CHECK(F(0) == 12.0f, "XLOD lowered a value above the cap: %f", F(0));
    SetLevel(kGeometry, 0);

    // ---- GPU particle caves
    float sim = -5, draw = -5;
    SetFxInstalled(&sim, &draw);
    CHECK(fxSimProbe(0.8f) == 0.8f && sim == 0.8f, "XPRT 0 sim: ret / global %f", sim);
    CHECK(fxDrawProbe(1.0f) == 1.0f && draw == 1.0f, "XPRT 0 draw %f", draw);
    SetLevel(kParticles, 2);
    CHECK(fxSimProbe(0.8f) == 0.8f && approx(sim, 0.4f), "XPRT 2 sim: register kept, global %f", sim);
    CHECK(fxDrawProbe(1.0f) == 1.0f && approx(draw, 0.5f), "XPRT 2 draw: global %f", draw);
    SetLevel(kParticles, 4);
    CHECK(fxDrawProbe(1.0f) == 1.0f && draw == 0.0f, "XPRT off: global %f", draw);
    SetLevel(kParticles, 0);

    // ---- XPRT even thinning (EPK1-4 caveFxKeepA-D)
    {
        using Probe = int (*)(int, int, int, uint64_t, uint64_t);
        const Probe probes[4] = {fxKeepProbeA, fxKeepProbeB, fxKeepProbeC, fxKeepProbeD};
        const char* names = "ABCD";
        CHECK(FxKeep16(0, 0) == 0x10000u && FxKeep16(1, 0) == 49152u && FxKeep16(2, 0) == 32768u && FxKeep16(3, 0) == 16384u &&
                  FxKeep16(4, 0) == 0u && FxKeep16(2, 1) == 0x10000u, "FxKeep16 table");
        for (int c = 0; c < 4; ++c) {
            const Probe p = probes[c];
            SetLevel(kParticles, 0);  // the engine's compare: skip when budget < running (unsigned)
            CHECK(p(1, 5, 3, 4, 0x1000) == 0 && p(1, 2, 3, 4, 0x1000) == 1, "cave %c level 0: stock compare", names[c]);
            CHECK(p(0, 0, 9, 4, 0x1000) == 0, "cave %c: a pool the engine does not cull is kept", names[c]);
            for (int lv = 1; lv <= 4; ++lv) {
                SetLevel(kParticles, lv);
                const double wantKeep = lv == 4 ? 0.0 : 1.0 - 0.25 * lv;
                int kept = 0, bad = 0;
                const int n = 4000;
                for (int i = 0; i < n; ++i) {
                    const uint64_t item = 0x7FF612340144ull + 0xF0ull * (uint64_t)i;
                    const int r = p(1, 0, 1000, 2 + (i % 7), item);  // remain >= 2: the hash decides; budget 0 ignored
                    if (r == 2) ++bad;
                    kept += r == 0;
                    CHECK(p(1, 0, 1000, 2 + (i % 7), item) == r, "cave %c: same slot, different decision", names[c]);
                }
                const double share = (double)kept / n;
                CHECK(bad == 0, "cave %c level %d: rax changed", names[c], lv);
                CHECK(share > wantKeep - 0.04 && share < wantKeep + 0.04, "cave %c level %d: kept %.3f, want %.2f", names[c], lv, share, wantKeep);
                CHECK(p(1, 0, 1000, 1, 0x7FF612340234ull) == 0, "cave %c level %d: the last group of a pool is skipped", names[c], lv);
                // a pool of 8 groups: at least one kept, never all at 25 %
                int poolKept = 0;
                for (int g = 8; g >= 1; --g) poolKept += p(1, 0, 1000, (uint64_t)g, 0x7FF6AB000144ull + 0xF0ull * (8 - g)) == 0;
                CHECK(poolKept >= 1, "cave %c level %d: an 8-group pool lost every group", names[c], lv);
            }
        }
        SetLevel(kParticles, 0);
    }

    // ---- presets
    ApplyPreset(kPresetPerformance);
    CHECK(MatchPreset() == kPresetPerformance, "Performance preset");
    CHECK(strcmp(PresetName(kPresetPerformance), "Optimized with effect visuals") == 0, "preset 1 name");
    CHECK(strcmp(PresetName(kPresetPotato), "Optimized") == 0, "preset 2 name");
    CHECK(strcmp(PresetName(-1), "custom") == 0, "custom name");
    SetLevel(kAO, 1);
    CHECK(MatchPreset() == -1, "a changed row must read 'custom'");
    ApplyPreset(kPresetGame);
    CHECK(AnyAvailable(), "installed");
    char line[1024];
    StatusLine(line, sizeof line);
    CHECK(strstr(line, "EXTRA") != nullptr, "status line: %s", line);

    // ---- #67225 Render distance caves (presets do not own this slider)
    ep_drawOrig = (uintptr_t)&fakeRdDist;
    ep_placeOrig = (uintptr_t)&fakeRdDist;
    SetRdDraw(ep_drawOrig);
    SetRdPlace(ep_placeOrig);
    auto rdDrawFn = reinterpret_cast<float (*)()>(&caveDrawLimit);
    auto rdPlaceFn = reinterpret_cast<float (*)()>(&cavePlaceDist);
    SetRdPct(100);
    CHECK(rdDrawFn() == 200.0f && rdPlaceFn() == 200.0f, "distance x1.00 changed the return");
    SetRdPct(50);
    CHECK(approx(rdDrawFn(), 100.0f) && approx(rdPlaceFn(), 100.0f), "distance x0.50: draw %f place %f", rdDrawFn(), rdPlaceFn());
    SetRdPct(100);
    CHECK(charLodProbe(100.0f, 40.0f) == 1 && approx(charLodScaled, 100.0f), "char visible x1 scaled %f", charLodScaled);
    CHECK(charLodProbe(100.0f, 150.0f) == 2, "char culled x1");
    CHECK(charLodProbe(100.0f, 100.0f) == 1, "cam == limit is still visible");
    SetRdPct(50);
    CHECK(charLodProbe(100.0f, 60.0f) == 2 && approx(charLodScaled, 50.0f), "char culled x0.50 scaled %f", charLodScaled);
    CHECK(charLodProbe(100.0f, 40.0f) == 1 && approx(charLodScaled, 50.0f), "char visible x0.50 scaled %f", charLodScaled);
    ep_propOrig = (uintptr_t)&fakePropCopy;
    SetRdProp(ep_propOrig);
    auto prop = [&](uint32_t key, const void* src, size_t n, int pct, void* out) {
        std::vector<unsigned char> keep((const unsigned char*)src, (const unsigned char*)src + n);
        SetRdPct(pct);
        void* r = propProbe(out, const_cast<void*>(src), n, key);
        CHECK(r == out, "prop cave did not return dest");
        CHECK(memcmp(src, keep.data(), n) == 0, "prop cave wrote the source");
    };
    uint32_t cm = 60000;
    uint32_t got = 0;
    prop(0xA3DAE7DAu, &cm, 4, 50, &got);
    CHECK(got == 30000, "ViewDistance cm 60000 x0.50 -> %u", got);
    uint32_t bits = 0x476A6000u;  // 60000.0f, above 500000 as a u32 so it takes the float path
    uint32_t fbits = 0;
    prop(0xA3DAE7DAu, &bits, 4, 50, &fbits);
    float fv;
    memcpy(&fv, &fbits, 4);
    CHECK(approx(fv, 30000.0f), "ViewDistance float x0.50 -> %f", fv);
    float arr[4] = {100.0f, -1.0f, 0.0f, 5000.0f};
    float arrOut[4] = {};
    prop(0x1A767A36u, arr, sizeof arr, 50, arrOut);
    CHECK(approx(arrOut[0], 50.0f) && arrOut[1] == -1.0f && arrOut[2] == 0.0f && approx(arrOut[3], 2500.0f),
          "ModelViewDistanceArray x0.50: %f %f %f %f", arrOut[0], arrOut[1], arrOut[2], arrOut[3]);
    uint32_t other = 60000;
    uint32_t otherOut = 0;
    prop(0x11111111u, &other, 4, 50, &otherOut);
    CHECK(otherOut == 60000, "unrelated hash was scaled to %u", otherOut);
    std::vector<unsigned char> oversized(1028, 1), bigOut(1028, 0);
    prop(0xA3DAE7DAu, oversized.data(), oversized.size(), 50, bigOut.data());
    CHECK(bigOut[0] == 1 && bigOut[1027] == 1, "n > 1024 was scaled");
    prop(0xA3DAE7DAu, &cm, 4, 100, &got);
    CHECK(got == 60000, "x1.00 scaled ViewDistance to %u", got);
    const int pct = RdPct();
    const int running = ResLevel();
    ApplyPreset(kPresetExtreme);
    CHECK(RdPct() == pct && ResLevel() == running && PendingRes() == 3 && ResRestartNeeded(),
          "ApplyPreset Extreme moved the running scale to %d (distance %d)", ResLevel(), RdPct());
    SetSharpLevel(2);
    ApplyPreset(kPresetExtremeHQ);
    CHECK(SharpLevel() == 2 && ResLevel() == running && PendingRes() == 0 && !ResRestartNeeded() && RdPct() == pct,
          "ApplyPreset Extreme HQ: sharp %d running %d pending %d", SharpLevel(), ResLevel(), PendingRes());
    ApplyPreset(kPresetExtreme);
    CHECK(SharpLevel() == 2 && MatchPreset() == kPresetExtreme && PendingRes() == 3 && ResLevel() == running,
          "XSHARP must not affect the preset match");
    SetSharpLevel(0);
    ApplyPreset(kPresetGame);
    SetRdPct(100);

    // ---- #151195 ParticleAmount (PAM1 + PAM2): proportional, floor of 1 per emitter, exact average, 100 % = original
    {
        float acc = 0.25f;
        SetPamPct(100);
        CHECK(pamProbe(3.0f, 0.016f, &acc) == 3.25f && pamScaled == 3.0f, "PAM 100: %f", pamScaled);
        acc = 0.25f;
        CHECK(pamTick(3.0f, 0.016f, &acc) == 3 && acc == 0.25f, "PAM 100 tick: acc %f", acc);
        acc = 0.0f;
        CHECK(pamTick(1.0f, 0.0f, &acc) == 1 && acc == 0.0f, "PAM 100 one-shot: acc %f", acc);
        SetPamPct(50);
        acc = 0.25f;
        CHECK(PamPct() == 50 && approx(pamProbe(3.0f, 0.016f, &acc), 1.75f) && approx(pamScaled, 1.5f), "PAM 50 rate: %f", pamScaled);
        acc = 0.0f;
        CHECK(pamTick(20.0f, 0.0f, &acc) == 10 && acc == 0.0f, "PAM 50 burst of 20 -> 10 (acc %f)", acc);
        // one-shot / one-tick emitters (a hit spark, a Ki pulse puff): always one particle, never 0
        acc = 0.0f;
        CHECK(pamTick(1.0f, 0.016f, &acc) == 1 && approx(acc, -0.5f), "PAM 50 single emits 1, owes 0.5 (acc %f)", acc);
        acc = 0.0f;
        CHECK(pamTick(1.0f, 0.0f, &acc) == 1, "PAM 50 burst of 1 keeps 1");
        acc = 0.0f;
        CHECK(pamTick(0.5f, 0.016f, &acc) == 0 && approx(acc, 0.25f), "PAM 50 fractional rate stays an accumulator (acc %f)", acc);
        // steady emitters: exact pattern and average at every level
        struct Case { int pct; float count; const char* pattern; };
        const Case cases[] = {{50, 1.0f, "1010101010101010"}, {75, 1.0f, "1011101110111011"}, {25, 1.0f, "1000100010001000"}};
        for (const Case& c : cases) {
            SetPamPct(c.pct);
            float a = 0.0f;
            char pat[17] = {};
            for (int t = 0; t < 16; ++t) pat[t] = (char)('0' + pamTick(c.count, 0.016f, &a));
            CHECK(strcmp(pat, c.pattern) == 0, "PAM %d%% 1/tick pattern %s (want %s)", PamPct(), pat, c.pattern);
        }
        const int pcts[] = {75, 50, 25, 10};
        const float counts[] = {1.0f, 2.0f, 3.0f, 0.3f, 7.0f};
        for (int p : pcts) {
            for (float n : counts) {
                SetPamPct(p);
                const double mul = PamPct() / 100.0;
                float a = 0.0f;
                long long total = 0;
                for (int t = 0; t < 4000; ++t) total += pamTick(n, 0.016f, &a);
                const double expect = 4000.0 * n * mul;
                CHECK(std::fabs(total - expect) <= 2.0, "PAM %d%% count %.1f: %lld in 4000 ticks (want %.0f)", PamPct(), n, total, expect);
            }
        }
        SetPamPct(75);
        acc = 0.25f;
        CHECK(PamPct() == 75 && approx(pamProbe(4.0f, 0.016f, &acc), 3.25f), "PAM 75: %f", pamScaled);
        SetPamPct(60);
        CHECK(PamPct() == 50, "PAM snaps 60 -> 50 (%d)", PamPct());
        StepPam(+1);
        CHECK(PamPct() == 75, "StepPam +1 from 50 -> %d", PamPct());
        StepPam(0);
        CHECK(PamPct() == 100, "StepPam 0 -> %d", PamPct());
        // merged "Particles": ParticleAmount is the XPRT level; Extreme's XPRT 3 is 25 % CPU too
        SetPamPct(50);
        CHECK(Level(kParticles) == 2 && PamPctForLevel(Level(kParticles)) == 50, "PAM 50 -> XPRT %d", Level(kParticles));
        SetLevel(kParticles, 4);
        CHECK(PamPct() == 10, "XPRT 4 -> PAM %d", PamPct());
        CHECK(PamLevel(100) == 0 && PamLevel(75) == 1 && PamLevel(50) == 2 && PamLevel(25) == 3 && PamLevel(10) == 4 &&
                  PamLevel(60) == 2 && PamLevel(0) == 4, "PamLevel table");
        StepPam(+1);
        CHECK(Level(kParticles) == 3, "StepPam +1 from fewest -> %d", Level(kParticles));
        ApplyPreset(kPresetExtreme);
        CHECK(PamPct() == 25, "Extreme preset: Particles CPU %d (want 25)", PamPct());
        ApplyPreset(kPresetGame);
        CHECK(PamPct() == 100, "game preset: %d", PamPct());
    }

    printf(g_fail ? "%d FAILED\n" : "ALL PASSED\n", g_fail);
    return g_fail ? 1 : 0;
}
