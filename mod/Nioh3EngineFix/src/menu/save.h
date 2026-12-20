// ---- save (background thread: WritePrivateProfileString rewrites the file per key) ------------------------------------
struct SaveJob {
    std::wstring ini;
    std::vector<std::wstring> entries;  // section, key, value triples
};
volatile LONG g_saveState = 0;  // 0 idle, 1 running, 2 ok, 3 failed
volatile LONG g_saveErr = 0;
ULONGLONG g_saveShownAt = 0;

DWORD WINAPI SaveThread(LPVOID p) {
    SaveJob* job = static_cast<SaveJob*>(p);
    DWORD err = 0;
    size_t ok = 0, same = 0;
    // B4 (audit M1): re-read the file right before writing. A key that already holds the value is left alone, so the
    // file is not rewritten for nothing and a value another writer (Mod Forge) put there in the meantime is never touched.
    GetPrivateProfileStringW(nullptr, nullptr, nullptr, nullptr, 0, job->ini.c_str());  // drop any cached profile view
    for (size_t i = 0; i + 2 < job->entries.size(); i += 3) {
        wchar_t cur[1024];
        const wchar_t kAbsent[] = L"\x01absent\x01";
        GetPrivateProfileStringW(job->entries[i].c_str(), job->entries[i + 1].c_str(), kAbsent, cur, 1024, job->ini.c_str());
        if (job->entries[i + 2] == cur) { ++same; continue; }
        if (WritePrivateProfileStringW(job->entries[i].c_str(), job->entries[i + 1].c_str(), job->entries[i + 2].c_str(),
                                       job->ini.c_str()))
            ++ok;
        else if (!err)
            err = GetLastError();
    }
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, job->ini.c_str());  // flush the profile cache
    if (err) MLOG("save: %zu of %zu keys written, first error %lu", ok, job->entries.size() / 3, err);
    else MLOG("save: %zu keys written to the ini (%zu already held that value)", ok, same);
    g_saveErr = (LONG)err;
    InterlockedExchange(&g_saveState, err ? 3 : 2);
    delete job;
    return 0;
}

// ---- B4 save discipline (audit M1): write only what the player changed ------------------------------------------------
// SaveCollect lists every key the menu can save, from in-memory state. The baseline is that list as it stood when the menu
// was last idle and clean (refreshed about once a second while the menu is closed with no unsaved change) or when the
// last save ran. StartSave writes only the keys whose value moved since (savediff::Pick), so a key the player never
// touched in game keeps whatever Mod Forge or a hand edit put in the file while the game runs: no more boot-time
// (g_boot*, g_expIni, ExtraPerf pending) values written over a newer edit.
#include "save_diff_calc.h"
std::vector<std::wstring> g_saveBase;
bool g_saveBaseValid = false;
ULONGLONG g_saveBaseTick = 0;
// ExtraPerf levels load as written only with Preset = 0 (else the file's preset overrides them next launch); XHALF follows.
const wchar_t* const kSaveEpLevels[] = {L"XCLD", L"XFOG", L"XGI", L"XSHD", L"XSHF", L"XLOD", L"XTER", L"XPRT", L"XAO",
                                        L"XFOGS", L"XSSR", nullptr};
const wchar_t* const kSaveEpCompanions[] = {L"Preset", L"XHALF", nullptr};
const savediff::Group kSaveGroups[] = {{L"ExtraPerf", kSaveEpLevels, kSaveEpCompanions}};

