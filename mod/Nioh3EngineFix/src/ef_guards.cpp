// ef_guards.cpp - see ef_guards.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "ef_guards.h"
#include "../../controller_features.h"
#include "../../common/reports_client.h"
#include "../../common/menu_link.h"
#include "../../crash_guards/assertguard.h"
#include "../../crash_guards/bannerguard.h"
#include "bitflipguard.h"
#include "../../crash_guards/coreguard.h"
#include "../../crash_guards/devresetguard.h"
#include "exitguard.h"
#include "ef_context.h"
#include "gadgetlistguard.h"
#include "uinodeguard.h"
#include "install_notice.h"
#include "../../crash_guards/motionguard.h"
#include "../../crash_guards/padguard.h"
#include "../../crash_guards/resinfoguard.h"
#include "../../fps120/aichainguard.h"
#include "../../fps120/charhelp.h"
#include "../../input/hidpoll.h"
#include "../../input/holdkeygap.h"
#include "../../input/padmaplock.h"
#include "../../input/unfocused.h"
#include "../../loading/bootnotice.h"
#include "../../shared/ef_ctx_keys.h"

namespace efguards {
namespace {

using efrt::Log;
using efstart::Ctx;
using efstart::Info;

// KeepRunningUnfocused (unfocused.cpp, [Debug] 0 by default)
void StartUnfocused(const Ctx& c) {
    unfocused::StartInfo ui;
    ui.log = &Log;
    ui.iniPath = c.iniPath;
    ui.base = c.base;
    ui.knownBuild = c.known;
    if (ControllerFeaturesOn()) unfocused::Start(ui);
}

// PadListGuard (padguard.cpp, [General] PadListGuard = 1): a null `next` link in the pad manager's list walks ends
// the walk for that frame instead of crashing (GitHub #79 / #55; game-side race, see padguard_cave.h)
void StartPadguard(const Ctx& c) { padguard::Start(Info<padguard::StartInfo>(c)); }

// PadMapLock (padmaplock.cpp, [General] PadMapLock = 1): the key-config rebuild of the pad maps (worker thread) and the
// per-frame pad walks share one lock, so a walk never at()s a half-rebuilt map (GitHub #51 / #87 / #88 root cause)
void StartPadmaplock(const Ctx& c) { padmaplock::Start(Info<padmaplock::StartInfo>(c)); }

// AiChainGuard (aichainguard.cpp, [General] AiChainGuard = 1): a boss AI chain list that runs into unreadable memory
// ends the copy at the last readable row instead of crashing (GitHub #95 / #30; game-side, see aichainguard.h)
void StartAichainguard(const Ctx& c) { aichainguard::Start(Info<aichainguard::StartInfo>(c)); }

// CharHelpWait (charhelp.cpp, [Perf] CharHelpWait = 0): Scheduler0 help-runs the character phase-6 jobs at the
// CharacterUpdateEventJoin 90CA90 (same JobHelpStep as the phase-5 join) instead of sleeping (TASK #170620)
void StartCharhelp(const Ctx& c) { charhelp::Start(Info<charhelp::StartInfo>(c)); }

// MotionGuard (motionguard.cpp, [General] MotionGuard = 1): missing or freed motion data in the root-motion track
// lookup / motion key walk reads as "no motion data" instead of crashing (GitHub #143 / #144 / #103; game-side)
void StartMotionguard(const Ctx& c) { motionguard::Start(Info<motionguard::StartInfo>(c)); }

// ResInfoGuard (resinfoguard.cpp, [General] ResInfoGuard = 1): a resource header whose sizes do not add up
// is rejected instead of hitting the game's breakpoint (GitHub #145; the reader's own false return)
void StartResinfoguard(const Ctx& c) { resinfoguard::Start(Info<resinfoguard::StartInfo>(c)); }

// coreguard.h (#307): a soul core with no game data is skipped
void StartCoreguard(const Ctx& c) { coreguard::Start(reinterpret_cast<uintptr_t>(c.base), &Log); }

// exitguard.h: the process ends when the game has closed, before the game frees memory its render threads still use
void StartExitguard(const Ctx& c) {
    exitguard::Start(reinterpret_cast<uintptr_t>(c.base), &Log, [] { reports::SetState("game", "closed"); });
}

// BannerGuard (bannerguard.cpp, [General] BannerGuard = 1): an area-name banner closed by a pause while it starts
// (key reset to id 0) skips its text instead of reading a missing area record (GitHub #213; game-side)
void StartBannerguard(const Ctx& c) { bannerguard::Start(Info<bannerguard::StartInfo>(c)); }

// DeviceResetGuard (devresetguard.cpp, [General] DeviceResetGuard = 1): a display reset that fails after a VSync /
// Frame Generation change is retried by the game's own watcher while frames are held (GitHub #215 / #216)
void StartDevresetguard(const Ctx& c) { devresetguard::Start(Info<devresetguard::StartInfo>(c)); }

// HidPollOnChange (hidpoll.cpp, [Perf] HidPollOnChange = 0): the PlayStation pad thread rescans HID on a device
// plug/unplug instead of every 500 ms (board #747; same look, CPU only; sites by signature, refuses on a miss)
void StartHidpoll(const Ctx& c) {
    hidpoll::StartInfo hpi;
    hpi.log = &Log;
    hpi.iniPath = c.iniPath;
    hpi.base = reinterpret_cast<uintptr_t>(c.base);
    hidpoll::Start(hpi);
}

// AssertGuard (assertguard.cpp, [General] AssertGuard = 1): a game assert logs its message and continues past the
// game's leftover debug break instead of closing (GitHub #153; the call sites' own recovery code runs)
void StartAssertguard(const Ctx& c) { assertguard::Start(Info<assertguard::StartInfo>(c)); }

// BitFlipGuard (bitflipguard.cpp, [General] BitFlipGuard = 1): a std::map walk whose pointer has one wrong bit gets the right one when it
// can be proven. The count goes to the crash report, and the player is told once.
DWORD WINAPI TellBitFlip(void*) {
    static const char* const kLines[1] = {"The game hit a bad value and was kept running."};
    switch (installnotice::Queue(&menulink::NoticeBox, [](DWORD ms) { Sleep(ms); }, kLines, 1, 10.0f)) {
    case installnotice::End::Queued: Log("BITFLIPGUARD: the player was told on screen"); break;
    case installnotice::End::NoOverlay:
    case installnotice::End::Busy: Log("BITFLIPGUARD: no free overlay notice, so this stays a log line"); break;
    }
    return 0;
}
void OnBitFlip(long repairs, const char* last) {
    reports::SetStateF("memory bit errors", "%ld repaired, last %s", repairs, last);
    if (repairs == 1)
        if (const HANDLE h = CreateThread(nullptr, 0, TellBitFlip, nullptr, 0, nullptr)) CloseHandle(h);
}
void StartBitflipguard(const Ctx& c) {
    auto bi = Info<bitflipguard::StartInfo>(c);
    bi.onRepair = &OnBitFlip;
    bitflipguard::Start(bi);
}

// UiNodeGuard (uinodeguard.cpp, [General] UiNodeGuard = 1): a null piece in a menu or HUD layout is left out for a frame
void StartUinodeguard(const Ctx& c) {
    auto ui = Info<uinodeguard::StartInfo>(c);
    ui.onSkip = [](long n, const char* last) { reports::SetStateF("null menu pieces", "%ld left out, last %s", n, last); };
    uinodeguard::Start(ui);
}

// GadgetListGuard (gadgetlistguard.cpp, [General] GadgetListGuard = 1): a missing part in a stage object's part list is read again or passed over
void StartGadgetlistguard(const Ctx& c) {
    auto gi = Info<gadgetlistguard::StartInfo>(c);
    gi.onSkip = [](long n, const char* last) { reports::SetStateF("missing object parts", "%ld passed over or read again, last %s", n, last); };
    gadgetlistguard::Start(gi);
}

// HoldKeyGap (holdkeygap.cpp, [General] HoldKeyGap = 3 default): a move branch key that falls between two uneven frames
// (held attack -> martial art at frame 12) is tested instead of skipped (human #120716, notes/hold-re-120730.md)
void StartHoldkeygap(const Ctx& c) {
    auto hki = Info<holdkeygap::StartInfo>(c);
    hki.setState = &reports::SetState;  // GH #154 last held presses in the report
    hki.lastRelease = &menulink::LastRelease;  // GH #154 player presses vs AI
    hki.anyDown = &menulink::AnyDown;  // human 2026-12-08: no stall time while no key / button is down (native PS pad)
    if (ControllerFeaturesOn()) holdkeygap::Start(hki);
}

// 1.7.48 SkipBootNotice (bootnotice.cpp, [Debug] SkipBootNotice, off by default):
// skips the every-boot autosave notice + the "reset settings?" warning, logs the boot sequencer state
void StartBootnotice(const Ctx& c) { bootnotice::Start(Info<bootnotice::StartInfo>(c)); }

}  // namespace

void StartPads(const Ctx& c) {
    StartPadguard(c);
    StartPadmaplock(c);
}

void Start(const Ctx& c) {
    StartUnfocused(c);
    StartAichainguard(c);
    StartCharhelp(c);
    StartMotionguard(c);
    StartResinfoguard(c);
    StartCoreguard(c);
    StartExitguard(c);
    StartBannerguard(c);
    StartDevresetguard(c);
    StartHidpoll(c);
    StartAssertguard(c);
    StartBitflipguard(c);
    StartUinodeguard(c);
    StartGadgetlistguard(c);
    StartHoldkeygap(c);
    StartBootnotice(c);
}

}  // namespace efguards
