// pageload.cpp - see pageload.h. Two places of the game's own set-up code, each run once before the graphics device exists, get another
// size; nothing that runs during play is changed. A thread of ours reads the pool's counters (reads only, each one guarded).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstring>

#include "st_ini.h"
#include "../shared/codepatch.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"
#include "latelog.h"
#include "loadwin.h"
#include "pageload.h"
#include "pageload_calc.h"

namespace pageload {
namespace {
// v2.02 RVAs (keys of rvas.json), 3.01.01 in brackets
constexpr uint32_t kListInit = 0x2F1136C;    // [3265D34] set-up of the list of mapping batches, one caller
constexpr uint32_t kSettingsAt = 0x2269A6F;  // [24ED697] the renderer's settings: 8 reads at a time
constexpr uint32_t kDeviceAt = 0x45BA588;    // the render device's pointer

constexpr uintptr_t kPool = 0x61A0, kMap = 0xA8, kQueue = 0x678, kRing = 0x6A8, kReads = 0x7B8, kUpload = 0x868;
constexpr DWORD kSampleMs = 50, kLineMs = 30000;
constexpr DWORD kFindMs = 800;  // an address is only trusted once the unpacked code has stopped changing (gamerva_impl.h)

void (*g_log)(const char*, ...) = nullptr;
uintptr_t g_base = 0;
int g_set = 0;  // what Boot changed
volatile uint32_t g_toRead = 0;

using loadwin::Rd;

template <class Look>
uint8_t* Find(const ioctx::Ctx& io, Look look, DWORD t0) {
    for (;;) {
        const uintptr_t at = look();
        if (at != io.base) return (uint8_t*)at;
        if (GetTickCount() - t0 > kFindMs) return nullptr;
        Sleep(10);
    }
}

const char* WidenMapping(uint8_t* at) {
    if (!at) return "address not found";
    if (memcmp(at, kListSetup, sizeof kListSetup) != 0) return "game bytes differ";
    void* list = VirtualAlloc(nullptr, kBatches * sizeof(uint64_t), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);  // the game's from now on
    if (!list) return "no memory";
    uint8_t b[kListLen];
    EmitList(b, (uint64_t)(uintptr_t)list, kBatches);
    if (!codepatch::FrozenWriteBytes(at + kListAt, b, sizeof b)) return "the game's code could not be written";
    return nullptr;
}

const char* WidenCopies(uint8_t* at, uintptr_t base) {
    if (!at) return "address not found";
    if (memcmp(at, kSettings, sizeof kSettings) != 0) return "game bytes differ";
    const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    uint8_t* code = codepatch::AllocNear(base, base + nt->OptionalHeader.SizeOfImage, 4096);
    if (!code) return "no memory near the game's code";
    DWORD old = 0;
    const int64_t rel = (int64_t)(uintptr_t)code - (int64_t)(uintptr_t)(at + 5);
    if (!EmitSettings(code, 4096, (uint64_t)(uintptr_t)code, (uint64_t)(uintptr_t)(at + sizeof kSettings), kCopiesWide) || rel < INT32_MIN ||
        rel > INT32_MAX || !VirtualProtect(code, 4096, PAGE_EXECUTE_READ, &old))
        return "the replacement could not be placed";
    FlushInstructionCache(GetCurrentProcess(), code, 4096);
    uint8_t b[sizeof kSettings];
    memset(b, 0x90, sizeof b);
    b[0] = 0xE9;
    const int32_t r32 = (int32_t)rel;
    memcpy(b + 1, &r32, 4);
    if (!codepatch::FrozenWriteBytes(at, b, sizeof b)) return "the game's code could not be written";
    return nullptr;
}

int PartsWanted(const ioctx::Ctx& io) { return Parts((int)stini::PatchIniInt(L"PageLoad", 1, io.iniPath)); }

bool ReadPool(Pool& p) {
    uintptr_t dev = 0;
    if (!Rd(g_base + Grva(kDeviceAt), dev) || !dev) return false;
    const uintptr_t a = dev + kPool;
    uint64_t queued = 0, list = 0;
    // from the last stage to the first: a page that moves on meanwhile is counted once, never as finished before it was asked for
    for (int i = 6; i >= 0; --i)
        if (!Rd(a + kRing + 0x0C + 4 * i, p.ring.c[i])) return false;
    if (!Rd(a + kRing + 8, p.ring.cap) || !Rd(a + kQueue + 8, queued) || !Rd(a + kMap + 0x468, p.batches) || !Rd(a + kMap + 0x470, p.batchCap) ||
        !Rd(a + kMap + 0x478, list) || !list || !Rd(a + kReads + 0x30, p.reads) || !Rd(a + kUpload + 0x20, p.copies))
        return false;
    if (!Rd(a + kMap + 0x488, p.calls)) p.calls = 0;
    p.queued = queued > 0xFFFFFFFF ? 0xFFFFFFFF : (uint32_t)queued;
    return Sane(p);
}

DWORD WINAPI Sampler(void*) {
    Window w;
    bool said = false;
    DWORD last = GetTickCount();
    for (;;) {
        Sleep(kSampleMs);
        const DWORD now = GetTickCount(), dt = now - last;
        last = now;
        Pool p;
        if (!ReadPool(p)) {  // no device yet, the game is closing, or another layout: no line
            w.have = false;
            g_toRead = 0;
            continue;
        }
        if (!said) {
            said = true;
            const bool late = ((g_set & kMapping) && p.batchCap != kBatches) || ((g_set & kCopies) && p.copies != kCopiesWide);
            g_log("PageLoad: the game runs with %llu mapping batches and %u upload buffers (its own: %u and %u)%s", (unsigned long long)p.batchCap,
                  p.copies, kStockBatches, kStockCopies, late ? " - the change came too late for this session" : "");
        }
        w.Sample(p, dt);
        g_toRead = Between(p.ring.c[2], p.ring.c[3]);
        if (w.ms < kLineMs) continue;
        if (w.Late() || (latelog::Full() && w.done)) {
            g_log("Pages: %.0f/s (%.0f MB/s), each on its way for %.1f s, at most %u waiting; on average %.0f queued, %.0f not mapped yet, %.0f being "
                  "mapped, %.0f to read, %.0f read or ready to copy, %.0f being copied; mapping full %.1f, copies full %.1f of %.0f s (%llu batches, "
                  "%u copies)",
                  w.PerSecond(), w.PerSecond() / 16.0, w.Seconds(), w.peak, w.Queued(), w.Average(kNoMemory), w.Average(kMappingOnGpu),
                  w.Average(kReading), w.Average(kReadOrCopy), w.Average(kCopyOnGpu), w.mapFullMs / 1000.0, w.copyFullMs / 1000.0, w.ms / 1000.0,
                  (unsigned long long)p.batchCap, p.copies);
            if (w.HasCalls())
                g_log("PageMaps: %llu pieces got their place in %llu calls (%.1f each); pieces waited for that %.1f of %.0f s, so at most %.2f ms per call, "
                      "and %.1f s more because all batches were taken",
                      (unsigned long long)w.mapped, (unsigned long long)w.calls, w.PagesPerCall(), w.mapWorkMs / 1000.0, w.ms / 1000.0, w.MsPerCall(),
                      w.mapFullMs / 1000.0);
        }
        w.Next();
    }
}

}  // namespace

uint32_t ToRead() { return g_toRead; }
bool Wants(const ioctx::Ctx& io) { return io.iniPath && (PartsWanted(io) || latelog::On(io)); }

void Boot(const ioctx::Ctx& io) {
    if (!io.iniPath) return;
    const int parts = PartsWanted(io);
    if (!parts) return;
    if (latelog::OldGame(io)) {  // streaming.cpp writes the line
        PSkip_UnknownBuild("Streaming", "PageLoad", "PageLoad");
        return;
    }
    const DWORD t0 = GetTickCount();
    const auto part = [&](int which, const char* name, const char* why) {
        if (!why) {
            g_set |= which;
            return;
        }
        io.log("PageLoad: %s left at the game's own (%s)", name, why);
        PSkip_Off("Streaming", "PageLoad", "PageLoad");
    };
    if (parts & kCopies) part(kCopies, "upload buffers", WidenCopies(Find(io, [&] { return io.base + Grva(kSettingsAt); }, t0), io.base));
    if (parts & kMapping) part(kMapping, "mapping batches", WidenMapping(Find(io, [&] { return io.base + Grva(kListInit); }, t0)));
    if (g_set) io.log("PageLoad: ON - %u mapping batches, %u upload buffers (%lu ms)", g_set & kMapping ? kBatches : kStockBatches,
                      g_set & kCopies ? kCopiesWide : kStockCopies, GetTickCount() - t0);
}

void Start(const ioctx::Ctx& io) {
    if (!Wants(io) || !latelog::On(io) || !Grva(kDeviceAt) || latelog::OldGame(io)) return;
    g_log = io.log;
    g_base = io.base;
    if (HANDLE h = CreateThread(nullptr, 0, &Sampler, nullptr, 0, nullptr)) CloseHandle(h);
}

}  // namespace pageload
