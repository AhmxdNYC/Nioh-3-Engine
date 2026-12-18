// devresetguard.cpp - DeviceResetGuard ([General] DeviceResetGuard = 1 by default; GitHub #215 / #216). See devresetguard.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include "../shared/gamerva.h"

#include <cstdint>
#include <cstring>

#include "devresetguard.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

extern "C" {
void drgRs();
void drgPre();
void drgRfbSwap();
void drgRfbDev();
void drgPostA();
void drgPostB();
void drgFlush();
extern uint64_t drg_skipPre;
extern uint64_t drg_skipPost;
extern uint64_t drg_skipFlush;
extern uint64_t drg_skipRfb;
extern uint32_t drg_down;
}

namespace devresetguard {
namespace {

void (*g_log)(const char*, ...) = nullptr;
bool g_on = false;
volatile LONG g_gaveUp = 0;
uint32_t (*g_now)() = nullptr;
FrameFn g_frame = nullptr;     // 3D1F20, the original target of the frame call
volatile LONG64 g_fails = 0;
volatile LONG64 g_recovered = 0;
volatile LONG64 g_skipFrame = 0;
uint32_t g_streak = 0;         // failed resets in a row (main thread only: the watcher runs there)
uint32_t g_streakStartMs = 0;
uint64_t g_streakSkips = 0;    // g_skipFrame when the streak started
uint8_t* g_watcher = nullptr;  // DisplaySettingsWatcher's object (the App), seen by the reset thunk (GH #224)
void* g_watcherRenderer = nullptr;  // DisplaySettingsWatcher's arg2 (r15 = renderer, [renderer+70h] = dev; GH #257)
WatcherFn g_watcherFn = nullptr;  // 1350210, ticked by held frames so the retry still runs (GH #224)
volatile LONG64 g_heldTicks = 0;

struct Site {
    uint8_t len;
    uint8_t orig[7];
    uint8_t* at = nullptr;
};
constexpr int kSites = 8;
Site g_sites[kSites] = {
    {7, {0xC6, 0x83, 0x38, 0x01, 0x00, 0x00, 0x00}},  // 13E8BE0 mov byte [rbx+138h],0 (DLC2: rdi->rbx)
    {5, {0xE8}},                                      // 1A749CB call 3D1F20 (rel32 read at install)
    {6, {0xFF, 0x90, 0x00, 0x01, 0x00, 0x00}},        // 1A746EE call qword [rax+100h]
    {7, {0x48, 0x8B, 0x89, 0x78, 0x42, 0x00, 0x00}},  // 4A532E mov rcx,[rcx+4278h] (RenderFrameBegin, GH #224)
    {7, {0x48, 0x8B, 0x6B, 0x70, 0x48, 0x85, 0xED}},  // 4A5461 mov rbp,[rbx+70h]; test rbp,rbp (RenderFrameBegin, GH #224)
    {7, {0x41, 0xFF, 0x90, 0x88, 0x00, 0x00, 0x00}},  // 1A74A0B call qword [r8+88h] (post-frame queue flush, GH #227)
    {6, {0xFF, 0x90, 0x88, 0x00, 0x00, 0x00}},        // 1A74A24 call qword [rax+88h] (post-frame queue flush, GH #227)
    {7, {0x48, 0x8D, 0x91, 0x88, 0x05, 0x00, 0x00}},  // 2F00A82 lea rdx,[rcx+588h] (teardown ring flush, GH #256)
};

uint32_t NowMs() { return g_now ? g_now() : GetTickCount(); }

bool Readable(const void* p, size_t n) {
    const uint8_t* b = static_cast<const uint8_t*>(p);
    __try {
        volatile uint8_t x = 0;
        for (size_t i = 0; i < n; ++i) x = b[i];
        (void)x;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Match(const uint8_t* p, const uint8_t* want, size_t n) { return Readable(p, n) && memcmp(p, want, n) == 0; }

// The code around each site, beyond the bytes we replace: proves the registers / stack slots the thunks rely on.
// 1350C99 `mov [rsp+39h],al; mov byte [rdi+139h],0; call 226D140; mov rdx,[rip+..]` then the 7-byte site.
// The call's rel32 is not checked (the [Debug] ResetLog cave may have retargeted it); its opcode is.
bool RsContext(const uint8_t* site) {
    static const uint8_t kPre[] = {0x88, 0x44, 0x24, 0x39, 0xC6, 0x83, 0x3A, 0x01, 0x00, 0x00, 0x00};
    static const uint8_t kMid[] = {0x48, 0x8B, 0x15};
    static const uint8_t kPost[] = {0x48, 0x85, 0xD2};  // 13E8BE7 test rdx,rdx
    const uint8_t* pre = site - 0x17;
    return Match(pre, kPre, sizeof kPre) && pre[0x0B] == 0xE8 && Match(pre + 0x10, kMid, sizeof kMid) &&
           Match(site + 7, kPost, sizeof kPost);
}

// 13E89BB `mov dword [rbx+140h],5; mov byte [rbx+138h],1`: the watcher's own arm (field offsets the retry writes).
bool ArmMatches(const uint8_t* arm) {
    static const uint8_t kArm[] = {0xC7, 0x83, 0x40, 0x01, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00,
                                   0xC6, 0x83, 0x38, 0x01, 0x00, 0x00, 0x01};
    return Match(arm, kArm, sizeof kArm);
}

// 1A749BF `xor r9d,r9d; movzx r8d,sil; xor edx,edx; mov rcx,r13` + `call 3D1F20` + 1A749D0 `test al,al; mov rcx,r15;
// mov rax,[r15]; sete sil`: the loop reads the frame result exactly as stock. 3D1F20 starts with its own prologue.
const uint8_t* FrameTarget(const uint8_t* site) {
    static const uint8_t kPre[] = {0x45, 0x33, 0xC9, 0x44, 0x0F, 0xB6, 0xC6, 0x33, 0xD2, 0x49, 0x8B, 0xCD};
    static const uint8_t kPost[] = {0x84, 0xC0, 0x49, 0x8B, 0xCF, 0x49, 0x8B, 0x07, 0x40, 0x0F, 0x94, 0xC6};
    static const uint8_t kHead[] = {0x48, 0x89, 0x5C, 0x24, 0x20, 0x44, 0x88, 0x44, 0x24, 0x18, 0x48, 0x89, 0x54, 0x24,
                                    0x10, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57};
    if (!Match(site - sizeof kPre, kPre, sizeof kPre) || site[0] != 0xE8 || !Match(site + 5, kPost, sizeof kPost))
        return nullptr;
    int32_t rel = 0;
    memcpy(&rel, site + 1, 4);
    const uint8_t* fn = site + 5 + rel;
    return Match(fn, kHead, sizeof kHead) ? fn : nullptr;
}

// 1A746E4 `mov rcx,[r13+F8h]; mov rax,[rcx]` before the pre-frame call, 1A746F4 `xor edx,edx` after it (result dead).
bool PreContext(const uint8_t* site) {
    static const uint8_t kPre[] = {0x49, 0x8B, 0x8D, 0xF8, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x01};
    static const uint8_t kPost[] = {0x33, 0xD2};
    return Match(site - sizeof kPre, kPre, sizeof kPre) && Match(site + 6, kPost, sizeof kPost);
}

// 4A5322 `mov rcx,[rip+g]; test rcx,rcx; je +2Bh` (to 4A5359) before the site, 4A5335 `mov rax,[rcx]; call [rax+108h]`
// after it: the thunk's skip lands where the game goes when the global device is null (site + 2Bh).
// The 6-byte `call [rax+108h]` at 4A5338 may already be WL's `call caveWL; nop` (WL is on by default and is applied
// before this guard; GH #224 live check #190421 found the guard refused on every default install). caveWL makes the
// same call through rax with rcx = the swapchain, so the thunk's contract (4A5335 reads [rcx]) is unchanged.
bool RfbSwapContext(const uint8_t* site) {
    static const uint8_t kPre[] = {0x48, 0x85, 0xC9, 0x74, 0x2B};
    static const uint8_t kUse[] = {0x48, 0x8B, 0x01};  // 4A5335 mov rax,[rcx]
    static const uint8_t kCall[] = {0xFF, 0x90, 0x08, 0x01, 0x00, 0x00};  // 4A5338 call [rax+108h] (stock)
    static const uint8_t kLoad[] = {0x48, 0x8B, 0x0D};
    if (!Match(site - sizeof kPre, kPre, sizeof kPre) || !Match(site - 12, kLoad, sizeof kLoad) ||
        !Match(site + 7, kUse, sizeof kUse))
        return false;
    const uint8_t* call = site + 7 + sizeof kUse;
    if (Match(call, kCall, sizeof kCall)) return true;
    return Readable(call, 6) && call[0] == 0xE8 && call[5] == 0x90;  // WL's form (Kind::Call, callAt 0, 1-byte pad)
}

// 4A5468 `je 4A56C4` right after the site: RenderFrameBegin's own "no device" exit (al = r15b, still 0 here).
// 4A56C4 `mov sil,r15b; mov al,sil` proves the exit returns r15b.
bool RfbDevContext(const uint8_t* site) {
    static const uint8_t kJe[] = {0x0F, 0x84};
    static const uint8_t kExit[] = {0x41, 0x8A, 0xF7, 0x40, 0x8A, 0xC6};
    if (!Match(site + 7, kJe, sizeof kJe) || !Readable(site + 9, 4)) return false;
    int32_t rel = 0;
    memcpy(&rel, site + 9, 4);
    return Match(site + 13 + rel, kExit, sizeof kExit);
}

// GH #227 post-frame flush sites, with the loop code that proves r13 = engine, rcx = r15, edx = 0 and a dead result:
// 1A749EC `cmp byte [r13+3B8h],0` (the flag that gates the flush), 1A749FF `mov r8,[r15]; mov rcx,r15; test al,al;
// je +0Bh; xor edx,edx` + site A + 1A74A12 `jmp +1Fh` (to 1A74A33 `mov byte [r13+3B8h],0`);
// 1A74A1C `mov rax,[r15]; xor edx,edx; mov rcx,r15` + site B + 1A74A2A `mov rax,[r15]; mov rcx,r15`.
bool PostContext(const uint8_t* a, const uint8_t* b) {
    static const uint8_t kFlag[] = {0x41, 0x80, 0xBD, 0xB8, 0x03, 0x00, 0x00, 0x00};
    static const uint8_t kPreA[] = {0x4D, 0x8B, 0x07, 0x49, 0x8B, 0xCF, 0x84, 0xC0, 0x74, 0x0B, 0x33, 0xD2};
    static const uint8_t kAfterA[] = {0xEB, 0x1F};
    static const uint8_t kPreB[] = {0x49, 0x8B, 0x07, 0x33, 0xD2, 0x49, 0x8B, 0xCF};
    static const uint8_t kAfterB[] = {0x49, 0x8B, 0x07, 0x49, 0x8B, 0xCF};
    static const uint8_t kClear[] = {0x41, 0xC6, 0x85, 0xB8, 0x03, 0x00, 0x00, 0x00};
    return b - a == 0x19 && Match(a - 0x1F, kFlag, sizeof kFlag) && Match(a - sizeof kPreA, kPreA, sizeof kPreA) &&
           Match(a + 7, kAfterA, sizeof kAfterA) && Match(b - sizeof kPreB, kPreB, sizeof kPreB) &&
           Match(b + 6, kAfterB, sizeof kAfterB) && Match(a + 0x28, kClear, sizeof kClear);
}

// GH #256 teardown ring-flush site 2F00A82: 2F00A74 `cmp qword [rcx+580h],0; jne rel32` before the site,
// 2F00A89 `add rcx,5A0h; jmp 2F14328` right after it. Confirms 2F00A74 has no stack frame (tail-jumped from 2EEDDEC).
bool FlushContext(const uint8_t* site) {
    static const uint8_t kPre[] = {0x48, 0x83, 0xB9, 0x80, 0x05, 0x00, 0x00, 0x00, 0x0F, 0x85};
    static const uint8_t kPost[] = {0x48, 0x81, 0xC1, 0xA0, 0x05, 0x00, 0x00, 0xE9};
    return Match(site - 0x0E, kPre, sizeof kPre) && Match(site + 7, kPost, sizeof kPost);
}

// 1350210 DisplaySettingsWatcher prologue (the reset thunk's caller; held frames tick it, GH #224).
bool WatcherHead(const uint8_t* fn) {
    static const uint8_t kHead[] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55,
                                    0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xAC, 0x24, 0x60, 0xFF, 0xFF, 0xFF};
    return Match(fn, kHead, sizeof kHead);
}

// An executable page within rel32 reach of the sites: one `jmp [rip+0]; dq thunk` stub per site.
uint8_t* StubsNear(uintptr_t s) {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const uintptr_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000;
    const uintptr_t span = 0x7F000000;  // leaves room for the sites' spread (1350CB0 - 4A532E < 16 MB)
    const uintptr_t lo = s > span ? s - span : gran;
    const uintptr_t hi = s + span;
    for (uintptr_t step = gran; step < span; step += gran) {
        for (int dir = 0; dir < 2; ++dir) {
            const uintptr_t a = dir ? (s + step) & ~(gran - 1) : (s - step) & ~(gran - 1);
            if (a < lo || a > hi) continue;
            void* p = VirtualAlloc(reinterpret_cast<void*>(a), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (p) return static_cast<uint8_t*>(p);
        }
    }
    return nullptr;
}

bool Rel32(const uint8_t* from, const uint8_t* to, int32_t* rel) {
    const intptr_t d = reinterpret_cast<intptr_t>(to) - reinterpret_cast<intptr_t>(from);
    if (d < INT32_MIN || d > INT32_MAX) return false;
    *rel = static_cast<int32_t>(d);
    return true;
}

struct Write {
    uint8_t* at;
    const uint8_t* bytes;
    unsigned len;
};

// Same scheme as dllmain.cpp ApplyBatch / drawprep.cpp FrozenWrite: all other threads suspended, none stopped strictly
// inside a site (a thread at a site's first byte is at an instruction boundary in both encodings), then all sites are
// written at once. The frame sites span several instructions, so a plain write could tear one the main thread is
// running. No heap / CRT / logging while threads are suspended.
bool FrozenWrite(const Write* w, int n) {
    constexpr int kMaxWrites = kSites;
    if (n < 0 || n > kMaxWrites) return false;
    DWORD oldProt[kMaxWrites] = {};
    for (int i = 0; i < n; ++i)
        if (!VirtualProtect(w[i].at, w[i].len, PAGE_EXECUTE_READWRITE, &oldProt[i])) {
            for (int j = 0; j < i; ++j) {
                DWORD t;
                VirtualProtect(w[j].at, w[j].len, oldProt[j], &t);
            }
            return false;
        }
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
            if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tids[i]))
                hs[nh++] = h;
        // ---- frozen section ----
        for (int i = 0; i < nh; ++i) sus[i] = SuspendThread(hs[i]) != (DWORD)-1;
        bool clash = false;
        for (int i = 0; i < nh && !clash; ++i) {
            if (!sus[i]) continue;
            CONTEXT ctx{};
            ctx.ContextFlags = CONTEXT_CONTROL;
            if (!GetThreadContext(hs[i], &ctx)) continue;
            for (int k = 0; k < n; ++k)
                if (ctx.Rip > (uintptr_t)w[k].at && ctx.Rip < (uintptr_t)w[k].at + w[k].len) {
                    clash = true;
                    break;
                }
        }
        if (!clash) {
            for (int k = 0; k < n; ++k) memcpy(w[k].at, w[k].bytes, w[k].len);
            FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
            written = true;
        }
        for (int i = 0; i < nh; ++i)
            if (sus[i]) ResumeThread(hs[i]);
        // ---- end frozen section ----
        for (int i = 0; i < nh; ++i) CloseHandle(hs[i]);
        if (!written) Sleep(1 + attempt % 4);
    }
    for (int i = 0; i < n; ++i) {
        DWORD t;
        VirtualProtect(w[i].at, w[i].len, oldProt[i], &t);
    }
    if (!written) return false;
    for (int i = 0; i < n; ++i)
        if (memcmp(w[i].at, w[i].bytes, w[i].len) != 0) return false;
    return true;
}

// Checks every site, then writes the stubs and the calls. Nothing is written unless all three sites match.
const char* Install(uintptr_t base, FrameFn testFrame, WatcherFn testWatcher) {
    if (!Grva(kRsClear) || !Grva(kFrameCall) || !Grva(kPreCall) || !Grva(kRsArm) || !Grva(kRfbSwap) || !Grva(kRfbDev) ||
        !Grva(kWatcher) || !Grva(kPostA) || !Grva(kPostB) || !Grva(kFlush))
        return "site not found";
    g_sites[0].at = reinterpret_cast<uint8_t*>(base + Grva(kRsClear));
    g_sites[1].at = reinterpret_cast<uint8_t*>(base + Grva(kFrameCall));
    g_sites[2].at = reinterpret_cast<uint8_t*>(base + Grva(kPreCall));
    g_sites[3].at = reinterpret_cast<uint8_t*>(base + Grva(kRfbSwap));
    g_sites[4].at = reinterpret_cast<uint8_t*>(base + Grva(kRfbDev));
    g_sites[5].at = reinterpret_cast<uint8_t*>(base + Grva(kPostA));
    g_sites[6].at = reinterpret_cast<uint8_t*>(base + Grva(kPostB));
    g_sites[7].at = reinterpret_cast<uint8_t*>(base + Grva(kFlush));
    if (!Match(g_sites[0].at, g_sites[0].orig, 7) || !Match(g_sites[2].at, g_sites[2].orig, 6) ||
        !Match(g_sites[3].at, g_sites[3].orig, 7) || !Match(g_sites[4].at, g_sites[4].orig, 7) ||
        !Match(g_sites[5].at, g_sites[5].orig, 7) || !Match(g_sites[6].at, g_sites[6].orig, 6) ||
        !Match(g_sites[7].at, g_sites[7].orig, 7))
        return "site bytes differ";
    if (!FlushContext(g_sites[7].at)) return "teardown flush bytes differ";
    if (!PostContext(g_sites[5].at, g_sites[6].at)) return "post-frame flush bytes differ";
    if (!RfbSwapContext(g_sites[3].at)) return "frame-begin swapchain bytes differ";
    if (!RfbDevContext(g_sites[4].at)) return "frame-begin device bytes differ";
    const uint8_t* watcherFn = reinterpret_cast<const uint8_t*>(base + Grva(kWatcher));
    if (!WatcherHead(watcherFn)) return "watcher bytes differ";
    if (!ArmMatches(reinterpret_cast<const uint8_t*>(base + Grva(kRsArm)))) return "watcher arm bytes differ";
    if (!RsContext(g_sites[0].at)) return "reset call bytes differ";
    const uint8_t* frame = FrameTarget(g_sites[1].at);
    if (!frame) return "frame call bytes differ";
    if (!PreContext(g_sites[2].at)) return "pre-frame call bytes differ";
    memcpy(g_sites[1].orig, g_sites[1].at, 5);
    g_frame = testFrame ? testFrame : reinterpret_cast<FrameFn>(const_cast<uint8_t*>(frame));
    g_watcherFn = testWatcher ? testWatcher : reinterpret_cast<WatcherFn>(const_cast<uint8_t*>(watcherFn));
    uint8_t* page = StubsNear(reinterpret_cast<uintptr_t>(g_sites[1].at));
    if (!page) return "no stub page near the game code";
    void* const thunks[kSites] = {reinterpret_cast<void*>(&drgRs), reinterpret_cast<void*>(&DrgFrame),
                                  reinterpret_cast<void*>(&drgPre), reinterpret_cast<void*>(&drgRfbSwap),
                                  reinterpret_cast<void*>(&drgRfbDev), reinterpret_cast<void*>(&drgPostA),
                                  reinterpret_cast<void*>(&drgPostB), reinterpret_cast<void*>(&drgFlush)};
    uint8_t calls[kSites][7];
    for (int i = 0; i < kSites; ++i) {
        uint8_t* stub = page + 16 * i;
        static const uint8_t kJmp[] = {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};
        memcpy(stub, kJmp, sizeof kJmp);
        const uint64_t fn = reinterpret_cast<uint64_t>(thunks[i]);
        memcpy(stub + sizeof kJmp, &fn, 8);
        int32_t rel = 0;
        if (!Rel32(g_sites[i].at + 5, stub, &rel)) {
            VirtualFree(page, 0, MEM_RELEASE);
            return "stub page out of reach";
        }
        calls[i][0] = 0xE8;
        memcpy(&calls[i][1], &rel, 4);
        for (int k = 5; k < g_sites[i].len; ++k) calls[i][k] = 0x90;  // the pre-frame / frame-begin returns land here
    }
    DWORD old = 0;
    if (!VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old)) {
        VirtualFree(page, 0, MEM_RELEASE);
        return "stub page not executable";
    }
    FlushInstructionCache(GetCurrentProcess(), page, 0x1000);
    // All in one frozen write: a retry is never armed without the torn-down frame handling.
    Write w[kSites];
    for (int i = 0; i < kSites; ++i) w[i] = {g_sites[i].at, calls[i], g_sites[i].len};
    if (!FrozenWrite(w, kSites)) return "site not writable (a thread stayed inside it)";
    return nullptr;
}

