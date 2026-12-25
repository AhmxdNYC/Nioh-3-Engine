// gridfast.cpp - see gridfast.h.
#include <windows.h>
#include <tlhelp32.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <intrin.h>

#include "gridfast.h"
#include "gridplan.h"
#include "../shared/codepatch.h"
#include "../shared/gamerva.h"
#include "../shared/older_layout.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace gridfast {
namespace {

void (*g_log)(const char*, ...) = nullptr;
long long (*g_frames)() = nullptr;
uintptr_t g_base = 0;
LARGE_INTEGER g_freq{};
int64_t g_qpc0 = 0;

int64_t Qpc() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
double Ms(int64_t ticks) { return (double)ticks * 1000.0 / (double)g_freq.QuadPart; }
int64_t Frame() {
    if (g_frames) {
        const long long f = g_frames();
        if (f > 0) return f;
    }
    return (Qpc() - g_qpc0) * 60 / g_freq.QuadPart;  // no Present counter yet: 60 Hz clock
}

// GridProbe (#642, open.md 20): call 0x4A2E00 -> 0x12AA5C (grid broadcast, chain 0x4A2DC8 <- 0x4A39FC). The hook is an exact
// C copy of 0x12AA5C (rows x cols of 64-byte cells, type-2 cells with an object get vfunc +0xA8(msg, cell+0x18), stop at first
// true) plus counters. Measurement only.
struct GridAcc {
    std::atomic<uint64_t> calls{0}, cells{0}, type2{0}, vcalls{0}, trues{0}, ticks{0}, vticks{0}, maxCells{0};
};
GridAcc g_grid;
bool g_gridOn = false;
uint8_t g_fastMode = 0;            // [Debug] GridFast 0 off, 1 on, 2 alternate per report window
std::atomic<uint8_t> g_fastNow{0};  // mode of the current window
std::atomic<uint64_t> g_gridSkips{0};
uintptr_t g_vf12AB0C = 0;
bool (*g_origGrid)(uint8_t*, void*) = nullptr;
constexpr int kVt = 16;
std::atomic<uint64_t> g_vtKey[kVt], g_vtN[kVt];
constexpr int kGr = 64;
std::atomic<uint64_t> g_grKey[kGr];
std::atomic<uint32_t> g_grDistinct{0};
void NoteVt(uint64_t vt) {
    for (int i = 0; i < kVt; ++i) {
        uint64_t k = g_vtKey[i].load(std::memory_order_relaxed);
        if (k == vt) { g_vtN[i].fetch_add(1, std::memory_order_relaxed); return; }
        if (k == 0) {
            uint64_t z = 0;
            if (g_vtKey[i].compare_exchange_strong(z, vt) || z == vt) { g_vtN[i].fetch_add(1, std::memory_order_relaxed); return; }
        }
    }
}
void NoteGrid(uint64_t g) {
    for (int i = 0; i < kGr; ++i) {
        uint64_t k = g_grKey[i].load(std::memory_order_relaxed);
        if (k == g) return;
        if (k == 0) {
            uint64_t z = 0;
            if (g_grKey[i].compare_exchange_strong(z, g)) { g_grDistinct.fetch_add(1); return; }
            if (z == g) return;
        }
    }
}
using VFn = bool (*)(void* self, void* msg, void* cellArg);

void AtomicMax(std::atomic<uint64_t>& a, uint64_t v) {
    uint64_t c = a.load(std::memory_order_relaxed);
    while (v > c && !a.compare_exchange_weak(c, v, std::memory_order_relaxed)) {
    }
}

uint64_t Take(std::atomic<uint64_t>& a) { return a.exchange(0, std::memory_order_relaxed); }

DWORD WINAPI Reporter(void*) {
    int64_t f0 = Frame();
    for (;;) {
        Sleep(250);
        const int64_t f = Frame();
        if (f - f0 < 600) continue;
        const double fr = (double)(f - f0);
        const uint64_t c = Take(g_grid.calls), ce = Take(g_grid.cells), t2 = Take(g_grid.type2), vc = Take(g_grid.vcalls),
                       tr = Take(g_grid.trues), tk = Take(g_grid.ticks), vt = Take(g_grid.vticks), mc = Take(g_grid.maxCells);
        g_log("OSS grid[%s]: %.0f frames, calls/f %.2f, cells/f %.0f, type2/f %.0f, vcalls/f %.0f, true %llu, ms/f %.4f (vfunc %.4f), "
              "us/vcall %.3f, max cells/call %llu, grids seen %u, inline skips/f %.0f",
              g_fastNow.load() ? "FAST" : (g_fastMode ? "PLAIN" : "PROBE"), fr, c / fr, ce / fr, t2 / fr, vc / fr, (unsigned long long)tr, Ms((int64_t)tk) / fr, Ms((int64_t)vt) / fr,
              vc ? 1000.0 * Ms((int64_t)vt) / vc : 0.0, (unsigned long long)mc, g_grDistinct.load(), Take(g_gridSkips) / fr);
        if (g_fastMode == 2) g_fastNow.store(g_fastNow.load() ? 0 : 1);
        char b[512]; int n = 0;
        for (int i = 0; i < kVt && n < 480; ++i) {
            const uint64_t k = g_vtKey[i].load(); if (!k) break;
            n += wsprintfA(b + n, " %X:%u", (unsigned)(k - g_base), (unsigned)g_vtN[i].exchange(0));
        }
        b[n] = 0;
        g_log("OSS grid vtables (rva:calls):%s", b);
        f0 = f;
    }
}

// exact copy of 0x12AA5C + counters. GridFast: cells are one contiguous rows*cols array (row r at +0x10 + r*cols*64); walk it
// row by row like the game with a prefetch of the cell 16 ahead and of the objects 8 ahead; for objects whose vfunc +0xA8 is 0x12AB0C run that
// function's side-effect-free early-out (obj+0x90, the frame-age test against obj+0x188, obj+0x1B8/0x1C0, obj+0x1C2, obj+0x10)
// inline and call it only when all pass. The early-out path writes nothing, so skipping the call is the same behaviour.

inline bool AgeOk(const uint8_t* obj, const uint8_t* ctx) {
    if (!*(const uint64_t*)(obj + 0x90)) return false;
    const uint32_t r9 = *(const uint32_t*)(ctx + 0x7560);
    const uint64_t now = *(const uint64_t*)(ctx + 0x6EB0);
    float k = 4.0f;
    if (r9) {
        const uint32_t ecx = *(const uint32_t*)(ctx + 0x7590) + *(const uint32_t*)(ctx + 0x6A90);
        const uint32_t edx = r9 > ecx ? ecx : r9;
        k = (float)(int64_t)(uint64_t)(r9 - edx);
        k = k * 3.0f;
        k = k / (float)(int64_t)(uint64_t)r9;
        k = k + 1.0f;
    }
    uint32_t a = *(const uint32_t*)(ctx + 0x7534);
    const uint32_t b = *(const uint32_t*)(ctx + 0x7538);
    if (a < b) a = b;
    const float x = (float)(int64_t)(uint64_t)a * k;
    const uint16_t ax = (uint16_t)((uint16_t)(int64_t)x + *(const uint16_t*)(ctx + 0x75AC));
    if (!(now > (uint64_t)ax + *(const uint64_t*)(obj + 0x188))) return false;
    if ((uint64_t)*(const uint16_t*)(obj + 0x1C0) + *(const uint64_t*)(obj + 0x1B8) >= now) return false;
    if (!obj[0x1C2]) return false;
    return *(const uint64_t*)(obj + 0x10) != 0;
}

bool GridFast(uint8_t* g, void* msg, uint64_t& cells, uint64_t& t2, uint64_t& vc, uint64_t& skips) {
    const uint32_t rows = *(uint32_t*)g, cols = *(uint32_t*)(g + 4);
    if (!*(uint32_t*)(g + 8) || !cols || !rows) return false;  // 0x12AA78: [g+8] == 0 -> false first
    const uint8_t* ctx = (const uint8_t*)msg;
    // like 0x12AA94: rows and the inner column count are taken once, but the row base ([g+0x10] + [g+4]*r*64) is re-read per
    // row, so a callback that reallocates the cell array behaves exactly as in the game.
    for (uint32_t r = 0; r < rows; ++r) {
        uint8_t* row = *(uint8_t**)(g + 0x10) + (((uint64_t)*(uint32_t*)(g + 4) * r) << 6);
        for (uint32_t c = 0; c < cols; ++c) {
            // prefetch runs ahead in the contiguous rows*cols array (a prefetch never faults)
            _mm_prefetch((const char*)(row + ((uint64_t)(c + 16) << 6)), _MM_HINT_T0);
            if ((uint64_t)r * cols + c + 8 < (uint64_t)rows * cols) {
                const uint8_t* pc = row + ((uint64_t)(c + 8) << 6);
                if (*(const int32_t*)(pc + 4) == 2) {
                    const uint8_t* po = *(const uint8_t* const*)(pc + 0x38);
                    if (po) {
                        _mm_prefetch((const char*)(po + 0x80), _MM_HINT_T0);
                        _mm_prefetch((const char*)(po + 0x180), _MM_HINT_T0);
                        _mm_prefetch((const char*)(po + 0x1C0), _MM_HINT_T0);
                    }
                }
            }
            uint8_t* cell = row + ((uint64_t)c << 6);
            ++cells;
            if (*(int32_t*)(cell + 4) != 2) continue;
            ++t2;
            uint8_t* obj = *(uint8_t**)(cell + 0x38);
            if (!obj) continue;
            const VFn f = *(VFn*)(*(uint64_t*)obj + 0xA8);
            if ((uintptr_t)f == g_vf12AB0C && !AgeOk(obj, ctx)) { ++skips; continue; }
            ++vc;
            if (f(obj, msg, cell + 0x18)) return true;
        }
    }
    return false;
}

// GridFast = 1 without GridProbe (#160086): the same GridFast walk, no timing, counters or report thread.
bool GridFastHook(uint8_t* g, void* msg) {
    uint64_t cells = 0, t2 = 0, vc = 0, sk = 0;
    return GridFast(g, msg, cells, t2, vc, sk);
}

bool GridHook(uint8_t* g, void* msg) {
    const int64_t t0 = Qpc();
    int64_t vt = 0;
    uint64_t cells = 0, t2 = 0, vc = 0, sk = 0;
    bool res = false;
    const uint32_t rows = *(uint32_t*)g, cols = *(uint32_t*)(g + 4);
    if (g_fastNow.load(std::memory_order_relaxed)) {
        res = GridFast(g, msg, cells, t2, vc, sk);
        if (res) g_grid.trues.fetch_add(1, std::memory_order_relaxed);
        g_gridSkips.fetch_add(sk, std::memory_order_relaxed);
    } else if (g_fastMode) {  // PLAIN window of the A/B: the game's own 0x12AA5C, timed only
        res = g_origGrid(g, msg);
        if (res) g_grid.trues.fetch_add(1, std::memory_order_relaxed);
    } else if (*(uint32_t*)(g + 8) && cols && rows) {
        for (uint32_t r = 0; r < rows && !res; ++r) {
            uint8_t* row = *(uint8_t**)(g + 0x10) + ((uint64_t)(*(uint32_t*)(g + 4)) * r << 6);
            for (uint32_t c = 0; c < cols; ++c) {
                uint8_t* cell = row + ((uint64_t)c << 6);
                ++cells;
                if (*(int32_t*)(cell + 4) != 2) continue;
                ++t2;
                void* obj = *(void**)(cell + 0x38);
                if (!obj) continue;
                const uint64_t vtab = *(uint64_t*)obj;
                NoteVt(vtab);
                const VFn f = *(VFn*)(vtab + 0xA8);
                ++vc;
                const int64_t a = Qpc();
                const bool r1 = f(obj, msg, cell + 0x18);
                vt += Qpc() - a;
                if (r1) { res = true; break; }
            }
        }
        if (res) g_grid.trues.fetch_add(1, std::memory_order_relaxed);
    }
    if (!g_fastMode) NoteGrid((uint64_t)g);
    g_grid.calls.fetch_add(1, std::memory_order_relaxed);
    g_grid.cells.fetch_add(cells, std::memory_order_relaxed);
    g_grid.type2.fetch_add(t2, std::memory_order_relaxed);
    g_grid.vcalls.fetch_add(vc, std::memory_order_relaxed);
    g_grid.vticks.fetch_add((uint64_t)vt, std::memory_order_relaxed);
    g_grid.ticks.fetch_add((uint64_t)(Qpc() - t0), std::memory_order_relaxed);
    AtomicMax(g_grid.maxCells, (uint64_t)rows * cols);
    return res;
}

const char* const kAnyBuildGridFast[] = {"gridfast.cpp", nullptr};

}  // namespace

