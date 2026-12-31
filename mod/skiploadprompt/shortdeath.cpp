// shortdeath.cpp - see shortdeath.h.
// The game's defeat sequence [24BBA68 on 3.00.02] fades the defeat screen in (0.5 s), waits until 120 units (2.0 s) after its start and
// opens the retry page. Only that sequence has this compare; leaving a mission and co-op have their own. But the game also runs it
// when a mission is lost without the player's defeat (a script sets the same state), so every frame of the wait asks the game's own
// test for "player defeated" [586308]: the one the game sets the state from. Anything else keeps the 2.0 s.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>

#include <cstring>

#include "../shared/codepatch.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"
#include "shortdeath.h"
#include "shortdeath_calc.h"

namespace shortdeath {

namespace {
constexpr uint32_t kWait = 0x223A22A;      // [24BBB32] the wait step
constexpr uint32_t kDefeated = 0x5508F0;   // [586308] bool(int): the player is defeated; always false in co-op
constexpr uint32_t kNetMgr = 0x45C84F8;    // net manager pointer, +1DCh = connected (u8)
constexpr uint32_t kPlayMode = 0x4709B50;  // play mode pointer, +34h = online word (i32)

uint8_t* const* s_net = nullptr;
uint8_t* const* s_mode = nullptr;
bool (*s_defeated)(int) = nullptr;
void (*s_log)(const char*, ...) = nullptr;
volatile long s_on = 1;
struct Done { volatile long n = 0; volatile double seconds = 0; volatile Why why = Why::Off; } s_done;

// Not readable = online: the game's own wait stays.
bool OnlineNow() {
    __try {
        const uint8_t* net = *s_net;
        if (net && net[0x1DC]) return true;
        const uint8_t* mode = *s_mode;
        return mode && *reinterpret_cast<const int32_t*>(mode + 0x34) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
}
bool Defeated() {
    __try {
        return s_defeated(0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Game thread, every frame of the wait: the time after which it ends.
float OnWait(float elapsed) {
    static Wait wait;
    LARGE_INTEGER q, f;
    QueryPerformanceCounter(&q);
    QueryPerformanceFrequency(&f);
    const bool online = OnlineNow();
    const Why why = Decide(s_on != 0, online, !online && Defeated());
    const float limit = Limit(why);
    double s = 0;
    if (wait.Add(elapsed, limit, (uint64_t)((double)q.QuadPart * 1e6 / (double)f.QuadPart), &s)) {
        s_done.seconds = s;
        s_done.why = why;
        s_done.n = s_done.n + 1;
    }
    return limit;
}

}  // namespace

void Start(const slpgame::Game& g) {
    const auto refuse = [&](const char* why) {
        g.log("ShortDeath: not installed (%s) - the defeat screen stays as it is", why);
        PSkip_Off("SkipLoadPrompt", "ShortDeath", "ShortDeath");
    };
    uint32_t miss = 0;
    int nMiss = 0;
    if (!gamerva::SitesOk(g.known, "shortdeath.cpp", &miss, &nMiss)) return refuse(gamerva::SitesWhy(g.known, miss, nMiss));
    if (!Grva(kWait) || !Grva(kDefeated) || !Grva(kNetMgr) || !Grva(kPlayMode)) return refuse("game code not found");
    uint8_t* const base = reinterpret_cast<uint8_t*>(g.base);
    uint8_t* at = base + Grva(kWait);
    if (!BytesOk(at)) return refuse("game bytes differ");
    const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    const uint8_t* end = base + nt->OptionalHeader.SizeOfImage;
    const uint8_t* lim = LimitAt(at);
    float stock = 0;
    if (lim < base || lim + 4 > end || (std::memcpy(&stock, lim, 4), stock != kStock)) return refuse("the game's wait is not 2.0 s");
    s_net = reinterpret_cast<uint8_t* const*>(base + Grva(kNetMgr));
    s_mode = reinterpret_cast<uint8_t* const*>(base + Grva(kPlayMode));
    s_defeated = reinterpret_cast<bool (*)(int)>(base + Grva(kDefeated));
    uint8_t* page = codepatch::AllocNear(g.base, (uintptr_t)end, 4096);
    if (!page) return refuse("no memory near the game's code");
    codepatch::WriteRelay(page, (void*)&caveDeathWait);
    DWORD old = 0;
    if (!VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old)) return refuse("no memory near the game's code");
    FlushInstructionCache(GetCurrentProcess(), page, 4096);
    s_log = g.log;
    death_fn = &OnWait;
    uint8_t b[kCompareLen] = {0xE8, 0, 0, 0, 0, 0x66, 0x90};  // call the relay; 2-byte nop
    const int32_t rel = (int32_t)((intptr_t)page - (intptr_t)(at + kCompareAt + 5));
    std::memcpy(b + 1, &rel, 4);
    if (!codepatch::FrozenWriteBytes(at + kCompareAt, b, sizeof b)) return refuse("the game's code could not be written");
    g.log("ShortDeath: ON - the retry page opens 0.5 s after your defeat screen starts instead of 2.0 s, not online");
}

void Live(bool on) { s_on = on; }

void Tick() {
    static long told = 0;
    if (s_done.n == told) return;
    told = s_done.n;
    s_log("ShortDeath: the defeat screen waited %.2f s (%s)", (double)s_done.seconds, Text(s_done.why));
}

}  // namespace shortdeath
