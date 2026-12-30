// ef_rows_calc.h - Engine Fix's own menu rows, the pure part (no Windows, no game): texts, colors and steps of one row, and the
// row as the menu gets it (shared/abi/sections_abi.h v3). Tests: tests/ef_rows_calc_test.cpp. Live part: ef_rows.h / ef_rows*.cpp.
#pragma once
#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "../../shared/abi/sections_abi.h"

namespace efrows {

// The menu's row colors as COLORREF 0x00BBGGRR (menu/items.h cGray ... ; the menu adds the alpha)
constexpr uint32_t kGray = 0x98A3AAu, kDim = 0x7A848Au, kGreen = 0xB0D98Au, kYellow = 0x67B5E5u, kOrange = 0x9491F2u, kWhite = 0xDEE9EFu, kCyan = 0xB8C4CEu;

struct Text {
    char s[64] = "";
    uint32_t color = kGray;
};
inline Text Say(uint32_t color, const char* fmt, ...) {
    Text t;
    t.color = color;
    va_list a;
    va_start(a, fmt);
    std::vsnprintf(t.s, sizeof t.s, fmt, a);
    va_end(a);
    return t;
}

inline Text OnOff(bool on) { return Say(on ? kGreen : kGray, "%s", on ? "ON" : "OFF"); }
// a switch that works from the next start of the game; launch = what this session started with
inline Text NextLaunchSwitch(int now, int launch) {
    const bool changed = now != launch;
    return Say(changed ? kYellow : now ? kGreen : kGray, "%s%s", now ? "ON" : "OFF", changed ? "  * restart" : "");
}

// ---- Job-thread limit ([Patches] WorkerCap): 0 = off, else 6..31 threads
inline Text WorkerCapText(int now, int launch) {
    const bool changed = now != launch;
    const char* tail = changed ? "  * restart" : "";
    if (!now) return Say(changed ? kYellow : kGray, "off%s", tail);
    return Say(changed ? kYellow : kGreen, "%d threads%s", now, tail);
}
inline int WorkerCapClamp(int v) { return v <= 0 ? 0 : std::clamp(v, 6, 31); }
inline int WorkerCapNext(int v, int dir) {
    if (!dir) return v ? 0 : 10;
    if (dir > 0) return v ? std::min(v + 1, 31) : 6;
    return v > 6 ? v - 1 : 0;
}

// ---- Frames queued ahead ([Latency] MaxFrameLatency): 0 = the game's own value
struct Latency {
    int want = 0, game = 0, state = 0;  // maxlatency::Status
};
inline Text LatencyText(const Latency& l) {
    char game[16] = "?";
    if (l.game > 0) std::snprintf(game, sizeof game, "%d", l.game);
    if (l.state == 2) return l.want ? Say(kDim, "%d (n/a: unsupported)", l.want) : Say(kDim, "game (n/a: unsupported)");
    return l.want ? Say(kGreen, "%d (game %s)", l.want, game) : Say(kGray, "game (%s)", game);
}
inline int LatencyNext(int v, int dir) { return !dir ? (v ? 0 : 1) : (v + (dir > 0 ? 1 : 3)) % 4; }

// ---- Frame warp ([Latency] FrameWarp): 0 off, 1 on, 2 the identity diagnostic
inline Text FrameWarpText(int mode, bool failed, bool fgActive) {
    if (!mode) return Say(kGray, "OFF");
    if (failed) return Say(kDim, "failed - see the log");
    if (mode == 2) return Say(kYellow, "ON (diagnostic)");
    return fgActive ? Say(kGreen, "ON") : Say(kYellow, "ON (needs FSR frame generation)");
}

// ---- Render wait timeout ([Tuning] R1_TimeoutMs): 0 = the game's busy poll
inline Text WaitTimeoutText(int ms) { return ms ? Say(kGreen, "%d ms", ms) : Say(kGray, "0 ms (game default)"); }

// ---- experimental switches
// Input-to-screen timing while on: the median in us, -1 = no data yet
inline Text InputDelayText(long us) { return us >= 0 ? Say(kGreen, "ON  %.1f ms", us / 1000.0) : Say(kGreen, "ON  measuring..."); }
// Logic ticks follow render rate while on: the cap it publishes, or why it does not engage (RowHost::tgState)
inline Text TickGovernorText(long state, uint32_t cap) {
    if (state == 1 && cap) return Say(kGreen, "ON  ticks <= %u", cap);
    if (state == 2) return Say(kYellow, "ON  (needs sleeping limiter)");
    return Say(kGreen, state == 3 ? "ON  (needs real-speed fix)" : "ON  (idle)");
}
// No live switch this session: v = what the next start gets, launch = what this one got
inline Text ExpBootText(int v, int launch, bool applied, bool knownBuild, bool automatic) {
    const bool changed = v != launch;
    if (launch && !applied && !changed) return Say(kDim, "%s", knownBuild ? "failed - see the log" : "not found on this game version - see the log");
    return Say(changed ? kYellow : v ? kGreen : kGray, "%s%s%s", v ? "ON" : "OFF", changed ? "  * restart" : applied ? "" : "  (ini)", automatic ? "  (auto)" : "");
}

// ---- the game's frame generation and upscaler settings: name = nullptr when it could not be read
// name = its value, nullptr = not known; can = the menu can switch it here and now
inline Text GameOptText(const char* name, const char* unit, bool on, bool pending, bool can, bool dlss) {
    if (!name) return Say(kDim, "?");
    if (dlss) return Say(kDim, "%s (off with DLSS frame generation)", name);
    if (!can) return Say(on ? kGreen : kGray, "%s%s  (game's Options)", name, unit);
    return Say(pending ? kYellow : on ? kGreen : kGray, "%s%s%s", name, unit, pending ? "  switching..." : "");
}
inline Text FpsText(bool measured, bool generated, double real, double shown) {
    if (!measured) return Say(kDim, "measuring...");
    return generated ? Say(kGreen, "%.0f real, %.0f on screen", real, shown) : Say(kWhite, "%.0f", real);
}
inline Text UpscalerText(const char* name, int setting) { return Say(name ? kWhite : kDim, "%s", !name ? "?" : setting ? name : "OFF (native)"); }

// ---- one row -------------------------------------------------------------------------------------------------------------------
struct Words {  // what never changes
    uint32_t key;  // stable, never 0
    const char *id, *label, *tech, *what, *effect;  // id: the place "item.<id>" in the menu; tech: for the log only, players see no code names
    uint32_t kind;  // N3SEC_KIND_*
    bool stepper, reset;
    double lo, hi, step;  // N3SEC_KIND_NUMBER
    bool info = false;    // a readout: shown, never selected
};
struct Now {  // what it shows now
    Text value;
    int raw = 0;
    bool usable = true, changed = false, restart = false;
};

inline uint32_t Flags(const Words& w, const Now& n) {
    return (w.stepper ? N3SEC_ROW_STEPPER : 0u) | (w.reset ? N3SEC_ROW_RESET : 0u) | (w.info ? N3SEC_ROW_INFO : 0u) | (n.usable ? 0u : N3SEC_ROW_DIM | N3SEC_ROW_DISABLED) |
           (n.changed ? N3SEC_ROW_CHANGED : 0u) | (n.changed && n.restart ? N3SEC_ROW_RESTART : 0u);
}
// bytes = the row the host knows (v1, v2 or v3): nothing past it is written.
inline void Fill(const Words& w, const Now& n, N3SectionRow* o, uint32_t bytes) {
    std::memset(static_cast<void*>(o), 0, std::min(bytes, (uint32_t)sizeof(N3SectionRowV3)));
    o->key = w.key;
    o->flags = Flags(w, n);
    o->value_color = n.value.color;
    std::snprintf(o->label, sizeof o->label, "%s", w.label);
    std::snprintf(o->value, sizeof o->value, "%s", n.value.s);
    std::snprintf(o->what, sizeof o->what, "%s", n.usable ? w.what : n.value.s);  // unusable: why is all there is to say
    std::snprintf(o->effect, sizeof o->effect, "%s", n.usable ? w.effect : "");
    if (bytes >= (uint32_t)sizeof(N3SectionRow)) std::snprintf(o->anchor, sizeof o->anchor, "item.%s", w.id);
    if (bytes < (uint32_t)sizeof(N3SectionRowV3)) return;
    auto* v3 = reinterpret_cast<N3SectionRowV3*>(o);
    v3->kind = w.kind;
    v3->choice = -1;
    if (w.kind == N3SEC_KIND_NUMBER) {
        v3->lo = w.lo;
        v3->hi = w.hi;
        v3->step = w.step;
    }
    std::snprintf(v3->raw, sizeof v3->raw, "%d", n.raw);
}

// A whole number from outside (N3SectionProvider.set). false = not a number.
inline bool Whole(const char* raw, int& v) {
    if (!raw || !*raw) return false;
    char* end = nullptr;
    const long n = std::strtol(raw, &end, 10);
    if (*end) return false;
    v = (int)n;
    return true;
}

}  // namespace efrows
