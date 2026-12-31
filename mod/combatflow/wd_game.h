// wd_game.h - the third weapon in the game's OWN weapon display (bottom right: the weapon's picture and one diamond per weapon slot).
//
// Nothing is drawn by this mod. When the game builds the display it makes group 7 of a layout; right behind that we let the game make the same
// group once more in the same layout, with the same function. The layout moves, scales, fades, hides, draws and frees all its groups alike, so the
// second one goes with the display everywhere. Of the second group everything is hidden except its lower diamond, kept dark: that is the third
// diamond. The rows (wd_calc.h) are the game's own distance. Without a third weapon the second group is hidden and the two
// diamonds stand where the game has them.
//
// What is in memory (3.00.02 dump with a running game, 2026-12-26; the same code in 2.02 and 3.01.01, tests/wd_patterns_test.py):
//   widget + 140 layout; + 3C0 the slot in hand (0 or 1) as the display shows it
//   layout + 1C8 list of groups: map +8, map size +10, first +18, count +20; the list is sorted by number, equal numbers in the order they were made
//   group: loaded = its table + 58 says 0, + 8 is -1, and + C is -1 if its table + 40 says so (WdLoaded, as the game asks it); + 138 number; + 80 / + 88 animations; + B0 / + B8 its 16 named parts (24 bytes each, node first)
//   parts: 0 all of it, 1 and 2 frames, 3 the picture with 4 to 8, 9 the holder of the diamonds, 10 the upper one,
//   12 the lower one (11 and 13 below them are never shown); 1 and 2 hang on 0, 9 on 2
//   node + 104 flags (40 hidden, also hides what is below it; 10 = its place changed), + D0 parent, + E8 its matrix (+34 = height),
//   its table + 78 = its colours (+6 alpha). Animations 9 / A: upper lit and lower dark / the other way round.
// If one of these is not as expected nothing is changed and the display stays the game's own.
#ifndef N3_WD_GAME_H
#define N3_WD_GAME_H
#include "wd_calc.h"
#include "wd_sites.h"

enum { WD_GROUP = 7, WD_PARTS = 16, WD_ANIMS = 11, WD_LAYOUT = 0x140, WD_HAND = 0x3C0 };
typedef uint8_t (*WdSetupFn)(uint64_t w);
typedef int (*WdLayerFn)(uint64_t w);
typedef void (*WdAddFn)(uint64_t layout, int number);
typedef void (*WdPlayEndFn)(uint64_t* where, uint64_t* anim);

static WdSetupFn g_wd_setup; static WdLayerFn g_wd_layer; static WdAddFn g_wd_add; static WdPlayEndFn g_wd_playEnd;
static uint64_t* g_wd_table;
static volatile LONG g_wd_places;               // 0 searching, 1 found, -1 not found
static volatile LONG g_wd_hook;                 // 0 not yet, 1 in, -1 refused
static volatile LONG g_wd_third, g_wd_place[2]; // from the tick: there is a third weapon; the place in the list of what is in game slot 0 / 1
static volatile LONG g_wd_state, g_wd_faults;   // g_wd_state: 0 no display seen, 1 three diamonds, 2 the game's two, 3 no second group (built before us), -1 the display is built differently
static uint64_t g_wd_ready;                     // game's UI thread: the second group whose dark diamond is set
static int g_wd_lit;                            // ditto: the game's own two are lit for the slot in hand
static int g_wd_moved;                          // ditto: the game's two diamonds do not stand in their own places

#define WD_Q(a) (*(volatile uint64_t*)(uintptr_t)(a))
#define WD_D(a) (*(volatile int32_t*)(uintptr_t)(a))
#define WD_F(a) (*(volatile float*)(uintptr_t)(a))

