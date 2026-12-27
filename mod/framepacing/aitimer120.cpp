// aitimer120.cpp - AiTimer120 ([General] AiTimer120 = 1 by default; FPS1). See aitimer120.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../shared/gamerva.h"
#include "../shared/codepatch.h"
#include <intrin.h>

#include <cstdint>
#include <cstring>

#include "aitimer120.h"
#include "aitimer120_thunk.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off
#include "aistepreal_calc.h"
#include "aisteptime_calc.h"
#include "aiclock120_calc.h"
#include "ailog_calc.h"
#include "../common/ai_countdown.h"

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
constexpr uint32_t kCountdown = 0x2757A8;    // the enemies' attack countdown (common/ai_countdown.h), read only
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
// GH #333 AiClock120 (aitimer120_thunk.h BuildClock): the behaviour-clock add in the AI update 27CC04 (DLC2 2071xx)
constexpr uint32_t kClockSite = 0x27D5E1;  // add [rdi+1AB8h],eax (DLC2: +2082A3, [rdi+1AF8h])
// (the checked bytes around it: aitimer120_thunk::ClockSiteDisp)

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
    uint64_t clock;     // AiClock120 (GH #333): bit 32 = set, low dword = whole 1/60 s units for the behaviour clock
};
thread_local AiSlots t_ai = {0, 0, 0, 0};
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
void AiLogObserve(void* chr, float stock, float real, int n, const aisteptime::Out* st = nullptr);

// ---- AiStepTime (GH #290, aisteptime_calc.h): the approach-rate divide uses the measured time since the character's
// previous AI step instead of 2 x the current frame's time ----
bool g_stepTime = false;                     // [General] AiStepTime (default 1) and the Rate site installed
int64_t g_qpf = 0;
aisteptime::Ent g_stTab[aisteptime::kTab];
aisteptime::ClassSite g_cls;                 // the class code after the divide (thresholds / mode / value-6 fields), decoded
volatile long g_stN[8] = {};                 // steps per aisteptime::Src
volatile LONG64 g_stRaw = 0, g_stEst = 0, g_stDiff = 0;  // measured steps: sums of raw / estimate / |raw - est| in 1/1000 units
void StepTimeCount(const aisteptime::Out& o, float est) {
    InterlockedIncrement(&g_stN[o.src & 7]);
    if (o.src != aisteptime::kMeasured) return;
    const float d = o.raw > est ? o.raw - est : est - o.raw;
    InterlockedExchangeAdd64(&g_stRaw, (LONG64)(o.raw * 1000.0f));
    InterlockedExchangeAdd64(&g_stEst, (LONG64)(est * 1000.0f));
    InterlockedExchangeAdd64(&g_stDiff, (LONG64)(d * 1000.0f));
}

