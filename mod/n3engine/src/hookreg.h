// Ordered hook-callback registry (pure, testable). Same order every run: (order, owner, registration index).
#pragma once
#include <stdint.h>
#include <string>
#include <vector>
#include <algorithm>
#include <mutex>

struct HookEntry { uintptr_t target; int order; void* cb; std::string owner; uint32_t seq; };

class HookRegistry {
public:
    int add(uintptr_t target, int order, void* cb, const char* owner) {
        if (!target || !cb) return -1;
        std::lock_guard<std::mutex> g(m_);
        for (auto& e : v_) if (e.target == target && e.cb == cb) return -2;  // duplicate
        v_.push_back({target, order, cb, owner ? owner : "", seq_++});
        std::stable_sort(v_.begin(), v_.end(), [](const HookEntry& a, const HookEntry& b) {
            if (a.target != b.target) return a.target < b.target;
            if (a.order != b.order) return a.order < b.order;
            if (a.owner != b.owner) return a.owner < b.owner;
            return a.seq < b.seq;
        });
        return 0;
    }
    int list(uintptr_t target, void** out, int max) const {
        std::lock_guard<std::mutex> g(m_);
        int n = 0;
        for (auto& e : v_) if (e.target == target) { if (n < max && out) out[n] = e.cb; ++n; }
        return n;
    }
private:
    mutable std::mutex m_;
    std::vector<HookEntry> v_;
    uint32_t seq_ = 0;
};
