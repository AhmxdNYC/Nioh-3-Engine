// ef_rows_calc_test.cpp - texts, colors and steps of Engine Fix's own rows (src/ef_rows_calc.h). No game.
#include "../../shared/fg_state_calc.h"
#include "../src/ef_rows_calc.h"
#include <cwchar>
#include <string>
#include <vector>
namespace {
#include "../../common/save_diff_calc.h"
#include "../src/ef_rows_preset_calc.h"
}
#include "../src/ef_rows_stats_calc.h"
using namespace efrows;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
static bool Is(const Text& t, const char* s, uint32_t c) {
    if (!std::strcmp(t.s, s) && t.color == c) return true;
    std::printf("  got \"%s\" %06X\n", t.s, t.color);
    return false;
}
int main() {
    CHECK(Is(OnOff(true), "ON", kGreen) && Is(OnOff(false), "OFF", kGray));
    CHECK(Is(NextLaunchSwitch(1, 1), "ON", kGreen) && Is(NextLaunchSwitch(0, 1), "OFF  * restart", kYellow));
    CHECK(Is(WorkerCapText(0, 0), "off", kGray) && Is(WorkerCapText(10, 10), "10 threads", kGreen));
    CHECK(Is(WorkerCapText(0, 8), "off  * restart", kYellow) && Is(WorkerCapText(8, 0), "8 threads  * restart", kYellow));
    CHECK(WorkerCapNext(0, 0) == 10 && WorkerCapNext(9, 0) == 0 && WorkerCapNext(0, 1) == 6 && WorkerCapNext(31, 1) == 31);
    CHECK(WorkerCapNext(6, -1) == 0 && WorkerCapNext(0, -1) == 0 && WorkerCapNext(12, -1) == 11);
    CHECK(WorkerCapClamp(-3) == 0 && WorkerCapClamp(2) == 6 && WorkerCapClamp(99) == 31);
    CHECK(Is(LatencyText({0, 0, 0}), "game (?)", kGray) && Is(LatencyText({0, 1, 1}), "game (1)", kGray));
    CHECK(Is(LatencyText({2, 1, 1}), "2 (game 1)", kGreen) && Is(LatencyText({2, 1, 2}), "2 (n/a: unsupported)", kDim));
    CHECK(Is(LatencyText({0, 1, 2}), "game (n/a: unsupported)", kDim));
    CHECK(LatencyNext(0, 0) == 1 && LatencyNext(3, 0) == 0 && LatencyNext(3, 1) == 0 && LatencyNext(0, -1) == 3);
    CHECK(Is(FrameWarpText(0, true, true), "OFF", kGray) && Is(FrameWarpText(1, true, true), "failed - see the log", kDim));
    CHECK(Is(FrameWarpText(2, false, true), "ON (diagnostic)", kYellow) && Is(FrameWarpText(1, false, true), "ON", kGreen));
    CHECK(Is(FrameWarpText(1, false, false), "ON (needs FSR frame generation)", kYellow));
    CHECK(Is(WaitTimeoutText(2), "2 ms", kGreen) && Is(WaitTimeoutText(0), "0 ms (game default)", kGray));
    CHECK(Is(InputDelayText(-1), "ON  measuring...", kGreen) && Is(InputDelayText(23450), "ON  23.4 ms", kGreen));
    CHECK(Is(TickGovernorText(1, 48), "ON  ticks <= 48", kGreen) && Is(TickGovernorText(1, 0), "ON  (idle)", kGreen) && Is(TickGovernorText(0, 48), "ON  (idle)", kGreen));
    CHECK(Is(TickGovernorText(2, 48), "ON  (needs sleeping limiter)", kYellow) && Is(TickGovernorText(3, 48), "ON  (needs real-speed fix)", kGreen) && Is(TickGovernorText(4, 48), "ON  (idle)", kGreen));
    CHECK(Is(ExpBootText(1, 1, false, true, true), "failed - see the log", kDim) && Is(ExpBootText(1, 1, false, false, false), "not found on this game version - see the log", kDim));
    CHECK(Is(ExpBootText(0, 0, false, true, true), "OFF  (ini)  (auto)", kGray) && Is(ExpBootText(1, 1, true, true, false), "ON", kGreen));
    CHECK(Is(ExpBootText(0, 1, false, true, false), "OFF  * restart", kYellow) && Is(ExpBootText(1, 0, true, true, false), "ON  * restart", kYellow));
    CHECK(Is(GameOptText(nullptr, "", false, false, true, false), "?", kDim) && Is(GameOptText("Off", "", false, false, true, false), "Off", kGray));
    CHECK(Is(GameOptText("FSR", "", true, false, true, false), "FSR", kGreen) && Is(GameOptText("FSR", "", true, true, true, false), "FSR  switching...", kYellow));
    CHECK(Is(GameOptText("120", " fps", true, false, false, false), "120 fps  (game's Options)", kGreen));
    CHECK(Is(GameOptText("Off", "", false, false, true, true), "Off (off with DLSS frame generation)", kDim));
    CHECK(Is(FpsText(false, true, 60, 120), "measuring...", kDim) && Is(FpsText(true, false, 59.6, 59.6), "60", kWhite) && Is(FpsText(true, true, 60, 120), "60 real, 120 on screen", kGreen));
    CHECK(Is(UpscalerText(nullptr, -1), "?", kDim) && Is(UpscalerText("OFF", 0), "OFF (native)", kWhite) && Is(UpscalerText("DLSS", 1), "DLSS", kWhite));
    int v = 7;
    CHECK(Whole("12", v) && v == 12 && Whole("-1", v) && v == -1 && !Whole("1x", v) && !Whole("", v) && !Whole(nullptr, v));

    const Words w = {5, "WorkerCap", "Limit", "(X)", "what", "effect", N3SEC_KIND_NUMBER, true, true, 0, 31, 1};
    N3SectionRowV3 r;
    Fill(w, {WorkerCapText(8, 0), 8, true, true, true}, &r.v2, sizeof r);
    CHECK(r.v2.key == 5 && !std::strcmp(r.v2.anchor, "item.WorkerCap") && !std::strcmp(r.raw, "8") && r.kind == N3SEC_KIND_NUMBER && r.hi == 31);
    CHECK(r.v2.flags == (N3SEC_ROW_STEPPER | N3SEC_ROW_RESET | N3SEC_ROW_CHANGED | N3SEC_ROW_RESTART) && r.choice == -1);
    Now off;
    off.usable = false;
    CHECK((Flags(w, off) & (N3SEC_ROW_DIM | N3SEC_ROW_DISABLED)) == (N3SEC_ROW_DIM | N3SEC_ROW_DISABLED));
    std::memset(&r, 0x5A, sizeof r);  // a menu that knows only v1 rows: nothing past them is written
    Fill(w, {OnOff(true)}, &r.v2, N3SECTIONS_ROW_V1_SIZE);
    CHECK((unsigned char)r.v2.anchor[0] == 0x5A && (unsigned char)r.raw[0] == 0x5A && !std::strcmp(r.v2.value, "ON"));
    const std::vector<std::wstring> base = {L"ExtraPerf", L"xcld", L"3", L"ExtraPerf", L"XSHARP", L"2", L"Perf", L"VrsCeiling", L"1", L"Patches", L"XCLD", L"1"};
    CHECK((presetleave::Without(base) == std::vector<std::wstring>{L"ExtraPerf", L"XSHARP", L"2", L"Patches", L"XCLD", L"1"}));
    const std::vector<std::wstring> shade = {L"Patches", L"VRR", L"1", L"Perf", L"VrsWideExclude", L"0"}, far_ = {L"ExtraPerf", L"RenderDistance", L"0.75"};
    CHECK(presetleave::SetByHand(shade, true, false) && !presetleave::SetByHand(shade, false, true));
    CHECK(presetleave::SetByHand(far_, false, true) && !presetleave::SetByHand(far_, true, false) && !presetleave::SetByHand({L"ExtraPerf", L"XSHARP", L"1"}, true, true));
    {   // the game's frame generation: setting and rates -> state -> text
        fgstate::Status s;
        CHECK(fgstate::StateOf(s) == fgstate::kUnknown);
        s.setting = 0;
        s.active = true;
        CHECK(fgstate::StateOf(s) == fgstate::kOff);
        s.setting = 2;
        CHECK(fgstate::StateOf(s) == fgstate::kRunning);
        s.active = false;
        CHECK(fgstate::StateOf(s) == fgstate::kStarting);  // no rates yet
        s.measured = true;
        CHECK(fgstate::StateOf(s) == fgstate::kNotRunning && fgstate::StateOf(s, true) == fgstate::kStarting);
        s.pauseReason = -1;  // the GameState tool does not know
        CHECK(fgstate::StateOf(s) == fgstate::kNotRunning);
        s.pauseReason = 3;
        s.state = fgstate::StateOf(s);
        char t[64];
        CHECK(s.state == fgstate::kPaused && fgstate::StateText(s, t, sizeof t) == 2 && !std::strcmp(t, "ON - paused (loading)"));
        s.pauseReason = 0;
        s.presenter = true;
        CHECK(fgstate::StateOf(s) == fgstate::kPaused && !fgstate::TypeName(4) && !fgstate::TypeName(-1) && !std::strcmp(fgstate::TypeName(3), "XeSS"));
    }
    {   // the live numbers: a window of 2 s, one 32-bit counter that wrapped, tick counters at 10 MHz
        Counters a, b;
        a.wkKept = 0xFFFFFFF0u;
        b.wkKept = 0x10u;
        b.w3 = 200, b.l1 = 120, b.fg = 3, b.wkSkipped = 50, b.w6 = 100, b.w6Ticks = 500000, b.fpcHits = 3, b.fpcMisses = 1, b.ppSkipped = 8, b.wg = 40, b.ds = 6;
        const Rates per = RatesOf(a, b, 2.0, 1e7);
        char t[240];
        StatsText(Rates{}, t, sizeof t);
        CHECK(!std::strcmp(t, "Stats/s: measuring..."));
        StatsText(per, t, sizeof t);
        CHECK(!std::strcmp(t, "Stats/s: W3 100  L1 60  F1 2  WK kept 16 skipped 25"));
        ExpStatsText(per, t, sizeof t);
        CHECK(!std::strcmp(t, "Exp/s: W6 50 x 500us  GF 0 x 0us  PP skip 4  FPC hit 75%  M1 0  X1 0  E1 0  WG skip 20  DS 3"));
        ExpStatsText(RatesOf(b, b, 1.0, 1e7), t, sizeof t);
        CHECK(std::strstr(t, "W6 0 x 0us") && std::strstr(t, "FPC hit -  M1"));
    }
    std::printf(g_fail ? "FAILED %d\n" : "ef_rows_calc: ALL PASSED\n", g_fail);
    return g_fail != 0;
}