static uint64_t WdPart(uint64_t g, int i) { return WD_Q(WD_Q(g + 0xB0) + 24ull * (unsigned)i); }
typedef uint8_t (*WdAskFn)(uint64_t g);
static int WdLoaded(uint64_t g) {
    const uint64_t t = WD_Q(g);
    if (((WdAskFn)(uintptr_t)WD_Q(t + 0x58))(g) || WD_D(g + 8) != -1) return 0;
    return !((WdAskFn)(uintptr_t)WD_Q(t + 0x40))(g) || WD_D(g + 0xC) == -1;
}
// The group is loaded and built as this mod knows it.
static int WdKnown(uint64_t g) {
    if (!WdLoaded(g)) return 0;
    if (WD_Q(g + 0xB8) - WD_Q(g + 0xB0) != 24ull * WD_PARTS || WD_Q(g + 0x88) - WD_Q(g + 0x80) != 8ull * WD_ANIMS) return -1;
    for (int i = 0; i < WD_PARTS; ++i) if (!WdPart(g, i)) return -1;
    const uint64_t hold = WdPart(g, 9), up = WdPart(g, 10), low = WdPart(g, 12);
    return WD_Q(up + 0xD0) == hold && WD_Q(low + 0xD0) == hold && WD_Q(hold + 0xD0) == WdPart(g, 2) && WD_Q(WdPart(g, 2) + 0xD0) == WdPart(g, 0) && WD_Q(up + 0xE8) && WD_Q(low + 0xE8) ? 1 : -1;
}
static int WdGroups(uint64_t layout, uint64_t* g, int cap) {  // the groups number 7, in their order; the number of them
    const uint64_t l = layout + 0x1C8, map = WD_Q(l + 8), size = WD_Q(l + 0x10), first = WD_Q(l + 0x18), n = WD_Q(l + 0x20);
    int got = 0;
    if (!map || !size || (size & (size - 1)) || n > 64) return 0;
    for (uint64_t i = 0; i < n; ++i) {
        const uint64_t at = WD_Q(map + 8 * ((first + i) & (size - 1))), x = at ? WD_Q(at) : 0;
        if (x && WD_D(x + 0x138) == WD_GROUP) { if (got < cap) g[got] = x; ++got; }
    }
    return got;
}
static void WdHide(uint64_t node, int hide) {
    const int32_t was = WD_D(node + 0x104), now = hide ? was | 0x40 : was & ~0x40;
    if (now != was) WD_D(node + 0x104) = now;
}
static void WdMove(uint64_t node, float y) {  // as the game's own animations do it (channel 1)
    volatile float* const at = &WD_F(WD_Q(node + 0xE8) + 0x34);
    if (*at != y) { *at = y; WD_D(node + 0x104) |= 0x10; }
}
static uint8_t* WdColours(uint64_t node) { return ((uint8_t* (*)(uint64_t, int))(uintptr_t)WD_Q(WD_Q(node) + 0x78))(node, 0); }
static void WdLight(uint64_t layout, uint64_t g, int slot) {  // animation 9 / A to its end, as the game does it: slot 0 lights the upper diamond, 1 the lower one
    uint64_t where[8] = {layout, 0, 0, 0, 0, 0, 0, 0};
    const uint64_t an = WD_Q(WD_Q(g + 0x80) + 8ull * (slot ? 10 : 9));
    uint64_t which[4] = {0, 0, 0, an};  // an animation itself instead of a search for it; the call takes one reference away
    WD_D(an + 8) += 1;
    g_wd_playEnd(where, which);
}
// One frame, on the game's UI thread, between "what is in hand" and "move and draw". Returns g_wd_state.
static int WdFrame(uint64_t w) {
    uint64_t g[2] = {0, 0};
    const uint64_t layout = w + WD_LAYOUT;
    const int n = WdGroups(layout, g, 2);
    if (n < 1 || WdKnown(g[0]) != 1) return n < 1 || !WdKnown(g[0]) ? 0 : -1;
    const uint64_t up = WdPart(g[0], 10), low = WdPart(g[0], 12);
    if (n < 2) return 3;
    const int k = WdKnown(g[1]);
    if (k != 1) { if (k < 0 && WD_Q(g[1] + 0xB8) != WD_Q(g[1] + 0xB0)) WdHide(WdPart(g[1], 0), 1); return k; }
    const uint64_t top = WdPart(g[1], 0), third = WdPart(g[1], 12);
    const float unit = WD_F(WD_Q(WdPart(g[1], 10) + 0xE8) + 0x34);  // the second group's upper diamond is never moved: the game's own height
    if (!(unit > 0.01f)) { WdHide(top, 1); return -1; }
    for (int i = 1; i < WD_PARTS; ++i) if (i != 2 && i != 9 && i != 12) WdHide(WdPart(g[1], i), 1);
    if (g_wd_ready != g[1]) {
        WdLight(layout, g[1], 0);                             // its lower one dark
        g_wd_ready = g[1]; g_wd_lit = 0;
    }
    const int slot = WD_D(w + WD_HAND) != 0;
    const WdRows r = WdPlace(g_wd_third != 0 && MtModOn(), slot, (int)g_wd_place[slot]);
    if (r.show && !g_wd_lit) { WdLight(layout, g[0], slot); g_wd_lit = 1; }  // the game lights its own only when the slot changes, not for a new layout
    if (r.show || g_wd_moved) { WdMove(up, unit * (float)r.upper); WdMove(low, unit * (float)r.lower); }
    g_wd_moved = r.show;
    if (r.show) {  // the display fades in and out by the alpha of its first part
        const uint8_t* const from = WdColours(WdPart(g[0], 0)); uint8_t* const to = WdColours(top);
        if (from && to && to[6] != from[6]) to[6] = from[6];
        WdMove(third, unit * (float)r.third);
    }
    WdHide(top, !r.show || (WD_D(WdPart(g[0], 0) + 0x104) & 0x40));
    return r.show ? 1 : 2;
}

static __attribute__((noinline)) void WdAddSafe(uint64_t w) {
    __try { g_wd_add(w + WD_LAYOUT, WD_GROUP); } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_wd_faults); }
}
static uint8_t WdSetupHook(uint64_t w) {
    const uint8_t r = g_wd_setup(w);
    if (r) { g_wd_ready = 0; g_wd_moved = 0; if (g_wd_faults < 3) WdAddSafe(w); }
    return r;
}
static __attribute__((noinline)) void WdFrameSafe(uint64_t w) {
    __try { const int s = WdFrame(w); if (s != g_wd_state) InterlockedExchange(&g_wd_state, s); }
    __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_wd_faults); }
}
static int WdLayerHook(uint64_t w) {
    if (g_wd_faults < 3) WdFrameSafe(w);
    return g_wd_layer(w);
}