// Puts the frame sites back (called on the game thread from the watcher). The watcher runs inside the frame call
// (3D1F20 -> 3254E38 -> 12399D0 -> 1350210, GH #224) or from a held frame's DrgFrame: the frame call's return address
// 1A749D0 is the byte after the 5 restored ones, so returning there is the original code. RenderFrameBegin is not on the
// stack yet (it comes later in 3D1F20). The reset site stays: we are running from it (its return address is inside the
// original 7 bytes); after give-up its thunk does exactly the original store and DrgResetResult returns at once.
void Restore() {
    Write w[kSites - 1];
    for (int i = 1; i < kSites; ++i) {
        if (!g_sites[i].at) return;
        w[i - 1] = {g_sites[i].at, g_sites[i].orig, g_sites[i].len};
    }
    FrozenWrite(w, kSites - 1);
}

}  // namespace

bool Installed() { return g_on; }
bool GaveUp() { return g_gaveUp != 0; }
uint64_t ResetFails() { return static_cast<uint64_t>(g_fails); }
uint64_t ResetRecovered() { return static_cast<uint64_t>(g_recovered); }
uint64_t FramesSkipped() { return static_cast<uint64_t>(g_skipFrame); }
uint64_t PreSkipped() { return drg_skipPre; }
uint64_t FrameBeginSkipped() { return drg_skipRfb; }
uint64_t HeldWatcherTicks() { return static_cast<uint64_t>(g_heldTicks); }
uint64_t PostSkipped() { return drg_skipPost; }
uint64_t FlushSkipped() { return drg_skipFlush; }
void SetClockForTest(uint32_t (*nowMs)()) { g_now = nowMs; }

