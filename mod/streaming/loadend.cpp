// loadend.cpp - see loadend.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "st_ini.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"
#include "../shared/callswap.h"
#include "loadend.h"
#include "loadend_calc.h"
#include "loadwin.h"

namespace loadend {
namespace {
constexpr uint32_t kWaitChoice = 0x223C32F;  // [24BE82B]
constexpr uint32_t kNetMgr = 0x45C84F8;      // net manager pointer, +1DCh = connected (u8)
constexpr uint32_t kPlayMode = 0x4709B50;    // play mode pointer, +34h = online word (i32)

uintptr_t g_net = 0, g_mode = 0;
bool (*g_long)() = nullptr;

// Not readable = online: the game's own wait stays.
bool OnlineNow() {
    uintptr_t net = 0, mode = 0;
    uint8_t connected = 0;
    int32_t word = 0;
    if (!loadwin::Rd(g_net, net) || !loadwin::Rd(g_mode, mode)) return true;
    if (net && (!loadwin::Rd(net + 0x1DC, connected) || connected)) return true;
    return mode && (!loadwin::Rd(mode + 0x34, word) || word != 0);
}

// Game thread, every frame of the last step.
bool OnChoice() { return LongWait(g_long(), OnlineNow()); }

struct Write {
    uint8_t* at;
    uint8_t bytes[5];
    unsigned len;
};
}  // namespace

bool Wants(const ioctx::Ctx& io) { return io.iniPath && stini::PatchIniInt(L"ShortLoadEnd", 0, io.iniPath) == 1; }

void Start(const ioctx::Ctx& io) {
    if (!Wants(io)) return;
    const auto refuse = [&](const char* why) {
        io.log("ShortLoadEnd: not installed (%s) - loads end as usual", why);
        PSkip_Off("Streaming", "ShortLoadEnd", "ShortLoadEnd");
    };
    uint32_t miss = 0;
    int nMiss = 0;
    if (!gamerva::SitesOk(io.knownBuild, "loadend.cpp", &miss, &nMiss)) {
        io.log("ShortLoadEnd: not installed - %s", gamerva::SitesWhy(io.knownBuild, miss, nMiss));
        PSkip_UnknownBuild("Streaming", "ShortLoadEnd", "ShortLoadEnd");
        return;
    }
    uint8_t* at = (uint8_t*)(io.base + Grva(kWaitChoice));
    const uintptr_t end = callswap::ImageEnd(io.base);
    const auto inside = [&](const uint8_t* p) { return (uintptr_t)p >= io.base && (uintptr_t)p + 4 <= end; };
    if (!BytesOk(at)) return refuse("game bytes differ");
    const uint8_t* l = Operand(at + kLongAt);
    const uint8_t* s = Operand(at + kShortAt);
    if (!inside(l) || !inside(s) || !inside(callswap::Target(at)) || !TimesOk(l, s)) return refuse("the game's waits are not 100 and 30");
    g_net = io.base + Grva(kNetMgr);
    g_mode = io.base + Grva(kPlayMode);
    g_long = (bool (*)())(void*)callswap::Target(at);
    Write w[1] = {{at, {}, 5}};
    if (!callswap::Bytes(io.base, end, at, (void*)&OnChoice, w[0].bytes)) return refuse("no memory near the game's code");
    if (!codepatch::FrozenWrite<1>(w, 1)) return refuse("the game's code could not be written");
    io.log("ShortLoadEnd: ON - the wait after a finished load is 0.5 s instead of 1.7 s, not online");
}

}  // namespace loadend
