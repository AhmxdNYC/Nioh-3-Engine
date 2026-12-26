// uinodeguard.cpp - UiNodeGuard ([General] UiNodeGuard = 1 by default). See uinodeguard.h.
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../../common/n3logtag.h"  // N3L_AREA: these lines belong to the crash area
#include "uinodeguard.h"

namespace uinodeguard {
namespace {

constexpr int kMaxCode = 48;

struct Site {
    const char* what;
    const char* code;      // the bytes around the faulting instruction, ?? = any
    uint8_t fault;         // where in them it starts
    uint8_t reg;           // the pointer to the piece: 0 = rax, 1 = rcx
    uint16_t field;        // the field it reads
    uint8_t next;          // go on here (offset into the code), 0 = return from the function
    uint8_t frame;         // for a return: rax (the stack pointer at the entry) - rsp
};
constexpr Site kSites[] = {
    {"a piece (update)", "48 8B C4 48 89 58 08 48 89 70 10 57 48 83 EC 50 0F 29 70 E8 48 8B D9 8B 89 44 01 00 00", 23, 1, 0x144, 0, 0x58},
    {"a piece (first pass)", "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 41 56 48 83 EC 30 48 8B D9 0F 29 70 E8 8B 89 44 01 00 00", 32, 1,
     0x144, 0, 0x38},
    {"a piece's animation", "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 57 48 81 EC 80 00 00 00 0F 29 70 E8 48 8B D9 8B 49 30", 30, 1, 0x30, 0, 0x88},
    {"a child piece", "48 8B 00 F6 80 04 01 00 00 08 75 2E", 3, 0, 0x104, 12 + 0x2E, 0},
    {"an animation in the list", "48 63 DE 48 8B 0C D9 48 8B 11 FF 52 20 48 8B 8D 78 02 00 00 0F 28 CE 48 8B 0C D9 E8 ?? ?? ?? ?? FF C6", 7, 1, 0, 32, 0},
    {"a child piece (question to every piece)", "48 8B 4B 48 45 8A C6 48 63 D7 48 8B 0C D1 48 8B D5 4C 8B 09 41 FF 11 84 C0 74 0B FF C7 3B FE 72 DF", 17, 1, 0, 27, 0},
};
constexpr int kSiteCount = static_cast<int>(sizeof kSites / sizeof kSites[0]);

struct Bytes {
    uint8_t b[kMaxCode], any[kMaxCode];
    int n;
};
Bytes g_bytes[kSiteCount];

void (*g_log)(const char*, ...) = nullptr;
void (*g_onSkip)(long, const char*) = nullptr;
uintptr_t g_base = 0, g_end = 0;
PVOID g_veh = nullptr;
HANDLE g_wake = nullptr;
volatile LONG g_skipped = 0, g_lastSite = 0, g_lastRva = 0;
volatile LONG64 g_lastPointer = 0;

bool Read(uint64_t a, void* out, size_t n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(a), out, n, &got) && got == n;
}

int Nibble(char c) { return c <= '9' ? c - '0' : c - 'A' + 10; }

void Parse(const char* s, Bytes* o) {
    for (o->n = 0; *s && o->n < kMaxCode; ++o->n) {
        o->any[o->n] = *s == '?';
        o->b[o->n] = o->any[o->n] ? 0 : static_cast<uint8_t>(Nibble(s[0]) << 4 | Nibble(s[1]));
        s += s[2] ? 3 : 2;
    }
}

bool Matches(const Bytes& want, uint64_t at) {
    uint8_t have[kMaxCode];
    if (at < g_base || !Read(at, have, static_cast<size_t>(want.n))) return false;
    for (int i = 0; i < want.n; ++i)
        if (!want.any[i] && have[i] != want.b[i]) return false;
    return true;
}

bool Skip(CONTEXT* c, uint64_t faultAddr) {
    for (int i = 0; i < kSiteCount; ++i) {
        const Site& s = kSites[i];
        const uint64_t p = s.reg ? c->Rcx : c->Rax;
        // an address that is no address at all is reported as -1
        const bool canonical = static_cast<int64_t>(p << 16) >> 16 == static_cast<int64_t>(p);
        if ((faultAddr != p + s.field && (canonical || faultAddr != ~0ull)) || !Matches(g_bytes[i], c->Rip - s.fault)) continue;
        const uint64_t rip = c->Rip;
        if (s.next) {
            c->Rip = rip - s.fault + s.next;
        } else {
            uint64_t top[2];  // the return address, and rbx in the caller's home space
            if (c->Rax != c->Rsp + s.frame || !Read(c->Rax, top, sizeof top)) return false;
            c->Rbx = top[1];
            c->Rip = top[0];
            c->Rsp = c->Rax + 8;
        }
        g_lastSite = i;
        g_lastPointer = static_cast<LONG64>(p);
        g_lastRva = static_cast<LONG>(rip - g_base);
        InterlockedIncrement(&g_skipped);
        SetEvent(g_wake);
        return true;
    }
    return false;
}

LONG CALLBACK Veh(EXCEPTION_POINTERS* ep) {
    const EXCEPTION_RECORD* er = ep->ExceptionRecord;
    if (er->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || er->NumberParameters < 2 || er->ExceptionInformation[0] != 0 ||
        ep->ContextRecord->Rip < g_base || ep->ContextRecord->Rip >= g_end)
        return EXCEPTION_CONTINUE_SEARCH;
    const DWORD err = GetLastError();
    const bool ok = Skip(ep->ContextRecord, er->ExceptionInformation[1]);
    SetLastError(err);
    return ok ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH;
}

DWORD WINAPI Watch(void*) {
    LONG said = 0;
    for (;;) {
        WaitForSingleObject(g_wake, INFINITE);
        const LONG n = g_skipped;
        if (n == said) continue;
        const char* const what = kSites[g_lastSite].what;
        const unsigned rva = static_cast<unsigned>(g_lastRva);
        // a layout that stays broken is skipped every frame: the first ten, then each time the count has doubled
        if (n <= 10 || n >= said * 2) {
            g_log(N3L_AREA("crash") "UINODEGUARD: +%X %s of a menu or HUD layout was at %llX, where nothing can be read; left out for this frame (%ld so far), the game goes on", rva, what,
                  static_cast<unsigned long long>(g_lastPointer), n);
            said = n;
            if (g_onSkip) {
                char last[80];
                snprintf(last, sizeof last, "+%X %s", rva, what);
                g_onSkip(n, last);
            }
        }
    }
}

}  // namespace