// ---- AiClock120 (GH #333, aitimer120_thunk.h BuildClock) ----
bool g_clockOn = false;             // the Clock thunk is patched in: every AI step writes the clock slot
uint32_t g_clockDisp = 0;           // C+1AB8h (v2.02) / C+1AF8h (DLC2), read from the site
uint32_t g_clockField = 0;          // the same field for AiLog's "clk" (set whenever the site matches, AiClock120 on or off)
aistepreal::Ent g_clockTab[aistepreal::kTab];  // per-character carry (used when AiStepReal is off)
volatile long g_clockSteps = 0;     // half-rate steps whose clock add differs from the game's 1
volatile long g_clockUnits = 0;     // units those steps added (for the log: mean units per corrected step)
// Whole units this step adds to the behaviour clock instead of the game's C+84h (= 1): the real length of a half-rate step
// (2 x [char+8FCh], AiStepReal's RealStep) with the fraction carried per character. n >= 0 = AiStepReal's own carried
// units for this step (same length, one carry). Every other step (full-rate, 30 / 60 caps, no gate) clears the slot: stock.
void SetClock(void* chr, float stock, int n) {
    if (!g_clockOn) return;
    if ((uintptr_t)t_ai.interval != 2) {
        t_ai.clock = 0;
        return;
    }
    (void)stock;
    n = aiclock120::Units(g_clockTab, chr, *(const float*)((const uint8_t*)chr + 0x8FC), GetTickCount(), n);
    t_ai.clock = (1ull << 32) | (uint32_t)n;
    if (n != 1) {
        InterlockedIncrement(&g_clockSteps);
        InterlockedExchangeAdd(&g_clockUnits, n);
    }
}
// Replaces 27EC38 behind the Gated / Every thunks (they set the interval slot, then jump here with rcx = character).
float AiStepReal(void* chr) {
    const float stock = g_origStep(chr);
    const uintptr_t interval = (uintptr_t)t_ai.interval;
    const float perFrame = *(const float*)((const uint8_t*)chr + 0x8FC);
    const float s = aistepreal::RealStep(stock, perFrame, interval);
    const uint32_t ms = GetTickCount();
    const int n = aistepreal::Whole(g_tab, chr, s, ms);
    aisteptime::Out o;
    o.len = s;
    if (g_stepTime) {  // GH #290: every step stamps the character's time; a half-rate step divides by the measured length
        LARGE_INTEGER q;
        QueryPerformanceCounter(&q);
        o = aisteptime::Step(g_stTab, chr, s, stock, interval, q.QuadPart, g_qpf, ms);
        if (interval == 2) StepTimeCount(o, s);
    }
    t_ai.stepInt = (1ull << 32) | (uint32_t)n;
    t_ai.stepReal = RealBits(o.len);
    if (n != (int)stock) InterlockedIncrement(&g_realSteps);
    SetClock(chr, stock, n);
    if (g_aiLog) AiLogObserve(chr, stock, s, n, &o);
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
// role, countdown and "wants to attack": read out of the game's own countdown (3.01.01 moved the role); all 0 = not known, not logged
AiCountdownOff CountdownOffsets() {
    static const AiCountdownOff off = [] {
        AiCountdownOff o{};
        uint8_t code[AI_COUNTDOWN_BYTES];
        const uint32_t rva = Grva(kCountdown);
        bool ok = rva != 0;
        for (uint32_t i = 0; ok && i < sizeof code; ++i) ok = Rd(g_base + rva + i, code[i]);
        if (!ok || !AiCountdownRead(code, &o)) g_log("AILOG: the enemies' attack countdown is not logged: its fields are not proven on this game version");
        return o;
    }();
    return off;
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
    const AiCountdownOff cd = CountdownOffsets();
    const uint32_t offC1   = dlc2 ? 0x3B3u  : 0x3AEu;
    const uint32_t offV1   = dlc2 ? 0x50Eu  : 0x504u;
    const uint32_t offD    = dlc2 ? 0x66Cu  : 0x65Cu;
    short plan = -1;
    if (Rd(C + offPlan, plan)) s.plan = plan;
    Rd(C + 0x1014, s.cls);
    if (cd.role) {  // GH #244: the countdown's holds (ailog_calc.h Snap), raw reads of the fields 2757A8 tests
        uint8_t b25f = 0, b3b5 = 0;
        if (Rd(C + cd.timer, s.atk) && Rd(C + cd.role, s.mode) && Rd(C + 0x130, s.eq) && Rd(C + 0x134, s.roll) && Rd(C + 0x13C, s.range) &&
            Rd(C + 0x14C, s.fire) && Rd(C + 0x25F, b25f) && Rd(C + cd.want, b3b5) &&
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
    if (g_clockField) {  // GH #333: the behaviour clock (frames in the current behaviour)
        int clk = 0;
        if (Rd(C + g_clockField, clk)) s.clk = clk;
    }
    if (g_cls.ok)  // GH #290: the class thresholds + approach mode, at the offsets the class code itself uses
        s.thrOk = Rd(C + g_cls.thrFast, s.thr0) && Rd(C + g_cls.thrClose, s.thr1) && Rd(C + g_cls.thrLeave, s.thr2) &&
                  Rd(C + g_cls.mode, s.am);
    float a[3], b[3];
    if (player && ReadPos(chr, a) && ReadPos(player, b)) s.dist = ailog::Dist(a, b);
    s.ok = true;
    return s;
}
// Called on the AI thread for every AI step with the step values; cheap when the character was sampled < 100 ms ago.
// st = AiStepReal's divide length for this step (GH #290; null = AiStepLog: no AiStepReal).
void AiLogObserve(void* chr, float stock, float real, int n, const aisteptime::Out* st0) {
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
    if (sl && st0 && g_cls.ok) {  // GH #290: the previous step's approach speed, from value 6 the game stored ([C+1018h])
        uintptr_t ai = 0, C = 0;
        int pd6 = 0;
        if (Rd((uintptr_t)chr + 0x3B0, ai) && Rd(ai + 0x50, C) && Rd(C + g_cls.pd6, pd6))
            sl->rate.Add(pd6, n, st0->len, real, g_rateOn, &aistepreal::RealRate, &aistepreal::StockRate);
    }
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
                if (st0 && g_cls.ok) {  // GH #290
                    st.rate = true;
                    st.len = st0->len;
                    st.raw = st0->raw;
                    st.src = st0->src;
                    st.est = real;
                    sl->rate.Fill(st);
                    sl->rate.Reset();
                }
                ailog::Rates r;
                uintptr_t fo = 0;
                int fps = 0;
                if (Rd(g_base + Grva(kFpsGlobal), fo) && Rd(fo + 0x61C, fps)) r.fps = fps;
                if (g_info.tgRates) g_info.tgRates(r);
                const float dd = sl->lastDist >= 0.0f && now.dist >= 0.0f ? now.dist - sl->lastDist : 0.0f;
                char line[900];  // #196781: + the sp tail; GH #290: + the rate segment (tests/ailog_test.cpp worst case)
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
    SetClock(chr, stock, -1);
    AiLogObserve(chr, stock, stock, (int)stock);
    return stock;
}
// AiClock120 without AiStepReal and AiLog: the game's step unchanged, only the clock slot written.
float AiStepClock(void* chr) {
    const float stock = g_origStep(chr);
    SetClock(chr, stock, -1);
    return stock;
}

uintptr_t CallTarget(uintptr_t site) {
    const uint8_t* p = (const uint8_t*)site;
    if (p[0] != 0xE8) return 0;
    int32_t rel;
    memcpy(&rel, p + 1, 4);
    return site + 5 + (intptr_t)rel;
}
// AllocIn / AllocNear (F1), PatchAtomic / PatchSpin (F3): mod/shared/codepatch.h (rewrite M6).
bool Retarget(uintptr_t site, uintptr_t to) {
    const intptr_t d = (intptr_t)to - (intptr_t)(site + 5);
    if (d < INT32_MIN || d > INT32_MAX) return false;
    uint8_t nb[5] = {0xE8, 0, 0, 0, 0};
    const int32_t rel = (int32_t)d;
    memcpy(nb + 1, &rel, 4);
    // #153086: a site that already is `call rel32` keeps its E8 byte, so only the 4 rel32 bytes change. Swap just those in one
    // interlocked write: the every-path call +27EC0F starts on the last byte of a 16-byte line, where neither the 5-byte
    // write nor the 2-byte `jmp $` park fits one compare-exchange (pc2: 'step call write failed', fix never installed).
    if (*(const uint8_t*)site == 0xE8 && codepatch::PatchAtomic((uint8_t*)site + 1, nb + 1, 4)) return true;
    return codepatch::PatchOrFreeze((uint8_t*)site, nb, 5);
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

// GH #290: once a minute while half-rate steps run, how their divide length was chosen (AISTEPREAL key line)
void StepTimeLine() {
    static long last[8] = {};
    static LONG64 lr = 0, le = 0, ld = 0;
    long d[8];
    long all = 0;
    for (int i = 0; i < 8; ++i) {
        const long v = g_stN[i];
        d[i] = v - last[i];
        last[i] = v;
        all += d[i];
    }
    const LONG64 r = g_stRaw, e = g_stEst, df = g_stDiff;
    const double m = d[aisteptime::kMeasured] > 0 ? 1000.0 * d[aisteptime::kMeasured] : 1.0;
    const double raw = (double)(r - lr) / m, est = (double)(e - le) / m, diff = (double)(df - ld) / m;
    lr = r, le = e, ld = df;
    if (!all) return;
    g_log("AISTEPREAL: step time 60 s: %ld half-rate AI steps; %ld divided by the measured time since the character's previous "
          "step (mean %.3f units, old 2-frame estimate %.3f, mean |measured - estimate| %.3f = %.0f%%); kept the estimate: %ld "
          "first step, %ld out of range, %ld time scale, %ld stock cadence, %ld no slot",
          all, d[aisteptime::kMeasured], raw, est, diff, est > 0 ? 100.0 * diff / est : 0.0, d[aisteptime::kFirst],
          d[aisteptime::kRange], d[aisteptime::kScale], d[aisteptime::kSnapped], d[aisteptime::kNoSlot]);
}

DWORD WINAPI WatchReal(void*) {
    long last = 0;
    bool armed = false;
    ULONGLONG lastLine = 0, lastStep = GetTickCount64();
    for (;;) {
        Sleep(1000);
        if (g_stepTime && GetTickCount64() - lastStep >= 60000) {
            lastStep = GetTickCount64();
            StepTimeLine();
        }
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

// The v2.02 AI step, gate, half-rate test, GetFps and the six timer call sites, byte for byte, and the two globals the gate /
// GetFps read are the ones the thunks read.
bool CodeMatches(uintptr_t b) {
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
    return ok;
}

// The two per-thread slots (t_ai in this module's static TLS, #174992); slots.ok = false (logged) = not found.
aitimer120_thunk::Slots TakeSlots() {
    AiSlots* const mine = &t_ai;  // this thread's copy: its offset in the block is the same in every thread
    const uintptr_t* const tlsArr = (const uintptr_t*)__readgsqword(0x58);
    const aitimer120_thunk::Slots slots =
        aitimer120_thunk::ThreadSlots(_tls_index, tlsArr ? tlsArr[_tls_index] : 0, &mine->interval, &mine->stepInt, &mine->stepReal,
                                        &mine->clock);
    if (!slots.ok) g_log("AITIMER120: not installed (module thread-local block not found)");
    return slots;
}

// g_page within rel32 reach of the image; false (logged) = none.
bool MakePage(uintptr_t b) {
    const auto* dos = (const IMAGE_DOS_HEADER*)b;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(b + dos->e_lfanew);
    g_page = codepatch::AllocNear(b, b + nt->OptionalHeader.SizeOfImage, 4096);
    if (!g_page) {
        g_log("AITIMER120: not installed (no executable page within 2 GB of the image)");
        return false;
    }
    return true;
}

// AiStepReal ([General] AiStepReal, default 0, human #177828): needs the three truncation sites byte-verified. Returns the ini value, or 0 (logged)
// when a site differs.
int RealSitesMatch(uintptr_t b, int realIni) {
    int real = realIni;
    const uint8_t* const kIntBytes[3] = {kIntA, kIntB, kIntC};
    const size_t kIntLen[3] = {sizeof kIntA, sizeof kIntB, sizeof kIntC};
    for (int i = 0; real && i < 3; ++i)
        if (memcmp((const void*)(b + Grva(kIntSite[i])), kIntBytes[i], kIntLen[i]) != 0) {
            g_log("AISTEPREAL: not installed (AI step truncation site +%X bytes differ)", kIntSite[i]);
            PSkip_Off("FramePacing", "AISTEPREAL", "AiStepReal");  // #163749
            real = 0;
        }
    return real;
}

// step-exit clear first, then the interval setters (harmless alone: nothing reads the slot yet). The exit site is not a call:
// write the 5-byte call over `mov rbx,[rsp+40h]` (jump targets keep their start). False (logged) = not installed.
bool PatchStepSites(uintptr_t b, const aitimer120_thunk::Layout& L) {
    if (!Retarget(b + Grva(kStepExit), (uintptr_t)(g_page + L.exit))) {
        g_log("AITIMER120: not installed (step exit write failed)");
        return false;
    }
    if (!Retarget(b + Grva(kGatedCall), (uintptr_t)(g_page + L.gated)) ||
        !Retarget(b + Grva(kEveryCall), (uintptr_t)(g_page + L.every))) {
        g_log("AITIMER120: not installed (step call write failed)");
        return false;
    }
    return true;
}

// the six timer reads; a failed one stays stock (logged). Returns how many now call Fps.
int PatchTimerSites(uintptr_t b, const aitimer120_thunk::Layout& L) {
    int timers = 0;
    for (int i = 0; i < 6; ++i) {
        if (Retarget(b + Grva(kTimerCall[i]), (uintptr_t)(g_page + L.fps)))
            ++timers;
        else
            g_log("AITIMER120: timer site +%X (%s) write failed - that timer stays stock", kTimerCall[i], kTimerName[i]);
    }
    return timers;
}

// AiStepReal: route the step through AiStepReal first (it writes the step-int slot), then the truncation sites read it.
// A step already in flight on another thread has an empty slot and keeps the game's truncation for that one step.
// The Gated / Every thunks reach AiStepReal through the Real thunk, which keeps r9 (live in the game's AI step across
// the getter call) intact around the C++ call; Real's unwind data must be registered first.
// AiLog (GH #256, wantLog): without AiStepReal the step getter goes through AiStepLog (stock value, observed).
bool g_stepWrapped = false;  // the step getter goes through the Real thunk (AiStepReal / AiStepLog / AiStepClock)
void RouteStep(uintptr_t b, uintptr_t fn) {
    g_origStep = (StepFn)(b + Grva(kStepFactor));
    memcpy(g_page + aitimer120_thunk::kPReal, &fn, 8);
    FlushInstructionCache(GetCurrentProcess(), g_page, aitimer120_thunk::kEnd);
    InterlockedExchange64((volatile LONG64*)(g_page + aitimer120_thunk::kPStep), (LONG64)(uintptr_t)(g_page + aitimer120_thunk::kReal));
    g_stepWrapped = true;
}
void InstallReal(uintptr_t b, const aitimer120_thunk::Layout& L, int real, int realIni, bool wantLog, bool wantClock,
                 const wchar_t* iniPath) {
    bool realFnOk = false;
    if ((real || wantLog || wantClock) && L.intA && L.real) {
        g_realFn = {(DWORD)L.real, (DWORD)L.realEnd, (DWORD)L.realUnwind};
        realFnOk = RtlAddFunctionTable(&g_realFn, 1, (DWORD64)g_page) != FALSE;
        if (!realFnOk && real) {
            g_log("AISTEPREAL: not installed (step thunk unwind registration failed)");
            real = 0;
        }
    }
    g_aiLog = wantLog && realFnOk;
    if (real && L.intA) {
        RouteStep(b, (uintptr_t)&AiStepReal);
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
                ok2 = d >= INT32_MIN && d <= INT32_MAX &&
                      codepatch::PatchOrFreeze((uint8_t*)site, nb, 6);
            }
            if (ok2)
                ++sites;
            else
                g_log("AISTEPREAL: site +%X write failed - that truncation stays stock", kIntSite[i]);
        }
        // GH #219: the approach-rate divide uses the step's real length (needs IntB: its n is the jle test there)
        const uintptr_t rateAt = Grva(kRateCheck) ? b + Grva(kRateCheck) : 0;
        // #196781: [General] AiApproachReal (default 1) = A/B switch for this site only (aistepreal::RateGate)
        const int approachIni = (int)GetPrivateProfileIntW(L"General", L"AiApproachReal", 1, iniPath);
        const int gate = aistepreal::RateGate(approachIni, sites,
                                              L.rate && rateAt && memcmp((const void*)rateAt, kRateBytes, sizeof kRateBytes) == 0);
        bool rateOk = gate == 0;
        if (rateOk) {
            const intptr_t d = (intptr_t)(g_page + L.rate) - (intptr_t)(rateAt + 5 + 5);
            uint8_t nb[8] = {0xE8, 0, 0, 0, 0, 0x0F, 0x1F, 0x00};  // call Rate ; nop dword [rax]
            const int32_t rel = (int32_t)d;
            memcpy(nb + 1, &rel, 4);
            uint8_t* site = (uint8_t*)(rateAt + 5);
            rateOk = d >= INT32_MIN && d <= INT32_MAX && codepatch::PatchOrFreeze(site, nb, 8);
        }
        g_rateOn = rateOk;
        // GH #290: the class code after the divide (thresholds / approach mode / value-6 fields for AiLog), by its own bytes
        if (rateAt) g_cls = aisteptime::ParseClass((const uint8_t*)rateAt - aisteptime::kClassBack);
        // GH #290: [General] AiStepTime (default 1; 0 = the 2 x current-frame estimate of 2.0.18 and before, for A/B)
        const int stIni = (int)GetPrivateProfileIntW(L"General", L"AiStepTime", 1, iniPath);
        LARGE_INTEGER qf{};
        QueryPerformanceFrequency(&qf);
        g_qpf = qf.QuadPart;
        g_stepTime = rateOk && stIni != 0 && g_qpf > 0;
        if (rateOk) {
            g_log("AISTEPREAL: approach rate +%X installed - [General] AiApproachReal = 1: divides by the step's real length (GH #219)",
                  kRateCheck + 5);
            if (g_stepTime)
                g_log("AISTEPREAL: step time on - [General] AiStepTime = %d: a half-rate step's length = the QPC time since that "
                      "character's previous AI step x its time scale (GH #290), not 2 x the current frame; first step / pause / "
                      "hitch over 3x / steady 60-120 cadence keep the old estimate; one 'step time 60 s' line a minute", stIni);
            else
                g_log("AISTEPREAL: step time off - [General] AiStepTime = 0: a half-rate step's length = 2 x the current frame's "
                      "time (2.0.18 and before)");
            if (g_cls.ok)
                g_log("AISTEPREAL: class site +%X found by pattern: value 6 C+%X, thresholds closing-fast C+%X / closing C+%X / "
                      "leaving C+%X, approach mode C+%X, class C+%X (AILOG 'rate' fields)",
                      (unsigned)(rateAt - b - aisteptime::kClassBack), g_cls.pd6, g_cls.thrFast, g_cls.thrClose, g_cls.thrLeave,
                      g_cls.mode, g_cls.cls);
            else
                g_log("AISTEPREAL: class site after +%X not recognised - AILOG lines carry no 'rate' fields", kRateCheck + 5);
        } else if (gate == 1) {
            g_log("AISTEPREAL: approach rate +%X skipped - [General] AiApproachReal = 0: its divide stays stock (A/B, GH #248); "
                  "the 3 timer sites are unchanged", kRateCheck + 5);
        } else if (gate == 2) {
            g_log("AISTEPREAL: approach-rate site +%X not patched (it needs all 3 truncation sites, %d/3 in) - its divide "
                  "stays stock", kRateCheck + 5, sites);
            PSkip_Off("FramePacing", "AISTEPREAL rate", "AiStepReal");
        } else {
            g_log("AISTEPREAL: approach-rate site +%X not patched (bytes differ or write failed) - its divide stays stock",
                  kRateCheck + 5);
            PSkip_Off("FramePacing", "AISTEPREAL rate", "AiStepReal");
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
        if (g_aiLog)  // log only: the step getter goes through AiStepLog (stock value, observed; it writes the clock slot too)
            RouteStep(b, (uintptr_t)&AiStepLog);
        else if (wantClock && realFnOk)  // AiClock120 alone: stock value, clock slot written
            RouteStep(b, (uintptr_t)&AiStepClock);
    }
    if (g_aiLog) {
        if (HANDLE h = CreateThread(nullptr, 0, LogWriter, nullptr, 0, nullptr)) CloseHandle(h);
        else InterlockedExchange(&g_logCapped, 1);  // no writer thread: the observer stays a no-op
    }
}

// GH #333 AiClock120: the behaviour-clock site bytes (kClockBytes with the displacements masked). Returns the clock field
// displacement read from the site (C+1AB8h on v2.02, C+1AF8h on DLC2), 0 = not this code.
uint32_t ClockSiteDisp(uintptr_t b) {
    if (!Grva(kClockSite)) return 0;
    return aitimer120_thunk::ClockSiteDisp((const uint8_t*)(b + Grva(kClockSite)));
}

// once a minute while it corrects steps: how many half-rate steps added other than 1 and their mean
DWORD WINAPI WatchClock(void*) {
    long lastN = 0, lastU = 0;
    bool armed = false;
    for (;;) {
        Sleep(60000);
        const long n = g_clockSteps, u = g_clockUnits;
        if (n == lastN) continue;
        if (!armed) {
            armed = true;
            g_log("AICLOCK120: armed - 120 fps mode below 120 fps: the behaviour clock of half-rate AI steps counts real time");
        }
        g_log("AICLOCK120: 60 s: %ld half-rate AI steps added other than 1 to the behaviour clock (mean %.2f units)", n - lastN,
              (double)(u - lastU) / (double)(n - lastN));
        lastN = n;
        lastU = u;
    }
}

// Clock thunk into the page above kEnd, then `call Clock ; nop` over the 6-byte add. Needs the step getter wrapped (the
// wrapper writes the clock slot every AI step). False (logged) = stock.
bool InstallClock(uintptr_t b, const aitimer120_thunk::Slots& slots, uint32_t disp) {
    if (!g_stepWrapped) {
        g_log("AICLOCK120: not installed (AI step getter not wrapped)");
        return false;
    }
    if (!aitimer120_thunk::BuildClock(g_page, slots, disp)) {
        g_log("AICLOCK120: not installed (thunk build failed)");
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), g_page + aitimer120_thunk::kClock,
                          aitimer120_thunk::kClockEnd - aitimer120_thunk::kClock);
    g_clockDisp = disp;
    g_clockOn = true;  // the wrapper writes the slot from now on (nothing reads it until the site is patched)
    const uintptr_t site = b + Grva(kClockSite);
    const intptr_t d = (intptr_t)(g_page + aitimer120_thunk::kClock) - (intptr_t)(site + 5);
    uint8_t nb[6] = {0xE8, 0, 0, 0, 0, 0x90};  // call Clock ; nop (over add [rdi+disp32],eax)
    const int32_t rel = (int32_t)d;
    memcpy(nb + 1, &rel, 4);
    const bool ok = d >= INT32_MIN && d <= INT32_MAX &&
                    codepatch::PatchOrFreeze((uint8_t*)site, nb, 6);
    if (!ok) {
        g_clockOn = false;
        g_log("AICLOCK120: not installed (site +%X write failed)", kClockSite);
        return false;
    }
    if (HANDLE h = CreateThread(nullptr, 0, WatchClock, nullptr, 0, nullptr)) CloseHandle(h);
    return true;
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
    // #330: other game builds too - every address below comes from Grva (pattern) and every byte is checked before writing
    if (!info.knownBuild) g_log("AITIMER120: other game build - AI step code found by pattern, checked byte by byte");
    const uintptr_t b = info.base;
    if (!CodeMatches(b)) {
        g_log("AITIMER120: not installed (AI step / timer code bytes differ - %s)", gamerva::MissWhy("another patch or build"));
        PSkip_Off("FramePacing", "AITIMER120", "AiTimer120");  // #163749
        return;
    }
    const aitimer120_thunk::Slots slots = TakeSlots();
    if (!slots.ok || !MakePage(b)) return;
    const int realIni = (int)GetPrivateProfileIntW(L"General", L"AiStepReal", 0, info.iniPath);
    const int real = RealSitesMatch(b, realIni);
    // AiLog ([Report] AiLog, default 1, GH #256): read-only AI decision log; without AiStepReal it observes the stock step
    const bool wantLog = GetPrivateProfileIntW(L"Report", L"AiLog", 1, info.iniPath) != 0;
    // GH #333 AiClock120 ([General] AiClock120, default 0, opt-in): the behaviour clock counts real time at the 120 fps cap
    const int clockIni = (int)GetPrivateProfileIntW(L"General", L"AiClock120", 0, info.iniPath);
    g_clockField = ClockSiteDisp(b);
    const uint32_t clockDisp = clockIni ? g_clockField : 0;
    if (clockIni && !clockDisp) {
        g_log("AICLOCK120: not installed (behaviour clock site +%X bytes differ - %s)", kClockSite, gamerva::MissWhy("another patch or build"));
        PSkip_Off("FramePacing", "AICLOCK120", "AiClock120");
    }
    const bool wantClock = clockDisp != 0;
    g_base = b;
    const auto L = aitimer120_thunk::Build(g_page, b + Grva(kModeGlobal), b + Grva(kFpsGlobal), b + Grva(kGetFps),
                                           b + Grva(kStepFactor), slots, real != 0 || wantLog || wantClock);
    if (!L.ok) {
        g_log("AITIMER120: not installed (thunk build failed)");
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), g_page, aitimer120_thunk::kEnd);
    if (!PatchStepSites(b, L)) return;
    const int timers = PatchTimerSites(b, L);
    g_installed = timers > 0;
    if (HANDLE h = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr)) CloseHandle(h);
    InstallReal(b, L, real, realIni, wantLog, wantClock, info.iniPath);
    if (!clockIni)
        g_log("AICLOCK120: off ([General] AiClock120 = 0) - the AI behaviour clock counts AI steps (fps / 2 per second at "
              "the 120 fps cap)");
    else if (wantClock && InstallClock(b, slots, clockDisp))
        g_log("AICLOCK120: installed - [General] AiClock120 = %d, behaviour clock C+%X (+%X): a half-rate AI step at the 120 fps "
              "cap adds the real 1/60 s units it covered (2 x [char+8FCh], fraction carried per character) instead of 1, so "
              "move / strafe / wait behaviours end on time below 120 fps (GH #333); 30/60 caps and full-rate steps unchanged",
              clockIni, clockDisp, kClockSite);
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
