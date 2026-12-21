// dsubcount.cpp - DSC ([Profiler] DrawSubmitCount = 0, #169579). See dsubcount.h. Measurement only: the hook always calls the
// original DrawSubmit with the same six arguments; it only reads the KTGL ctx (its command-stream write pointer) and the args.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "dsubcount.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"

#pragma warning(disable : 4324)  // Ctx is padded to its cache line on purpose

namespace dsubcount {

int StreamClass(const uint8_t* from, const uint8_t* to) {
    if (to == from) return 0;
    const uint8_t* p = from;
    while (p + 16 <= to) {
        uint32_t w;
        memcpy(&w, p, 4);
        if ((w & 0xFFFFu) != 0x3Cu) return 2;
        p += 16;  // 0x3C: header (slot | offset << 8 | flag) << 16 | 3Ch, stride dword, buffer qword (1D44F8)
    }
    return p == to ? 1 : 2;
}

namespace {

void (*g_log)(const char*, ...) = nullptr;
bool g_inst = false;

// v2.02 (patches.json group DSC, rvas.json)
constexpr uint32_t kSite = 0x1EAA5C;    // DrawEmit 1E80B0: call DrawSubmit
constexpr uint32_t kSubmit = 0x1D2F60;  // DrawSubmit
const uint8_t kSubmitHead[] = {0x48, 0x89, 0x5C, 0x24, 0x20, 0x48, 0x89, 0x4C, 0x24, 0x08, 0x55, 0x56, 0x57,
                               0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x50,
                               0x48, 0x8B, 0x71, 0x70};  // ... mov rsi, [rcx+70h] (KTGL ctx)
constexpr size_t kCtx = 0x70, kStreamPtr = 0x3C40, kMulti = 0x38;

using SubmitFn = void (*)(int64_t, int64_t, int64_t*, uint8_t, uint8_t, int);
SubmitFn g_orig = nullptr;

// Per KTGL ctx (one command stream = one recording thread at a time): the material last re-applied, the stream end after the
// previous DrawSubmit returned, and that thread's counters (single writer; the stats thread reads aligned 64-bit values).
struct alignas(64) Ctx {
    volatile int64_t key = 0;
    int64_t* lastMat = nullptr;
    const uint8_t* end = nullptr;
    uint64_t n[kNumCls] = {};
    uint64_t ticks[kNumCls] = {};
    uint64_t sameVbBytes = 0;  // 0x3C bytes between VBONLY draws (16 per changed slot)
};
constexpr int kMaxCtx = 16;
Ctx g_ctx[kMaxCtx];
volatile LONG64 g_overflow = 0;
volatile LONG64 g_frames = 0;
LARGE_INTEGER g_qpf;

Ctx* Find(int64_t key) {
    for (int i = 0; i < kMaxCtx; ++i) {
        const int64_t k = g_ctx[i].key;
        if (k == key) return &g_ctx[i];
        if (k == 0 && InterlockedCompareExchange64(&g_ctx[i].key, key, 0) == 0) return &g_ctx[i];
        if (g_ctx[i].key == key) return &g_ctx[i];
    }
    return nullptr;
}

void DscSubmit(int64_t p1, int64_t p2, int64_t* mat, uint8_t p4, uint8_t p5, int p6) {
    const int64_t ctx = *(const int64_t*)(p1 + kCtx);
    Ctx* c = ctx ? Find(ctx) : nullptr;
    if (!c) {
        InterlockedIncrement64(&g_overflow);
        g_orig(p1, p2, mat, p4, p5, p6);
        return;
    }
    const uint8_t* cur = *(const uint8_t* const*)(ctx + kStreamPtr);
    int cls;
    uint64_t vbBytes = 0;
    if (!mat) {
        cls = kNoApp;
    } else if (p4 != 0 || *(const int64_t*)(p2 + kMulti) != 0) {
        cls = kSpec;
    } else if (mat != c->lastMat) {
        cls = kNew;
    } else if (!c->end || cur < c->end || cur - c->end > 4096) {
        cls = kUnk;  // a flush / new stream buffer in between
    } else {
        const int s = StreamClass(c->end, cur);
        cls = s == 0 ? kNoTok : s == 1 ? kVbOnly : kOther;
        if (s == 1) vbBytes = (uint64_t)(cur - c->end);
    }
    if (mat) c->lastMat = mat;
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    g_orig(p1, p2, mat, p4, p5, p6);
    QueryPerformanceCounter(&t1);
    c->end = *(const uint8_t* const*)(ctx + kStreamPtr);
    c->n[cls] += 1;
    c->ticks[cls] += (uint64_t)(t1.QuadPart - t0.QuadPart);
    c->sameVbBytes += vbBytes;
}

struct Totals {
    uint64_t n[kNumCls] = {}, ticks[kNumCls] = {}, vbBytes = 0;
    int ctxs = 0;
};
Totals Sum() {
    Totals t;
    for (int i = 0; i < kMaxCtx; ++i) {
        if (!g_ctx[i].key) continue;
        ++t.ctxs;
        for (int k = 0; k < kNumCls; ++k) t.n[k] += g_ctx[i].n[k], t.ticks[k] += g_ctx[i].ticks[k];
        t.vbBytes += g_ctx[i].sameVbBytes;
    }
    return t;
}

uint8_t* AllocIn(uintptr_t from, uintptr_t to, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t g = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (from + g - 1) & ~(g - 1); a < to;) {
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (rb + g - 1) & ~(g - 1);
            if (c >= from && c + size <= re && c + size <= to)
                if (void* p = VirtualAlloc((void*)c, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return (uint8_t*)p;
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}
uint8_t* AllocNear(uintptr_t lo, uintptr_t hi, size_t size) {
    const uintptr_t reach = 0x7FF00000ull - (hi - lo);
    if (uint8_t* p = AllocIn(hi, hi + reach, size)) return p;
    return AllocIn(lo > reach + 0x10000 ? lo - reach : 0x10000, lo, size);
}

// 5-byte call rewrite with every other thread suspended and none stopped inside the site (same as cbvupload.cpp FrozenWrite5).
bool FrozenWrite5(uint8_t* at, const uint8_t* bytes) {
    DWORD old = 0;
    if (!VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    constexpr int kMaxT = 1024;
    static DWORD tids[kMaxT];
    static HANDLE hs[kMaxT];
    static bool sus[kMaxT];
    bool written = false;
    for (int attempt = 0; attempt < 200 && !written; ++attempt) {
        int nt = 0;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snap != INVALID_HANDLE_VALUE) {
            THREADENTRY32 te{};
            te.dwSize = sizeof(te);
            for (BOOL ok = Thread32First(snap, &te); ok && nt < kMaxT; ok = Thread32Next(snap, &te))
                if (te.th32OwnerProcessID == pid && te.th32ThreadID != self) tids[nt++] = te.th32ThreadID;
            CloseHandle(snap);
        }
        int nh = 0;
        for (int i = 0; i < nt; ++i)
            if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tids[i])) hs[nh++] = h;
        for (int i = 0; i < nh; ++i) sus[i] = SuspendThread(hs[i]) != (DWORD)-1;
        bool clash = false;
        for (int i = 0; i < nh && !clash; ++i) {
            if (!sus[i]) continue;
            CONTEXT ctx{};
            ctx.ContextFlags = CONTEXT_CONTROL;
            if (!GetThreadContext(hs[i], &ctx)) continue;
            if (ctx.Rip > (uintptr_t)at && ctx.Rip < (uintptr_t)at + 5) clash = true;
        }
        if (!clash) {
            memcpy(at, bytes, 5);
            FlushInstructionCache(GetCurrentProcess(), at, 5);
            written = true;
        }
        for (int i = 0; i < nh; ++i)
            if (sus[i]) ResumeThread(hs[i]);
        for (int i = 0; i < nh; ++i) CloseHandle(hs[i]);
        if (!written) Sleep(1 + attempt % 4);
    }
    VirtualProtect(at, 5, old, &old);
    return written && memcmp(at, bytes, 5) == 0;
}

}  // namespace

bool Active() { return g_inst; }

void OnFrame() {
    if (g_inst) InterlockedIncrement64(&g_frames);
}

void LogLine() {
    if (!g_inst || !g_log) return;
    static Totals p;
    static LONG64 pf = 0;
    static LARGE_INTEGER pt = {};
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    const Totals c = Sum();
    const LONG64 f = g_frames;
    if (!pt.QuadPart) {
        p = c, pf = f, pt = now;
        return;
    }
    const double sec = (double)(now.QuadPart - pt.QuadPart) / (double)g_qpf.QuadPart;
    const double fr = (double)(f - pf);
    const double per = fr > 0 ? fr : (sec > 0 ? sec : 1);  // per presented frame (per second when no present clock)
    double n[kNumCls], ms[kNumCls], us[kNumCls];
    double all = 0, allMs = 0, apply = 0;
    for (int k = 0; k < kNumCls; ++k) {
        n[k] = (double)(c.n[k] - p.n[k]);
        ms[k] = (double)(c.ticks[k] - p.ticks[k]) * 1000.0 / (double)g_qpf.QuadPart;
        us[k] = n[k] > 0 ? ms[k] * 1000.0 / n[k] : 0.0;
        all += n[k], allMs += ms[k];
        if (k != kNoApp) apply += n[k];
    }
    const double same = n[kVbOnly] + n[kNoTok] + n[kOther] + n[kUnk];
    auto ceil = [&](int k) { return us[k] > us[kNoApp] ? (us[k] - us[kNoApp]) * n[k] / 1000.0 / per : 0.0; };
    auto pct = [](double a, double b) { return b > 0 ? 100.0 * a / b : 0.0; };
    g_log("DSC: %.1f s, %.0f presents (%s) | DrawSubmit %.0f/frame %.3f ms/frame | re-applies %.0f/frame (%.1f %%), same material %.0f/frame "
          "(%.1f %% of re-applies) | NOAPP %.0f/f %.2f us | NEW %.0f/f %.2f us | VBONLY %.0f/f %.2f us %.3f ms/f (avg %.1f B of 0x3C) | "
          "NOTOK %.0f/f %.2f us %.3f ms/f | OTHER %.0f/f %.2f us | UNK %.0f/f | SPEC %.0f/f %.2f us | skip ceiling VBONLY %.3f + NOTOK %.3f "
          "ms/frame (avg - NOAPP avg) | ctxs %d, no-slot calls %lld",
          sec, fr, fr > 0 ? "per present" : "no present clock: per second", all / per, allMs / per, apply / per, pct(apply, all), same / per,
          pct(same, apply), n[kNoApp] / per, us[kNoApp], n[kNew] / per, us[kNew], n[kVbOnly] / per, us[kVbOnly], ms[kVbOnly] / per,
          n[kVbOnly] > 0 ? (double)(c.vbBytes - p.vbBytes) / n[kVbOnly] : 0.0, n[kNoTok] / per, us[kNoTok], ms[kNoTok] / per, n[kOther] / per,
          us[kOther], n[kUnk] / per, n[kSpec] / per, us[kSpec], ceil(kVbOnly), ceil(kNoTok), c.ctxs, (long long)g_overflow);
    p = c, pf = f, pt = now;
}

void StatusLine(char* buf, unsigned n) {
    if (!n) return;
    buf[0] = 0;
    if (g_inst) snprintf(buf, n, "DSC: DrawSubmit counter ON (measurement, ~2 QPC reads per draw)");
}

bool Start(const StartInfo& info) {
    g_log = info.log;
    if (!g_log || !info.iniPath || !info.base) return false;
    if (GetPrivateProfileIntW(L"Profiler", L"DrawSubmitCount", 0, info.iniPath) != 1) return false;
    uint32_t miss = 0;
    int nMiss = 0;
    if (!gamerva::SitesOk(info.knownBuild, "dsubcount.cpp", &miss, &nMiss)) {  // #anybuild
        g_log("DSC: not installed on this game build - %s", gamerva::SitesWhy(info.knownBuild, miss, nMiss));
        PSkip_UnknownBuild("EngineFix", "DSC DrawSubmit counter", "DrawSubmitCount");  // #169782
        return false;
    }
    if (!info.knownBuild) g_log("DSC: other game build - DrawEmit / DrawSubmit found by pattern, checked byte by byte");
    const uintptr_t b = info.base;
    if (!Grva(kSite) || !Grva(kSubmit)) {
        g_log("DSC: DrawEmit -> DrawSubmit call or DrawSubmit not found on this build - not installed");
        PSkip_Note("DSC", "DrawSubmitCount");
        return false;
    }
    const uint8_t* site = (const uint8_t*)(b + Grva(kSite));
    int32_t rel;
    memcpy(&rel, site + 1, 4);
    const bool siteOk = site[0] == 0xE8 && (uintptr_t)site + 5 + (intptr_t)rel == b + Grva(kSubmit);
    if (!siteOk || memcmp((const void*)(b + Grva(kSubmit)), kSubmitHead, sizeof kSubmitHead) != 0) {
        g_log("DSC: DrawEmit -> DrawSubmit call 1EAA5C or DrawSubmit 1D2F60 differ from the expected bytes (another mod?) - not installed");
        PSkip_Note("DSC", "DrawSubmitCount");
        return false;
    }
    const auto* dos = (const IMAGE_DOS_HEADER*)b;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(b + dos->e_lfanew);
    uint8_t* page = AllocNear(b, b + nt->OptionalHeader.SizeOfImage, 4096);
    if (!page) {
        g_log("DSC: no executable page within 2 GB of the image - not installed");
        return false;
    }
    QueryPerformanceFrequency(&g_qpf);
    g_orig = (SubmitFn)(b + Grva(kSubmit));
    // relay `mov rax, imm64; jmp rax` (rax is not an argument); the stack args [rsp+20h]/[rsp+28h] reach the hook unchanged
    page[0] = 0x48;
    page[1] = 0xB8;
    const uint64_t fn = (uint64_t)(uintptr_t)&DscSubmit;
    memcpy(page + 2, &fn, 8);
    page[10] = 0xFF;
    page[11] = 0xE0;
    FlushInstructionCache(GetCurrentProcess(), page, 16);
    const intptr_t d = (intptr_t)page - (intptr_t)(site + 5);
    uint8_t nb[5] = {0xE8, 0, 0, 0, 0};
    const int32_t r = (int32_t)d;
    memcpy(nb + 1, &r, 4);
    g_inst = true;  // before the write: the hook may run at once and OnFrame / LogLine read g_inst
    if (d < INT32_MIN || d > INT32_MAX || !FrozenWrite5((uint8_t*)site, nb)) {
        g_inst = false;
        g_log("DSC: call-site write at 1EAA5C failed - not installed");
        return false;
    }
    g_log("DSC: DrawSubmit counter installed at 1EAA5C (measurement only; \"DSC:\" line every 30 s)");
    return true;
}

}  // namespace dsubcount
