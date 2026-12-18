// hidpoll.cpp - HidPollOnChange: rescan HID pads on a device change, not every 500 ms. See hidpoll.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cwchar>

#include "hidpoll.h"

namespace hidpoll {
namespace {

// ---- CM_Register_Notification, loaded at run time (cfgmgr32 may lack it on old Wine) ----
// Mirrors cfgmgr32.h (Windows 8+) so this file needs no SDK version or import library.
struct CmNotifyFilter {  // sizeof must be 416 (CM_NOTIFY_FILTER) or CM returns CR_INVALID_DATA
    DWORD cbSize;
    DWORD Flags;
    DWORD FilterType;  // 0 = CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE
    DWORD Reserved;
    union {
        struct {
            GUID ClassGuid;
        } DeviceInterface;
        WCHAR InstanceId[200];  // largest member: DeviceInstance { WCHAR InstanceId[MAX_DEVICE_ID_LEN = 200] }
    } u;
};
static_assert(sizeof(CmNotifyFilter) == 416, "CM_NOTIFY_FILTER layout");
using CmCallback = DWORD(WINAPI*)(void* hNotify, void* ctx, DWORD action, void* data, DWORD size);
using CmRegisterFn = DWORD(WINAPI*)(CmNotifyFilter*, void*, CmCallback, void**);
using CmUnregisterFn = DWORD(WINAPI*)(void*);
constexpr DWORD kCmActionArrival = 0, kCmActionRemoval = 1;  // CM_NOTIFY_ACTION_DEVICEINTERFACE{ARRIVAL,REMOVAL}
// GUID_DEVINTERFACE_HID {4D1E55B2-F16F-11CF-88CB-001111000030}
constexpr GUID kHidGuid = {0x4D1E55B2, 0xF16F, 0x11CF, {0x88, 0xCB, 0x00, 0x11, 0x11, 0x00, 0x00, 0x30}};

using SleepFn = void(WINAPI*)(DWORD);
using CreateFileWFn = HANDLE(WINAPI*)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);

void (*g_log)(const char*, ...) = nullptr;
Sites g_s;
int g_mode = 0;                  // 0 off, 1 on, 2 count-only
std::atomic<bool> g_armed{false};
bool g_useCm = true;
SleepFn g_sleep = nullptr;       // what the game's Sleep import slot pointed at when we armed
CreateFileWFn g_cf = nullptr;
HANDLE g_evt = nullptr;
void* g_notify = nullptr;
CmUnregisterFn g_unreg = nullptr;
bool g_cmTried = false, g_cmOk = false;
bool g_cfPatched = false;
uint8_t* g_cfStub = nullptr;
std::atomic<uint32_t> g_sonyFailPass{0};  // Sony open failures since the last Wait()
uint32_t g_safetyMs = 10000;
uint32_t g_sonyOpens = 0;
ULONGLONG g_lastPass = 0, g_lastLog = 0;
Counters g_c{};
Counters g_cLogged{};

bool SafeRead(const volatile void* a, void* out, size_t n) {
    if ((uintptr_t)a < 0x10000) return false;
    __try {
        memcpy(out, (const void*)a, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- image scanning ----
const IMAGE_NT_HEADERS64* Nt(uintptr_t base) {
    const auto* dos = (const IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
    return nt->Signature == IMAGE_NT_SIGNATURE ? nt : nullptr;
}

struct Pat {
    const char* hex;  // "48 8D 35 ?? ..."
    uint8_t b[64];
    uint8_t w[64];
    size_t n;
};
bool ParsePat(Pat& p) {
    p.n = 0;
    for (const char* s = p.hex; *s && p.n < 64;) {
        if (*s == ' ') { ++s; continue; }
        if (s[0] == '?') {
            p.b[p.n] = 0, p.w[p.n++] = 1, s += 2;
            continue;
        }
        char h[3] = {s[0], s[1], 0};
        char* e = nullptr;
        p.b[p.n] = (uint8_t)strtoul(h, &e, 16), p.w[p.n++] = 0;
        if (e != h + 2) return false;
        s += 2;
    }
    return p.n > 0;
}

bool Readable(DWORD prot) {
    return !(prot & (PAGE_GUARD | PAGE_NOACCESS)) && (prot & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY |
                                                              PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY));
}

// Matches inside [lo, hi) (only committed readable pages); stops at 2. *first = first match.
int Find(const Pat& p, uint8_t* lo, uint8_t* hi, uint8_t** first) {
    int n = 0;
    *first = nullptr;
    for (uint8_t* r = lo; r < hi;) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQuery(r, &mbi, sizeof(mbi))) break;
        uint8_t* rEnd = (uint8_t*)mbi.BaseAddress + mbi.RegionSize;
        if (rEnd > hi) rEnd = hi;
        if (mbi.State == MEM_COMMIT && Readable(mbi.Protect)) {
            for (uint8_t* c = r; c + p.n <= rEnd; ++c) {
                if (c[0] != p.b[0]) continue;
                size_t k = 1;
                while (k < p.n && (p.w[k] || c[k] == p.b[k])) ++k;
                if (k == p.n) {
                    if (!n) *first = c;
                    if (++n >= 2) return n;
                }
            }
        }
        r = rEnd;
    }
    return n;
}

// Exactly one match across the executable sections.
const char* FindOnce(uintptr_t base, const char* hex, uint8_t** out) {
    Pat p{hex, {}, {}, 0};
    if (!ParsePat(p)) return "bad pattern";
    const auto* nt = Nt(base);
    if (!nt) return "no PE header";
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    int total = 0;
    *out = nullptr;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        uint8_t* lo = (uint8_t*)base + sec->VirtualAddress;
        uint8_t* f = nullptr;
        const int n = Find(p, lo, lo + sec->Misc.VirtualSize, &f);
        if (n && !*out) *out = f;
        total += n;
        if (total >= 2) break;
    }
    return total == 1 ? nullptr : total == 0 ? "signature not found" : "signature not unique";
}

// Import slot of dll!name in the image's own import table, or nullptr.
void* const* ImportSlot(uintptr_t base, const char* dll, const char* name) {
    const auto* nt = Nt(base);
    if (!nt) return nullptr;
    const auto& dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dd.VirtualAddress) return nullptr;
    for (const auto* d = (const IMAGE_IMPORT_DESCRIPTOR*)(base + dd.VirtualAddress); d->Name; ++d) {
        if (_stricmp((const char*)(base + d->Name), dll) != 0) continue;
        const uint32_t ilt = d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk;
        const auto* t = (const IMAGE_THUNK_DATA64*)(base + ilt);
        for (size_t i = 0; t[i].u1.AddressOfData; ++i) {
            if (IMAGE_SNAP_BY_ORDINAL64(t[i].u1.Ordinal)) continue;
            const auto* ibn = (const IMAGE_IMPORT_BY_NAME*)(base + t[i].u1.AddressOfData);
            if (strcmp((const char*)ibn->Name, name) == 0) return (void* const*)(base + d->FirstThunk + i * 8);
        }
    }
    return nullptr;
}

