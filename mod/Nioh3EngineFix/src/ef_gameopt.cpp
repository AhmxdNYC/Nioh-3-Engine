// ef_gameopt.cpp - see ef_gameopt.h.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include "../../common/coremod.h"
#include "../../shared/gamerva.h"
#include "../../shared/older_layout.h"
#include "ef_gameopt.h"
#include "ef_present.h"

namespace devresetguard {  // crash_guards/devresetguard.h; not included: its game addresses are not needed here
bool Installed();
bool GaveUp();
uint64_t ResetFails();  // failed rebuilds of the picture chain
}

namespace gameopt {
namespace {
// v2.02; found by pattern on every other version
constexpr uint32_t kRvaSetFrameGen = 0x1FDDFCC;
constexpr uint32_t kRvaSetMulti = 0x1FDDF00;
constexpr uint32_t kRvaSetFps = 0x1FDE480;
constexpr uint32_t kRvaSaveConfig = 0x283892C;  // saves when the options were changed
constexpr const char* const kSites[] = {"ef_gameopt.cpp", nullptr};

StartInfo g_i;
Sites g_s;
bool g_found = false;
std::atomic<int> g_want[kOptN] = {-1, -1, -1, -1};
std::atomic<uint64_t> g_wantAt[kOptN];
std::atomic<unsigned> g_can[kOptN];
std::atomic<bool> g_ticks{false};
bool g_dead = false;       // a call into the game failed: no more of them this session (game thread)
std::atomic<bool> g_off{false};

#define GOLOG(...) do { if (g_i.log) g_i.log("GAMEOPT: " __VA_ARGS__); } while (0)

int* Slot(Opt o) { return reinterpret_cast<int*>(const_cast<uint8_t*>(g_i.base) + g_s.slot[o]); }
int Read(Opt o) {
    int v = -1;
    __try {
        v = *const_cast<const volatile int*>(Slot(o));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return Name(o, v) ? v : -1;
}
template <class F>
F Fn(uint32_t rva) { return reinterpret_cast<F>(const_cast<uint8_t*>(g_i.base) + rva); }
unsigned AskGame() {  // both answers in one word: frame generation in bits 0-3, the multiplier in 8-10; 0 = could not ask
    unsigned m = 0;
    __try {
        for (int v = 0; v < kValueN[kFrameGen]; ++v)
            if (Fn<bool (*)(int)>(g_s.canFrameGen)(v)) m |= 1u << v;
        for (int v = 0; v < kValueN[kMulti]; ++v)
            if (Fn<bool (*)(int)>(g_s.canMulti)(v)) m |= 0x100u << v;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
    return m;
}
bool Give(Opt o, int v) {
    __try {
        if (o == kFrameGen) Fn<void (*)(int)>(g_s.setFrameGen)(v);
        else if (o == kMulti) Fn<void (*)(int)>(g_s.setMulti)(v);
        else if (o == kFpsCap) Fn<void (*)(int)>(g_s.setFps)(v);
        else *Slot(kVsync) = v;  // as the game's options page does: no function of its own
        *(const_cast<uint8_t*>(g_i.base) + g_s.dirty) = 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}
bool SaveGameConfig() {
    __try {
        Fn<void (*)()>(g_s.saveConfig)();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}
void Dead(const char* what) {
    g_dead = true;
    g_off = true;
    GOLOG("%s failed - the game's options are status only for the rest of this session", what);
}

// The game's thread, once per logic step.
void Tick(void*) {
    static uint64_t next = 0, rebuiltAt = 0, changedAt = 0, fails = 0;
    static int64_t frames = 0;
    const uint64_t now = GetTickCount64();
    if (now < next || g_dead) return;
    next = now + 100;
    static uint64_t asked = 0;
    if (!asked || now - asked >= 2000) {
        asked = now;
        const unsigned m = AskGame();
        if (!m) return Dead("asking the game what this PC can do");
        g_can[kFrameGen] = m & 0xF;
        g_can[kMulti] = m >> 8;
    }
    bool pending = false;
    for (int i = 0; i < kOptN; ++i) {
        const Opt o = (Opt)i;
        int v = g_want[o];
        if (v < 0) continue;
        if (!Due(kRebuilds[o], now, g_wantAt[o], rebuiltAt)) { pending = true; continue; }
        const int was = Read(o);
        if (was != v && Can(o)) {
            if (!Give(o, v)) return Dead("setting an option");
            const int is = Read(o);
            GOLOG("%s %s -> %s%s", o == kFrameGen ? "frame generation" : o == kMulti ? "DLSS multiplier" : o == kVsync ? "VSync" : "frame limit",
                  was < 0 ? "?" : Name(o, was), Name(o, v), is == v ? "" : " (the game refused it)");
            if (kRebuilds[o]) rebuiltAt = now;
            changedAt = now;
            fails = devresetguard::ResetFails();
            frames = efpresent::Frames();
        }
        g_want[o].compare_exchange_strong(v, -1);  // a newer press stays
    }
    const int64_t shown = efpresent::Frames();
    switch (SaveStep(now, changedAt, pending, !shown || shown > frames, devresetguard::ResetFails() != fails, devresetguard::GaveUp())) {
        case Save::Wait: break;
        case Save::Later:
            changedAt = now;
            fails = devresetguard::ResetFails();
            frames = shown;
            break;
        case Save::Never:
            changedAt = 0;
            GOLOG("the game's config is not saved: its picture device is lost");
            break;
        case Save::Now:
            changedAt = 0;
            if (!SaveGameConfig()) return Dead("saving the game's config");
            GOLOG("the game saved its config");
            break;
    }
}
}  // namespace

void Start(const StartInfo& info) {
    g_i = info;
    if (!info.base) return;
    const uint8_t* base = info.base;
    const char* why = "";
    if (!gamerva::LayoutOk((uintptr_t)info.base, info.knownBuild, kSites, nullptr, 0, &why)) {
        GOLOG("frame generation, VSync and frame limit are not switched here - %s", why);
        return;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(info.base + reinterpret_cast<const IMAGE_DOS_HEADER*>(info.base)->e_lfanew);
    const auto at = [&](const uint8_t* p) { return (uint32_t)(p - base); };  // 0 = not found
    g_found = Derive(base, nt->OptionalHeader.SizeOfImage, at(base + Grva(kRvaSetFrameGen)), at(base + Grva(kRvaSetMulti)), at(base + Grva(kRvaSetFps)),
                     at(base + Grva(kRvaSaveConfig)), g_s);
    if (!g_found) GOLOG("frame generation, VSync and frame limit are not switched here - the game's option functions look different");
    g_can[kVsync] = 3;
    g_can[kFpsCap] = 7;
}
void Poll() {
    if (!g_found || g_ticks) return;
    const Nioh3CoreApi* c = CoreApi();
    if (NIOH3_CORE_HAS_V4(c) && c->tick_add && c->tick_add(210, Tick, nullptr, nullptr, "EngineFix")) g_ticks = true;
}
int Shown(Opt o) {
    const int w = g_want[o];
    return w >= 0 ? w : g_found ? Read(o) : -1;
}
bool Pending(Opt o) { return g_want[o] >= 0; }
bool Can(Opt o) {
    if (!g_found || !g_ticks || g_off || !g_can[o] || Read(o) < 0) return false;
    const Nioh3CoreApi* c = CoreApi();
    if (!c || c->tick_state() != 1) return false;
    if (!kRebuilds[o]) return true;
    if (g_i.wine || !devresetguard::Installed() || devresetguard::GaveUp()) return false;
    return o == kFrameGen || (o == kMulti) == (Read(kFrameGen) == 1);  // DLSS frame generation: a multiplier, and no VSync
}
unsigned Values(Opt o) { return g_can[o]; }
void Want(Opt o, int v) {
    if (!Name(o, v) || !(g_can[o] & (1u << v)) || !Can(o)) return;
    g_wantAt[o] = GetTickCount64();
    g_want[o] = v;
}

}  // namespace gameopt
