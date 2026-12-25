// exitguard.cpp - the game's process ends when the game has closed. See exitguard.h.
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>

#include <cstdint>
#include <cstring>

#include "patcher.h"
#include "../../shared/codepatch.h"
#include "../../shared/pattern_skip.h"
#include "exitguard.h"

namespace exitguard {
namespace {

// push rbx ; sub rsp,20 ; three times "if (flag) call [import]" ; the heap object: test, destroy
constexpr char kPattern[] =
    "40 53 48 83 EC 20 80 B9 ?? ?? 00 00 00 48 8B D9 74 06 FF 15 ?? ?? ?? ?? 80 BB ?? ?? 00 00 00 74 06 FF 15 ?? ?? ?? ?? "
    "80 BB ?? ?? 00 00 00 74 06 FF 15 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 85 C9 74 10 E8 ?? ?? ?? ?? 48 C7 05";
constexpr unsigned kJump = 12;  // mov rax, imm64 ; jmp rax

constexpr DWORD kQuietMs = 150;  // no write for this long: the log threads of the mods write every 50 ms
constexpr DWORD kMostMs = 2000;

LogFn g_log = nullptr;
void (*g_onEnd)() = nullptr;

// Until no file write of this process has ended for kQuietMs, at most kMostMs.
void WaitForWrites() {
    const ULONGLONG t0 = GetTickCount64();
    ULONGLONG quiet = t0;
    IO_COUNTERS was{}, now{};
    GetProcessIoCounters(GetCurrentProcess(), &was);
    for (ULONGLONG t = t0; t - quiet < kQuietMs && t - t0 < kMostMs; t = GetTickCount64()) {
        Sleep(10);
        if (!GetProcessIoCounters(GetCurrentProcess(), &now)) continue;
        if (now.WriteOperationCount != was.WriteOperationCount) quiet = GetTickCount64();
        was = now;
    }
}

void __fastcall End(void*) {
    if (g_onEnd) g_onEnd();
    g_log("EXITGUARD: the game has closed, the process ends here");
    WaitForWrites();
    if (const HMODULE core = GetModuleHandleW(L"Core.dll"))
        if (const auto sync = reinterpret_cast<int (*)(uint32_t)>(reinterpret_cast<void*>(GetProcAddress(core, "Nioh3Core_LogSync")))) sync(200);
    TerminateProcess(GetCurrentProcess(), 0);
}

struct Write {
    uint8_t* at;
    uint8_t bytes[kJump];
    unsigned len;
};

}  // namespace

uint8_t* Start(uintptr_t base, LogFn log, void (*onEnd)()) {
    if (!base || !log) return nullptr;
    g_log = log;
    g_onEnd = onEnd;
    patcher::Pattern p;
    uint8_t* at = nullptr;
    const int hits = patcher::ParsePattern(kPattern, p) ? patcher::FindPattern(p, patcher::ExecRanges(reinterpret_cast<uint8_t*>(base)), &at) : 0;
    if (hits != 1) {
        log("EXITGUARD: not installed (%s): the game can stay behind as a hung process after it is closed",
            hits ? "code pattern not unique" : "code pattern not found");
        PSkip_Off("EngineFix", "clean end when the game closes", nullptr);
        return nullptr;
    }
    Write w[1] = {{at, {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0}, kJump}};
    const uint64_t fn = reinterpret_cast<uint64_t>(&End);
    memcpy(w[0].bytes + 2, &fn, 8);
    if (!codepatch::FrozenWrite<1>(w, 1)) {
        log("EXITGUARD: not installed (the game code could not be patched)");
        return nullptr;
    }
    log("EXITGUARD: installed at +%X: when the game has closed its process ends, before it frees memory its threads still use",
        static_cast<unsigned>(at - reinterpret_cast<uint8_t*>(base)));
    return at;
}

}  // namespace exitguard