bool Installed() { return g_veh != nullptr; }
long Skipped() { return g_skipped; }

void Start(const StartInfo& info) {
    g_log = info.log;
    if (!g_log || !info.base || !info.iniPath || g_veh) return;
    const int want = static_cast<int>(GetPrivateProfileIntW(L"General", L"UiNodeGuard", 1, info.iniPath));
    if (want == 0) {
        g_log(N3L_AREA("crash") "UINODEGUARD: off ([General] UiNodeGuard = 0) - a wrong pointer to a piece of a menu or HUD layout closes the game");
        return;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(info.base + reinterpret_cast<const IMAGE_DOS_HEADER*>(info.base)->e_lfanew);
    g_base = info.base;
    g_end = info.base + nt->OptionalHeader.SizeOfImage;
    g_onSkip = info.onSkip;
    for (int i = 0; i < kSiteCount; ++i) Parse(kSites[i].code, &g_bytes[i]);
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    const HANDLE t = g_wake ? CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr) : nullptr;
    if (t) {
        CloseHandle(t);
        g_veh = AddVectoredExceptionHandler(1, &Veh);
    }
    if (!g_veh) {
        g_log(N3L_AREA("crash") "UINODEGUARD: not installed (Windows refused the event, thread or handler)");
        return;
    }
    g_log(N3L_AREA("crash") "UINODEGUARD: installed - a piece of a menu or HUD layout that cannot be read is left out for a frame instead of closing the game - "
          "[General] UiNodeGuard = %d", want);
}

}  // namespace uinodeguard
