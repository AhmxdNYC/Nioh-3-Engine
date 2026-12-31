// The table behind Core's "modules" service (shared/abi/modules_abi.h). Writers are serialized by the caller; readers never lock and
// never allocate: an entry is complete before the count that shows it, its texts live as long as the process, and only state,
// fault_code and image change afterwards. Test: tests/svc_test.cpp.
#pragma once
#include <string.h>
#include <wchar.h>
#include <atomic>
#include <string>
#include "../../shared/abi/modules_abi.h"

namespace n3svc {
struct ModTable {
    static constexpr int kMax = 256;
    N3ModuleInfo* rows[kMax] = {};
    std::atomic<int> n{0};

    static const char* Keep(const char* s) { return s && *s ? (new std::string(s))->c_str() : ""; }
    static const wchar_t* Keep(const wchar_t* s) { return s && *s ? (new std::wstring(s))->c_str() : L""; }

    // the new entry's index, -1 = refused (no name, full, or a caller built for another entry)
    int add(const N3ModuleInfo* in) { return put(Copy(in)); }
    // The two halves of add: Copy reads the caller's texts, so it runs before the writers' lock is taken. nullptr = refused.
    static N3ModuleInfo* Copy(const N3ModuleInfo* in) {
        if (!in || in->size != sizeof(N3ModuleInfo) || !in->name || !*in->name) return nullptr;
        N3ModuleInfo* r = new N3ModuleInfo(*in);
        r->name = Keep(in->name);
        r->version = Keep(in->version);
        r->folder = Keep(in->folder);
        r->dll = Keep(in->dll);
        r->ini = Keep(in->ini);
        r->log = Keep(in->log);
        r->report_file = Keep(in->report_file);
        r->file = Keep(in->file);
        return r;
    }
    int put(N3ModuleInfo* r) {
        const int i = n.load(std::memory_order_relaxed);
        if (!r || i >= kMax) return -1;  // full: the copy is lost, at most a few texts
        rows[i] = r;
        n.store(i + 1, std::memory_order_release);
        return i;
    }
    // image and fault code first: whoever sees the new state sees them too
    bool set(int i, int state, uint32_t code, void* image) {
        if (i < 0 || i >= n.load(std::memory_order_relaxed)) return false;
        rows[i]->image = image;
        rows[i]->fault_code = code;
        std::atomic_thread_fence(std::memory_order_release);
        rows[i]->state = state;
        return true;
    }
    int count() const { return n.load(std::memory_order_acquire); }
    const N3ModuleInfo* get(int i, uint32_t need) const {
        return i >= 0 && i < count() && need && need <= sizeof(N3ModuleInfo) ? rows[i] : nullptr;
    }
};
}  // namespace n3svc
