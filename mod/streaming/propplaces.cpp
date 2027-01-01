// propplaces.cpp - see propplaces.h. One place of the loader's code is replaced once, at the start; the number it then reads is set by a
// thread of ours that looks at the game's load flag.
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
#include "propplaces.h"
#include "propplaces_calc.h"

namespace propplaces {
namespace {
constexpr uint32_t kPlacesAt = 0x1FEE98;  // v2.02 RVA (key of rvas.json) [3.00.02 9D558]
constexpr DWORD kLookMs = 50;

void (*g_log)(const char*, ...) = nullptr;
uintptr_t g_base = 0;
int g_want = 0;
volatile int g_inCode = kStock;             // while nothing of ours is in
volatile uint64_t* volatile g_number = nullptr;  // what the replacement reads

using loadwin::Rd;

DWORD WINAPI Turns(void*) {
    Turn turn;
    for (bool said = false;; Sleep(kLookMs)) {
        uintptr_t gm = 0;
        uint8_t flag = 0;
        const bool known = Rd(g_base + Grva(loadwin::kGameMainPtr), gm) && gm && Rd(gm + loadwin::kGm58A, flag);
        const uint64_t n = (uint64_t)turn.Next(known, flag != 0, g_want);
        if (n == *g_number) continue;
        *g_number = n;
        if (!said && n != kStock) g_log("PropPlaces: %d at a time from now on, 10 again during loads", g_want);
        said = said || n != kStock;
    }
}

void Refuse(const char* why) {
    g_log("PropPlaces: not installed (%s)", why);
    PSkip_Off("Streaming", "PropPlaces", "PropPlaces");
}

}  // namespace

bool Wants(const ioctx::Ctx& io) { return io.iniPath && Wanted((int)stini::PatchIniInt(L"PropPlaces", 0, io.iniPath)); }
int Now() { return g_number ? (int)*g_number : g_inCode; }

void Start(const ioctx::Ctx& io) {
    g_log = io.log;
    g_base = io.base;
    g_want = io.iniPath ? Wanted((int)stini::PatchIniInt(L"PropPlaces", 0, io.iniPath)) : 0;
    if (latelog::OldGame(io)) {  // streaming.cpp writes the line
        if (g_want) PSkip_UnknownBuild("Streaming", "PropPlaces", "PropPlaces");
        return;
    }
    uint32_t miss = 0;
    int nMiss = 0;
    if (!gamerva::SitesOk(io.knownBuild, "propplaces.cpp", &miss, &nMiss) || !Grva(kPlacesAt) || !Grva(loadwin::kGameMainPtr)) {
        if (!g_want) return;
        g_log("PropPlaces: not installed - %s", gamerva::SitesWhy(io.knownBuild, miss, nMiss));
        PSkip_UnknownBuild("Streaming", "PropPlaces", "PropPlaces");
        return;
    }
    uint8_t* at = (uint8_t*)(io.base + Grva(kPlacesAt));
    const int inCode = InCode(at);
    if (inCode) g_inCode = inCode;
    if (!g_want) return;
    if (!inCode) return Refuse("game bytes differ");
    if (inCode != kStock) {  // the player's own choice, not a fault
        g_log("PropPlaces: off, Engine Fix's LC already sets the number (%d)", inCode);
        return;
    }
    const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(io.base + ((const IMAGE_DOS_HEADER*)io.base)->e_lfanew);
    uint8_t* page = codepatch::AllocNear(io.base, io.base + nt->OptionalHeader.SizeOfImage, 8192);  // code, then data
    if (!page) return Refuse("no memory near the game's code");
    volatile uint64_t* number = (volatile uint64_t*)(page + 4096);
    *number = kStock;
    DWORD old = 0;
    const int64_t rel = (int64_t)(uintptr_t)page - (int64_t)(uintptr_t)(at + 5);
    if (!Emit(page, 4096, (uint64_t)(uintptr_t)page, (uint64_t)(uintptr_t)number, (uint64_t)(uintptr_t)(at + kSiteLen)) || rel < INT32_MIN ||
        rel > INT32_MAX || !VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old))
        return Refuse("the replacement could not be placed");
    FlushInstructionCache(GetCurrentProcess(), page, 4096);
    uint8_t b[kSiteLen];
    memset(b, 0x90, sizeof b);
    b[0] = 0xE9;
    const int32_t r32 = (int32_t)rel;
    memcpy(b + 1, &r32, 4);
    if (!codepatch::FrozenWriteBytes(at, b, sizeof b)) return Refuse("the game's code could not be written");
    g_number = number;
    HANDLE h = CreateThread(nullptr, 0, &Turns, nullptr, 0, nullptr);  // without it the number stays at the game's 10
    if (h) CloseHandle(h);
    g_log(h ? "PropPlaces: ON - %d at a time in play instead of 10 (after the first load)" : "PropPlaces: no thread, stays at the game's 10 (%d asked for)", g_want);
}

}  // namespace propplaces