bool InstallForTest(uintptr_t base, void (*log)(const char*, ...), FrameFn frameFn, WatcherFn watcherFn) {
    g_log = log;
    const char* why = Install(base, frameFn, watcherFn);
    if (why && g_log) g_log("DEVRESETGUARD: test install refused (%s)", why);
    g_on = !why;
    return g_on;
}

void Start(const StartInfo& info) {
    g_log = info.log;
    if (!g_log || !info.base || !info.iniPath || g_on) return;
    const int want = static_cast<int>(GetPrivateProfileIntW(L"General", L"DeviceResetGuard", 1, info.iniPath));
    if (want == 0) {
        g_log("DEVRESETGUARD: off ([General] DeviceResetGuard = 0) - a failed display reset after a VSync / Frame "
              "Generation change can still crash the game (+2526D1 / +4A5335)");
        return;
    }
    const char* why = Install(info.base, nullptr, nullptr);
    if (why) {
        g_log("DEVRESETGUARD: not installed (%s - another patch or build)", why);
        PSkip_Off("EngineFix", "DEVRESETGUARD", "DeviceResetGuard");  // #163749
        return;
    }
    g_on = true;
    g_log("DEVRESETGUARD: installed (%s) - a display reset that fails after a VSync / Frame Generation change is "
          "retried by the game every %d ticks while frames are held (no crash at +2526D1 / +4A5335 / +3D2D09 / "
          "+2F13EA5 / +2EE8479, GitHub #215 / #227 / #256 / #257) - "
          "[General] DeviceResetGuard = %d",
          info.knownBuild ? "v2.02" : "found by pattern", kRetryFrames, want);
}

}  // namespace devresetguard

