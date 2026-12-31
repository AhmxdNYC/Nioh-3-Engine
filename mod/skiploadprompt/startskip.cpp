// startskip.cpp - see startskip.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <atomic>

#include "../shared/callswap.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"
#include "startskip.h"
#include "startskip_calc.h"

namespace startskip {
namespace {
constexpr uint32_t kLogoReady = 0x27DBF38;    // [2A32EFC]
constexpr uint32_t kLogoTick = 0x27DC36A;     // [2A3332E]

void (*g_log)(const char*, ...) = nullptr;
void (*g_fill)(void* screen) = nullptr;

uint8_t* g_call = nullptr;  // the changed call and what the game had there
uint8_t g_callWas[5];
std::atomic<uint8_t*> g_screen{nullptr};  // the emptied screen the watch looks at
Dropped g_dropped;

bool SafeNow(const uint8_t* screen, Now& n) {
    __try {
        n = Read(screen);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool SafePutBack(uint8_t* screen, const Dropped& d) {
    __try {
        PutBack(screen, d);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The safety net (startskip_calc.h): ends when the emptied screen is closed, or after it gave everything back.
DWORD WINAPI Watch(void*) {
    uint8_t* screen = g_screen.load(std::memory_order_acquire);
    const Dropped d = g_dropped;
    const uint64_t t0 = GetTickCount64();
    for (;; Sleep(50)) {
        Now n;
        const bool readable = SafeNow(screen, n);
        const uint64_t age = GetTickCount64() - t0;
        const Next next = Look(d, readable, n, age);
        if (next == kWait) continue;
        if (next == kGone) {
            g_log("SkipStartLogos: the logo screen closed after %llu ms", (unsigned long long)age);
        } else {
            const bool call = codepatch::FrozenWriteBytes(g_call, g_callWas, sizeof g_callWas), list = SafePutBack(screen, d);
            g_log("SkipStartLogos: the logo screen did not close in %llu ms (state %u) - undone (call %s, pictures %s), the game goes on as usual",
                  (unsigned long long)age, n.state, call ? "ok" : "FAILED", list ? "ok" : "FAILED");
        }
        g_screen.store(nullptr, std::memory_order_release);
        return 0;
    }
}

// Game thread, once per logo screen, in place of the call that fills its list. No watch = nothing is skipped.
void OnFill(void* screen) {
    g_fill(screen);
    uint8_t* s = static_cast<uint8_t*>(screen);
    if (g_screen.load(std::memory_order_acquire)) return;
    g_dropped = Remember(s);
    if (g_dropped.count > kMaxPictures) {
        g_log("SkipStartLogos: the logo list looks wrong - left alone");
        return;
    }
    g_screen.store(s, std::memory_order_release);
    HANDLE watch = CreateThread(nullptr, 0, &Watch, nullptr, CREATE_SUSPENDED, nullptr);
    if (!watch) {
        g_screen.store(nullptr, std::memory_order_release);
        g_log("SkipStartLogos: no thread for the safety net - the logos stay");
        return;
    }
    const int n = EmptyList(s);  // before the watch looks: a filled list means "not ours" to it
    ResumeThread(watch);
    CloseHandle(watch);
    g_log("SkipStartLogos: %d start screen picture(s) skipped", n);
}

void Refuse(const char* why) {
    g_log("SkipStartLogos: not installed (%s) - the game starts as usual", why);
    PSkip_Off("SkipLoadPrompt", "SkipStartLogos", "SkipStartLogos");
}

}  // namespace

void Start(const slpgame::Game& g) {
    g_log = g.log;
    uint32_t miss = 0;
    int nMiss = 0;
    if (!gamerva::SitesOk(g.known, "startskip.cpp", &miss, &nMiss)) {
        g_log("SkipStartLogos: not installed - %s", gamerva::SitesWhy(g.known, miss, nMiss));
        PSkip_UnknownBuild("SkipLoadPrompt", "SkipStartLogos", "SkipStartLogos");
        return;
    }
    uint8_t* ready = (uint8_t*)(g.base + Grva(kLogoReady));
    const uint8_t* tick = (const uint8_t*)(g.base + Grva(kLogoTick));
    const uintptr_t end = callswap::ImageEnd(g.base);
    if (!LogoReadyOk(ready) || !TickOk(tick)) return Refuse("game bytes differ");
    const uint8_t* fill = FillOf(ready);
    if ((uintptr_t)fill < g.base || (uintptr_t)fill + 64 > end || !FillOk(fill)) return Refuse("game bytes differ");
    g_fill = (void (*)(void*))(uintptr_t)fill;
    g_call = ready + kFillCall;
    memcpy(g_callWas, g_call, sizeof g_callWas);
    uint8_t ours[5];
    if (!callswap::Bytes(g.base, end, g_call, (void*)&OnFill, ours)) return Refuse("no memory near the game's code");
    if (!codepatch::FrozenWriteBytes(g_call, ours, sizeof ours)) return Refuse("the game's code could not be written");
    g_log("SkipStartLogos: ON - the start logos are skipped");
}

}  // namespace startskip
