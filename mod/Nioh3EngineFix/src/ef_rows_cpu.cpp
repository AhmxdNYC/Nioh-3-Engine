// ef_rows_cpu.cpp - Engine Fix's rows of the CPU page (ef_rows.h); its experimental switches are in ef_rows_exp.cpp.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "ef_rows.h"
#include "menu_shipped_defaults.h"
#include "patch_defaults.h"

namespace efrows {
namespace {
constexpr const char* kCpu = "Same picture. Applies now.";
constexpr const char* kCpuNext = "Same picture. Applies at the next launch.";

const char* W3Missing(const Row&, bool) { return Host().w3Enable ? nullptr : HookMissing(); }
Now W3Now(const Row&) { return {OnOff(*Host().w3Enable != 0), *Host().w3Enable != 0}; }
void W3Set(const Row&, int v) { InterlockedExchange(Host().w3Enable, v ? 1 : 0); }

bool W3ModeShown(const Row&) { return Host().wine && Host().w3Enable && Host().w3UseSleep; }
Now W3ModeNow(const Row&) {
    const bool sleep = *Host().w3UseSleep != 0;
    return {Say(sleep ? kGreen : kYellow, "%s", sleep ? "Sleep 1 ms" : "MsgWait"), sleep};
}
void W3ModeSet(const Row&, int v) { InterlockedExchange(Host().w3UseSleep, v ? 1 : 0); }

bool g_r1Auto = false;  // the ini holds -1: decided by the OS
bool g_r1AutoOn = false;
const char* R1Missing(const Row&, bool) { return Host().r1Timeout ? nullptr : HookMissing(); }
uint32_t R1Default() { return Host().r1Default ? Host().r1Default : 2; }
Now R1Now(const Row&) { return {WaitTimeoutText((int)*Host().r1Timeout), (int)*Host().r1Timeout}; }
int R1Next(const Row&, int cur, int dir) { return dir ? cur + dir : cur ? 0 : (int)R1Default(); }
void R1Set(const Row&, int v) { *Host().r1Timeout = (uint32_t)std::clamp(v, 0, 16); }
void R1Reset(const Row&, int) {  // the switch [Patches] R1 decides
    const int v = atoi(shipped_defaults::Get("Patches", "R1", "0"));
    g_r1Auto = v < 0;
    g_r1AutoOn = v < 0 ? Host().wine : v == 1;
    *Host().r1Timeout = g_r1AutoOn ? R1Default() : 0u;
}
void R1Save(const Row& r, Sink& out) {
    SaveNow(r, out);
    const bool on = *Host().r1Timeout != 0;  // 0 still installs the hook next launch
    Put(out, "Patches", "R1", g_r1Auto && on == g_r1AutoOn ? -1 : on);  // unchanged automatic stays automatic
}

const char* L1Missing(const Row&, bool full) {
    if (Host().l1Enable) return nullptr;
    if (Host().l1 != FixState::WineSkipped) return HookMissing();
    return full ? "Off on Linux/Proton. Turn on 'Sleeping frame limiter on Linux/Proton' on this page, then restart." : "off on Linux/Proton";
}
Now L1Now(const Row&) { return {OnOff(*Host().l1Enable != 0), *Host().l1Enable != 0}; }
void L1Set(const Row&, int v) { InterlockedExchange(Host().l1Enable, v ? 1 : 0); }

const char* WkMissing(const Row&, bool) { return Host().wkEnable ? nullptr : HookMissing(); }
Now WkNow(const Row&) { return {OnOff(*Host().wkEnable != 0), *Host().wkEnable != 0}; }
void WkSet(const Row&, int v) { *Host().wkEnable = v ? 1u : 0u; }

int g_l1Wine = 0, g_l1WineAutoVal = 0;
bool g_l1WineAuto = false;
bool OnProton(const Row&) { return Host().wine; }
Now L1WineNow(const Row&) { return {NextLaunchSwitch(g_l1Wine, Host().l1OnWine), g_l1Wine, true, g_l1Wine != Host().l1OnWine, true}; }
void L1WineSet(const Row&, int v) { g_l1Wine = v ? 1 : 0; }
void L1WineReset(const Row&, int v) {
    g_l1WineAuto = v < 0;
    g_l1Wine = g_l1WineAutoVal = v < 0 ? (Host().wine ? 1 : 0) : v;
}
void L1WineSave(const Row& r, Sink& out) { Put(out, r.section, r.key, g_l1WineAuto && g_l1Wine == g_l1WineAutoVal ? -1 : g_l1Wine != 0); }

const Row kRows[] = {
    {{10, "W3", "Window thread sleeps instead of spinning", "(W3)", "The thread for window messages sleeps for up to 1 ms instead of keeping a processor core busy.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "W3", nullptr, W3Missing, W3Now, Flip, W3Set, ResetSwitch, SaveNow, W3Set},
    {{11, "W3WineSleep", "Its way of waiting (Linux/Proton)", "(W3 mode)", "Sleep 1 ms wakes up rarely; the Windows wait wakes up about 24,000 times a second there.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "W3WineSleep", W3ModeShown, nullptr, W3ModeNow, Flip, W3ModeSet, ResetSwitch, SaveNow, W3ModeSet},
    {{12, "R1", "Longest wait for the graphics card", "(R1)", "The game thread sleeps while it waits for the graphics card, for at most this long at a time. 0 = the game's own way, which keeps a core busy.",
      kCpu, N3SEC_KIND_NUMBER, true, true, 0, 16, 1},
     "Tuning", "R1_TimeoutMs", nullptr, R1Missing, R1Now, R1Next, R1Set, R1Reset, R1Save, R1Set},
    {{13, "L1", "Frame limiter sleeps instead of spinning", "(L1)", "The frame limiter sleeps until the next frame is due instead of keeping a processor core busy.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "L1", nullptr, L1Missing, L1Now, Flip, L1Set, ResetSwitch, SaveNow, L1Set},
    {{14, "WK", "Fewer useless wake-ups of workers", "(WK)", "A worker thread is not woken when there is no work waiting.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "WK", nullptr, WkMissing, WkNow, Flip, WkSet, ResetSwitch, SaveNow, WkSet},
    {{15, "L1OnWine", "Sleeping frame limiter on Linux/Proton", "(L1)", "Uses 'Frame limiter sleeps instead of spinning' on Linux/Proton too.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "L1OnWine", OnProton, nullptr, L1WineNow, Flip, L1WineSet, L1WineReset, L1WineSave, nullptr},
};
}  // namespace

Page CpuRows() { return {kRows, (int)(sizeof kRows / sizeof kRows[0])}; }
void CpuStart(const wchar_t* ini) {
    g_r1Auto = (int)patchdef::PatchIniInt(L"R1", 0, ini) < 0;
    g_r1AutoOn = Host().r1Timeout && *Host().r1Timeout;
    g_l1WineAuto = (int)patchdef::PatchIniInt(L"L1OnWine", 0, ini) < 0;
    g_l1Wine = g_l1WineAutoVal = Host().l1OnWine;
}
}  // namespace efrows
