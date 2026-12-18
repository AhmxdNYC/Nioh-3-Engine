// shrine_reload.h - Present-thread live apply for settings written by the Shrine launcher.
// Included inside menu.cpp's anonymous namespace right after remote.h.
#pragma once
#include "shrine_live.h"

struct ShrineSnapshot {
    std::array<std::string, kConfigN> cfg;
    colorgrade::Settings look;
    vrsmenu::Values vrs;
    int rdPct = 100;
    int pamPct = 100;
    int pvisPct = 100;
    int psizePct = 100;
    int skipRenew = 0;
    bool valid = false;
};

SRWLOCK g_shrineLock = SRWLOCK_INIT;
volatile LONG g_shrinePending = 0;
ShrineSnapshot g_shrineStaged;
ShrineSnapshot g_shrineLast;
shrine_live::Watcher g_shrineWatcher;

static std::string ShrineIniStr(const wchar_t* ini, const char* sec, const char* key, const char* def) {
    wchar_t b[256] = {};
    GetPrivateProfileStringW(setting_ui::Wide(sec).c_str(), setting_ui::Wide(key).c_str(),
                             setting_ui::Wide(def).c_str(), b, 256, ini);
    std::string out;
    for (const wchar_t* p = b; *p; ++p) out.push_back(*p < 128 ? (char)*p : '?');
    return out;
}

static void ShrineReadSnapshot(const std::wstring& ini, ShrineSnapshot& out) {
    out.valid = false;
    if (ini.empty()) return;
    const wchar_t* f = ini.c_str();
    // Flush any cached Win32 INI profile view before reading fresh disk contents.
    GetPrivateProfileStringW(nullptr, nullptr, nullptr, nullptr, 0, f);
    for (int i = 0; i < kConfigN; ++i) {
        const auto& d = kConfigSettings[i];
        out.cfg[(size_t)i] = ShrineIniStr(f, d.section, d.key, d.initial);
    }
    colorgrade::Settings st;
    st.filter = (int)GetPrivateProfileIntW(L"Look", L"Filter", 0, f);
    st.saturation = (int)GetPrivateProfileIntW(L"Look", L"Saturation", 0, f);
    st.contrast = (int)GetPrivateProfileIntW(L"Look", L"Contrast", 0, f);
    st.brightness = (int)GetPrivateProfileIntW(L"Look", L"Brightness", 0, f);
    st.warmth = (int)GetPrivateProfileIntW(L"Look", L"Warmth", 0, f);
    st.sharpen = (int)GetPrivateProfileIntW(L"Look", L"Sharpen", 0, f);
    out.look = colorgrade::Sanitize(st);

    vrsmenu::Values v;
    v.mode = (int)GetPrivateProfileIntW(L"Perf", L"VrsCeiling", 0, f);
    v.layouts = (int)GetPrivateProfileIntW(L"Perf", L"VrsLayouts", 7, f);
    v.rate = (int)GetPrivateProfileIntW(L"Perf", L"VrsRate", 0, f);
    v.skip = GetPrivateProfileIntW(L"Perf", L"VrsSkipSkinned", 1, f) != 0;
    v.keep = GetPrivateProfileIntW(L"Perf", L"VrsKeepCharacters", 1, f) != 0;
    v.wide = (int)GetPrivateProfileIntW(L"Perf", L"VrsWideExclude", 0, f);
    out.vrs = vrsmenu::Clamped(v);

    wchar_t rdBuf[32] = {};
    GetPrivateProfileStringW(L"ExtraPerf", L"RenderDistance", L"1.00", rdBuf, 32, f);
    const double rd = _wtof(rdBuf);
    out.rdPct = (rd > 0.0 && std::isfinite(rd)) ? std::clamp((int)std::lround(rd * 100.0), 50, 100) : 100;
    out.pamPct = (int)GetPrivateProfileIntW(L"ExtraPerf", L"ParticleAmount", 100, f);
    out.pvisPct = extraperf::SnapPvis((int)GetPrivateProfileIntW(L"ExtraPerf", L"ParticleVisibility", 100, f));
    out.psizePct = extraperf::SnapPsize((int)GetPrivateProfileIntW(L"ExtraPerf", L"ParticleSize", 100, f));
    out.skipRenew = (int)GetPrivateProfileIntW(L"ExtraPerf", L"SkipRenewFilter", 0, f) ? 1 : 0;
    out.valid = true;
}

