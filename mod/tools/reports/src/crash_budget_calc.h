// crash_budget_calc.h - how many crash files one game start may write, and which crash is the same one again.
// The game can live on after a crash (its "Fatal error" box stays open, or a filter behind ours continues), and then the same crash comes
// back: 466 files of 80 KB in one start (12-22). The first record is always written in full. After it:
//   the same crash again -> no second file; a different one -> its own file, until kMaxRecords.
// Popups may use only part of the room: a box whose text keeps changing must not use up the place of a real exception that comes later.
// No locks, no allocation; one thread (crashreport.cpp Writer). Test: tests/reports_core_test.cpp.
#pragma once
#include <cstddef>
#include <cstdint>

namespace crash_budget {

constexpr int kMaxRecords = 12, kMaxPopups = 6;

enum class Kind { Exception, Popup, Other };  // Other: an abort without a record. Nothing says that two of them are the same.
enum class Verdict { Write, Same, Full };

inline uint64_t Mix(uint64_t h, const void* p, size_t n) {  // FNV-1a
    for (size_t i = 0; i < n; ++i) h = (h ^ static_cast<const unsigned char*>(p)[i]) * 1099511628211ull;
    return h;
}
constexpr uint64_t kSeed = 14695981039346656037ull;

// The whole call stack, not the address alone: every C++ throw has the same address (RaiseException).
inline uint64_t ExceptionId(uint32_t code, uint64_t address, const uint64_t* frames, int n) {
    uint64_t h = Mix(Mix(kSeed, &code, sizeof code), &address, sizeof address);
    return n > 0 ? Mix(h, frames, sizeof *frames * (size_t)n) : h;
}
inline uint64_t PopupId(const char* text) {
    uint64_t h = kSeed;
    for (; *text; ++text) h = Mix(h, text, 1);
    return h;
}

class Budget {
public:
    bool First() const { return tried_ == 0; }  // the first one needs no id: nothing may come before its file
    Verdict Ask(Kind k, uint64_t id) const {
        for (int i = 0; k != Kind::Other && i < kept_; ++i)
            if (seen_[i].kind == k && seen_[i].id == id) return Verdict::Same;
        return tried_ >= kMaxRecords || (k == Kind::Popup && popups_ >= kMaxPopups) ? Verdict::Full : Verdict::Write;
    }
    // written = false: no file came of it, so the same crash may try again (it still counts).
    void Done(Kind k, uint64_t id, bool written) {
        ++tried_;
        if (k == Kind::Popup) ++popups_;
        if (written && kept_ < kMaxRecords) seen_[kept_++] = {k, id};
    }
    int Tried() const { return tried_; }

private:
    struct Seen { Kind kind; uint64_t id; };
    Seen seen_[kMaxRecords] = {};
    int tried_ = 0, popups_ = 0, kept_ = 0;
};

}  // namespace crash_budget