using namespace devresetguard;

// Device torn down: no command stream, or (after a failed reset) no swapchain. Frames cannot run on it; stock crashes.
static bool Torn(void* engine) {
    const uint8_t* renderer = *reinterpret_cast<uint8_t* const*>(static_cast<uint8_t*>(engine) + 0xF8);
    if (!renderer) return false;
    const uint8_t* dev = *reinterpret_cast<uint8_t* const*>(renderer + 0x70);
    if (!dev) return false;  // no device at all: the game's own checks (RenderFrameBegin 4A5468)
    if (*reinterpret_cast<const uint64_t*>(dev + 0x3C30) == 0) return true;
    if (*reinterpret_cast<const uint64_t*>(dev + 0x3C40) == 0) return true;  // stream cursor (2526C8 writes through it)
    return drg_down && *reinterpret_cast<const uint64_t*>(dev + 0x4278) == 0;
}

extern "C" uint8_t DrgFrame(void* engine, uint64_t a2, uint64_t a3, uint64_t a4) {
    if (Torn(engine)) {
        InterlockedIncrement64(&g_skipFrame);
        // GH #224 / #257: the display watcher is ticked from INSIDE the frame call (12399D0 -> 1350210), so a held
        // frame would also hold the retry the guard armed. Tick the watcher here with (App, renderer, 0): 1350210
        // reads [arg2+70h] = GfxDevice* (1350389 / 1350C96 -> 226D140). Prefer the exact r15 captured on the failed
        // reset call, falling back to [engine+F8h] (never `engine` itself, whose +70h is a static .data object!).
        void* renderer = *reinterpret_cast<void* const*>(static_cast<uint8_t*>(engine) + 0xF8);
        void* target = g_watcherRenderer ? g_watcherRenderer : renderer;
        if (drg_down && g_watcher && g_watcherFn && target && !g_gaveUp) {
            InterlockedIncrement64(&g_heldTicks);
            g_watcherFn(g_watcher, target, 0);
        }
        return 0;  // what the frame returns when it could not render: the loop skips frame end + Present
    }
    return g_frame(engine, a2, a3, a4);
}