static void ShrineWatcherCallback(const std::wstring& iniPath, void*) {
    ShrineSnapshot snap;
    ShrineReadSnapshot(iniPath, snap);
    if (!snap.valid) return;
    AcquireSRWLockExclusive(&g_shrineLock);
    g_shrineStaged = std::move(snap);
    ReleaseSRWLockExclusive(&g_shrineLock);
    InterlockedExchange(&g_shrinePending, 1);
}

static void StartShrineWatch() {
    if (g_ini.empty()) return;
    if (GetFileAttributesW(g_ini.c_str()) == INVALID_FILE_ATTRIBUTES) {
        // Still allow watching if the parent folder exists (INI may be created later by Shrine).
        const std::wstring dir = shrine_live::DirOf(g_ini);
        if (GetFileAttributesW(dir.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    }
    ShrineReadSnapshot(g_ini, g_shrineLast);
    if (g_shrineWatcher.Start(g_ini, &ShrineWatcherCallback, nullptr))
        MLOG("Shrine live-reload bridge active (event + .shrine-reload watcher)");
}

static void StopShrineWatch() {
    g_shrineWatcher.Stop();
}

static int ParseOverlayPos(const std::string& v) {
    if (!_stricmp(v.c_str(), "TopLeft")) return 0;
    if (!_stricmp(v.c_str(), "TopRight")) return 1;
    if (!_stricmp(v.c_str(), "BottomLeft")) return 2;
    if (!_stricmp(v.c_str(), "BottomRight")) return 3;
    return -1;
}

static bool ApplyShrineLegacy(int id, const std::string& v) {
    auto& o = osd::Overlay();
    if (IsExp(id)) {
        const int e = id - kXW6;
        if (volatile uint32_t* sw = g_host.exp[e].enable) {
            const int iv = atoi(v.c_str());
            *sw = (iv == 1) ? 1u : 0u;
            g_expIni[e] = *sw ? 1 : 0;
            return true;
        }
        return false;
    }
    if (IsEp(id)) {
        const int e = id - kEp0;
        if (!extraperf::Available(e)) return false;
        extraperf::SetLevel(e, atoi(v.c_str()));
        return true;
    }
    switch (id) {
        case kVrr: case kHitStop: case kW3: case kW3Mode: case kL1: case kF1: case kWk:
            if (!Available(id)) return false;
            SetLiveBool(id, atoi(v.c_str()) != 0);
            return true;
        case kR1:
            if (!Available(kR1)) return false;
            *g_host.r1Timeout = (uint32_t)std::clamp(atoi(v.c_str()), 0, 16);
            return true;
        case kLat: {
            const int lv = atoi(v.c_str());
            if (lv < 0 || lv > 3) return false;
            o.maxLatency = lv;
            return true;
        }
        case kFps: o.fpsCounter = atoi(v.c_str()) != 0; return true;
        case kFrameTime: o.frameTime = atoi(v.c_str()) != 0; return true;
        case kSpeed: o.speed = atoi(v.c_str()) != 0; return true;
        case kPos: {
            const int p = ParseOverlayPos(v);
            if (p < 0) return false;
            o.pos = p;
            return true;
        }
        case kScale:
            o.scale = std::clamp((float)atof(v.c_str()), 0.5f, 6.0f);
            return true;
        case kOffX:
            o.offX = std::clamp(atoi(v.c_str()), -1900, 1900);
            o.offUser = true;
            return true;
        case kOffY:
            o.offY = std::clamp(atoi(v.c_str()), -1060, 1060);
            o.offUser = true;
            return true;
        case kAutoCont:
            if (!Available(kAutoCont)) return false;
            *g_host.autoContinue = atoi(v.c_str()) ? 1 : 0;
            return true;
        case kHint:
            g_cfg.pauseHint = std::clamp(atoi(v.c_str()), 0, 2);
            return true;
        case kFreeze:
            g_cfg.freezeGame = atoi(v.c_str()) != 0;
            return true;
        case kGpu:
            if (!Available(kGpu)) return false;
            gpuopt::SetBatching(atoi(v.c_str()) == 1);
            return true;
        case kGR2a: case kGR2b: case kGR1:
            if (!Available(id)) return false;
            gpuopt::SetRewrite(id - kGR2a, atoi(v.c_str()) != 0);
            return true;
        case kEpPre: {
            if (!extraperf::AnyAvailable()) return false;
            const int p = std::clamp(atoi(v.c_str()), 0, extraperf::kNumPresets - 1);
            g_selectedEpPreset = p;
            extraperf::ApplyPreset(p);
            return true;
        }
        case kSharp:
            if (!extraperf::SharpAvailable()) return false;
            extraperf::SetSharpLevel(atoi(v.c_str()));
            return true;
        default:
            return false;
    }
}

static bool LookDiffers(const colorgrade::Settings& a, const colorgrade::Settings& b) {
    return a.filter != b.filter || a.saturation != b.saturation || a.contrast != b.contrast ||
           a.brightness != b.brightness || a.warmth != b.warmth || a.sharpen != b.sharpen;
}

static bool VrsDiffers(const vrsmenu::Values& a, const vrsmenu::Values& b) {
    return a.mode != b.mode || a.layouts != b.layouts || a.rate != b.rate ||
           a.skip != b.skip || a.keep != b.keep || a.wide != b.wide;
}

static void ProcessShrineReload() {
    if (InterlockedCompareExchange(&g_shrineResyncBaseline, 0, 1) == 1) {
        // After an in-game StartSave(), sync baseline from current in-memory values so we do not echo them back.
        for (int i = 0; i < kConfigN; ++i) g_shrineLast.cfg[(size_t)i] = g_configValues.values[(size_t)i].text;
        g_shrineLast.look = g_lookCache;
        g_shrineLast.vrs = g_vrsVals;
        g_shrineLast.rdPct = extraperf::RdPct();
        g_shrineLast.pamPct = extraperf::PamPct();
        g_shrineLast.pvisPct = extraperf::PvisPct();
        g_shrineLast.psizePct = extraperf::PsizePct();
        g_shrineLast.skipRenew = extraperf::SkipRenewFilterLevel();
    }
    if (InterlockedCompareExchange(&g_shrinePending, 0, 1) != 1) return;
    if (!TryAcquireSRWLockExclusive(&g_shrineLock)) {
        InterlockedExchange(&g_shrinePending, 1);
        return;
    }
    ShrineSnapshot snap = std::move(g_shrineStaged);
    ReleaseSRWLockExclusive(&g_shrineLock);
    if (!snap.valid) return;

    const bool wasDirty = g_dirty;
    int applied = 0;
    // Pass 1: if ExtraPerf Preset changed to a non-zero preset, apply it first so individual keys can still override.
    for (int i = 0; i < kConfigN; ++i) {
        if (kConfigSettings[i].legacy == kEpPre && snap.cfg[(size_t)i] != g_shrineLast.cfg[(size_t)i]) {
            const int p = atoi(snap.cfg[(size_t)i].c_str());
            g_configValues.values[(size_t)i] = {snap.cfg[(size_t)i], false};
            if (p > 0 && ApplyShrineLegacy(kEpPre, snap.cfg[(size_t)i])) {
                ++applied;
                MLOG("Shrine live: [ExtraPerf] Preset -> %s", snap.cfg[(size_t)i].c_str());
            }
        }
    }
    // Pass 2: diff every catalog setting.
    for (int i = 0; i < kConfigN; ++i) {
        if (snap.cfg[(size_t)i] == g_shrineLast.cfg[(size_t)i]) continue;
        const auto& d = kConfigSettings[i];
        const std::string& v = snap.cfg[(size_t)i];
        g_configValues.values[(size_t)i] = {v, false};
        if (d.legacy == kEpPre && atoi(v.c_str()) > 0) continue;  // handled in Pass 1
        if (d.apply != setting_ui::Apply::NextLaunch) {
            if (d.legacy == kFreeze) {
                ApplyShrineLegacy(kFreeze, v);
            } else {
                ApplyConfigValue(i);
            }
            ++applied;
            MLOG("Shrine live: [%s] %s -> %s", d.section, d.key, v.c_str());
        } else if (d.legacy >= 0 && ApplyShrineLegacy(d.legacy, v)) {
            ++applied;
            MLOG("Shrine live: [%s] %s -> %s", d.section, d.key, v.c_str());
        }
    }
    // Pass 3: [Look] color filter settings.
    if (LookDiffers(snap.look, g_shrineLast.look)) {
        g_lookCache = snap.look;
        g_lookCacheTick = g_openedTick;
        if (psoswap::LookArmed()) {
            psoswap::LookApply(snap.look.filter, snap.look.saturation, snap.look.contrast,
                               snap.look.brightness, snap.look.warmth, snap.look.sharpen);
            ++applied;
            MLOG("Shrine live: [Look] Filter=%d Sat=%d Con=%d Bri=%d Warm=%d Sharp=%d",
                 snap.look.filter, snap.look.saturation, snap.look.contrast,
                 snap.look.brightness, snap.look.warmth, snap.look.sharpen);
        }
    }
    // Pass 4: [Perf] VRS settings.
    if (VrsDiffers(snap.vrs, g_shrineLast.vrs) && gpuopt::VrsSupport() >= 0) {
        g_vrsVals = snap.vrs;
        g_bootVrs = g_vrsVals.mode != 0;
        gpuopt::VrsSetLive(g_vrsVals);
        ++applied;
        MLOG("Shrine live: [Perf] VrsCeiling=%d Wide=%d", g_vrsVals.mode, g_vrsVals.wide);
    }
    // Pass 5: [ExtraPerf] RenderDistance / ParticleAmount / SkipRenewFilter.
    if (snap.rdPct != g_shrineLast.rdPct && extraperf::RdAvailable()) {
        extraperf::SetRdPct(snap.rdPct);
        ++applied;
        MLOG("Shrine live: [ExtraPerf] RenderDistance -> %d%%", snap.rdPct);
    }
    if (snap.pamPct != g_shrineLast.pamPct && extraperf::PamAvailable()) {
        extraperf::SetPamPct(snap.pamPct);
        ++applied;
        MLOG("Shrine live: [ExtraPerf] ParticleAmount -> %d%%", snap.pamPct);
    }
    if (snap.pvisPct != g_shrineLast.pvisPct && extraperf::PvisAvailable()) {
        extraperf::SetPvisPct(snap.pvisPct);
        ++applied;
        MLOG("Shrine live: [ExtraPerf] ParticleVisibility -> %d%%", snap.pvisPct);
    }
    if (snap.psizePct != g_shrineLast.psizePct) {
        extraperf::SetPsizePct(snap.psizePct);
        ++applied;
        MLOG("Shrine live: [ExtraPerf] ParticleSize -> %d%%", snap.psizePct);
    }
    if (snap.skipRenew != g_shrineLast.skipRenew && extraperf::AnyAvailable()) {
        extraperf::SetSkipRenewFilterLevel(snap.skipRenew);
        ++applied;
        MLOG("Shrine live: [ExtraPerf] SkipRenewFilter -> %d", snap.skipRenew);
    }
    g_shrineLast = std::move(snap);
    g_dirty = wasDirty;
    if (applied > 0) MLOG("Shrine live reload applied %d setting(s)", applied);
}