uint8_t* RipTarget(uint8_t* insn, size_t dispOff, size_t len) {
    int32_t d;
    memcpy(&d, insn + dispOff, 4);
    return insn + len + d;
}

// ---- patching ----
uint8_t* AllocNear(uintptr_t lo, uintptr_t hi) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t g = si.dwAllocationGranularity, reach = 0x7FF00000ull - (hi - lo);
    auto in = [&](uintptr_t from, uintptr_t to) -> uint8_t* {
        MEMORY_BASIC_INFORMATION mbi;
        for (uintptr_t a = (from + g - 1) & ~(g - 1); a < to;) {
            if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
            const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
            if (mbi.State == MEM_FREE) {
                const uintptr_t c = (rb + g - 1) & ~(g - 1);
                if (c >= from && c + 4096 <= re && c + 4096 <= to)
                    if (void* p = VirtualAlloc((void*)c, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return (uint8_t*)p;
            }
            if (re <= a) break;
            a = re;
        }
        return nullptr;
    };
    if (uint8_t* p = in(hi, hi + reach)) return p;
    return in(lo > reach + 0x10000 ? lo - reach : 0x10000, lo);
}

// jmp [rip+0] / abs64 at stub, 14 bytes.
void WriteJmpStub(uint8_t* stub, const void* target) {
    static const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(stub, jmp, 6);
    memcpy(stub + 6, &target, 8);
}

// FF 15 rel32 (6 bytes) -> E8 rel32 to stub + NOP.
bool CallBytes(const uint8_t* site, const uint8_t* stub, uint8_t out[6]) {
    const intptr_t d = (intptr_t)stub - (intptr_t)(site + 5);
    if (d < INT32_MIN || d > INT32_MAX) return false;
    const int32_t r = (int32_t)d;
    out[0] = 0xE8;
    memcpy(out + 1, &r, 4);
    out[5] = 0x90;
    return true;
}

// One interlocked 8- or 16-byte compare-exchange; false if the 6 bytes straddle both windows.
bool PatchAtomic(uint8_t* p, const uint8_t* bytes, size_t len) {
    const uintptr_t a = (uintptr_t)p, w8 = a & ~uintptr_t(7), w16 = a & ~uintptr_t(15);
    const bool fit8 = a + len <= w8 + 8, fit16 = a + len <= w16 + 16;
    if (!fit8 && !fit16) return false;
    void* win = fit8 ? (void*)w8 : (void*)w16;
    const size_t wlen = fit8 ? 8 : 16;
    DWORD old = 0;
    if (!VirtualProtect(win, wlen, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok;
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

// Plain write; only called on the HID thread itself (it cannot be executing the site while it is in Wait()).
bool PatchOwnThread(uint8_t* p, const uint8_t* bytes, size_t len) {
    DWORD old = 0;
    if (!VirtualProtect(p, len, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(p, bytes, len);
    VirtualProtect(p, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, len);
    return true;
}

// ---- notification ----
DWORD WINAPI OnCm(void*, void*, DWORD action, void*, DWORD) {
    if (action == kCmActionArrival || action == kCmActionRemoval) SetEvent(g_evt);  // nothing else on the CM thread
    return ERROR_SUCCESS;
}

// The callback CM really gets: a stub on a page we never free that does SetEvent(ctx) and returns 0. If the EF is
// FreeLibrary'd while registered, Stop() may not call CM_Unregister_Notification (loader lock) and leaks the
// registration; the stub and the event stay valid, so a later plug never jumps into the unloaded module.
// (A device-interface filter only delivers arrival/removal, the two actions OnCm acts on.)
CmCallback g_cmStub = nullptr;
CmCallback CmStub() {
    if (g_cmStub) return g_cmStub;
    auto* p = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!p) return nullptr;
    const void* setEvent = (const void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetEvent");
    if (!setEvent) return VirtualFree(p, 0, MEM_RELEASE), nullptr;
    static const uint8_t pre[] = {0x48, 0x83, 0xEC, 0x28,  // sub rsp,28h
                                  0x48, 0x8B, 0xCA,        // mov rcx,rdx (ctx = event)
                                  0x48, 0xB8};             // mov rax,imm64
    static const uint8_t post[] = {0xFF, 0xD0,              // call rax (SetEvent)
                                   0x33, 0xC0,              // xor eax,eax (ERROR_SUCCESS)
                                   0x48, 0x83, 0xC4, 0x28,  // add rsp,28h
                                   0xC3};                   // ret
    memcpy(p, pre, sizeof(pre));
    memcpy(p + sizeof(pre), &setEvent, 8);
    memcpy(p + sizeof(pre) + 8, post, sizeof(post));
    DWORD old = 0;
    if (!VirtualProtect(p, 4096, PAGE_EXECUTE_READ, &old)) return VirtualFree(p, 0, MEM_RELEASE), nullptr;
    FlushInstructionCache(GetCurrentProcess(), p, 64);
    return g_cmStub = (CmCallback)p;
}

void RegisterCm() {
    g_cmTried = true;
    HMODULE m = LoadLibraryW(L"cfgmgr32.dll");
    auto reg = m ? (CmRegisterFn)GetProcAddress(m, "CM_Register_Notification") : nullptr;
    g_unreg = m ? (CmUnregisterFn)GetProcAddress(m, "CM_Unregister_Notification") : nullptr;
    if (!reg || !g_unreg) {
        if (g_log) g_log("HidPoll: CM_Register_Notification not available -> stock Sleep(500) (fallback)");
        return;
    }
    CmNotifyFilter f{};
    f.cbSize = sizeof(f);
    f.FilterType = 0;
    f.u.DeviceInterface.ClassGuid = kHidGuid;
    const CmCallback cb = CmStub();
    if (!cb) {
        if (g_log) g_log("HidPoll: no callback stub page -> stock Sleep(500) (fallback)");
        return;
    }
    const DWORD r = reg(&f, g_evt, cb, &g_notify);
    g_cmOk = r == 0 && g_notify;
    if (g_log)
        g_log("HidPoll: CM_Register_Notification(HID) %s (CR %lu)%s", g_cmOk ? "ok" : "FAILED", (unsigned long)r,
              g_cmOk ? "" : " -> stock Sleep(500) (fallback)");
}

void UnregisterCm(const char* why) {
    if (g_notify && g_unreg) g_unreg(g_notify);
    g_notify = nullptr;
    g_cmOk = false;
    g_cmTried = false;  // the game may start the thread again (pad lib re-init): register again then
    if (g_log) g_log("HidPoll: notification unregistered (%s)", why);
}

bool PendingSlot() {
    if (!g_s.slots || !g_s.stride) return false;
    for (uint8_t* s = g_s.slots; s + g_s.stride <= g_s.slotsEnd; s += g_s.stride) {
        uint8_t used = 0, pend = 0;
        uint64_t path = 0;
        if (!SafeRead(s, &used, 1) || !SafeRead(s + 8, &path, 8) || !SafeRead(s + g_s.pendingOff, &pend, 1)) return true;
        if (used && path && pend) return true;
    }
    return false;
}

bool ExitRequested() {
    uint8_t v = 1;
    return SafeRead(g_s.exitFlag, &v, 1) && v == 0;
}

void MaybeLog(ULONGLONG now) {
    if (!g_log || now - g_lastLog < 60000) return;
    const Counters a = g_cLogged, b = g_c;
    g_log("HidPoll: %s %.0f s: passes %llu (device %llu, safety %llu, pending %llu, sony-fail %llu, plain %llu), "
          "unknown-path opens %llu (failed %llu, Sony failed %llu)",
          g_mode == 1 ? "on" : "count-only", (double)(now - g_lastLog) / 1000.0, (unsigned long long)(b.waits - a.waits),
          (unsigned long long)(b.wakeDevice - a.wakeDevice), (unsigned long long)(b.wakeSafety - a.wakeSafety),
          (unsigned long long)(b.wakePending - a.wakePending), (unsigned long long)(b.wakeSonyFail - a.wakeSonyFail),
          (unsigned long long)(b.plainSleeps - a.plainSleeps), (unsigned long long)(b.opens - a.opens),
          (unsigned long long)(b.openFails - a.openFails), (unsigned long long)(b.sonyFails - a.sonyFails));
    g_cLogged = b;
    g_lastLog = now;
}

void InstallCfHook() {
    if (g_cfPatched || !g_cfStub) return;
    uint8_t nb[6];
    if (!CallBytes(g_s.cfCall, g_cfStub, nb) || !PatchOwnThread(g_s.cfCall, nb, 6)) {
        if (g_log) g_log("HidPoll: CreateFileW site not patched (no reach / protect) - Sony-fail cadence unavailable");
        g_cfStub = nullptr;
        return;
    }
    g_cfPatched = true;
}

}  // namespace

bool IsSonyHidPath(const wchar_t* path) {
    if (!path) return false;
    // USB: ...hid#vid_054c&pid_0ce6...   Bluetooth: ...hid#{00001124-...}_vid&0002054c_pid&0ce6...
    wchar_t low[512];
    size_t n = 0;
    for (; path[n] && n < 511; ++n) low[n] = (wchar_t)towlower(path[n]);
    low[n] = 0;
    return wcsstr(low, L"vid_054c") || wcsstr(low, L"vid&0002054c") || wcsstr(low, L"vid&0001054c");
}

const char* Resolve(uintptr_t base, Sites& o) {
    o = Sites{};
    const char* e;
    uint8_t *sd, *sl, *cf, *tb;
    // SetupDiGetClassDevsW(&guid, 0, 0, DIGCF_PRESENT|DIGCF_DEVICEINTERFACE): mov r9d,12h; xor r8d,r8d; xor edx,edx; lea rcx,[rbp+X]; call [iat]
    if ((e = FindOnce(base, "41 B9 12 00 00 00 45 33 C0 33 D2 48 8D 8D ?? ?? ?? ?? FF 15", &sd))) return e;
    // mov ecx,1F4h; call [Sleep]; cmp byte [rip+X],0 (the loop's exit flag)
    if ((e = FindOnce(base, "B9 F4 01 00 00 FF 15 ?? ?? ?? ?? 80 3D ?? ?? ?? ?? 00", &sl))) return e;
    // lea r14,[rbx+4]; mov rcx,r14; call [CreateFileW] (the unknown-path open)
    if ((e = FindOnce(base, "4C 8D 73 04 49 8B CE FF 15", &cf))) return e;
    // lea rsi,[8 slots]; lea rbx,[end]; lea r12,[4 slots]; lea rax,[end]; cmp byte [rip+exit],0
    if ((e = FindOnce(base, "48 8D 35 ?? ?? ?? ?? 48 8D 1D ?? ?? ?? ?? 4C 8D 25 ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 80 3D ?? ?? ?? ?? 00", &tb)))
        return e;
    // All four inside one function: table setup < SetupDi call < CreateFileW < Sleep, within 16 KB.
    if (!(tb < sd && sd < cf && cf < sl && sl - tb < 0x4000)) return "sites not in one function";
    o.setupDiCall = sd + 18;
    o.sleepCall = sl + 5;
    o.cfCall = cf + 7;
    o.exitFlag = RipTarget(sl + 11, 2, 7);
    if (RipTarget(tb + 28, 2, 7) != o.exitFlag) return "exit flag differs between table setup and sleep";
    o.slots = RipTarget(tb, 3, 7);
    o.slotsEnd = RipTarget(tb + 7, 3, 7);
    // Slot walk right after the table setup: cmp byte [rcx+pend],0; jne; add rcx,stride
    {
        Pat p{"80 B9 ?? ?? 00 00 00 75 ?? 48 81 C1 ?? ?? 00 00", {}, {}, 0};
        ParsePat(p);
        uint8_t* w = nullptr;
        if (!Find(p, tb, tb + 0x200, &w) || !w) return "slot walk not found";
        memcpy(&o.pendingOff, w + 2, 4);
        memcpy(&o.stride, w + 12, 4);
    }
    if (!o.stride || o.pendingOff + 1 > o.stride || o.slotsEnd <= o.slots || (o.slotsEnd - o.slots) % o.stride)
        return "slot table shape";
    o.sleepIat = ImportSlot(base, "KERNEL32.dll", "Sleep");
    o.cfIat = ImportSlot(base, "KERNEL32.dll", "CreateFileW");
    void* const* sdIat = ImportSlot(base, "SETUPAPI.dll", "SetupDiGetClassDevsW");
    if (!o.sleepIat || !o.cfIat || !sdIat) return "import slot missing";
    if ((void* const*)RipTarget(o.sleepCall, 2, 6) != o.sleepIat) return "Sleep call is not the Sleep import";
    if ((void* const*)RipTarget(o.cfCall, 2, 6) != o.cfIat) return "CreateFileW call is not the CreateFileW import";
    if ((void* const*)RipTarget(o.setupDiCall, 2, 6) != sdIat) return "SetupDi call is not SetupDiGetClassDevsW";
    return nullptr;
}

void __stdcall Wait(uint32_t ms) {
    const SleepFn sleep = g_sleep ? g_sleep : &::Sleep;
    if (!g_armed.load(std::memory_order_acquire)) return sleep(ms);
    InstallCfHook();  // on this thread: it is not inside the pass now
    ++g_c.waits;
    const ULONGLONG start = GetTickCount64();
    if (!g_lastLog) g_lastLog = start;
    const uint32_t sonyFail = g_sonyFailPass.exchange(0);
    if (g_mode == 1 && !g_cmTried) RegisterCm();
    if (g_mode != 1 || !g_cmOk || ms != 500 || !g_evt) {
        ++g_c.plainSleeps;
        sleep(ms);
        if (ExitRequested() && g_notify) UnregisterCm("game pad thread exiting");
        g_lastPass = GetTickCount64();
        MaybeLog(g_lastPass);
        return;
    }
    if (sonyFail) {  // a Sony pad path could not be opened: keep the stock cadence until it opens
        ++g_c.wakeSonyFail;
        sleep(ms);
    } else {
        for (;;) {
            const DWORD r = WaitForSingleObject(g_evt, ms);
            if (r == WAIT_OBJECT_0) {
                ++g_c.wakeDevice;
                if (g_log && g_c.wakeDevice <= 50) g_log("HidPoll: HID plug/unplug -> rescan #%llu", (unsigned long long)g_c.wakeDevice);
                // Never rescan sooner than stock: at least `ms` since the last pass ended (a flapping device can't
                // make the pass run more often than every 500 ms).
                const ULONGLONG spent = GetTickCount64() - start;
                if (spent < ms) {
                    ++g_c.wakeFloor;
                    sleep((DWORD)(ms - spent));
                }
                break;
            }
            if (ExitRequested()) {
                ++g_c.wakeExit;
                break;
            }
            if (PendingSlot()) {
                ++g_c.wakePending;
                break;
            }
            if (GetTickCount64() - (g_lastPass ? g_lastPass : start) >= g_safetyMs) {
                ++g_c.wakeSafety;
                break;
            }
        }
    }
    if (ExitRequested()) UnregisterCm("game pad thread exiting");
    g_lastPass = GetTickCount64();
    MaybeLog(g_lastPass);
}

void* __stdcall OpenHook(const wchar_t* path, uint32_t access, uint32_t share, void* sa, uint32_t disp, uint32_t flags,
                         void* tmpl) {
    const CreateFileWFn cf = g_cf ? g_cf : &::CreateFileW;
    HANDLE h = cf(path, access, share, (LPSECURITY_ATTRIBUTES)sa, disp, flags, (HANDLE)tmpl);
    const DWORD le = GetLastError();
    ++g_c.opens;
    if (h != INVALID_HANDLE_VALUE && IsSonyHidPath(path) && g_log && ++g_sonyOpens <= 20)
        g_log("HidPoll: Sony pad path opened by the game: %ls", path);
    if (h == INVALID_HANDLE_VALUE) {
        ++g_c.openFails;
        if (IsSonyHidPath(path)) {
            ++g_c.sonyFails;
            g_sonyFailPass.fetch_add(1);
            if (g_log && g_c.sonyFails <= 5)
                g_log("HidPoll: Sony pad path could not be opened (error %lu) - stock 500 ms rescans until it opens: %ls",
                      (unsigned long)le, path);
        }
    }
    SetLastError(le);
    return h;
}

Counters Get() { return g_c; }
bool CmActiveForTest() { return g_cmOk && g_notify; }
void SetSafetyMsForTest(uint32_t ms) { g_safetyMs = ms; }
void SignalForTest() { OnCm(nullptr, nullptr, kCmActionArrival, nullptr, 0); }
bool FireCmStubForTest() {
    const CmCallback cb = CmStub();
    return cb && g_evt && cb(nullptr, g_evt, kCmActionRemoval, nullptr, 0) == ERROR_SUCCESS;
}

bool ArmForTest(const Sites& s, int mode, void (*log)(const char*, ...), bool registerCm) {
    g_s = s;
    g_mode = mode;
    g_log = log;
    if (!g_evt) g_evt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (registerCm)
        g_cmTried = false, g_cmOk = false;
    else
        g_cmTried = true, g_cmOk = g_evt != nullptr;
    g_armed.store(true, std::memory_order_release);
    return g_evt != nullptr;
}

void Start(const StartInfo& info) {
    g_log = info.log;
    g_mode = info.iniPath ? (int)GetPrivateProfileIntW(L"Perf", L"HidPollOnChange", 0, info.iniPath) : 0;
    if (g_mode != 1 && g_mode != 2) {
        if (g_log) g_log("HidPollOnChange = 0 (off): game pad HID rescans stay every 500 ms");
        g_mode = 0;
        return;
    }
    const char* why = Resolve(info.base, g_s);
    if (why) {
        if (g_log) g_log("HidPollOnChange = %d refused: %s - nothing patched, stock 500 ms rescans", g_mode, why);
        return;
    }
    g_sleep = *(SleepFn const*)g_s.sleepIat;
    g_cf = *(CreateFileWFn const*)g_s.cfIat;
    g_evt = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    const auto* nt = Nt(info.base);
    uint8_t* page = nt ? AllocNear(info.base, info.base + nt->OptionalHeader.SizeOfImage) : nullptr;
    if (!g_evt || !page) {
        if (g_log) g_log("HidPollOnChange = %d refused: %s", g_mode, g_evt ? "no stub page in rel32 reach" : "CreateEvent failed");
        return;
    }
    WriteJmpStub(page, (const void*)&Wait);
    WriteJmpStub(page + 16, (const void*)&OpenHook);
    FlushInstructionCache(GetCurrentProcess(), page, 32);
    g_cfStub = page + 16;  // patched later from Wait() on the pad thread (the 6 bytes straddle a 16-byte line)
    g_armed.store(true, std::memory_order_release);
    uint8_t nb[6];
    if (!CallBytes(g_s.sleepCall, page, nb) || !PatchAtomic(g_s.sleepCall, nb, 6)) {
        g_armed.store(false);
        if (g_log) g_log("HidPollOnChange = %d refused: Sleep site not patched atomically", g_mode);
        return;
    }
    if (g_log)
        g_log("HidPollOnChange = %d (%s): pad thread Sleep +%llX, open +%llX, SetupDi +%llX, exit flag +%llX, slots +%llX x%u "
              "(stride %X, pending +%X), safety %u ms",
              g_mode, g_mode == 1 ? "rescan on HID plug/unplug" : "count-only, stock timing",
              (unsigned long long)(g_s.sleepCall - (uint8_t*)info.base), (unsigned long long)(g_s.cfCall - (uint8_t*)info.base),
              (unsigned long long)(g_s.setupDiCall - (uint8_t*)info.base),
              (unsigned long long)((uintptr_t)g_s.exitFlag - info.base), (unsigned long long)(g_s.slots - (uint8_t*)info.base),
              (unsigned)((g_s.slotsEnd - g_s.slots) / g_s.stride), g_s.stride, g_s.pendingOff, g_safetyMs);
}

void Stop(bool processExit) {
    if (processExit) return;  // threads are gone; the OS frees the registration and the event
    // FreeLibrary path (inside DllMain, loader lock held): only disarm. No CM_Unregister_Notification here; it waits
    // for running callbacks. The pad thread unregisters itself when the game's exit flag drops; a registration still
    // live now is leaked on purpose: its callback is the never-freed SetEvent stub and the event is never closed.
    g_armed.store(false, std::memory_order_release);
}

}  // namespace hidpoll
