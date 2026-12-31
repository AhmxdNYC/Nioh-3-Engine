// ef_present.h - Engine Fix as a client of the Present tool (shared/abi/present_abi.h v3): its GPU-queue and per-frame code, in the
// order it has always had. The tool holds the hooks; nothing here hooks Present or the queue.
#pragma once
#include <cstdint>

struct N3PrRates;

namespace efpresent {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;
    uint8_t* base = nullptr;  // Nioh3.exe image base
    bool knownBuild = false;
    bool wine = false;
    void (*onRates)(double rendered, double ticks) = nullptr;  // TG: every rates window (~0.5 s), on the presenting thread
    void (*onRatesLost)() = nullptr;                           // no more of them this session
};
// After the features' own Start (they say what they want) and before osd::Start (it asks the tool whether to hook at all).
void Start(const StartInfo& info);

// Any thread; 0 without the tool.
int64_t Frames();       // frames the game itself presented (no generated ones)
bool Rates(N3PrRates& out);  // the newest window of frame rates (shared/abi/present_abi.h), false = none yet
bool NoGeneratedFrames();    // measured, and no generated frames reach the screen
int64_t LastPresent();  // QPC of the newest Present on any swapchain, 0 = none yet

}  // namespace efpresent