extern "C" void DrgResetResult(uint8_t* watcher, uint32_t ok, uint32_t force, void* renderer) {
    g_watcher = watcher;
    if (renderer) g_watcherRenderer = renderer;
    if (ok) {
        if (g_streak) {
            const LONG64 n = InterlockedIncrement64(&g_recovered);
            if (g_log)
                g_log("DEVRESETGUARD: display reset succeeded on retry %u after %u ms (%llu frames held); recovered "
                      "%lld time(s) this session (frame-begin holds %llu, watcher ticks from held frames %lld, queue flushes "
                      "held %llu, teardown flushes skipped %llu)",
                      g_streak, NowMs() - g_streakStartMs,
                      static_cast<unsigned long long>(g_skipFrame - g_streakSkips), n,
                      static_cast<unsigned long long>(drg_skipRfb), static_cast<long long>(g_heldTicks),
                      static_cast<unsigned long long>(drg_skipPost), static_cast<unsigned long long>(drg_skipFlush));
        }
        g_streak = 0;
        drg_down = 0;
        return;
    }
    InterlockedIncrement64(&g_fails);
    if (g_gaveUp) return;  // frame sites already restored; the reset site's thunk did the original store
    if (g_streak == 0) {
        g_streakStartMs = NowMs();
        g_streakSkips = static_cast<uint64_t>(g_skipFrame);
    }
    ++g_streak;
    const uint32_t ms = NowMs() - g_streakStartMs;
    if (ms >= kGiveUpSec * 1000u && g_streak > 3) {
        InterlockedExchange(&g_gaveUp, 1);
        drg_down = 0;
        Restore();
        if (g_log)
            g_log("DEVRESETGUARD: display reset still failing after %u tries / %u ms - guard removed, the game now "
                  "behaves as stock (it will close with its own error)",
                  g_streak, ms);
        return;
    }
    drg_down = 1;
    // The watcher's own retry: pending flag, countdown, and the full-reset byte it consumed for this attempt.
    *reinterpret_cast<volatile int32_t*>(watcher + 0x140) = kRetryFrames;
    watcher[0x13A] = static_cast<uint8_t>(force);
    *reinterpret_cast<volatile uint8_t*>(watcher + 0x138) = 1;
    if (g_log && (g_streak <= 8 || (g_streak & (g_streak - 1)) == 0))
        g_log("DEVRESETGUARD: display reset failed (swapchain / device recreate returned false; the game would crash "
              "at +2526D1 / +4A5335, GitHub #215) - retry %u in %d ticks, frames held until it works",
              g_streak, kRetryFrames);
}
