// aitimer120.cpp - AiTimer120 ([General] AiTimer120 = 1 by default; FPS1). See aitimer120.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "gamerva.h"
#include <intrin.h>

#include <cstdint>
#include <cstring>

#include "aitimer120.h"
#include "aitimer120_thunk.h"
#include "../../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off
#include "aistepreal_calc.h"
#include "ailog_calc.h"

extern "C" unsigned long _tls_index;  // this module's TLS index (CRT tlssup): its block = gs:[58h][_tls_index]

namespace aitimer120 {
namespace {

// ---- v2.02 RVAs ----
constexpr uint32_t kModeGlobal = 0x475A148;  // mode object pointer (+1Dh = 120 mode, +1Ch = frame parity)
constexpr uint32_t kFpsGlobal = 0x4759910;   // frame-timing object pointer (+614h = fps, written by EngineFix VRR)
constexpr uint32_t kGetFps = 0x46594;        // int GetFps(): [[4759910]+614h], fallback 5AF604; leaf, rax only
constexpr uint32_t kStepFactor = 0x27EC38;   // float AiStepFactor(char): [char+8E8h] (* fps / 60 in 120 mode)
constexpr uint32_t kGate = 0x27EC74;         // bool AiHalfRateGate(char)
constexpr uint32_t kHalfRateTest = 0x486BE0; // bool: [[char+3B0h]+50h]+1574h == 1
constexpr uint32_t kGatedCall = 0x27EB96;    // call 27EC38 after the gate passed
constexpr uint32_t kEveryCall = 0x27EC0F;    // call 27EC38 on the ungated path
constexpr uint32_t kGateCall = 0x27EB8D;     // call 27EC74 (verified: the gated call follows it)
constexpr uint32_t kStepExit = 0x27EC26;     // AI step 27EB18 epilogue (its only ret path): mov rbx,[rsp+40h] -> call Exit
constexpr uint32_t kTimerCall[6] = {0x274878, 0x274636, 0x27D052, 0x27D0A2, 0x27D0E9, 0x27D5F7};  // call 46594
const char* const kTimerName[6] = {"act-set recast", "C+1554/1930/1938", "C+1558", "C+1568", "C+1DB8", "C+192C"};

// whole bodies (RIP-relative disp32 / call rel32 bytes are masked in Start() and verified via target checks)
const uint8_t kGetFpsBytes[] = {0x48, 0x8B, 0x05, 0x00, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x07,
                                0x8B, 0x80, 0x1C, 0x06, 0x00, 0x00, 0xC3};
const uint8_t kGateBytes[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x00, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x33, 0x80, 0x78,
                              0x1D, 0x00, 0x74, 0x2D, 0xE8, 0x00, 0x00, 0x00, 0x00, 0x84, 0xC0, 0x74, 0x24, 0x48, 0x8B, 0x81, 0xB0, 0x03,
                              0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x18, 0x48, 0x83, 0x78, 0x50, 0x00, 0x74, 0x11, 0x8B, 0x05, 0x00, 0x00,
                              0x00, 0x00, 0x39, 0x81, 0x2C, 0xB5, 0x00, 0x00, 0x0F, 0x94, 0xC0, 0xEB, 0x02, 0xB0, 0x01, 0x48, 0x83, 0xC4,
                              0x28, 0xC3};
const uint8_t kHalfRateBytes[] = {0x48, 0x8B, 0x81, 0xB0, 0x03, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x14, 0x48, 0x8B, 0x40, 0x50, 0x48, 0x85,
                                  0xC0, 0x74, 0x0B, 0x83, 0xB8, 0xA4, 0x15, 0x00, 0x00, 0x01, 0x0F, 0x94, 0xC0, 0xC3, 0x32, 0xC0, 0xC3};
// 25CC84 (v2.02 27EC38) up to its two calls: sub rsp,28h ; movss xmm0,[rcx+8FCh] ; call ...
const uint8_t kStepHead[] = {0x48, 0x83, 0xEC, 0x28, 0xF3, 0x0F, 0x10, 0x81, 0xFC, 0x08, 0x00, 0x00, 0xE8};
// bytes right after each timer call: mov r8d,eax (5 sites) / movss xmm7,[rip+..] (27463B)
const uint8_t kAfterMovR8[] = {0x44, 0x8B, 0xC0};
const uint8_t kAfterMovss[] = {0xF3, 0x0F, 0x10, 0x3D};
// after the gate call: test al,al ; je +52h ; (then the gated call)
const uint8_t kAfterGate[] = {0x84, 0xC0, 0x74, 0x52};
// after the ungated call: movaps xmm1,xmm0 ; mov rcx,r9 ; call 86CC38
const uint8_t kAfterEvery[] = {0x0F, 0x28, 0xC8, 0x49, 0x8B, 0xC9, 0xE8};
// 27EC26 .. 27EC37: mov rbx,[rsp+40h] ; movaps xmm6,[rsp+20h] ; add rsp,30h ; pop rdi ; ret ; int3 int3
const uint8_t kStepEpilogue[] = {0x48, 0x8B, 0x5C, 0x24, 0x40, 0x0F, 0x28, 0x74, 0x24, 0x20,
                                 0x48, 0x83, 0xC4, 0x30, 0x5F, 0xC3, 0xCC, 0xCC};

// AiStepReal (aistepreal_calc.h): the three sites that truncate the AI step to whole 1/60 s units
constexpr uint32_t kIntSite[3] = {0x27CCB7, 0x273317, 0x2757C2};
const uint8_t kIntA[] = {0xF3, 0x45, 0x0F, 0x2C, 0xE4, 0xC7, 0x87, 0x84, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00};  // cvttss2si r12d,xmm12 ; mov dword [rdi+84h],1
const uint8_t kIntB[] = {0xF3, 0x44, 0x0F, 0x2C, 0xFE, 0x44, 0x0F, 0x29, 0xA8};  // cvttss2si r15d,xmm6 ; movaps [rax-98h],xmm13
const uint8_t kIntC[] = {0xF3, 0x0F, 0x2C, 0xF1, 0x85, 0xC0, 0x7F, 0x18};  // cvttss2si esi,xmm1 ; test eax,eax ; jg +18h
// GH #219 (aistepreal_calc.h RealRate): test r15d,r15d ; jle +8 ; mov eax,ecx ; cdq ; idiv r15d ; mov ecx,eax (DLC2: r12d->r15d)
constexpr uint32_t kRateCheck = 0x273EB9;
constexpr uint32_t kPlayerTabPtr = 0x4745348;  // AiLog: player 0 = [[4745348] + 0xCD * 0x18] (tour.cpp Player); pos +110h  // the patched 8 bytes start 5 bytes in
const uint8_t kRateBytes[] = {0x45, 0x85, 0xFF, 0x7E, 0x08, 0x8B, 0xC1, 0x99, 0x41, 0xF7, 0xFF, 0x8B, 0xC8,
                              0x3B, 0x8F, 0x94, 0x01, 0x00, 0x00};  // .. ; cmp ecx,[rdi+194h]

void (*g_log)(const char*, ...) = nullptr;
uint8_t* g_page = nullptr;
bool g_installed = false;
using StepFn = float (*)(void*);
StepFn g_origStep = nullptr;
// The two per-thread slots the thunks read and write (aitimer120_thunk.h ThreadSlots): static TLS of this module, so no
// TlsAlloc index is needed (report 200: all 64 TEB TlsSlots taken -> AITIMER120 was not installed, #174992).
struct AiSlots {
    uint64_t interval;  // 0 = not inside an AI step, 1 = full-rate step, 2 = half-rate step
    uint64_t stepInt;   // AiStepReal: bit 32 = set, low dword = whole 1/60 s units of this step
    uint64_t stepReal;  // AiStepReal (GH #219): bit 32 = set, low dword = float bits of this step's real 1/60 s units
};
thread_local AiSlots t_ai = {0, 0, 0};
aistepreal::Ent g_tab[aistepreal::kTab];
volatile long g_realSteps = 0;  // AI steps whose whole units differ from the game's truncation
bool g_rateOn = false;          // GH #219 Rate site installed (the step-real slot is read by the approach-rate divide)
uint64_t RealBits(float s) {
    uint32_t u;
    memcpy(&u, &s, 4);
    return (1ull << 32) | u;
}
RUNTIME_FUNCTION g_realFn{};    // unwind entry of the Real thunk
bool g_realOn = false;          // AiStepReal installed (the step-int slot is read by the three truncation sites)

bool g_aiLog = false;  // AiLog installed (ailog_calc.h)
void AiLogObserve(void* chr, float stock, float real, int n);
// Replaces 27EC38 behind the Gated / Every thunks (they set the interval slot, then jump here with rcx = character).
float AiStepReal(void* chr) {
    const float stock = g_origStep(chr);
    const uintptr_t interval = (uintptr_t)t_ai.interval;
    const float perFrame = *(const float*)((const uint8_t*)chr + 0x8FC);
    const float s = aistepreal::RealStep(stock, perFrame, interval);
    const int n = aistepreal::Whole(g_tab, chr, s, GetTickCount());
    t_ai.stepInt = (1ull << 32) | (uint32_t)n;
    t_ai.stepReal = RealBits(s);
    if (n != (int)stock) InterlockedIncrement(&g_realSteps);
    if (g_aiLog) AiLogObserve(chr, stock, s, n);
    return s;
}

// ---- AiLog (ailog_calc.h, GH #256): read-only per-character AI decision log -------------------------------------------
uintptr_t g_base = 0;
StartInfo g_info;
SRWLOCK g_aiLogLock = SRWLOCK_INIT;
constexpr unsigned kLogSlots = 64;
ailog::Slot g_logTab[kLogSlots];
ailog::Budget g_logBudget;
ailog::Cap g_logCap;
volatile long g_logLines = 0;
volatile long g_logCapped = 0;  // #189073: session cap reached, the observer returns at once

// #189073: the AI thread only appends finished lines here; LogWriter (its own thread) hands them to g_log every
// kFlushMs, so the log's fputs + fflush never run on the AI thread. Lines that do not fit count as dropped.
SRWLOCK g_qLock = SRWLOCK_INIT;
constexpr size_t kQBytes = 64 * 1024;
char g_q[kQBytes];
size_t g_qLen = 0;
uint32_t g_qDropped = 0;
bool Enqueue(const char* line, size_t n) {  // n excludes the terminating 0; stored with it as the separator
    AcquireSRWLockExclusive(&g_qLock);
    const bool ok = g_qLen + n + 1 <= kQBytes;
    if (ok) {
        memcpy(g_q + g_qLen, line, n);
        g_q[g_qLen + n] = 0;
        g_qLen += n + 1;
    } else {
        ++g_qDropped;
    }
    ReleaseSRWLockExclusive(&g_qLock);
    return ok;
}
DWORD WINAPI LogWriter(LPVOID) {
    static char local[kQBytes];
    for (;;) {
        Sleep(ailog::kFlushMs);
        AcquireSRWLockExclusive(&g_qLock);
        const size_t len = g_qLen;
        const uint32_t dropped = g_qDropped;
        memcpy(local, g_q, len);
        g_qLen = 0;
        g_qDropped = 0;
        ReleaseSRWLockExclusive(&g_qLock);
        for (size_t i = 0; i < len;) {
            const size_t n = strlen(local + i);
            g_log("%s", local + i);
            i += n + 1;
        }
        if (dropped) g_log("AILOG: %u lines dropped (writer queue full)", dropped);
    }
}

template <class T>
bool Rd(uintptr_t a, T& v) {
    if (a < 0x10000) return false;
    __try {
        v = *(const volatile T*)a;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool ReadPos(uintptr_t obj, float p[3]) { return Rd(obj + 0x110, p[0]) && Rd(obj + 0x114, p[1]) && Rd(obj + 0x118, p[2]); }
uintptr_t PlayerChr() {
    uintptr_t t = 0, p = 0;
    return Rd(g_base + Grva(kPlayerTabPtr), t) && Rd(t + gamerva::g_playerSlot0Off, p) ? p : 0;
}
ailog::Snap ReadSnap(uintptr_t chr, uintptr_t player) {
    ailog::Snap s;
    uintptr_t ai = 0, ctrl = 0, C = 0, cur = 0;
    if (!Rd(chr + 0x3B0, ai) || !Rd(ai + 8, ctrl) || !Rd(ai + 0x50, C)) return s;
    uint32_t act = 0;
    if (Rd(ctrl + 0xE8, cur) && Rd(cur, act)) s.act = act;
    int req = -1;
    if (Rd(ctrl + 0x2E4, req) && req >= 0 && req <= 0xFFFF) s.req = req;
    const bool dlc2 = gamerva::IsDlc2();
    const uint32_t offPlan = dlc2 ? 0x1436u : 0x1426u;
    const uint32_t offAtk  = dlc2 ? 0xFB4u  : 0xF9Cu;
    const uint32_t offMode = dlc2 ? 0x1AE4u : 0x1AA4u;
    const uint32_t off3b5  = dlc2 ? 0x3BAu  : 0x3B5u;
    const uint32_t offC1   = dlc2 ? 0x3B3u  : 0x3AEu;
    const uint32_t offV1   = dlc2 ? 0x50Eu  : 0x504u;
    const uint32_t offD    = dlc2 ? 0x66Cu  : 0x65Cu;
    short plan = -1;
    if (Rd(C + offPlan, plan)) s.plan = plan;
    Rd(C + 0x1014, s.cls);
    Rd(C + offAtk, s.atk);
    {  // GH #244: the countdown's holds (ailog_calc.h Snap), raw reads of the fields 2757A8 tests
        uint8_t b25f = 0, b3b5 = 0;
        if (Rd(C + offMode, s.mode) && Rd(C + 0x130, s.eq) && Rd(C + 0x134, s.roll) && Rd(C + 0x13C, s.range) &&
            Rd(C + 0x14C, s.fire) && Rd(C + 0x25F, b25f) && Rd(C + off3b5, b3b5) &&
            Rd(C + (s.mode == 1 ? 0x140 : s.mode == 2 ? 0x144 : 0x148), s.mul)) {
            s.f25f = b25f;
            s.f3b5 = b3b5;
            s.tm = true;
            // GH #244 (#193496): condition 0x1A / 0x1B cache (ailog_calc.h Snap); all-or-nothing like the fields above
            uint8_t c1a = 0, c1b = 0, v1a = 0, v1b = 0, p1a = 0, p1b = 0;
            if (Rd(C + offC1 + 0x1A, c1a) && Rd(C + offC1 + 0x1B, c1b) && Rd(C + offV1 + 0x1A, v1a) && Rd(C + offV1 + 0x1B, v1b) &&
                Rd(C + 0x258 + 0x1A, p1a) && Rd(C + 0x258 + 0x1B, p1b)) {
                s.c1a = c1a; s.c1b = c1b; s.v1a = v1a; s.v1b = v1b; s.p1a = p1a; s.p1b = p1b;
                s.cOk = true;
            }
            // #196781 (ailog_calc.h Snap): 274C04's cached values 4 / 5 / 6, the approach-rate base and the class offsets
            if (Rd(C + offD + 4 * 4, s.d4) && Rd(C + offD + 5 * 4, s.d5) && Rd(C + offD + 6 * 4, s.d6) &&
                Rd(C + 0x1018, s.pd6) && Rd(C + 0x1A0, s.off0) && Rd(C + 0x1A4, s.off1) && Rd(C + 0x1A8, s.off2))
                s.spOk = true;
        }
    }
    float a[3], b[3];
    if (player && ReadPos(chr, a) && ReadPos(player, b)) s.dist = ailog::Dist(a, b);
    s.ok = true;
    return s;
}
// Called on the AI thread for every AI step with the step values; cheap when the character was sampled < 100 ms ago.
void AiLogObserve(void* chr, float stock, float real, int n) {
    if (g_logCapped) return;
    const uint32_t ms = GetTickCount();
    if (!TryAcquireSRWLockExclusive(&g_aiLogLock)) return;  // another AI thread is logging: skip this sample
    ailog::Slot* sl = nullptr;
    ailog::Slot* freeSl = nullptr;
    for (unsigned i = 0; i < kLogSlots && !sl; ++i) {
        ailog::Slot& e = g_logTab[i];
        if (e.key == chr) sl = &e;
        else if (!freeSl && (!e.key || ms - e.used > 10000)) freeSl = &e;
    }
    if (!sl && freeSl) {
        *freeSl = ailog::Slot{};
        freeSl->key = chr;
        sl = freeSl;
    }
    if (sl) sl->steps.Add(stock);
    if (sl && (!sl->seen || ms - sl->lastRead >= ailog::kSampleMs)) {
        sl->lastRead = ms;
        const uintptr_t player = PlayerChr();
        if ((uintptr_t)chr != player) {
            const ailog::Snap now = ReadSnap((uintptr_t)chr, player);
            static volatile long s_first = 0;  // one proof line that the observer runs and what it reads
            if (now.ok && InterlockedExchange(&s_first, 1) == 0) {
                char first[200];
                const int m = snprintf(first, sizeof first,
                                       "AILOG: first AI step observed - chr %p act 0x%X cls 0x%X player %p dist %.1f m (lines need <= %.0f m)",
                                       chr, now.act, now.cls, (void*)player, (double)now.dist, (double)ailog::kNearDist);
                if (m > 0) Enqueue(first, (size_t)m < sizeof first ? (size_t)m : sizeof first - 1);
            }
            if (sl->seen && now.ok && ailog::IsFlip(sl->prev, now)) ++sl->flips;
            const int why = ailog::Want(*sl, now, ms);
            if (why && g_logBudget.Take(ms)) {
                ailog::Step st;
                st.stock = stock;
                st.real = real;
                st.n = n;
                st.frames = (int)t_ai.interval;
                sl->steps.Fill(st);
                sl->steps = ailog::StepStats{};
                ailog::Rates r;
                uintptr_t fo = 0;
                int fps = 0;
                if (Rd(g_base + Grva(kFpsGlobal), fo) && Rd(fo + 0x61C, fps)) r.fps = fps;
                if (g_info.tgTicks) r.tgTicks = *g_info.tgTicks;
                if (g_info.tgRendered) r.tgRendered = *g_info.tgRendered;
                if (g_info.tgCap) r.tgCap = *g_info.tgCap;
                if (g_info.tgState) r.tgState = *g_info.tgState;
                const float dd = sl->lastDist >= 0.0f && now.dist >= 0.0f ? now.dist - sl->lastDist : 0.0f;
                char line[640];  // #196781: + the sp tail
                int len = ailog::Format(line, sizeof line, why, (uintptr_t)chr, now, dd, st, r, g_logBudget.dropped, sl->flips);
                if (len < 0) len = 0;
                if ((size_t)len >= sizeof line) len = (int)sizeof line - 1;
                g_logBudget.dropped = 0;
                sl->flips = 0;
                sl->lastLine = ms;
                sl->lastDist = now.dist;
                const int cap = g_logCap.Take((size_t)len + 16);  // + the log's time stamp and newline
                if (cap && Enqueue(line, (size_t)len)) InterlockedIncrement(&g_logLines);
                if (cap == 2) {
                    char msg[160];
                    const int m = snprintf(msg, sizeof msg, "AILOG capped - %llu MB of AI lines this session, no more until the game "
                                                            "restarts (%ld lines)",
                                           (unsigned long long)(ailog::kCapBytes >> 20), (long)g_logLines);
                    Enqueue(msg, (size_t)(m > 0 ? m : 0));
                    InterlockedExchange(&g_logCapped, 1);
                }
            }
            if (now.ok) {
                sl->prev = now;
                sl->seen = true;
            }
        }
    }
    if (sl) sl->used = ms;
    ReleaseSRWLockExclusive(&g_aiLogLock);
}
// AiLog without AiStepReal: the game's step unchanged, only observed.
float AiStepLog(void* chr) {
    const float stock = g_origStep(chr);
    AiLogObserve(chr, stock, stock, (int)stock);
    return stock;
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

// One interlocked 8- or 16-byte compare-exchange; a site that straddles 16 bytes parks on `jmp $` first (autocont.cpp scheme).
bool PatchAtomic(uint8_t* p, const uint8_t* bytes, size_t len) {
    const uintptr_t a = (uintptr_t)p, w8 = a & ~uintptr_t(7), w16 = a & ~uintptr_t(15);
    const bool fit8 = a + len <= w8 + 8, fit16 = a + len <= w16 + 16;
    if (!fit8 && !fit16) return false;
    void* win = fit8 ? (void*)w8 : (void*)w16;
    const size_t wlen = fit8 ? 8 : 16;
    DWORD old = 0;
    if (!VirtualProtect(win, wlen, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok = false;
    if (fit8) {
        volatile LONG64* q = (volatile LONG64*)w8;
        const LONG64 cur = *q;
        LONG64 nw = cur;
        memcpy((uint8_t*)&nw + (a - w8), bytes, len);
        ok = InterlockedCompareExchange64(q, nw, cur) == cur;
    } else {
        volatile LONG64* q = (volatile LONG64*)w16;
        alignas(16) LONG64 cur[2] = {q[0], q[1]};
        LONG64 nw[2] = {cur[0], cur[1]};
        memcpy((uint8_t*)nw + (a - w16), bytes, len);
        ok = _InterlockedCompareExchange128(q, nw[1], nw[0], cur) != 0;
    }
    VirtualProtect(win, wlen, old, &old);
    FlushInstructionCache(GetCurrentProcess(), win, wlen);
    return ok;
}
bool PatchSpin(uint8_t* p, const uint8_t* bytes, size_t len) {
    static const uint8_t spin[2] = {0xEB, 0xFE};
    uint8_t orig[2] = {p[0], p[1]};
    if (len < 3 || !PatchAtomic(p, spin, 2)) return false;
    DWORD old = 0;
    if (!VirtualProtect(p + 2, len - 2, PAGE_EXECUTE_READWRITE, &old)) {
        PatchAtomic(p, orig, 2);
        return false;
    }
    memcpy(p + 2, bytes + 2, len - 2);
    VirtualProtect(p + 2, len - 2, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, len);
    return PatchAtomic(p, bytes, 2);
}
bool Retarget(uintptr_t site, uintptr_t to) {
    const intptr_t d = (intptr_t)to - (intptr_t)(site + 5);
    if (d < INT32_MIN || d > INT32_MAX) return false;
    uint8_t nb[5] = {0xE8, 0, 0, 0, 0};
    const int32_t rel = (int32_t)d;
    memcpy(nb + 1, &rel, 4);
    // #153086: a site that already is `call rel32` keeps its E8 byte, so only the 4 rel32 bytes change. Swap just those in one
    // interlocked write: the every-path call +27EC0F starts on the last byte of a 16-byte line, where neither the 5-byte
    // write nor the 2-byte `jmp $` park fits one compare-exchange (pc2: 'step call write failed', fix never installed).
    if (*(const uint8_t*)site == 0xE8 && PatchAtomic((uint8_t*)site + 1, nb + 1, 4)) return true;
    return PatchAtomic((uint8_t*)site, nb, 5) || PatchSpin((uint8_t*)site, nb, 5);
}

// "armed" once at the first halved read, then one count line per 10 min while it keeps counting.
DWORD WINAPI Watch(void*) {
    volatile long* cnt = (volatile long*)(g_page + aitimer120_thunk::kCount);
    long last = 0;
    bool armed = false;
    ULONGLONG lastLine = 0;
    for (;;) {
        Sleep(1000);
        const long n = *cnt;
        if (n == last) continue;
        const ULONGLONG now = GetTickCount64();
        if (!armed) {
            armed = true;
            lastLine = now;
            g_log("AITIMER120: armed - 120 fps mode, half-rate AI step seen: AI timers now count 2 frames per step (real time)");
        } else if (now - lastLine >= 600000) {
            lastLine = now;
            g_log("AITIMER120: %ld half-rate AI timer reads corrected so far", n);
        }
        last = n;
    }
}

DWORD WINAPI WatchReal(void*) {
    long last = 0;
    bool armed = false;
    ULONGLONG lastLine = 0;
    for (;;) {
        Sleep(1000);
        const long n = g_realSteps;
        if (n == last) continue;
        const ULONGLONG now = GetTickCount64();
        if (!armed) {
            armed = true;
            lastLine = now;
            g_log("AISTEPREAL: armed - an AI step's whole 1/60 s units now follow its real time (first corrected step)");
        } else if (now - lastLine >= 600000) {
            lastLine = now;
            g_log("AISTEPREAL: %ld AI steps counted in real time so far", n);
        }
        last = n;
    }
}

}  // namespace

bool Installed() { return g_installed; }
void CadenceStep(int frames, int whole, float real) {
    if (!g_installed) return;
    t_ai.interval = frames >= 2 ? 2 : 1;
    if (g_realOn) t_ai.stepInt = (1ull << 32) | (uint32_t)(whole < 0 ? 0 : whole);
    if (g_rateOn) t_ai.stepReal = RealBits(real);
}
long Halved() { return g_page ? *(volatile long*)(g_page + aitimer120_thunk::kCount) : 0; }

void Start(const StartInfo& info) {
    g_log = info.log;
    g_info = info;
    g_info.iniPath = nullptr;  // not kept (the caller's string)
    if (!g_log || !info.base || !info.iniPath || g_installed) return;
    const int want = (int)GetPrivateProfileIntW(L"General", L"AiTimer120", 1, info.iniPath);
    if (want == 0) {
        g_log("AITIMER120: off ([General] AiTimer120 = 0) - AI timers stock (2x long at the 120 fps cap)");
        return;
    }
    if (!info.knownBuild) {
        g_log("AITIMER120: not installed (v2.02 only)");
        PSkip_UnknownBuild("EngineFix", "AiTimer120", "AiTimer120");  // #169438
        return;
    }
    const uintptr_t b = info.base;
    const uintptr_t getFps = b + Grva(kGetFps), step = b + Grva(kStepFactor), gate = b + Grva(kGate);
    auto getFpsOk = [&]() -> bool {
        const uint8_t* p = (const uint8_t*)getFps;
        return memcmp(p, kGetFpsBytes, 3) == 0 && memcmp(p + 7, kGetFpsBytes + 7, sizeof(kGetFpsBytes) - 7) == 0 && p[0x13] == 0xE9;
    };
    auto gateOk = [&]() -> bool {
        const uint8_t* p = (const uint8_t*)gate;
        // mask disp32 at [7..10], call rel32 at [23..26] (verified below), disp32 at [52..55]
        return memcmp(p, kGateBytes, 7) == 0 && memcmp(p + 11, kGateBytes + 11, 12) == 0 &&
               memcmp(p + 27, kGateBytes + 27, 25) == 0 && memcmp(p + 56, kGateBytes + 56, sizeof(kGateBytes) - 56) == 0 &&
               CallTarget(gate + 22) == b + Grva(kHalfRateTest);
    };
    bool ok = getFpsOk() && gateOk() &&
              memcmp((const void*)(b + Grva(kHalfRateTest)), kHalfRateBytes, sizeof kHalfRateBytes) == 0 &&
              memcmp((const void*)step, kStepHead, sizeof kStepHead) == 0 &&
              CallTarget(b + Grva(kGateCall)) == gate &&
              memcmp((const void*)(b + Grva(kGateCall) + 5), kAfterGate, sizeof kAfterGate) == 0 &&
              b + Grva(kGateCall) + 5 + sizeof kAfterGate == b + Grva(kGatedCall) &&
              CallTarget(b + Grva(kGatedCall)) == step && CallTarget(b + Grva(kEveryCall)) == step &&
              memcmp((const void*)(b + Grva(kEveryCall) + 5), kAfterEvery, sizeof kAfterEvery) == 0 &&
              memcmp((const void*)(b + Grva(kStepExit)), kStepEpilogue, sizeof kStepEpilogue) == 0;
    // the two globals the gate / GetFps read must be the ones the thunks read
    ok = ok && gate + 0xB + *(const int32_t*)(gate + 7) == b + Grva(kModeGlobal) &&
         getFps + 7 + *(const int32_t*)(getFps + 3) == b + Grva(kFpsGlobal);
    for (int i = 0; ok && i < 6; ++i) {
        const uintptr_t s = b + Grva(kTimerCall[i]);
        ok = CallTarget(s) == getFps &&
             (i == 1 ? memcmp((const void*)(s + 5), kAfterMovss, sizeof kAfterMovss) == 0
                     : memcmp((const void*)(s + 5), kAfterMovR8, sizeof kAfterMovR8) == 0);
    }
    if (!ok) {
        g_log("AITIMER120: not installed (AI step / timer code bytes differ - another patch or build)");
        PSkip_Off("EngineFix", "AITIMER120", "AiTimer120");  // #163749
        return;
    }
    AiSlots* const mine = &t_ai;  // this thread's copy: its offset in the block is the same in every thread
    const uintptr_t* const tlsArr = (const uintptr_t*)__readgsqword(0x58);
    const aitimer120_thunk::Slots slots = aitimer120_thunk::ThreadSlots(_tls_index, tlsArr ? tlsArr[_tls_index] : 0,
                                                                        &mine->interval, &mine->stepInt, &mine->stepReal);
    if (!slots.ok) {
        g_log("AITIMER120: not installed (module thread-local block not found)");
        return;
    }
    const auto* dos = (const IMAGE_DOS_HEADER*)b;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(b + dos->e_lfanew);
    g_page = AllocNear(b, b + nt->OptionalHeader.SizeOfImage, 4096);
    if (!g_page) {
        g_log("AITIMER120: not installed (no executable page within 2 GB of the image)");
        return;
    }
    // AiStepReal ([General] AiStepReal, default 0, human #177828): needs the three truncation sites byte-verified
    const int realIni = (int)GetPrivateProfileIntW(L"General", L"AiStepReal", 0, info.iniPath);
    int real = realIni;
    const uint8_t* const kIntBytes[3] = {kIntA, kIntB, kIntC};
    const size_t kIntLen[3] = {sizeof kIntA, sizeof kIntB, sizeof kIntC};
    for (int i = 0; real && i < 3; ++i)
        if (memcmp((const void*)(b + Grva(kIntSite[i])), kIntBytes[i], kIntLen[i]) != 0) {
            g_log("AISTEPREAL: not installed (AI step truncation site +%X bytes differ)", kIntSite[i]);
            PSkip_Off("EngineFix", "AISTEPREAL", "AiStepReal");  // #163749
            real = 0;
        }
    // AiLog ([Report] AiLog, default 1, GH #256): read-only AI decision log; without AiStepReal it observes the stock step
    const bool wantLog = GetPrivateProfileIntW(L"Report", L"AiLog", 1, info.iniPath) != 0;
    g_base = b;
    const auto L = aitimer120_thunk::Build(g_page, b + Grva(kModeGlobal), b + Grva(kFpsGlobal), getFps, step, slots,
                                           real != 0 || wantLog);
    if (!L.ok) {
        g_log("AITIMER120: not installed (thunk build failed)");
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), g_page, aitimer120_thunk::kEnd);
    // step-exit clear first, then the interval setters (harmless alone: nothing reads the slot yet), then the six timer
    // reads. The exit site is not a call: write the 5-byte call over `mov rbx,[rsp+40h]` (jump targets keep their start).
    if (!Retarget(b + Grva(kStepExit), (uintptr_t)(g_page + L.exit))) {
        g_log("AITIMER120: not installed (step exit write failed)");
        return;
    }
    if (!Retarget(b + Grva(kGatedCall), (uintptr_t)(g_page + L.gated)) ||
        !Retarget(b + Grva(kEveryCall), (uintptr_t)(g_page + L.every))) {
        g_log("AITIMER120: not installed (step call write failed)");
        return;
    }
    int timers = 0;
    for (int i = 0; i < 6; ++i) {
        if (Retarget(b + Grva(kTimerCall[i]), (uintptr_t)(g_page + L.fps)))
            ++timers;
        else
            g_log("AITIMER120: timer site +%X (%s) write failed - that timer stays stock", kTimerCall[i], kTimerName[i]);
    }
    g_installed = timers > 0;
    if (HANDLE h = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr)) CloseHandle(h);
    // AiStepReal: route the step through AiStepReal first (it writes the step-int slot), then the truncation sites read it.
    // A step already in flight on another thread has an empty slot and keeps the game's truncation for that one step.
    // The Gated / Every thunks reach AiStepReal through the Real thunk, which keeps r9 (live in the game's AI step across
    // the getter call) intact around the C++ call; Real's unwind data must be registered first.
    bool realFnOk = false;
    if ((real || wantLog) && L.intA && L.real) {
        g_realFn = {(DWORD)L.real, (DWORD)L.realEnd, (DWORD)L.realUnwind};
        realFnOk = RtlAddFunctionTable(&g_realFn, 1, (DWORD64)g_page) != FALSE;
        if (!realFnOk && real) {
            g_log("AISTEPREAL: not installed (step thunk unwind registration failed)");
            real = 0;
        }
    }
    g_aiLog = wantLog && realFnOk;
    if (real && L.intA) {
        g_origStep = (StepFn)step;
        const uintptr_t fn = (uintptr_t)&AiStepReal;
        memcpy(g_page + aitimer120_thunk::kPReal, &fn, 8);
        FlushInstructionCache(GetCurrentProcess(), g_page, aitimer120_thunk::kEnd);
        InterlockedExchange64((volatile LONG64*)(g_page + aitimer120_thunk::kPStep), (LONG64)(uintptr_t)(g_page + L.real));
        const size_t at[3] = {L.intA, L.intB, L.intC};
        int sites = 0;
        for (int i = 0; i < 3; ++i) {
            const uintptr_t site = b + Grva(kIntSite[i]);
            bool ok2;
            if (i < 2) {
                ok2 = Retarget(site, (uintptr_t)(g_page + at[i]));  // 5-byte cvttss2si -> call
            } else {
                const intptr_t d = (intptr_t)(g_page + at[i]) - (intptr_t)(site + 5);
                uint8_t nb[6] = {0xE8, 0, 0, 0, 0, 0x90};  // call IntC ; nop (over cvttss2si esi,xmm1 + test eax,eax)
                const int32_t rel = (int32_t)d;
                memcpy(nb + 1, &rel, 4);
                ok2 = d >= INT32_MIN && d <= INT32_MAX && (PatchAtomic((uint8_t*)site, nb, 6) || PatchSpin((uint8_t*)site, nb, 6));
            }
            if (ok2)
                ++sites;
            else
                g_log("AISTEPREAL: site +%X write failed - that truncation stays stock", kIntSite[i]);
        }
        // GH #219: the approach-rate divide uses the step's real length (needs IntB: its n is the jle test there)
        const uintptr_t rateAt = Grva(kRateCheck) ? b + Grva(kRateCheck) : 0;
        // #196781: [General] AiApproachReal (default 1) = A/B switch for this site only (aistepreal::RateGate)
        const int approachIni = (int)GetPrivateProfileIntW(L"General", L"AiApproachReal", 1, info.iniPath);
        const int gate = aistepreal::RateGate(approachIni, sites,
                                              L.rate && rateAt && memcmp((const void*)rateAt, kRateBytes, sizeof kRateBytes) == 0);
        bool rateOk = gate == 0;
        if (rateOk) {
            const intptr_t d = (intptr_t)(g_page + L.rate) - (intptr_t)(rateAt + 5 + 5);
            uint8_t nb[8] = {0xE8, 0, 0, 0, 0, 0x0F, 0x1F, 0x00};  // call Rate ; nop dword [rax]
            const int32_t rel = (int32_t)d;
            memcpy(nb + 1, &rel, 4);
            uint8_t* site = (uint8_t*)(rateAt + 5);
            rateOk = d >= INT32_MIN && d <= INT32_MAX && (PatchAtomic(site, nb, 8) || PatchSpin(site, nb, 8));
        }
        g_rateOn = rateOk;
        if (rateOk) {
            g_log("AISTEPREAL: approach rate +%X installed - [General] AiApproachReal = 1: divides by the step's real length (GH #219)",
                  kRateCheck + 5);
        } else if (gate == 1) {
            g_log("AISTEPREAL: approach rate +%X skipped - [General] AiApproachReal = 0: its divide stays stock (A/B, GH #248); "
                  "the 3 timer sites are unchanged", kRateCheck + 5);
        } else {
            g_log("AISTEPREAL: approach-rate site +%X not patched (bytes differ or write failed) - its divide stays stock",
                  kRateCheck + 5);
            PSkip_Off("EngineFix", "AISTEPREAL rate", "AiStepReal");
        }
        if (HANDLE h = CreateThread(nullptr, 0, WatchReal, nullptr, 0, nullptr)) CloseHandle(h);
        g_realOn = sites > 0;
        g_log("AISTEPREAL: installed - [General] AiStepReal = 1, %d/3 AI step truncation sites (+27CCB7, +273317, +2757C2) "
              "use the step's real whole 1/60 s units with the fraction carried per character; 120-mode half-rate step = "
              "2 x [char+8E8h] (2 frames); integer AI timers (attack timer C+F9C, C+FA8..1018, C+18D0) run in real time at "
              "any fps and frame pacing; approach rate +273EBE %s",
              sites, g_rateOn ? "divides by the step's real length (GH #219)" : "stock");
    } else {
        if (realIni == 0) g_log("AISTEPREAL: off - AI integer timers stock (count fps/2 per second at the 120 fps cap)");
        if (g_aiLog) {  // log only: the step getter goes through AiStepLog (stock value, observed)
            g_origStep = (StepFn)step;
            const uintptr_t fn = (uintptr_t)&AiStepLog;
            memcpy(g_page + aitimer120_thunk::kPReal, &fn, 8);
            FlushInstructionCache(GetCurrentProcess(), g_page, aitimer120_thunk::kEnd);
            InterlockedExchange64((volatile LONG64*)(g_page + aitimer120_thunk::kPStep), (LONG64)(uintptr_t)(g_page + L.real));
        }
    }
    if (g_aiLog) {
        if (HANDLE h = CreateThread(nullptr, 0, LogWriter, nullptr, 0, nullptr)) CloseHandle(h);
        else InterlockedExchange(&g_logCapped, 1);  // no writer thread: the observer stays a no-op
    }
    if (g_aiLog && g_logCapped)
        g_log("AILOG: not started (writer thread failed)");
    else if (g_aiLog)
        g_log("AILOG: on - [Report] AiLog = 1 (GH #256): nearby enemies (<= %.0f m) log their AI action, request, plan, approach "
              "class (C+FFC), attack timer, distance to the player, AI step and fps/TG ticks; per change + 1/s, <= %u lines/min, "
              "<= %llu MB/session, steady<->leaving flips counted, written off the AI thread every %u ms, read only",
              (double)ailog::kNearDist, ailog::kLinesPerMin, (unsigned long long)(ailog::kCapBytes >> 20), ailog::kFlushMs);
    else if (wantLog)
        g_log("AILOG: not installed (AI step thunk not available)");
    else
        g_log("AILOG: off ([Report] AiLog = 0)");
    g_log("AITIMER120: installed - [General] AiTimer120 = %d, %d/6 AI timer sites (act-set recast +27487D, +27463B, +27D057, "
          "+27D0A7, +27D0EE, +27D5FC) count the real time of each character's AI step (half-rate step at the 120 fps cap = "
          "2 frames), interval cleared at AI step exit +27EC26; 30/60 caps unchanged",
          want, timers);
}

}  // namespace aitimer120
