// ef_rows_fg.cpp - Engine Fix's rows of the Frame Gen page (ef_rows.h): the game's frame generation as measured, and the switches.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../../shared/gamerva.h"
#include "ef_fgstate.h"
#include "ef_rows.h"
#include "patch_defaults.h"
#include <windows.h>

namespace efrows {
namespace {
// ---- readouts: shown on every game version where their addresses were found
bool g_readouts = false;
bool ReadoutsShown(const Row&) { return g_readouts; }
Now StateNow(const Row&) {
    static const uint32_t kCol[4] = {kGray, kGreen, kOrange, kYellow};
    char b[64];
    const fgstate::Status s = fgstate::Read(Host().base);
    const int cls = fgstate::StateText(s, b, sizeof b);
    return {Say(kCol[cls & 3], "%s", b), s.state};
}
Now SettingNow(const Row&) {
    const fgstate::Status s = fgstate::Read(Host().base);
    return {FgSettingText(fgstate::TypeName(s.setting), s.setting, s.active), s.setting};
}
Now UpscalerNow(const Row&) {
    const fgstate::Status s = fgstate::Read(Host().base);
    return {UpscalerText(fgstate::TypeName(s.upscaler), s.upscaler), s.upscaler};
}

// ---- switches
const char* FgMissing(const Row&, bool full) {
    if (Host().fgEnable) return nullptr;
    if (Host().f1 != FixState::WineSkipped) return HookMissing();
    return full ? "Off on Linux/Proton. Turn on 'Sleeping FG presenter on Proton' on this page, save, and restart." : "off on Linux/Proton";
}
Now FgNow(const Row&) { return {OnOff(*Host().fgEnable != 0), *Host().fgEnable != 0}; }
void FgSet(const Row&, int v) { InterlockedExchange(Host().fgEnable, v ? 1 : 0); }

int g_fgWine = 0, g_fgWineAutoVal = 0;
bool g_fgWineAuto = false;  // the ini holds -1: decided by the OS
bool OnProton(const Row&) { return Host().wine; }
Now FgWineNow(const Row&) { return {NextLaunchSwitch(g_fgWine, Host().fgOnWine), g_fgWine, true, g_fgWine != Host().fgOnWine, true}; }
void FgWineSet(const Row&, int v) { g_fgWine = v ? 1 : 0; }
void FgWineReset(const Row&, int v) {
    g_fgWineAuto = v < 0;
    g_fgWine = g_fgWineAutoVal = v < 0 ? (Host().wine ? 1 : 0) : v;
}
void FgWineSave(const Row& r, Sink& out) { Put(out, r.section, r.key, g_fgWineAuto && g_fgWine == g_fgWineAutoVal ? -1 : g_fgWine != 0); }

int g_fgQueue = 0;
Now FgQueueNow(const Row&) { return {NextLaunchSwitch(g_fgQueue, Host().fgQueue), g_fgQueue, true, g_fgQueue != Host().fgQueue, true}; }
void FgQueueSet(const Row&, int v) { if ((v != 0) != (g_fgQueue != 0)) g_fgQueue = v ? 1 : 0; }  // a 2 from the ini stays until it is switched
void FgQueueReset(const Row&, int v) { g_fgQueue = v; }

// [Patches] FWP: no gain found (two PCs), so never shown; the key stays in the ini for tests
bool Never(const Row&) { return false; }
Now FwpNow(const Row&) { return {NextLaunchSwitch(Host().fwp, Host().fwp), Host().fwp}; }

const Row kRows[] = {
    {{90, "FrameGen", "Frame generation (game setting)", "(FG)", "Shows the game's frame-generation setting. Change it in the game's Options.", "Status only.",
      N3SEC_KIND_NONE, false, false, 0, 0, 0, true},
     "", "", ReadoutsShown, nullptr, SettingNow, nullptr, nullptr, nullptr, nullptr, nullptr},
    {{91, "FrameGenState", "Frame gen:", "", "Real fps (game thread) vs displayed fps (FSR presenter thread): running when displayed > 1.15x real.", "Status only.",
      N3SEC_KIND_NONE, false, false, 0, 0, 0, true},
     "", "", ReadoutsShown, nullptr, StateNow, nullptr, nullptr, nullptr, nullptr, nullptr},
    {{92, "Upscaler", "Upscaler (game setting)", "", "The game's upscaler setting. FSR frame gen does not need the FSR upscaler.", "Status only.",
      N3SEC_KIND_NONE, false, false, 0, 0, 0, true},
     "", "", ReadoutsShown, nullptr, UpscalerNow, nullptr, nullptr, nullptr, nullptr, nullptr},
    {{93, "FG", "Frame-gen presenter sleeps", "(F1)", "The FSR frame-gen presenter sleeps instead of spinning (only matters with frame gen ON).",
      "Picture unchanged. Applies now. Reduces CPU overhead.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "FG", nullptr, FgMissing, FgNow, Flip, FgSet, ResetSwitch, SaveNow, FgSet},
    {{94, "FGOnWine", "Sleeping FG presenter on Proton", "(F1)", "Install F1 under Wine/Proton too (same timer caveat as L1).",
      "Picture unchanged. Applies at the next launch.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "FGOnWine", OnProton, nullptr, FgWineNow, Flip, FgWineSet, FgWineReset, FgWineSave, nullptr},
    {{95, "FgQueue", "Queue 1 more real frame", "(FgQueue)", "With the game's FSR frame generation on, the next real frame starts one frame earlier.",
      "Same picture. On by default. Applies at the next launch. Ally boss test: input lag 109 ms to 68 ms.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "FgQueue", nullptr, nullptr, FgQueueNow, Flip, FgQueueSet, FgQueueReset, SaveNow, nullptr},
    {{96, "FWP", "Frame wait parks instead of spinning", "(FWP)", "The render thread sleeps on a timer while it waits for the frame, instead of spinning a core. Experimental.",
      "Picture unchanged. Applies at the next launch. Lowers CPU use where the frame wait spins; fps gain unproven.", N3SEC_KIND_SWITCH, false, false, 0, 0, 0},
     "Patches", "FWP", Never, nullptr, FwpNow, Flip, nullptr, nullptr, nullptr, nullptr},
};
}  // namespace

Page FgRows() { return {kRows, (int)(sizeof kRows / sizeof kRows[0])}; }
void FgStart(const wchar_t* ini) {
    g_fgWineAuto = (int)patchdef::PatchIniInt(L"FGOnWine", 0, ini) < 0;
    g_fgWine = g_fgWineAutoVal = Host().fgOnWine;
    g_fgQueue = Host().fgQueue;
    uint32_t miss = 0;
    int nMiss = 0;
    const bool known = Host().knownBuild;
    g_readouts = Host().base && gamerva::SitesOk(known, fgstate::kSites, &miss, &nMiss);
    if (known || !Host().base || !Host().log) return;
    if (g_readouts) Host().log("MENU: other game build - frame generation / upscaler rows: game addresses found by pattern");
    else Host().log("MENU: frame generation / upscaler rows off on this game build - %s", gamerva::SitesWhy(known, miss, nMiss));
}
}  // namespace efrows
