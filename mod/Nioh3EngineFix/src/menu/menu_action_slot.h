// menu_action_slot.h - the last accepted mod-menu action (page + row text, human #121835), kept by EngineFix and taken once by
// whoever logs it (Training's Fight now line) through the menustate service's take_action (shared/abi/menustate_abi.h).
// 2.0.28 layers audit: replaces EngineFix calling Nioh3Training_SetMenuAction. Any thread; a writer and a taker never share the bytes
// (state 0 empty, 1 owned by one side, 2 published), so a reader never sees a torn line. Pure: no Windows; tests/menu_action_slot_test.cpp.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>

namespace menu_action {

constexpr uint64_t kMaxAgeMs = 3000;

struct Slot {
    char page[96] = {};
    char row[112] = {};
    uint64_t at = 0;
    std::atomic<int> st{0};

    bool Own() {
        for (int n = 0; n < 64; ++n) {
            int e = 0;
            if (st.compare_exchange_weak(e, 1, std::memory_order_acq_rel, std::memory_order_relaxed)) return true;
            e = 2;
            if (st.compare_exchange_weak(e, 1, std::memory_order_acq_rel, std::memory_order_relaxed)) return true;
        }
        return false;
    }
    static void Copy(char* dst, size_t n, const char* s) {
        size_t i = 0;
        if (!s) s = "";
        for (; *s && i + 1 < n; ++s) {
            unsigned char c = (unsigned char)*s;
            if (c < 32 || c == '"' || c == '%') c = ' ';
            dst[i++] = (char)c;
        }
        dst[i] = 0;
    }
    // now: a monotonic ms clock (GetTickCount64)
    void Put(const char* pg, const char* rw, uint64_t now) {
        if (!Own()) return;
        Copy(page, sizeof page, pg && pg[0] ? pg : "(none)");
        Copy(row, sizeof row, rw && rw[0] ? rw : "(no row)");
        at = now ? now : 1;
        st.store(2, std::memory_order_release);
    }
    // 1 = filled (and the slot is empty again), 0 = nothing younger than kMaxAgeMs
    int Take(char* pg, int pageCap, char* rw, int rowCap, uint64_t now) {
        if (pg && pageCap > 0) pg[0] = 0;
        if (rw && rowCap > 0) rw[0] = 0;
        int e = 2;
        if (!st.compare_exchange_strong(e, 1, std::memory_order_acq_rel, std::memory_order_relaxed)) return 0;
        const uint64_t t = at;
        const bool fresh = t && now >= t && now - t <= kMaxAgeMs;
        if (fresh && pg && pageCap > 0) Copy(pg, (size_t)pageCap, page);
        if (fresh && rw && rowCap > 0) Copy(rw, (size_t)rowCap, row);
        at = 0;
        st.store(0, std::memory_order_release);
        return fresh ? 1 : 0;
    }
};

}  // namespace menu_action
