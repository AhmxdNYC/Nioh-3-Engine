// psojournal_bootlist.cpp - PJ / PL: the real end of the game's boot PSO list (design: psojournal_gate_calc.h).
//
// Finds PreloadPSOLoadRequest::Execute by its byte pattern (unique in the executable sections; wildcards only on
// displacements) and its one vtable slot (the only qword in the image's read-only data sections that points at it), and swaps that
// data pointer for BootListExec (the same kind of hook as PJ's D3D12 vtable hooks; no game code byte changes). The
// wrapper calls the game's Execute with every argument register unchanged and returns its result; around the call it
// records "running" (entry) and "returned" (exit, only when the request's own done byte +98h is set, i.e. the list was
// really created). The gate thread (psojournal_prewarm.cpp) reads the phase. Not found / not unique / patch refused:
// nothing is hooked and the gate uses its fallback (quiet + minimum creates), logged once.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <atomic>

#include "psojournal_internal.h"
#include "../shared/freeze_guard.h"

namespace pj {
namespace detail {

std::atomic<int> g_blPhase{0};
std::atomic<bool> g_blHooked{false};
std::atomic<int64_t> g_blStartQpc{0}, g_blEndQpc{0};
std::atomic<uint64_t> g_blCreates{0};
BootListCounts g_blCounts;
char g_blWhy[160] = "not looked up yet";

namespace {
using ExecFn = uint64_t(__cdecl*)(void*, void*, void*, void*);
ExecFn g_blOrig = nullptr;
std::atomic<bool> g_blTried{false};

// The game's Execute(request, args): every integer argument register is passed through (Execute reads rcx / rdx only;
// r8 / r9 are forwarded in case), the result returned as is. Only the first run that ends with the done byte set counts.
uint64_t __cdecl BootListExec(void* req, void* a2, void* a3, void* a4) {
    int expect = 0;
    const bool mine = g_blPhase.compare_exchange_strong(expect, 1, std::memory_order_acq_rel);
    if (mine) g_blStartQpc.store(Qpc(), std::memory_order_release);
    const uint64_t r = g_blOrig(req, a2, a3, a4);
    if (mine) {
        // the request is alive here (its owner frees it after seeing the done byte); read inside __try all the same
        uint8_t raw[gate::kReqDone + 1 - (gate::kReqList + gate::kListGfx)] = {};
        const uint8_t* at = static_cast<const uint8_t*>(req) + gate::kReqList + gate::kListGfx;
        const bool ok = req && SafeCopy(raw, at, sizeof raw);
        const uint8_t done = ok ? raw[sizeof raw - 1] : 0;
        if (done == 1) {
            BootListCounts c;
            c.ok = true;
            auto u32 = [&](size_t listOff) {
                uint32_t v;
                memcpy(&v, raw + (listOff - gate::kListGfx), 4);
                return v;
            };
            c.gfx = u32(gate::kListGfx);
            c.cs = u32(gate::kListCs);
            c.gfxDone = u32(gate::kListGfxDone);
            c.csDone = u32(gate::kListCsDone);
            g_blCounts = c;
            g_blEndQpc.store(Qpc(), std::memory_order_release);
            g_blPhase.store(2, std::memory_order_release);
        } else {
            g_blStartQpc.store(0, std::memory_order_release);  // first: the next run must not begin with this one's time
            g_blPhase.store(0, std::memory_order_release);  // refused / failed run (no list made): wait for the next one
        }
    }
    return r;
}

struct Region {
    const uint8_t* p;
    size_t n;
};
// committed, readable pages of [p, p+n) as runs (at most cap)
int Readable(const uint8_t* p, size_t n, Region* out, int cap) {
    int k = 0;
    const uint8_t* end = p + n;
    while (p < end && k < cap) {
        MEMORY_BASIC_INFORMATION mi{};
        if (!VirtualQuery(p, &mi, sizeof mi)) break;
        const uint8_t* rEnd = static_cast<const uint8_t*>(mi.BaseAddress) + mi.RegionSize;
        if (rEnd > end) rEnd = end;
        const DWORD pr = mi.Protect & 0xFF;
        const bool ok = mi.State == MEM_COMMIT && !(mi.Protect & PAGE_GUARD) && pr != PAGE_NOACCESS && pr != 0;
        if (ok) {
            if (k && out[k - 1].p + out[k - 1].n == p) out[k - 1].n += (size_t)(rEnd - p);
            else out[k++] = {p, (size_t)(rEnd - p)};
        }
        p = rEnd;
    }
    return k;
}
const uint8_t* FindSafe(const Region& r, unsigned& count) {
    __try {
        return gate::Find(r.p, r.n, gate::kExecPattern, gate::kExecAnchor, count);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        count = 99;
        return nullptr;
    }
}
const uint8_t* FindQwordSafe(const Region& r, uint64_t v, unsigned& count) {
    __try {
        return gate::FindQword(r.p, r.n, v, count);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        count = 99;
        return nullptr;
    }
}

bool PatchSlot(void** slot, void* hook) {
    codepatch::PageUnlock page(slot, sizeof(void*), PAGE_READWRITE);
    if (!page) return false;
    void* const was = *slot;
    g_blOrig = reinterpret_cast<ExecFn>(was);  // published before the slot so the hook never sees a null original
    MemoryBarrier();
    const bool ok = InterlockedCompareExchangePointer(slot, hook, was) == was;
    page.Close();
    return ok;
}
}  // namespace

bool BootListInstallAt(void** slot) {
    g_blTried = true;
    if (!slot || !*slot || !PatchSlot(slot, (void*)&BootListExec)) return false;
    g_blHooked = true;
    snprintf(g_blWhy, sizeof g_blWhy, "test slot %p hooked", (void*)slot);
    return true;
}

void BootListInstall() {
    if (g_blTried.exchange(true)) return;
    const int64_t t0 = Qpc();
    auto* base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    const char* fail = nullptr;
    unsigned nExec = 0, nSlot = 0;
    const uint8_t* exec = nullptr;
    const uint8_t* slot = nullptr;
    __try {
        auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
        const unsigned ns = nt->FileHeader.NumberOfSections;
        Region rg[64];
        for (unsigned i = 0; i < ns && nExec < 2; ++i) {
            if (!(sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
            const int k = Readable(base + sec[i].VirtualAddress, sec[i].Misc.VirtualSize, rg, 64);
            for (int j = 0; j < k && nExec < 2; ++j) {
                const uint8_t* h = FindSafe(rg[j], nExec);
                if (h && !exec) exec = h;
            }
        }
        if (nExec != 1) {
            fail = nExec ? "Execute pattern not unique" : "Execute pattern not found";
        } else if (memcmp(exec + gate::kExecDoneSet, "\xC6\x85\x98\x00\x00\x00\x01", 7) != 0) {
            fail = "Execute body differs (done byte +98h not where expected)";
        } else {
            const uint64_t want = (uint64_t)(uintptr_t)exec;
            for (unsigned i = 0; i < ns && nSlot < 2; ++i) {
                if (sec[i].Characteristics & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_WRITE)) continue;  // vtables: read-only data
                const int k = Readable(base + sec[i].VirtualAddress, sec[i].Misc.VirtualSize, rg, 64);
                for (int j = 0; j < k && nSlot < 2; ++j) {
                    const uint8_t* h = FindQwordSafe(rg[j], want, nSlot);
                    if (h && !slot) slot = h;
                }
            }
            if (nSlot != 1) fail = nSlot ? "vtable slot not unique" : "vtable slot not found";
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        fail = "exception while reading the image";
    }
    const double ms = (double)(Qpc() - t0) * g_qpcMs;
    if (!fail && !PatchSlot(reinterpret_cast<void**>(const_cast<uint8_t*>(slot)), (void*)&BootListExec))
        fail = "vtable slot not writable / changed";
    if (fail) {
        snprintf(g_blWhy, sizeof g_blWhy, "%s", fail);
        LOG("boot-list signal: %s - the boot gate falls back to quiet %d ms after >= %llu creates (or %d s quiet); looked up in %.0f ms",
            fail, g_cfg.gate.quietMs, (unsigned long long)g_cfg.gate.minCreates, g_cfg.gate.longQuietMs / 1000, ms);
        return;
    }
    g_blHooked = true;
    snprintf(g_blWhy, sizeof g_blWhy, "PreloadPSOLoadRequest::Execute +%llX, vtable slot +%llX",
             (unsigned long long)(exec - base), (unsigned long long)(slot - base));
    LOG("boot-list signal: %s hooked (found in %.0f ms) - the boot gate opens when the game's boot PSO list returns", g_blWhy, ms);
}

}  // namespace detail
}  // namespace pj