void SaveCollect(std::vector<std::wstring>& out, bool forSave) {
    auto add = [&](const wchar_t* sec, const wchar_t* key, const std::wstring& val) {
        out.push_back(sec);
        out.push_back(key);
        out.push_back(val);
    };
    auto b = [](bool v) { return std::wstring(v ? L"1" : L"0"); };
    if (Available(kVrr)) add(L"Patches", L"VRR", b(LiveBool(kVrr)));
    if (Available(kHitStop)) add(L"VRR", L"HitStopFix", b(LiveBool(kHitStop)));  // GH #159
    if (Available(kW3)) add(L"Patches", L"W3", b(LiveBool(kW3)));
    if (Visible(kW3Mode) && Available(kW3Mode)) add(L"Patches", L"W3WineSleep", b(LiveBool(kW3Mode)));
    if (Available(kR1)) {
        add(L"Tuning", L"R1_TimeoutMs", std::to_wstring(*g_host.r1Timeout));
        const int on = *g_host.r1Timeout ? 1 : 0;  // 0 still installs the hook next launch
        add(L"Patches", L"R1", g_r1Auto && on == g_r1AutoOn ? std::wstring(L"-1") : b(on != 0));  // unchanged auto stays auto
    }
    if (Available(kL1)) add(L"Patches", L"L1", b(LiveBool(kL1)));
    if (Available(kF1)) add(L"Patches", L"FG", b(LiveBool(kF1)));
    if (Available(kWk)) add(L"Patches", L"WK", b(LiveBool(kWk)));
    for (int e = 0; e < kNumExp; ++e) {
        int v = g_expIni[e];
        // ED / WG / DS / CP / SPF installed with the switch off stay installed (2) so the live A/B keeps working next
        // launch (TG needs no install: its 0 already keeps the live switch)
        if ((e == kExpED || e == kExpWG || e == kExpDS || e == kExpCP || e == kExpSPF || e == kExpMQ || e == kExpPT1 || e == kExpDL ||
             e == kExpDQ || e == kExpP1E7 || e == kExpBPO || e == kExpAABB || e == kExpW1B || e == kExpRPA || e == kExpAS || e == kExpPJH || e == kExpTR ||
             e == kExpVSMA || e == kExpLPVR || e == kExpSKYR || e == kExpFOGT || e == kExpCLDR || e == kExpRTP || e == kExpPCM) && g_host.exp[e].enable &&
            !*g_host.exp[e].enable && v == 0)
            v = 2;
        add(L"Patches", kExpIniKey[e], g_expAuto[e] && v == g_expIni0[e] ? std::wstring(L"-1") : std::to_wstring(v));  // unchanged auto stays auto
    }
    if (extraperf::AnyAvailable() || extraperf::RdAvailable()) {  // 1.7.59 Extra performance: every level explicitly; Preset 0 so the levels are what loads
        if (extraperf::AnyAvailable()) {
            for (int e = 0; e < extraperf::kNumOpts; ++e) {
                if (!extraperf::Key(e)[0]) continue;  // kRetiredPost (XPOST): CamKi's own since 2.0.28
                wchar_t k[16];
                swprintf(k, 16, L"%hs", extraperf::Key(e));
                add(L"ExtraPerf", k, std::to_wstring(extraperf::Level(e)));
            }
            // XHALF is a companion (savediff): it reads the ini, so the baseline (taken on the Present thread) skips the I/O.
            const int half = !forSave ? 0 : epmenu::HalfForSave(g_selectedEpPreset,
                (int)GetPrivateProfileIntW(L"ExtraPerf", L"XHALF", -1, g_ini.c_str()),
                (int)GetPrivateProfileIntW(L"ExtraPerf", L"Preset", 0, g_ini.c_str()),
                GetPrivateProfileIntW(L"ExtraPerf", L"Enabled", 1, g_ini.c_str()) == 1);
            add(L"ExtraPerf", L"XHALF", std::to_wstring(half));
            add(L"ExtraPerf", L"XRES", std::to_wstring(extraperf::PendingRes()));  // #80507: running scale stays; save the pick for next launch
            add(L"ExtraPerf", L"Preset", L"0");
        }
        wchar_t rd[16];
        swprintf(rd, 16, L"%.2f", (double)extraperf::RdMul());
        add(L"ExtraPerf", L"RenderDistance", rd);
        add(L"ExtraPerf", L"ParticleAmount", std::to_wstring(extraperf::PamPct()));  // #151195
        add(L"ExtraPerf", L"ParticleVisibility", std::to_wstring(extraperf::PvisPct()));
        add(L"ExtraPerf", L"ParticleSize", std::to_wstring(extraperf::PsizePct()));
        if (extraperf::AnyAvailable()) {
            add(L"ExtraPerf", L"XSHARP", std::to_wstring(extraperf::SharpLevel()));  // #67772
            add(L"ExtraPerf", L"SkipRenewFilter", std::to_wstring(extraperf::SkipRenewFilterLevel()));
        }
    }
    if (Available(kGpu))  // hooks installed only for the GP profiler (Barriers 0 at launch) stay 0 unless switched on here
        add(L"GpuOpt", L"Barriers", gpuopt::Batching() ? L"1" : gpuopt::BarriersIni() ? L"2" : L"0");
    if (Available(kGpu) && g_host.wine) {
        add(L"GpuOpt", L"R2a", gpuopt::Rewrite(0) ? L"1" : L"0");
        add(L"GpuOpt", L"R2b", gpuopt::Rewrite(1) ? L"1" : L"0");
        add(L"GpuOpt", L"R1", gpuopt::Rewrite(2) ? L"1" : L"0");
    }
    add(L"Latency", L"MaxFrameLatency", osd::Overlay().maxLatencyAuto && osd::Overlay().maxLatency == g_latBoot ? std::wstring(L"-1") : std::to_wstring(osd::Overlay().maxLatency));
    add(L"Latency", L"FrameWarp", std::to_wstring(fwarp::Mode()));
    if (g_vrsEdited) { if (g_vrsPresetOn) vrsmenu::Save(true, add); else vrsmenu::SaveValues(g_vrsVals, add); }
    add(L"Patches", L"WorkerCap", std::to_wstring(g_bootWorkerCap));
    add(L"Patches", L"P12", b(g_bootP12 != 0));
    if (g_bootFwp) add(L"Patches", L"FWP", std::to_wstring(g_bootFwp));  // #188110: dev-only key, never written as 0
    add(L"Patches", L"FgQueue", std::to_wstring(g_bootFgQueue));  // default 1 since 1.8.72 (#172592); keeps 2 unless toggled
    if (g_host.wine) {
        add(L"Patches", L"L1OnWine", g_l1WineAuto && g_bootL1Wine == g_l1WineAutoVal ? std::wstring(L"-1") : b(g_bootL1Wine != 0));
        add(L"Patches", L"FGOnWine", g_fgWineAuto && g_bootFgWine == g_fgWineAutoVal ? std::wstring(L"-1") : b(g_bootFgWine != 0));
    }
    osd::OverlaySettings& o = osd::Overlay();
    if (o.offUser) {
        add(L"Overlay", L"OffsetX", std::to_wstring(o.offX));
        add(L"Overlay", L"OffsetY", std::to_wstring(o.offY));
    }
    add(L"Overlay", L"FpsCounter", b(o.fpsCounter != 0));
    if (Available(kAutoCont)) add(L"General", L"AutoContinueLoad", b(*g_host.autoContinue != 0));
    add(L"Menu", L"PauseHint", std::to_wstring(g_cfg.pauseHint));
    add(L"Menu", L"FreezeGame", b(g_cfg.freezeGame != 0));
    add(L"Menu", L"PanelWidth", std::to_wstring(std::clamp(g_cfg.panelCols, 58, 104)));
    add(L"Menu", L"PanelDock", g_cfg.panelDock == 1 ? L"Left" : g_cfg.panelDock == 2 ? L"Center" : L"Right");
    add(L"Menu", L"PanelOffsetX", std::to_wstring(std::clamp(g_cfg.panelPosX, -100, 100)));
    add(L"Menu", L"PanelOffsetY", std::to_wstring(std::clamp(g_cfg.panelPosY, 0, 100)));
    add(L"Menu", L"PanelHeight", std::to_wstring(std::clamp(g_cfg.panelHeightPct, 50, 90)));
    {
        auto w = [](const std::string& s) {
            std::wstring o(s.size() + 1, L'\0');
            o.resize((size_t)std::max(0, MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, o.data(), (int)o.size()) - 1));
            return o;
        };
        add(L"Menu", L"TabOrder", w(g_cfg.tabOrder));
        add(L"Menu", L"TabHidden", w(g_cfg.tabHidden));
        add(L"Menu", L"RememberPosition", g_cfg.rememberPos ? L"1" : L"0");
    }
    add(L"Overlay", L"FrameTime", b(o.frameTime != 0));
    add(L"Overlay", L"SpeedFactor", b(o.speed != 0));
    {
        wchar_t w[32];
        swprintf(w, 32, L"%hs", osd::PositionName(o.pos));
        add(L"Overlay", L"Position", w);
        swprintf(w, 32, L"%.1f", o.scale);
        add(L"Overlay", L"Scale", w);
    }
}

