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
        const std::string who = owner ? owner : "";  // read before the lock: a bad pointer must not leave it held
        std::lock_guard<std::mutex> g(m_);
        for (auto& e : v_) if (e.target == target && e.cb == cb) return -2;  // duplicate
        v_.push_back({target, order, cb, who, seq_++});
        std::stable_sort(v_.begin(), v_.end(), [](const HookEntry& a, const HookEntry& b) {
            if (a.target != b.target) return a.target < b.target;
            if (a.order != b.order) return a.order < b.order;
            if (a.owner != b.owner) return a.owner < b.owner;
            return a.seq < b.seq;
        });
        return 0;
    }
    int list(uintptr_t target, void** out, int max) const {
        std::vector<void*> hit;
        {
            std::lock_guard<std::mutex> g(m_);
            for (auto& e : v_) if (e.target == target) hit.push_back(e.cb);
        }
        for (int i = 0; out && i < max && i < (int)hit.size(); ++i) out[i] = hit[(size_t)i];
        return (int)hit.size();
    }
private:
    mutable std::mutex m_;
    std::vector<HookEntry> v_;
    uint32_t seq_ = 0;
};
