// loadfault_calc.h - which faults of a module's DllMain / Init become a report. The loader keeps the game alive after them, so the
// unhandled-exception filter never sees them.
//  - Init: the loader's __except filter has the exact record: Fault().
//  - DllMain: Windows catches the fault itself and LoadLibrary only fails, so a first-chance handler is in place for the time of
//    that one load and hands every exception of the loading thread to FirstChance(). A first-chance exception alone proves nothing
//    (a module may probe memory under its own __try), so the last one is only kept, and it counts when the load then fails.
// A fault the game survived is a report on this PC, never an upload (Verdict.upload stays false).
// Pure, fixed storage, no allocation: FirstChance runs inside an exception handler. One loader thread. Tests: tests/loadfault_test.cpp, loader_smoke "faults".
#pragma once
#include <cstdint>

namespace loadfault {

enum class Phase { None, DllMain, Init };

constexpr uint32_t kCppThrow = 0xE06D7363u, kStackOverflow = 0xC00000FDu;

// An exception that can be the reason a load failed: an error status or a C++ throw. Debugger traffic (output strings, thread
// names, breakpoints), guard pages and other warnings are not. .NET's own throws (0xE0434352) are handled by its runtime.
constexpr bool IsFault(uint32_t code) { return (code >> 28) == 0xCu || code == kCppThrow; }

struct Seen {
    uint32_t code = 0;
    uintptr_t address = 0;
};

struct Verdict {
    bool report = false;
    bool upload = false;
    Phase phase = Phase::None;
    Seen what;
};

constexpr int kMaxReports = 8;  // a session; a broken install must not write a file per module

class Watch {
public:
    void Begin(Phase p, uint32_t tid) { tid_ = tid; last_ = {}; phase_ = p; }
    // The first-chance handler. True = the caller keeps the full record too (its copy belongs to `last`).
    bool FirstChance(uint32_t tid, uint32_t code, uintptr_t address) {
        if (phase_ != Phase::DllMain || tid != tid_ || !IsFault(code)) return false;
        last_ = {code, address};
        return true;
    }
    // Init's __except filter: the loader catches everything there, so everything it catches is a fault of the module.
    Verdict Fault(uint32_t code, uintptr_t address) {
        if (phase_ == Phase::None) return {};
        last_ = {code, address};
        return Close(true);
    }
    // The load or the Init call came back. loaded = false: LoadLibrary failed. A plain failure (missing import, DllMain said no) has
    // no exception and is only a log line.
    Verdict End(bool loaded) { return Close(!loaded && last_.code != 0); }
    bool Active() const { return phase_ != Phase::None; }

private:
    Verdict Close(bool faulted) {
        Verdict v;
        v.phase = phase_;
        v.what = last_;
        v.report = faulted && phase_ != Phase::None && reports_ < kMaxReports;
        if (v.report) ++reports_;
        phase_ = Phase::None;
        return v;
    }
    volatile uint32_t tid_ = 0;
    volatile Phase phase_ = Phase::None;
    Seen last_;
    int reports_ = 0;
};

}  // namespace loadfault
