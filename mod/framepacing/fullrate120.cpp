// fullrate120.cpp - FullRate120 ([General] FullRate120). See fullrate120.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

#include <cstring>
#include <intrin.h>

#include "aitimer120.h"
#include "fullrate120.h"
#include "fullrate120_cadence.h"
#include "../shared/gamerva.h"

namespace fullrate120 {
namespace {
// #anybuild: every source file whose fixed game addresses FullRate120 uses (gamerva::SitesOk)
const char* const kAnyBuildFiles[] = {"fullrate120.cpp", "fullrate120.h", nullptr};
bool g_installed = false;
void (*g_logCadence)(const char* fmt, ...) = nullptr;

// ---- AI cadence (fullrate120_cadence.h, #186675), v2.02 RVAs ----
constexpr uint32_t kModeGlobal = 0x475A148;  // mode object pointer (+1Dh = 120 mode flag)
constexpr uint32_t kFpsGlobal = 0x4759910;   // frame-timing object G (+614h = fps; EngineFix VRR: measured)
// The three AI calls of the per-character AI step 27EB18 (rbx = character there, rcx = AI object, xmm1 = step 27EC38):
constexpr uint32_t kSiteCtx[3] = {0x27EBB9, 0x27EBD8, 0x27EC14};  // context bytes, the call follows
const uint8_t kCtxGated[] = {0x0F, 0x28, 0xC8, 0x49, 0x8B, 0xC9, 0xE8};  // movaps xmm1,xmm0 ; mov rcx,r9 ; call 86CC50
const uint8_t kCtxLod[] = {0x0F, 0x28, 0xCE, 0xE8};                     // movaps xmm1,xmm6 ; call 27ECC0 (rcx = [r9+50h])
const uint8_t kCtxEvery[] = {0x0F, 0x28, 0xC8, 0x49, 0x8B, 0xC9, 0xE8};  // movaps xmm1,xmm0 ; mov rcx,r9 ; call 86CC38
// callee heads (the original targets, read from the calls)
const uint8_t kHead86CC50[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x41, 0x50, 0x48, 0x8B, 0xD9};
const uint8_t kHead27ECC0[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xD9};
const uint8_t kHead86CC38[] = {0x48, 0x83, 0xEC, 0x28, 0x80, 0xB9, 0xF4, 0x07, 0x00, 0x00, 0x00};
// gate-failed path of 27EB18 (stock 120-mode off frame): mov rcx,[r9+50h] ; test rcx,rcx ; je ; call 201AC04
constexpr uint32_t kLightCtx = 0x27EBE8;
const uint8_t kCtxLight[] = {0x49, 0x8B, 0x49, 0x50, 0x48, 0x85, 0xC9, 0x74, 0x35, 0xE8};
const uint8_t kHead201AC04[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x56, 0x48, 0x83, 0xEC, 0x20, 0xBA, 0x01, 0x00, 0x00, 0x00};
// 27EB18 keeps the character in rbx from +27EB30 on: mov rbx,rcx
constexpr uint32_t kRbxSet = 0x27EB30;
const uint8_t kCtxRbx[] = {0x48, 0x8B, 0xD9};

using AiFn = void (*)(void*, float);
using LightFn = void (*)(void*);
uintptr_t g_base = 0;
AiFn g_call[3] = {};
LightFn g_light = nullptr;
bool g_cadence = false;
cadence::Ent g_tab[cadence::kTab];
volatile long g_runs = 0, g_skips = 0;

bool ActiveNow() {
    if (!g_cadence) return false;
    const uint8_t* mode = *(uint8_t* const volatile*)(g_base + Grva(kModeGlobal));
    const uint8_t* g = *(uint8_t* const volatile*)(g_base + Grva(kFpsGlobal));
    if (!mode || !g) return false;
    return cadence::Active(g_installed, mode[0x1D] != 0, *(const volatile int32_t*)(g + 0x61C));
}

// The character the stock half-rate gate would hold back: its AI object [[char+3B0h]+50h] has +15A4h == 1 (DLC2 +0x30).
bool HalfRateChar(const uint8_t* chr) {
    if (!chr) return false;
    const uint8_t* comp = *(const uint8_t* const*)(chr + 0x3B0);
    if (!comp) return false;
    const uint8_t* algo = *(const uint8_t* const*)(comp + 0x50);
    return algo && *(const int32_t*)(algo + 0x15A4) == 1;
}

// I = 0: gated call 86CC50 (x = [char+3B0h]), 1: 27ECC0 (x = AI object), 2: ungated call 86CC38 (x = [char+3B0h]).
// Reached from a thunk `mov r8,rbx ; jmp`: x in rcx, the game's step in xmm1, the character in r8.
template <int I>
void Wrap(void* x, float step, void* chr) {
    if (!ActiveNow() || !HalfRateChar((const uint8_t*)chr)) {
        g_call[I](x, step);
        return;
    }
    const cadence::Out o = cadence::Decide(g_tab, chr, step, GetTickCount());
    if (o.act == cadence::Act::Pass) {
        g_call[I](x, step);
    } else if (o.act == cadence::Act::Run) {
        aitimer120::CadenceStep(o.frames, (int)o.step, o.real);
        InterlockedIncrement(&g_runs);
        g_call[I](x, o.step);
    } else {
        InterlockedIncrement(&g_skips);
        void* algo = I == 0 ? (x ? *(void* const*)((const uint8_t*)x + 0x50) : nullptr) : I == 1 ? x : nullptr;
        if (algo) g_light(algo);  // the game's own off-frame path of a half-rate character
    }
}

uintptr_t CallTarget(uintptr_t site) {
    const uint8_t* p = (const uint8_t*)site;
    if (p[0] != 0xE8) return 0;
    int32_t rel;
    memcpy(&rel, p + 1, 4);
    return site + 5 + (intptr_t)rel;
}

uint8_t* AllocIn(uintptr_t from, uintptr_t to, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t gr = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (from + gr - 1) & ~(gr - 1); a < to;) {
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (rb + gr - 1) & ~(gr - 1);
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

// Swap the rel32 of an existing `call rel32` in one interlocked 8- or 16-byte compare-exchange.
bool SwapRel32(uintptr_t site, uintptr_t to) {
    const intptr_t d = (intptr_t)to - (intptr_t)(site + 5);
    if (d < INT32_MIN || d > INT32_MAX || *(const uint8_t*)site != 0xE8) return false;
    const uintptr_t a = site + 1, w8 = a & ~uintptr_t(7), w16 = a & ~uintptr_t(15);
    const bool fit8 = a + 4 <= w8 + 8;
    if (!fit8 && a + 4 > w16 + 16) return false;
    void* win = fit8 ? (void*)w8 : (void*)w16;
    const size_t wlen = fit8 ? 8 : 16;
    DWORD old = 0;
    if (!VirtualProtect(win, wlen, PAGE_EXECUTE_READWRITE, &old)) return false;
    const int32_t rel = (int32_t)d;
    bool ok = false;
    if (fit8) {
        volatile LONG64* q = (volatile LONG64*)w8;
        const LONG64 cur = *q;
        LONG64 nw = cur;
        memcpy((uint8_t*)&nw + (a - w8), &rel, 4);
        ok = InterlockedCompareExchange64(q, nw, cur) == cur;
    } else {
        volatile LONG64* q = (volatile LONG64*)w16;
        alignas(16) LONG64 cur[2] = {q[0], q[1]};
        LONG64 nw[2] = {cur[0], cur[1]};
        memcpy((uint8_t*)nw + (a - w16), &rel, 4);
        ok = _InterlockedCompareExchange128(q, nw[1], nw[0], cur) != 0;
    }
    VirtualProtect(win, wlen, old, &old);
    FlushInstructionCache(GetCurrentProcess(), win, wlen);
    return ok;
}

DWORD WINAPI WatchCadence(void*) {
    bool armed = false;
    ULONGLONG lastLine = 0;
    long lastRuns = 0;
    for (;;) {
        Sleep(1000);
        const long r = g_runs;
        if (r == lastRuns) continue;
        lastRuns = r;
        const ULONGLONG now = GetTickCount64();
        if (!armed) {
            armed = true;
            lastLine = now;
            g_logCadence("FULLRATE120: AI cadence armed - fps above 60 at the full-rate 120 cap: AI steps run on every 2nd pass "
                         "with whole 1/60 s units (first step)");
        } else if (now - lastLine >= 600000) {
            lastLine = now;
            g_logCadence("FULLRATE120: AI cadence %ld steps run, %ld off passes so far", r, (long)g_skips);
        }
    }
}

// Installs the AI cadence; returns a short reason on failure (nullptr = installed).
const char* StartCadence() {
    const uint8_t* const ctx[3] = {kCtxGated, kCtxLod, kCtxEvery};
    const size_t ctxLen[3] = {sizeof kCtxGated, sizeof kCtxLod, sizeof kCtxEvery};
    const uint8_t* const head[3] = {kHead86CC50, kHead27ECC0, kHead86CC38};
    const size_t headLen[3] = {sizeof kHead86CC50, sizeof kHead27ECC0, sizeof kHead86CC38};
    uintptr_t site[3];
    if (!Grva(kModeGlobal) || !Grva(kFpsGlobal)) return "frame mode / frame timing global not found";  // ActiveNow reads both
    for (int i = 0; i < 3; ++i) {
        if (!Grva(kSiteCtx[i])) return "AI step site pattern not found";
        const uintptr_t c = g_base + Grva(kSiteCtx[i]);
        if (memcmp((const void*)c, ctx[i], ctxLen[i] - 1) != 0) return "AI step call bytes differ";
        site[i] = c + ctxLen[i] - 1;
        const uintptr_t t = CallTarget(site[i]);
        if (!t || memcmp((const void*)t, head[i], headLen[i]) != 0) return "AI step callee bytes differ";
        g_call[i] = (AiFn)t;
    }
    if (!Grva(kLightCtx) || !Grva(kRbxSet)) return "AI step pattern not found";
    const uintptr_t lc = g_base + Grva(kLightCtx);
    if (memcmp((const void*)lc, kCtxLight, sizeof kCtxLight) != 0) return "AI off-frame path bytes differ";
    const uintptr_t lt = CallTarget(lc + sizeof kCtxLight - 1);
    if (!lt || memcmp((const void*)lt, kHead201AC04, sizeof kHead201AC04) != 0) return "AI off-frame callee bytes differ";
    if (memcmp((const void*)(g_base + Grva(kRbxSet)), kCtxRbx, sizeof kCtxRbx) != 0) return "AI step prologue bytes differ";
    g_light = (LightFn)lt;
    const uintptr_t b = g_base;
    const auto* dos = (const IMAGE_DOS_HEADER*)b;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(b + dos->e_lfanew);
    uint8_t* page = AllocNear(b, b + nt->OptionalHeader.SizeOfImage, 4096);
    if (!page) return "no executable page within 2 GB of the image";
    // per site at 0x20*i: mov r8,rbx (49 89 D8) ; jmp qword [rip+0] (FF 25 00000000) ; dq Wrap<i>. No rsp change: a leaf.
    const uintptr_t fn[3] = {(uintptr_t)&Wrap<0>, (uintptr_t)&Wrap<1>, (uintptr_t)&Wrap<2>};
    memset(page, 0xCC, 0x60);
    for (int i = 0; i < 3; ++i) {
        uint8_t* p = page + 0x20 * i;
        const uint8_t code[9] = {0x49, 0x89, 0xD8, 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};
        memcpy(p, code, 9);
        memcpy(p + 9, &fn[i], 8);
    }
    DWORD old = 0;
    VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old);
    FlushInstructionCache(GetCurrentProcess(), page, 0x60);
    g_cadence = true;  // wrappers read it; set before the first call can reach them
    int done = 0;
    for (int i = 0; i < 3; ++i) done += SwapRel32(site[i], (uintptr_t)(page + 0x20 * i)) ? 1 : 0;
    if (done != 3) {  // undo the ones written: every AI call then keeps the game's own value
        for (int i = 0; i < 3; ++i) SwapRel32(site[i], (uintptr_t)g_call[i]);
        g_cadence = false;
        return "AI step call write failed";
    }
    return nullptr;
}
}  // namespace

bool Installed() { return g_installed; }
bool AiCadenceOn() { return ActiveNow(); }

void Start(const StartInfo& info) {
    if (!info.log || !info.base || !info.iniPath || g_installed) return;
    const int want = (int)GetPrivateProfileIntW(L"General", L"FullRate120", 0, info.iniPath);
    if (want == 0) {
        info.log("FULLRATE120: off ([General] FullRate120 = 0) - the 120 fps cap keeps the game's half-rate mode");
        return;
    }
    uint32_t miss = 0;
    int nMiss = 0;
    if (!gamerva::SitesOk(info.knownBuild, kAnyBuildFiles, &miss, &nMiss)) {  // #anybuild
        info.log("FULLRATE120: not installed on this game build - %s", gamerva::SitesWhy(info.knownBuild, miss, nMiss));
        PSkip_UnknownBuild("FramePacing", "FullRate120", "FullRate120");  // #169438
        return;
    }
    if (!info.knownBuild) info.log("FULLRATE120: other game build - SetFrameMode and the AI step found by pattern, checked byte by byte");
    if (!Grva(kSetFrameMode)) {
        info.log("FULLRATE120: not installed (SetFrameMode pattern not found)");
        PSkip_Off("FramePacing", "FULLRATE120", "FullRate120");  // #163749
        return;
    }
    uint8_t* fn = reinterpret_cast<uint8_t*>(info.base + Grva(kSetFrameMode));
    const uint32_t rva = Grva(kSetFrameMode);
    uint8_t copy[36];
    memcpy(copy, fn, sizeof copy);
    if (!Apply(copy)) {
        info.log("FULLRATE120: not installed (SetFrameMode +%X bytes differ - another patch or build)", rva);
        PSkip_Off("FramePacing", "FULLRATE120", "FullRate120");  // #163749
        return;
    }
    DWORD old = 0;
    if (!VirtualProtect(fn + kImm120, 1, PAGE_EXECUTE_READWRITE, &old)) {
        info.log("FULLRATE120: not installed (VirtualProtect failed)");
        return;
    }
    fn[kImm120] = 0x00;
    VirtualProtect(fn + kImm120, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 36);
    g_installed = true;
    info.log("FULLRATE120: installed - [General] FullRate120 = %d: the 120 fps cap uses the game's full-rate (60-tier) mode "
             "flags (SetFrameMode +%X), so every character updates every frame and every timer counts 1/fps; frame cap, "
             "tier fps and VRR unchanged", want, rva);
    g_base = info.base;
    g_logCadence = info.log;
    if (const char* why = StartCadence()) {
        info.log("FULLRATE120: AI cadence not installed (%s) - AI steps below 1/60 s truncate to 0 above 60 fps (#186675)", why);
        PSkip_Off("FramePacing", "FULLRATE120 AI cadence", "FullRate120");
    } else {
        if (HANDLE h = CreateThread(nullptr, 0, WatchCadence, nullptr, 0, nullptr)) CloseHandle(h);
        info.log("FULLRATE120: AI cadence installed - above 60 fps each AI character's AI step (+27EBBF / +27EBDB / +27EC1A) "
                 "runs on every 2nd pass with the whole 1/60 s units it covers, the game's off-frame path between (#186675); "
                 "AiTimer120 / GroupTimer120 count those 2-frame steps");
    }
}

}  // namespace fullrate120
