// ef_context.cpp - see ef_context.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <string>

#include "controller_features_ini.h"
#include "ef_context.h"
#include "ef_features.h"
#include "ef_runtime.h"
#include "reports_client.h"
#include "../../common/menu_link.h"
#include "../../perf/psojournal.h"
#include "../../shared/ef_ctx_keys.h"

using efrt::Log;
using efrt::SelfPathWithExt;

// #135494 (human #135492): hit-stop lines in the Player log. Nioh3Training detects the player's hit-stop (ctrl+0x3CC speed) and asks
// EngineFix for the fix state once per episode. out[0] = HitStopFix live (vrr_hsOn), out[1] = P11 installed, out[2] = VRR armed this frame
// (measured fps, 0 = stock frame), out[3] = VRR tier (30/60/120), out[4] = drain scale x1000 this frame. Read only. Returns 5 (fields written).
extern "C" float vrr_hsK;
extern "C" __declspec(dllexport) int Nioh3EngineFix_HitStopInfo(int* out, int n) {
    if (!out || n <= 0) return 0;
    const int v[5] = {vrr_hsOn ? 1 : 0, hs_callee ? 1 : 0, (int)vrr_fpsOut, (int)vrr_tier, (int)(vrr_hsK * 1000.0f + 0.5f)};
    const int m = n < 5 ? n : 5;
    for (int i = 0; i < m; ++i) out[i] = v[i];
    return m;
}

// Audit #25 (rule 13): the same values (and the [VRR] MaxFps / [Patches] FG / [Menu] FrameGenToggle the Player Log's SET line shows)
// as Core Fight Context keys (shared/ef_ctx_keys.h), so readers need neither this .asi's exports nor its ini. EngineFix has no Core
// tick: a small thread writes every 100 ms, only the keys whose value changed (a Core v4 lookup each; nothing with no Core v4).
namespace efctx {
const Nioh3CoreApi* Core() {
    static const Nioh3CoreApi* c = nullptr;
    if (!c) {
        HMODULE m = GetModuleHandleW(L"Core.dll");
        auto get = m ? reinterpret_cast<Nioh3Core_GetApi_t>(GetProcAddress(m, "Nioh3Core_GetApi")) : nullptr;
        const Nioh3CoreApi* t = get ? get(NIOH3_CORE_API_VERSION) : nullptr;
        if (NIOH3_CORE_HAS_V4(t) && t->ctx_set) c = t;
    }
    return c;
}
// Audit #10: [General] ControllerFeatures as this session runs it, once, from DllMain (Core.dll is loaded: Core loads us) and again
// from Thread (a Core that came up later). Mods read ef.cfg.controller_features instead of this ini (controller_features.h).
void PublishControllerFeatures() {
    if (const Nioh3CoreApi* c = Core()) c->ctx_set(N3CTX_EF_CTLFEAT, ControllerFeaturesOn() ? 1 : 0);
}
void Set(const char* key, int64_t v) {
    if (const Nioh3CoreApi* c = Core()) c->ctx_set(key, v);
}
// For the Reports tool: its sections and input ring (once), and what its freeze lines ask for: the level load, the boot list,
// the mod menu.
void PublishForReports(const Nioh3CoreApi* c) {
    reports::Register();
    static int64_t lastBoot = 0;
    static int lastMenu = -1;  // -1: publish "closed" once too, no key = nobody can say
    const int menuOpen = menulink::MenuOpen();
    if (menuOpen >= 0 && menuOpen != lastMenu) c->ctx_set(N3CTX_EF_MENU_OPEN, lastMenu = menuOpen);
    static bool bootDone = false;  // nothing changes after the boot gate
    if (bootDone) return;
    pj::Stats ps;
    pj::GetStats(ps);
    if (!ps.mode && !ps.pl) return;
    bootDone = ps.bootDone && ps.listPhase != 1;
    const int64_t boot = (int64_t)(ps.bootN << 8) | 1 | (ps.bootDone ? 2 : 0) | (ps.listPhase == 1 ? 4 : 0);
    if (boot != lastBoot) c->ctx_set(N3CTX_EF_PSO_BOOT, lastBoot = boot);
}
DWORD WINAPI Thread(LPVOID) {
    PublishControllerFeatures();
    static const char* const kKeys[12] = {N3CTX_EF_HS_FIX, N3CTX_EF_HS_P11, N3CTX_EF_VRR_FPS, N3CTX_EF_VRR_TIER, N3CTX_EF_HS_K1000,
                                         N3CTX_EF_MAXFPS, N3CTX_EF_FG, N3CTX_EF_FGTOGGLE,
                                         N3CTX_EF_TG_TICKS, N3CTX_EF_TG_RENDERED, N3CTX_EF_TG_CAP, N3CTX_EF_TG_STATE};
    int64_t last[12], v[12];
    for (auto& x : last) x = N3CTX_EF_NONE;
    const std::wstring ini = SelfPathWithExt(L".ini");
    for (unsigned i = 0;; ++i) {
        const Nioh3CoreApi* c = Core();
        if (!c) {
            if (i >= 1200) { Log("CTX: no Core v4 after 2 min: ef.* Fight Context keys not published"); return 0; }
            Sleep(100);
            continue;
        }
        int hs[5] = {0, 0, 0, 0, 0};
        Nioh3EngineFix_HitStopInfo(hs, 5);
        for (int k = 0; k < 5; ++k) v[k] = hs[k];
        if (last[5] == N3CTX_EF_NONE || i % 10 == 0) {  // the saved ini, once a second (the menu saves to it)
            v[5] = (int)GetPrivateProfileIntW(L"VRR", L"MaxFps", -1, ini.c_str());
            v[6] = (int)GetPrivateProfileIntW(L"Patches", L"FG", -1, ini.c_str());
            v[7] = (int)GetPrivateProfileIntW(L"Menu", L"FrameGenToggle", -1, ini.c_str());
        } else for (int k = 5; k < 8; ++k) v[k] = last[k];
        for (int k = 8; k < 12; ++k) v[k] = last[k];
        if (vrr::g_tgSeen) {  // the governor's rates, for Frame Pacing's AILOG lines
            v[8] = (int64_t)(vrr::g_tgTicks * 1000.0 + 0.5);
            v[9] = (int64_t)(vrr::g_tgRendered * 1000.0 + 0.5);
            v[10] = tg_cap;
            v[11] = vrr::g_tgState;
        }
        for (int k = 0; k < 12; ++k) if (v[k] != last[k]) { c->ctx_set(kKeys[k], v[k]); last[k] = v[k]; }
        PublishForReports(c);
        Sleep(100);
    }
}
}  // namespace efctx
