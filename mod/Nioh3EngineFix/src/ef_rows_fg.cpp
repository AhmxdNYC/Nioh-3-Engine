// ef_rows_fg.cpp - Engine Fix's rows about frame generation (ef_rows.h): the game's own display options (ef_gameopt.h), what is
// measured, and the switches of our fixes.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../../shared/gamerva.h"
#include "../../shared/older_layout.h"
#include "ef_fgstate.h"
#include "ef_gameopt.h"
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
Now FpsNow(const Row&) {
    const fgstate::Status s = fgstate::Read(Host().base);
    return {FpsText(s.measured, s.active, s.realFps, s.presentFps), 0};
}
Now UpscalerNow(const Row&) {
    const fgstate::Status s = fgstate::Read(Host().base);
    return {UpscalerText(fgstate::TypeName(s.upscaler), s.upscaler), s.upscaler};
}

// ---- the game's own options: a press leaves a wish, the game takes it a moment later and saves it itself
using gameopt::Opt;
int GameValue(Opt o) { return o == gameopt::kFrameGen && gameopt::Shown(o) < 0 ? fgstate::Read(Host().base).setting : gameopt::Shown(o); }
bool GameShown(const Row& r) { return GameValue((Opt)r.arg) >= 0; }
bool MultiShown(const Row& r) { return GameShown(r) && gameopt::Shown(gameopt::kFrameGen) == 1; }
Now GameNow(const Row& r) {
    const Opt o = (Opt)r.arg;
    const int v = GameValue(o);
    const bool can = gameopt::Can(o), dlss = o == gameopt::kVsync && gameopt::Shown(gameopt::kFrameGen) == 1;
    return {GameOptText(gameopt::Name(o, v), o == gameopt::kFpsCap ? " fps" : "", v != 0, gameopt::Pending(o), can, dlss), v, can};
}
void GameSet(const Row& r, int v) { gameopt::Want((Opt)r.arg, v); }
void GamePress(const Row& r, int dir) {
    static const int kFg[] = {0, 2, 1, 3}, kUp[] = {0, 1, 2};  // Off, FSR, DLSS, XeSS
    const Opt o = (Opt)r.arg;
    const bool fg = o == gameopt::kFrameGen;
    gameopt::Want(o, gameopt::Next(fg ? kFg : kUp, gameopt::kValueN[o], gameopt::Values(o), gameopt::Shown(o), dir));
}
void NoSave(const Row&, Sink&) {}  // the game writes its own config
constexpr Row GameRow(Words w, int opt, bool (*shown)(const Row&)) {
    Row r{};
    r.w = w;
    r.section = r.key = "";
    r.shown = shown;
    r.now = GameNow;
    r.set = GameSet;
    r.save = NoSave;
    r.arg = opt;
    r.press = GamePress;
    return r;
}

