// replaycuts.cpp - see ../shared/ef/replaycuts.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "../shared/ef/replaycuts.h"
#include "../Nioh3EngineFix/src/patcher.h"

struct GcvSlot {
    volatile uint64_t fence, value;
};
extern "C" {
extern GcvSlot gcv_tab[16];
extern volatile uint64_t gcv_hits;
}

namespace replaycuts {

Settings set;
AllocFn g_alloc = nullptr;

namespace {
volatile uint64_t g_reads = 0;
bool g_on = false;

uint64_t Read(void* fence) {
    g_reads = g_reads + 1;
    return (*reinterpret_cast<uint64_t(__stdcall***)(void*)>(fence))[0x40 / 8](fence);
}

// The slot of this fence; a new one takes a reference before it can be seen. Table full: null, and the fence is read each time.
GcvSlot* SlotOf(void* f) {
    const uint64_t key = (uint64_t)(uintptr_t)f;
    for (GcvSlot& s : gcv_tab) {
        if (s.fence == key) return &s;
        if (s.fence) continue;
        using RefFn = ULONG(__stdcall*)(void*);
        (*reinterpret_cast<RefFn**>(f))[1](f);
        const LONG64 was = InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(&s.fence), (LONG64)key, 0);
        if (!was) return &s;
        (*reinterpret_cast<RefFn**>(f))[2](f);
        if ((uint64_t)was == key) return &s;
    }
    return nullptr;
}

uint64_t ReadAndKeep(void* fence, GcvSlot* s) {
    const uint64_t v = Read(fence);
    if (!s) s = SlotOf(fence);
    if (s && v > s->value) s->value = v;  // a lost race keeps another value read from this fence
    return v;
}

void LoadGCV(const ef::LoadCtx& c) { set.gcv = c.num(L"Patches", L"GCV", set.gcv); }

void InstallGCV(const ef::InstallCtx& cx) {
    if (!set.gcv) return;
    g_on = cx.group("GCV", true, [&] {
        g_alloc = reinterpret_cast<AllocFn>(ef::Callee(cx.item("GCV5")->addr));
        return cx.inModule((uintptr_t)g_alloc);
    });
    cx.log("GCV: %s (the graphics card's progress is asked only when the last answer is too old, compute dispatches)", g_on ? "ON" : "NOT installed");
}

void TickGCV(unsigned sec) {
    static uint64_t h0 = 0, r0 = 0;
    if (!g_on || sec % 300) return;
    const uint64_t h = gcv_hits, r = g_reads;
    N3EngineFix_Log("GCV: per second %.0f answers kept, %.0f read from the card", (double)(h - h0) / 300, (double)(r - r0) / 300);
    h0 = h, r0 = r;
}
}  // namespace

const ef::Feature kGCV = {"GCV", &LoadGCV, &InstallGCV, &TickGCV};

}  // namespace replaycuts

// From gcvCore: the kept value is too old (slot = the fence's) or there is none (null)
extern "C" uint64_t GcvSlow(void* fence, uint64_t, GcvSlot* slot) { return replaycuts::ReadAndKeep(fence, slot); }

extern "C" bool GcvAlloc(void* ring, uint64_t size, uint64_t stamp, uint64_t completed, void* out, uint64_t* needed, uint8_t* ctx) {
    using namespace replaycuts;
    // no spare block header ([ring+30h]): only then the allocator looks at more blocks than it needs, so it gets today's value
    if (!*reinterpret_cast<void**>(static_cast<uint8_t*>(ring) + 0x30)) completed = ReadAndKeep(*reinterpret_cast<void**>(ctx + 0x20), nullptr);
    if (g_alloc(ring, size, stamp, completed, out, needed)) return true;
    const uint64_t now = ReadAndKeep(*reinterpret_cast<void**>(ctx + 0x20), nullptr);
    return now > completed && g_alloc(ring, size, stamp, now, out, needed);
}