std::vector<std::wstring> SaveCollectNow(bool forSave) {
    std::vector<std::wstring> v;
    v.reserve(300);
    SaveCollect(v, forSave);
    return v;
}

void SaveBaseCapture() {
    g_saveBase = SaveCollectNow(false);
    g_saveBaseValid = true;
    g_saveBaseTick = GetTickCount64();
}

// Present thread, every frame (ProcessShrineReload): keep the baseline current while nothing is being edited.
void SaveBaseTick() {
    if (g_open || g_dirty || g_saveState == 1) return;
    const ULONGLONG now = GetTickCount64();
    if (g_saveBaseValid && now - g_saveBaseTick < 1000) return;
    SaveBaseCapture();
}

void StartSave() {
    if (g_saveState == 1) return;
    SaveJob* job = new (std::nothrow) SaveJob;
    if (!job) return;
    job->ini = g_ini;
    const std::vector<std::wstring> now = SaveCollectNow(true);
    job->entries = savediff::Pick(g_saveBase, g_saveBaseValid, now, kSaveGroups, sizeof(kSaveGroups) / sizeof(kSaveGroups[0]));
    const size_t menuKeys = job->entries.size() / 3;
    auto add = [&](const wchar_t* sec, const wchar_t* key, const std::wstring& val) {
        job->entries.push_back(sec);
        job->entries.push_back(key);
        job->entries.push_back(val);
    };
    // Catalog rows: only the ones edited since the last save. Store::Save clears their edited flag (store.h), so a row
    // edited once is not written again over a later Mod Forge edit.
    g_configValues.Save(kConfigSettings, add);
    InterlockedExchange(&g_saveState, 1);
    g_saveShownAt = 0;
    MLOG("save: writing %zu changed keys (%zu menu, %zu catalog; %zu checked)", job->entries.size() / 3, menuKeys,
         job->entries.size() / 3 - menuKeys, now.size() / 3);
    for (size_t i = 0; i + 2 < job->entries.size() && i < 3 * 24; i += 3)
        MLOG("save:   [%ls] %ls = %ls", job->entries[i].c_str(), job->entries[i + 1].c_str(), job->entries[i + 2].c_str());
    g_saveBase = now;  // what is in memory now is the new reference: the next save writes only what moves after this
    g_saveBaseValid = true;
    g_saveBaseTick = GetTickCount64();
    if (HANDLE h = CreateThread(nullptr, 0, SaveThread, job, 0, nullptr)) {
        CloseHandle(h);
        g_dirty = false;
        InterlockedExchange(&g_shrineResyncBaseline, 1);
    } else {
        MLOG("save: CreateThread failed (%lu)", GetLastError());
        g_saveErr = (LONG)GetLastError();
        InterlockedExchange(&g_saveState, 3);
        delete job;
    }
}