// ---- switches
const char* FgMissing(const Row&, bool full) {
    if (Host().fgEnable) return nullptr;
    if (Host().f1 != FixState::WineSkipped) return HookMissing();
    return full ? "Off on Linux/Proton. Turn on 'FSR frame generation sleep (Linux/Proton)' below, then restart." : "off on Linux/Proton";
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

constexpr const char* kGameWay = "The game takes it about a second later. The picture blinks once.";
const Row kRows[] = {
    GameRow({90, "FrameGen", "Frame generation", "(FG)", "Extra pictures between the real ones. Left / Right: Off, or a kind this PC can do (FSR, DLSS, XeSS).",
             "More pictures on screen, not more real frames. The game takes it about a second later and the picture blinks once. On Linux/Proton: change it in the game's Options.",
             N3SEC_KIND_NONE, true, false, 0, 0, 0}, gameopt::kFrameGen, GameShown),
    GameRow({97, "FrameGenMulti", "DLSS pictures per real frame", "(FGx)", "How many pictures DLSS shows for each real frame: 2X, 3X or 4X, as far as the card can.", kGameWay,
             N3SEC_KIND_NONE, true, false, 0, 0, 0}, gameopt::kMulti, MultiShown),
    GameRow({98, "VSync", "VSync", "(VSync)", "On: no torn pictures, a little more input delay. The game keeps it off while DLSS frame generation runs.",
             "The game's own setting. The picture blinks once. On Linux/Proton: change it in the game's Options.",
             N3SEC_KIND_NONE, true, false, 0, 0, 0}, gameopt::kVsync, GameShown),
    GameRow({99, "FpsCap", "Frame limit", "(FpsCap)", "The most real frames per second: 30, 60 or 120.", "The game's own setting. Applies about a second later.",
             N3SEC_KIND_NONE, true, false, 0, 0, 0}, gameopt::kFpsCap, GameShown),
    {{100, "FpsNow", "FPS now", "", "Real frames per second, and with frame generation the ones on screen.", "Status only.",
      N3SEC_KIND_NONE, false, false, 0, 0, 0, true},
     "", "", nullptr, nullptr, FpsNow, nullptr, nullptr, nullptr, nullptr, nullptr},
    {{91, "FrameGenState", "Frame generation status", "", "Shows whether generated frames are reaching the screen (active when more frames are displayed than rendered).", "Status only.",
      N3SEC_KIND_NONE, false, false, 0, 0, 0, true},
     "", "", ReadoutsShown, nullptr, StateNow, nullptr, nullptr, nullptr, nullptr, nullptr},
    {{92, "Upscaler", "Upscaler (change in game Options)", "", "Current in-game upscaler setting. FSR frame generation works with any upscaler.", "Status only.",
      N3SEC_KIND_NONE, false, false, 0, 0, 0, true},
     "", "", ReadoutsShown, nullptr, UpscalerNow, nullptr, nullptr, nullptr, nullptr, nullptr},
    {{93, "FG", "FSR frame generation sleeps while waiting", "(F1)", "Lets FSR frame generation sleep until the next display frame is due instead of spinning a CPU core.",
      "Same visuals. Applies now. Only active when FSR frame generation is on.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "FG", nullptr, FgMissing, FgNow, Flip, FgSet, ResetSwitch, SaveNow, FgSet},
    {{94, "FGOnWine", "FSR frame generation sleep (Linux/Proton)", "(F1 Proton)", "Enables 'FSR frame generation sleeps while waiting' on Linux/Proton as well.",
      "Same visuals. Applies at next launch.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "FGOnWine", OnProton, nullptr, FgWineNow, Flip, FgWineSet, FgWineReset, FgWineSave, nullptr},
    {{95, "FgQueue", "Lower input lag with FSR frame generation", "(FgQueue)", "Starts rendering the next real frame one frame earlier while FSR frame generation is active.",
      "Same visuals. Applies at next launch. Cuts FSR frame-generation input lag significantly on slower GPUs.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "FgQueue", nullptr, nullptr, FgQueueNow, Flip, FgQueueSet, FgQueueReset, SaveNow, nullptr},
    {{96, "FWP", "Frame wait without spinning", "(FWP)", "The render thread sleeps while it waits for the frame, instead of keeping a processor core busy.",
      "Same picture. Applies at the next launch. No gain measured.", N3SEC_KIND_SWITCH, false, false, 0, 0, 0},
     "Patches", "FWP", Never, nullptr, FwpNow, Flip, nullptr, nullptr, nullptr, nullptr},
};
}  // namespace

Page FgRows() { return {kRows, (int)(sizeof kRows / sizeof kRows[0])}; }
void FgStart(const wchar_t* ini) {
    g_fgWineAuto = (int)patchdef::PatchIniInt(L"FGOnWine", 0, ini) < 0;
    g_fgWine = g_fgWineAutoVal = Host().fgOnWine;
    g_fgQueue = Host().fgQueue;
    gameopt::Start({Host().base, Host().knownBuild, Host().wine, Host().log});
    const char* why = nullptr;
    const bool known = Host().knownBuild;
    g_readouts = Host().base && gamerva::LayoutOk((uintptr_t)Host().base, known, fgstate::kSites, nullptr, 0, &why);
    if (known || !Host().base || !Host().log) return;
    if (g_readouts) Host().log("MENU: other game build - frame generation / upscaler rows: game addresses found by pattern");
    else Host().log("MENU: frame generation / upscaler rows off on this game build - %s", why);
}
}  // namespace efrows