static __attribute__((noinline)) uint64_t* WdTable(uint64_t setup, uint64_t step, int* n) {  // the table with both functions at their places
    const IMAGE_NT_HEADERS64* nt = GrNt();
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    uint64_t* hit = 0;
    *n = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const DWORD c = s[i].Characteristics;
        if (c & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_WRITE | IMAGE_SCN_MEM_DISCARDABLE) || !(c & IMAGE_SCN_MEM_READ)) continue;
        const uint8_t* const at = (const uint8_t*)(B + s[i].VirtualAddress);
        const size_t size = s[i].Misc.VirtualSize;
        __try {
            for (size_t o = 0; o + WD_SLOT_LAYER + 8 <= size; o += 8) {
                if (*(const uint64_t*)(at + o + WD_SLOT_SETUP) != setup) continue;
                const uint64_t f = *(const uint64_t*)(at + o + WD_SLOT_STEP);
                if (f < step && step - f < WD_STEP_MAX) { hit = (uint64_t*)(at + o); ++*n; }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    return hit;
}
static const uint8_t* WdCall(const uint8_t* call) { int32_t d; memcpy(&d, call + 1, 4); return call + 5 + d; }
static int WdFind(const char** bad) {  // the worker, once
    const uint8_t *const setup = CnOne(WD_SETUP), *const step = CnOne(WD_STEP), *const light = CnOne(WD_LIGHT), *const end = CnOne(WD_PLAY_END);
    if (!setup) { *bad = "weapon display: how it is made"; return 0; }
    if (!step) { *bad = "weapon display: its step"; return 0; }
    if (!light || !end || WdCall(light + WD_LIGHT_CALL) != end) { *bad = "weapon display: which diamond is lit"; return 0; }
    int n;
    uint64_t* const t = WdTable((uint64_t)(uintptr_t)setup, (uint64_t)(uintptr_t)step, &n);
    if (n != 1) { *bad = "weapon display: its table"; return 0; }
    g_wd_add = (WdAddFn)(uintptr_t)WdCall(setup + WD_SETUP_ADD);
    g_wd_playEnd = (WdPlayEndFn)(uintptr_t)end;
    g_wd_table = t;
    return 1;
}
static int WdSwapSlot(unsigned slot, uint64_t to) {
    uint64_t* const at = g_wd_table + slot / 8;
    const uint64_t old = *at;
    return HcSwap((uint8_t*)at, (const uint8_t*)&old, (const uint8_t*)&to, 8) == HC_OK;
}
// From the worker, as soon as it is found: the game builds the display when a character is loaded, before the first tick there.
static int WdHook(const char* owner) {
    uint64_t *const a = g_wd_table + WD_SLOT_SETUP / 8, *const b = g_wd_table + WD_SLOT_LAYER / 8;
    if (g_mt_core->hook_claim && (!g_mt_core->hook_claim((uintptr_t)a, 8, owner) || !g_mt_core->hook_claim((uintptr_t)b, 8, owner))) {
        Log("WEAPON DISPLAY: another mod owns it: it stays the game's own");
        return -1;
    }
    g_wd_setup = (WdSetupFn)(uintptr_t)*a;
    g_wd_layer = (WdLayerFn)(uintptr_t)*b;
    MemoryBarrier();
    if (!WdSwapSlot(WD_SLOT_LAYER, (uint64_t)(uintptr_t)WdLayerHook)) { Log("WEAPON DISPLAY: its table could not be changed"); return -1; }
    if (!WdSwapSlot(WD_SLOT_SETUP, (uint64_t)(uintptr_t)WdSetupHook)) {
        WdSwapSlot(WD_SLOT_LAYER, (uint64_t)(uintptr_t)g_wd_layer);
        Log("WEAPON DISPLAY: its table could not be changed");
        return -1;
    }
    Log("WEAPON DISPLAY: ready");
    return 1;
}
static void WdSet(int third, int place0, int place1) {  // from EwTick
    InterlockedExchange(&g_wd_place[0], place0);
    InterlockedExchange(&g_wd_place[1], place1);
    InterlockedExchange(&g_wd_third, third);
}
static void WdTick(void) {
    static LONG said = 0, faults; static int lines;
    const LONG s = g_wd_state, f = g_wd_faults;
    if (s != said && lines < 100) {
        ++lines; said = s;
        Log("WEAPON DISPLAY: %s", s == 1 ? "three diamonds" : s == 2 ? "the game's two diamonds" : s == 3 ? "it was built before this mod was there: the third diamond comes with the next loading screen" :
            s < 0 ? "built differently on this game version: it stays the game's own" : "not there");
    }
    if (f != faults) { faults = f; Log("WEAPON DISPLAY: fault %ld%s", f, f >= 3 ? ": it is left alone for this session" : ""); }
}
#undef WD_Q
#undef WD_D
#undef WD_F
#endif  // N3_WD_GAME_H