bool Start(const StartInfo& info) {
    g_log = info.log;
    g_base = info.base;
    g_frames = info.gameFrames;
    if (!g_log || !g_base || !info.iniPath) return false;
    const gridplan::Plan gp = gridplan::Resolve((int)GetPrivateProfileIntW(L"Debug", L"GridProbe", 0, info.iniPath),
                                                (int)GetPrivateProfileIntW(L"Debug", L"GridFast", 0, info.iniPath));
    g_gridOn = gp.hook == gridplan::Hook::Probe;
    g_fastMode = gp.fastMode;
    if (gp.fastModeDropped) g_log("OSS probe GridFast = 2 needs GridProbe = 1 (A/B per report window) - GridFast off");
    g_fastNow.store(g_fastMode == 1);
    g_vf12AB0C = info.base + Grva(0x12AB0C);
    g_origGrid = (bool (*)(uint8_t*, void*))(info.base + Grva(0x12AA5C));
    if (gp.hook == gridplan::Hook::None) return false;  // GridFast = 1 hooks 0x4A2E00 on its own (#160086)
    const char* why = nullptr;
    if (!gamerva::LayoutOk(info.base, info.knownBuild, kAnyBuildGridFast, nullptr, 0, &why)) {  // #anybuild
        g_log("OSS probe: not started on this game build - %s", why);
        PSkip_UnknownBuild("EngineFix", "OSS probe", "GridProbe");  // #169438
        return false;
    }
    if (!info.knownBuild) g_log("OSS probe: other game build - call site found by pattern, checked before it is hooked");
    QueryPerformanceFrequency(&g_freq);
    g_qpc0 = Qpc();
    const auto* dos = (const IMAGE_DOS_HEADER*)g_base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
    uint8_t* page = codepatch::AllocNear(g_base, g_base + nt->OptionalHeader.SizeOfImage, 4096);
    if (!page) {
        g_log("OSS probe: no executable page within 2 GB - off");
        return false;
    }
    const uint32_t gSiteRva = Grva(0x4A2E00), gCalleeRva = Grva(0x12AA5C);
    uint8_t* p = (uint8_t*)(g_base + gSiteRva);
    const uintptr_t tgt = (uintptr_t)p + 5 + (gSiteRva ? *(const int32_t*)(p + 1) : 0);
    bool ok = gSiteRva && gCalleeRva && p[0] == 0xE8 && tgt == g_base + gCalleeRva;
    if (!ok) PSkip_Off("EngineFix", "OSS probe GridProbe", g_gridOn ? "GridProbe" : "GridFast");  // #163749: bytes differ
    if (ok) {
        uint8_t* stub = page;
        static const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};
        memcpy(stub, jmp, 6);
        const uint64_t th = g_gridOn ? (uint64_t)&GridHook : (uint64_t)&GridFastHook;
        memcpy(stub + 6, &th, 8);
        FlushInstructionCache(GetCurrentProcess(), stub, 16);
        uint8_t nb[5] = {0xE8};
        const int32_t nr = (int32_t)((intptr_t)stub - ((intptr_t)p + 5));
        memcpy(nb + 1, &nr, 4);
        ok = codepatch::Patch(p, nb, 5);
    }
    if (!ok) {
        g_gridOn = false;
        g_fastMode = 0;
        g_fastNow.store(0);
    }
    g_log("OSS probe %s: site 4A2E00 -> 12AA5C %s", g_gridOn || !ok ? "GridProbe" : "GridFast (no probe)",
          ok ? "hooked" : "PATCH FAILED / bytes differ");
    if (g_gridOn)
        if (HANDLE h = CreateThread(nullptr, 0, Reporter, nullptr, 0, nullptr)) CloseHandle(h);
    return true;
}

}  // namespace gridfast
