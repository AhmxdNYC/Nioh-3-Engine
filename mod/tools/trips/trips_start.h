// trips_start.h - the player's own start point. The game keeps the point where Continue puts him in the mission state (+14h, with the journey +10h and the
// world +11h) and once more per journey in the clear db (+40h, six of them). Praying sets both, and so does every switch into another world
// (WarpOtherWorld: 2.02 223B4E2 / 223B517, 3.00.02 24BD40A / 24BD43F): it writes the point the switch asked for. Our switches ask for a point of the arena
// table, on the way home too, so the save at home kept that one and Continue began there (12-26: 140 m from his shrine).
// So: his own point is remembered before the first switch and put back once the home world is loaded, before anything is saved there. A mission has the game's
// own way home (MissionRequestReturn), which brings his point back by itself (21851FC keeps it, 2239706 takes it). A run ends by loading his save: not touched.
// What cannot be read is not guessed. What he set himself since then stays: only a point one of our switches asked for is replaced.
#pragma once
enum { HS_SLOTS = 6, HS_ASKED = 8 };
static struct { int due, slots; uint8_t world, journey; uint32_t start, slot[HS_SLOTS], asked[HS_ASKED], n; } g_hs;
static int RnOn(void); static int SvHeld(void);  // trips_run_game.h, trips_saves.h

static uint64_t HsDb(void) { uint64_t db = 0, p = 0; return Grva(0x4751848) && GrRd64(Grva(0x4751848), &db) && db && Rd64(db + 8, &p) ? p : 0; }
static __attribute__((noinline)) int HsRead(uint8_t* world, uint8_t* journey, uint32_t* start) {
    uint64_t mm = 0, ms = 0; if (!Grva(0x47514D0) || !GrRd64(Grva(0x47514D0), &mm) || !mm || !Rd64(mm + 8, &ms) || !ms) return 0;
    __try { *journey = *(volatile uint8_t*)(ms + 0x10); *world = *(volatile uint8_t*)(ms + 0x11); *start = *(volatile uint32_t*)(ms + 0x14); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
static __attribute__((noinline)) int HsSlots(uint32_t* s) {
    const uint64_t p = HsDb(); if (!p) return 0;
    __try { for (int i = 0; i < HS_SLOTS; ++i) s[i] = ((volatile uint32_t*)(p + 0x40))[i]; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
static __attribute__((noinline)) int HsWrite(uint32_t start) {
    uint64_t mm = 0, ms = 0; if (!GrRd64(Grva(0x47514D0), &mm) || !mm || !Rd64(mm + 8, &ms) || !ms) return 0;
    __try { *(volatile uint32_t*)(ms + 0x14) = start; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
static __attribute__((noinline)) int HsWriteSlot(int i, uint32_t v) {
    const uint64_t p = HsDb(); if (!p) return 0;
    __try { ((volatile uint32_t*)(p + 0x40))[i] = v; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
static int HsOurs(uint32_t start) { for (uint32_t i = 0; i < g_hs.n && i < HS_ASKED; ++i) if (g_hs.asked[i] == start) return 1; return 0; }
static void HsForget(void) { memset(&g_hs, 0, sizeof g_hs); }
static void HsAsked(uint32_t start) { if (g_hs.due && start && !HsOurs(start)) g_hs.asked[g_hs.n++ % HS_ASKED] = start; }  // a switch asks for this point
static void HsRemember(void) {  // before a trip. Inside one (an arena to the next) the first stays
    uint8_t w = 0, j = 0; uint32_t s = 0;
    if (RnOn()) { HsForget(); return; }
    const int ok = HsRead(&w, &j, &s);
    if (g_hs.due && (!ok || HsOurs(s) || (SvHeld() && w != g_hs.world))) return;
    HsForget();
    if (!ok || !s) { Log("START POINT: %s: nothing will be put back after this trip", ok ? "the game names none" : "it cannot be read"); return; }
    g_hs.due = 1; g_hs.world = w; g_hs.journey = j; g_hs.start = s; g_hs.slots = HsSlots(g_hs.slot);
    Log("START POINT: the player's own is %u (world 0x%02X, journey %u)%s", s, w, j, g_hs.slots ? "" : "; the journey's own copy cannot be read and is left alone");
}
// arrived: our own switch has just brought him home, so whatever stands there is its work. Else only a point we asked for is replaced
static void HsPutBack(int arrived, const char* when) {
    uint8_t w = 0, j = 0; uint32_t s = 0, now[HS_SLOTS];
    if (!g_hs.due) return;
    if (!HsRead(&w, &j, &s)) { Log("START POINT: it cannot be read (%s): not put back", when); return; }
    if (w != g_hs.world || j != g_hs.journey) { Log("START POINT: %s: world 0x%02X journey %u is not where %u belongs (world 0x%02X, journey %u): left as it is", when, w, j, g_hs.start, g_hs.world, g_hs.journey); return; }
    if (s != g_hs.start) {
        if (!arrived && !HsOurs(s)) { Log("START POINT: %s: %u is the player's own since then, it stays", when, s); return; }
        Log("START POINT: %s: %u -> the player's own %u%s", when, s, g_hs.start, HsWrite(g_hs.start) ? "" : " FAILED");
    }
    if (!g_hs.slots || !HsSlots(now)) return;
    for (int i = 0; i < HS_SLOTS; ++i) if (now[i] != g_hs.slot[i] && HsOurs(now[i])) Log("START POINT: %s: the journey's copy %d: %u -> %u%s", when, i, now[i], g_hs.slot[i], HsWriteSlot(i, g_hs.slot[i]) ? "" : " FAILED");
}
