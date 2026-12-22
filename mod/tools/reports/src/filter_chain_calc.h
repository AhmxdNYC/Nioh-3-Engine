// filter_chain_calc.h - our unhandled-exception filter, armed twice. Reports arms at once; the game may set its own filter later and
// replace ours, so Reports arms again. If the game's filter calls the one it replaced, that is ours: ours -> game's -> ours ->
// game's ... without end. Here each round of ours calls the next older filter, so every filter runs once:
//   ours (writes the report) -> the game's -> ours again (no second report) -> the one before the game's -> done.
// Set(f) = SetUnhandledExceptionFilter: installs f, returns the one before. tid = the calling thread.
// No locks, no allocation, no thread-local storage (Run is on the crash path); a second thread that crashes at the same time has a
// count of its own. Arm from one thread. Test: tools/reports/tests/reports_core_test.cpp.
#pragma once
#include <atomic>
#include <cstdint>

namespace filter_chain {

constexpr int kMaxOlder = 4, kThreads = 8;
constexpr long kContinueSearch = 0;  // EXCEPTION_CONTINUE_SEARCH

template <class Fn>
class Chain {
public:
    // Installs ours. True = someone had replaced it since the last Arm (always true the first time when a filter was there).
    template <class Set>
    bool Arm(Fn ours, Set&& set) {
        const Fn old = set(ours);
        if (!old || old == ours) return false;
        const int n = count_.load();
        int keep = 0;  // older ones, without old: a filter set twice stays in the list once, as the newest
        Fn next[kMaxOlder] = {};
        for (int i = 0; i < n; ++i)
            if (older_[i].load() != old) next[keep++] = older_[i].load();
        if (keep == kMaxOlder) {  // full: the oldest but one goes, so the filter from before us still ends the chain
            for (int i = 1; i + 1 < keep; ++i) next[i] = next[i + 1];
            --keep;
        }
        next[keep++] = old;
        for (int i = 0; i < keep; ++i) older_[i].store(next[i]);
        count_.store(keep);
        return true;
    }
    int Older() const { return count_.load(); }

    // The body of our filter. report() runs once per crash of a thread, before any other filter; call(fn) calls an older filter.
    template <class Report, class Call>
    long Run(uint32_t tid, Report&& report, Call&& call) {
        const int s = Slot(tid);
        if (s < 0) return kContinueSearch;  // more threads crash at once than we count: the others have written it
        const int depth = depth_[s].fetch_add(1);
        if (depth == 0) report();
        const int i = count_.load() - 1 - depth;
        const Fn next = i >= 0 ? older_[i].load() : nullptr;
        const long r = next ? call(next) : kContinueSearch;
        if (depth_[s].fetch_sub(1) == 1) tid_[s].store(0);
        return r;
    }

private:
    int Slot(uint32_t tid) {
        for (int i = 0; i < kThreads; ++i)
            if (tid_[i].load() == tid) return i;
        for (int i = 0; i < kThreads; ++i) {
            uint32_t none = 0;
            if (tid_[i].compare_exchange_strong(none, tid)) { depth_[i].store(0); return i; }
        }
        return -1;
    }
    std::atomic<Fn> older_[kMaxOlder] = {};
    std::atomic<int> count_{0};
    std::atomic<uint32_t> tid_[kThreads] = {};
    std::atomic<int> depth_[kThreads] = {};
};

}  // namespace filter_chain
