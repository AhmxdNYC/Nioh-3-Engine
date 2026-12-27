// ew_restore_test.c - Extra Weapons switched off: weapon 1 is back in game slot 1 and weapon 2 in game slot 2, whatever the moment. The mod's own tick
// (extra_weapons_game.h, EwTick) runs on a made-up inventory with a made-up clock; the equip routine behaves like the game's (one slot, one weapon, the
// marks in the bag). Also: weapons 1 / 2 are read as soon as it is on, with a menu open too, and the page's snapshot shows them.
//   ew_restore_test                 everything
//   ew_restore_test start ...       (it calls itself) one start of the game with these settings and slots
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#define N3T_API static
static int bad, n, g_verbose;
#define CHECK(c) do { ++n; if (!(c)) { if (++bad < 40) { printf("FAIL %d: %s [%s]\n", __LINE__, #c, g_what); } } } while (0)
static char g_what[200];
static void Log(const char* f, ...) { if (!g_verbose) return; va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); }
// ---- the game: one bag, 17 slots per style, the player
static uint8_t* g_inv; static uint8_t g_pc[0x3000], g_pl[0x1200], g_ti[0x1200], g_db[0x100], g_rowS[0x100], g_rowN[0x100], g_pmO[0x40], g_gs[8];
static uint64_t g_ctx, g_plP, g_dbP, g_pmP;
static DWORD g_now = 100000; static int g_menuOpen, g_trip, g_pad, g_equips, g_refuse;
static uintptr_t B = 0x1000;
static uint32_t Grva(uint32_t r) { return r; }
static uintptr_t GrFn(uint32_t r) { (void)r; return 0; }
static int Rd64(uint64_t a, uint64_t* o) { if (a < 0x10000) return 0; memcpy(o, (const void*)(uintptr_t)a, 8); return 1; }
static int GrRd64(uint32_t r, uint64_t* o) { (void)r; *o = (uint64_t)(uintptr_t)&g_ctx; return 1; }
static const uint8_t* GameState(void) { return g_gs; }
static int GateMenuOpen(void) { return g_menuOpen; }
static int EwModTrip(void);
static uint32_t IhReadAction(uint64_t c) { (void)c; return 0; }
static void DrForceNative(uint64_t c, uint32_t i) { (void)c; (void)i; }
static void PSkip_Off(const char* a, const char* b, const char* c) { (void)a; (void)b; (void)c; }
typedef struct { int b; } SmPadPoll;
enum { N3IN_PAD_SHARED };
static void N3PadRead(SmPadPoll* p, int w) { (void)w; p->b = g_pad; }
static const char* N3InputWhy(void) { return 0; }
static void SmPadOr(SmPadPoll* p, uint16_t* b, uint8_t* l, uint8_t* r) { *b = (uint16_t)p->b; *l = *r = 0; }
static DWORD TestTick(void) { return g_now; }
#define GetTickCount TestTick
static int g_noIni;  // the thousands of moments: without the file, it is slow
static BOOL TestWrite(const char* s, const char* k, const char* v, const char* f) { return g_noIni || WritePrivateProfileStringA(s, k, v, f); }
#define WritePrivateProfileStringA TestWrite
static int g_third, g_place[2];  // what the game's weapon display is told (wd_game.h)
static void WdSet(int third, int a, int b) { g_third = third != 0; g_place[0] = a; g_place[1] = b; }
#include "../extra_weapons_game.h"
static int EwModTrip(void) { return EwTripPart(g_trip); }  // g_trip: what the Trips tool says (N3TRIP_KEEPGEAR_*)

#define NB 12u  // bag: 0..5 Samurai weapons, 6..10 Ninja weapons, 11 armour
static uint32_t* SlotP(int s, int j) { return (uint32_t*)(g_inv + 0x23B630 + (s * 17 + j) * 4); }
static uint32_t* MarkP(int s, uint32_t i) { return (uint32_t*)(g_inv + 0x10 + (uint64_t)i * 0xF0 + 0xE8 + s * 4); }
static uint64_t RowOf(uint64_t t, uint32_t id) { (void)t; return (uint64_t)(uintptr_t)(id < 0x200 ? g_rowS : id < 0x300 ? g_rowN : g_pmO); }
static void Wear(int s, int j, uint32_t i) {
    const uint32_t old = *SlotP(s, j);
    if (old < NB) *MarkP(s, old) = 0x11;
    if (i < NB) *MarkP(s, i) = (uint32_t)j;
    *SlotP(s, j) = i;
}
static void Equip(uint64_t ctx, int slot, int idx, uint64_t z, int set, int notify) {
    (void)z; (void)notify; ++g_equips;
    CHECK(ctx == (uint64_t)(uintptr_t)&g_ctx && idx >= 0 && idx < (int)NB && (slot == 0 || slot == 1));
    CHECK(!g_gs[2] && !g_gs[3] && !g_menuOpen && g_trip != N3TRIP_KEEPGEAR_HANDS_OFF && *(int32_t*)(g_pmO + 0x34) == 0);   // never in a menu, a load, online or with things that are not his
    CHECK(*SlotP(set, 1 - slot) != (uint32_t)idx && *MarkP(set, (uint32_t)idx) == 0x11);  // never a weapon that is worn
    if (g_refuse) return;
    Wear(set, slot, (uint32_t)idx);
}
static void Bag(int who) {  // who 1 = another character: the same kinds of weapons, other ones
    for (uint32_t i = 0; i < NB; ++i) {
        uint8_t* r = g_inv + 0x10 + (uint64_t)i * 0xF0;
        *(uint16_t*)r = (uint16_t)(i == 11 ? 0x300 : i < 6 ? 0x100 + i : 0x200 + i); *(uint64_t*)(r + 0x28) = 1000u * (unsigned)(who + 1) + i;
        *MarkP(0, i) = *MarkP(1, i) = 0x11;
    }
}
static void Game(void) {
    g_inv = (uint8_t*)VirtualAlloc(0, 0x240000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    g_ctx = (uint64_t)(uintptr_t)g_inv; g_plP = (uint64_t)(uintptr_t)g_ti; g_dbP = (uint64_t)(uintptr_t)g_db; g_pmP = (uint64_t)(uintptr_t)g_pmO;
    *(uint64_t*)(g_ti + 0x11B0) = (uint64_t)(uintptr_t)g_pl; *(uint64_t*)(g_pl + 0x3A0) = (uint64_t)(uintptr_t)g_pc; *(uint64_t*)(g_db + 0x68) = 0x20000;
    *(uint32_t*)(g_rowS + 0x58) = *(uint32_t*)(g_rowN + 0x58) = 1; *(uint32_t*)(g_rowS + 0xB0) = 1u << 11; *(uint32_t*)(g_rowN + 0xB0) = 1u << 12;
    memset(g_inv + 0x23B630, 0xFF, 34 * 4);
    *(uint64_t*)(g_inv + 0x927D0) = NB;
    Bag(0);
    g_ew_gPlayer = (uint64_t)(uintptr_t)&g_plP; g_ew_plOff = 0x11B0; g_ew_gDb = (uint64_t)(uintptr_t)&g_dbP; g_ew_gPm = (uint64_t)(uintptr_t)&g_pmP;
    g_ew_fnRow = (uintptr_t)RowOf; g_ew_fnEquip = (uintptr_t)Equip; g_ew_status = 0; g_ew_flOn = 0; g_ew_nnames = 0;
}
static int Style(void) { return *(int32_t*)(g_pc + 0x2470); }
static void SetStyle(int s) { *(int32_t*)(g_pc + 0x2470) = s; *(int32_t*)(g_inv + 0x23B62C) = s; }
static int Hand(void) { return g_pc[Style() * 0xF70 + 0x14F8] ? 0 : 1; }
static void SetHand(int j) { g_pc[Style() * 0xF70 + 0x14F8] = j == 0; }
static void Run(int ms) { for (; ms > 0; ms -= 10) { g_now += 10; EwTick(); } }
static int Is(int s, uint32_t a, uint32_t b) { return *SlotP(s, 0) == a && *SlotP(s, 1) == b; }
static int IniInt(const char* k) { return (int)GetPrivateProfileIntA("ExtraWeapons", k, -7, g_ew_ini); }
static void Pick(int s, uint32_t i) { CHECK(Nioh3Training_EwSetRing(s, 2, (int)i) == 1); Run(100); CHECK(!g_ew_reqOn); }
static void Press(void) {  // Direct: RB + d-pad up; the mod loads weapon 3 into the put-away slot, then the game's swap comes
    g_pad = 0x0201; Run(60); g_pad = 0; Run(60);
}
static void Off(void) {  // and everything that has to be true afterwards
    g_ew_on = 0;
}
static void Fresh(uint32_t a, uint32_t b, int hand) {  // it is off, nothing pending, the player wears a and b
    Off(); g_refuse = 0; g_menuOpen = g_trip = 0; g_gs[3] = 0; *(int32_t*)(g_pmO + 0x34) = 0; Run(12000);
    CHECK(!g_ew_restore[0] && !g_ew_restore[1] && g_ew_home[0] == 0 && g_ew_home[1] == 0);
    Wear(0, 0, EW_NONE); Wear(0, 1, EW_NONE); Wear(0, 0, a); Wear(0, 1, b); SetHand(hand); g_ew_ctrl = 0;
}
static EwSnap g_sn;
static EwSnap* Snap(void) { Nioh3Training_EwSnapshot(&g_sn, sizeof g_sn); Run(400); CHECK(Nioh3Training_EwSnapshot(&g_sn, sizeof g_sn) == 1); return &g_sn; }

static void AllMoments(void) {
    static const int gap[] = {0, 30, 60, 130, 160, 300, 700};
    for (int ctrl = 0; ctrl < 2; ++ctrl) for (int hand = 0; hand < 2; ++hand) for (int third = 0; third < 2; ++third) for (int swaps = 0; swaps < 8; ++swaps)
        for (int g = 0; g < 7; ++g) for (int late = -1; late < 2600; late += late < 0 ? 1 : 350) {
            snprintf(g_what, sizeof g_what, "ctrl %d hand %d third %d swaps %d gap %d switch after off %d", ctrl, hand, third, swaps, gap[g], late);
            Fresh(0, 1, hand);
            g_ew_ctrl = ctrl; g_ew_on = 1; Run(60);
            Pick(0, third ? 2 : EW_NONE); Run(400);
            for (int k = 0; k < swaps; ++k) {
                if (ctrl && third && k % 3 != 2) Press();
                SetHand(1 - Hand()); Run(k == swaps - 1 ? gap[g] : 400);
            }
            Off();
            if (late >= 0) { Run(late); SetHand(1 - Hand()); }  // the player switches weapons while they are put back
            Run(9000);
            CHECK(Is(0, 0, 1)); CHECK(!g_ew_restore[0] && g_ew_home[0] == 0);
        }
    CHECK(g_equips > 1000);
}
static void AllSlots(void) {  // every arrangement of the two slots, reached or not, with every weapon in hand
    static const uint32_t all[] = {0, 1, 2, 3, EW_NONE};
    for (int a = 0; a < 5; ++a) for (int b = 0; b < 5; ++b) for (int hand = 0; hand < 2; ++hand) for (int third = 0; third < 2; ++third) {
        if (a == b && a != 4) continue;
        if (a == 3 || b == 3) continue;  // 3 = put there by the player: below
        snprintf(g_what, sizeof g_what, "slots %d %d hand %d third %d", (int)all[a], (int)all[b], hand, third);
        Fresh(0, 1, hand); g_ew_on = 1; Run(100); Pick(0, third ? 2 : EW_NONE); Run(300);
        Wear(0, 0, EW_NONE); Wear(0, 1, EW_NONE); Wear(0, 0, all[a]); Wear(0, 1, all[b]);
        g_ew_loaded[0][0] = g_ew_loaded[0][1] = third ? -1 : -2 - 2;
        Off(); Run(9000);
        CHECK(Is(0, 0, 1));
    }
}
static void Special(void) {
    // both styles: the other one goes back when the player is in it
    snprintf(g_what, sizeof g_what, "both styles");
    Fresh(0, 1, 0); SetStyle(1); Wear(1, 0, 6); Wear(1, 1, 7); SetHand(0); SetStyle(0);
    g_ew_on = 1; Run(100); Pick(0, 2); Pick(1, 8);
    SetHand(1); Run(400); SetHand(0); Run(400); CHECK(Is(0, 2, 0));
    SetStyle(1); Run(300); SetHand(1); Run(400); SetHand(0); Run(400); CHECK(Is(1, 8, 6));
    Off(); Run(9000); CHECK(Is(1, 6, 7) && Is(0, 2, 0) && g_ew_restore[0] && IniInt("RestoreSamurai") == 1 && IniInt("HomeNinja") == 0);
    SetStyle(0); Run(9000); CHECK(Is(0, 0, 1) && !g_ew_restore[0] && IniInt("RestoreSamurai") == 0 && IniInt("HomeSamurai") == 0);
    // a menu, online or a trip: it waits, then it does it
    for (int w = 0; w < 4; ++w) {
        snprintf(g_what, sizeof g_what, "wait %d", w);
        Fresh(0, 1, 0); g_ew_on = 1; Run(100); Pick(0, 2); SetHand(1); Run(400); SetHand(0); Run(400); CHECK(Is(0, 2, 0));
        if (w == 0) g_menuOpen = 1; else if (w == 1) g_gs[3] = 1; else if (w == 2) *(int32_t*)(g_pmO + 0x34) = 1; else g_trip = N3TRIP_KEEPGEAR_HANDS_OFF;
        Off(); Run(9000); CHECK(Is(0, 2, 0) && g_ew_restore[0]);
        g_menuOpen = g_trip = 0; g_gs[3] = 0; *(int32_t*)(g_pmO + 0x34) = 0;
        Run(9000); CHECK(Is(0, 0, 1));
    }
    // on again before it was done, off again
    for (int t = 0; t < 4000; t += 150) {
        snprintf(g_what, sizeof g_what, "off, on after %d, off", t);
        Fresh(0, 1, 0); g_ew_on = 1; Run(100); Pick(0, 2); SetHand(1); Run(400); SetHand(0); Run(400); SetHand(1); Run(400); CHECK(Is(0, 1, 0));
        Off(); Run(t); g_ew_on = 1; Run(500); SetHand(1 - Hand()); Run(400); CHECK(*SlotP(0, 0) < 3 && *SlotP(0, 1) < 3);
        Off(); Run(9000); CHECK(Is(0, 0, 1));
    }
    // weapon 3 picked anew while the old one is in your hands, then off at once
    snprintf(g_what, sizeof g_what, "weapon 3 changed in hand");
    Fresh(0, 1, 0); g_ew_on = 1; Run(100); Pick(0, 2); SetHand(1); Run(400); SetHand(0); Run(400); CHECK(Is(0, 2, 0)); Pick(0, 3); Off(); Run(9000); CHECK(Is(0, 0, 1));
    // weapon 3 taken out of the list while it is in your hands
    Fresh(0, 1, 0); g_ew_on = 1; Run(100); Pick(0, 2); SetHand(1); Run(400); SetHand(0); Run(400); Pick(0, EW_NONE); Off(); Run(9000); CHECK(Is(0, 0, 1));
    // the player puts another weapon into slot 1 himself: that is weapon 1 then, before and after switching off
    snprintf(g_what, sizeof g_what, "the player's own change");
    Fresh(0, 1, 0); g_ew_on = 1; Run(100); Pick(0, 2); Wear(0, 0, 4); Run(500); Off(); Run(9000); CHECK(Is(0, 4, 1));
    Fresh(0, 1, 0); g_ew_on = 1; Run(100); Pick(0, 2); Run(400); Off(); Run(200); Wear(0, 0, 4); Run(9000); CHECK(Is(0, 4, 1));
    // switched on again later: weapons 1 and 2 are what he wears now, not the old list; weapon 3 stays
    snprintf(g_what, sizeof g_what, "new weapons between two times");
    Fresh(0, 1, 0); g_ew_on = 1; Run(100); Pick(0, 2); Run(400); Fresh(4, 5, 1); g_ew_on = 1; Run(100);
    CHECK(Snap()->ringIdx[0][0] == 4 && g_sn.ringIdx[0][1] == 5 && g_sn.ringIdx[0][2] == 2); CHECK(Is(0, 2, 5)); SetHand(0); Run(400); CHECK(Is(0, 2, 4)); SetHand(1); Run(400); CHECK(Is(0, 5, 4));
    Off(); Run(9000); CHECK(Is(0, 4, 5));
    // weapon 1 sold meanwhile: weapon 2 still goes back, slot 1 keeps a real weapon
    snprintf(g_what, sizeof g_what, "weapon 1 gone");
    Fresh(0, 1, 0); g_ew_on = 1; Run(100); Pick(0, 2); SetHand(1); Run(400); SetHand(0); Run(400); SetHand(1); Run(400); CHECK(Is(0, 1, 0));
    Wear(0, 1, 2); *(uint16_t*)(g_inv + 0x10) = 0x300; Off(); Run(9000); CHECK(*SlotP(0, 1) == 1 && *SlotP(0, 0) == 2); Bag(0); *MarkP(0, 2) = 0; *MarkP(0, 1) = 1;
    // another character: nothing is touched; back with the right one: done
    snprintf(g_what, sizeof g_what, "another character");
    Fresh(0, 1, 0); g_ew_on = 1; Run(100); Pick(0, 2); SetHand(1); Run(400); SetHand(0); Run(400); CHECK(Is(0, 2, 0));
    Off(); Run(100); Bag(1); *SlotP(0, 0) = *SlotP(0, 1) = EW_NONE; Wear(0, 0, 3); Wear(0, 1, 4); { const int e = g_equips; Run(20000); CHECK(g_equips == e && Is(0, 3, 4) && g_ew_restore[0]); }
    Bag(0); *SlotP(0, 0) = *SlotP(0, 1) = EW_NONE; Wear(0, 0, 2); Wear(0, 1, 0); Run(9000); CHECK(Is(0, 0, 1));
    // the game refuses for a while: kept, tried again at the next switch
    snprintf(g_what, sizeof g_what, "refused");
    Fresh(0, 1, 0); g_ew_on = 1; Run(100); Pick(0, 2); SetHand(1); Run(400); SetHand(0); Run(400); g_refuse = 1; Off(); Run(20000);
    CHECK(Is(0, 2, 0) && g_ew_restore[0] && g_ew_status == 0 && IniInt("RestoreSamurai") == 1); { const int e = g_equips; Run(20000); CHECK(g_equips == e); }
    g_refuse = 0; g_ew_on = 1; Run(500); Off(); Run(9000); CHECK(Is(0, 0, 1));
    // Direct: off right after the press, weapon 3 is only loaded
    snprintf(g_what, sizeof g_what, "press, then off");
    Fresh(0, 1, 0); g_ew_ctrl = 1; g_ew_on = 1; Run(100); Pick(0, 2); Run(400); Press(); CHECK(Is(0, 0, 2)); Off(); Run(9000); CHECK(Is(0, 0, 1));
}
static void Shown(int s) {  // the game's weapon display: three diamonds, and the lit one is the weapon in hand
    static const uint32_t bag[2][3] = {{0, 1, 2}, {6, 7, 8}};
    const int j = Hand(), p = g_place[j] < 0 ? j : g_place[j];  // not looked at yet: the row of the slot (WdPlace)
    CHECK(g_third && p < 3 && bag[s][p] == *SlotP(s, j) && (g_place[0] < 0 || g_place[0] != g_place[1]));
}
static void Display(void) {
    snprintf(g_what, sizeof g_what, "display");
    Fresh(0, 1, 0); CHECK(!g_third); g_ew_on = 1; Run(100); Pick(0, EW_NONE); CHECK(!g_third);  // no weapon 3: the game's two
    SetStyle(1); Wear(1, 0, 6); Wear(1, 1, 7); SetHand(0); SetStyle(0); Pick(0, 2); Pick(1, 8); Run(100);
    int seen = 0;
    for (int s = 0; s < 2; ++s) {
        SetStyle(s); Run(100);
        for (int k = 0; k < 7; ++k) { Shown(s); seen |= 1 << (g_place[Hand()] + 3 * s); SetHand(1 - Hand()); Run(60); Shown(s); Run(400); }
    }
    CHECK(seen == 0x3F);
    SetStyle(0); g_ew_ctrl = 1; Run(400);  // Direct: right from the press, and in every step after it
    for (int k = 0; k < 6; ++k) { if (k % 3 == 0) Press(); Shown(0); SetHand(1 - Hand()); Run(60); Shown(0); Run(400); Shown(0); }
    g_menuOpen = 1; Run(2000); Shown(0); g_menuOpen = 0; g_ew_ctrl = 0; Run(400);
    Pick(0, 3); Run(100); CHECK(g_third); Pick(0, EW_NONE); Run(100); CHECK(!g_third);  // changed, taken out
    Pick(0, 2); Run(100); CHECK(g_third); Off(); Run(100); CHECK(!g_third); Run(9000);
    CHECK(Is(0, 0, 1)); SetStyle(1); Run(9000); SetStyle(0); Fresh(0, 1, 0);
}
static void Two(void) { CHECK(!g_third); }  // the game's own two diamonds
static void Load(int ms) { g_gs[2] = 1; Run(ms); g_gs[2] = 0; }
static void Hold(int p) { for (int k = 0; k < 4 && EwFind((const uint32_t[]){0, 1, 2}, *SlotP(0, Hand())) != p; ++k) { SetHand(1 - Hand()); Run(400); } CHECK(*SlotP(0, Hand()) == (uint32_t)p); }
static int Keys(void) { return g_ew_key[0][0].idx == 0 && g_ew_key[0][1].idx == 1 && g_ew_key[0][2].idx == 2 && g_ew_key[0][0].serial == 1000 && g_ew_key[0][2].serial == 1002; }
static int IniKeys(void) {
    for (int p = 0; p < 3; ++p) { char k[16], v[64]; EwKey e; snprintf(k, sizeof k, "Samurai%d", p + 1); GetPrivateProfileStringA("ExtraWeapons", k, "", v, sizeof v, g_ew_ini); if (!EwKeyParse(v, &e) || e.serial != 1000u + p) return 0; }
    return IniInt("HomeSamurai") == 1;
}
static void Cycle(void) { int seen = 0; for (int k = 0; k < 6; ++k) { SetHand(1 - Hand()); Run(400); Shown(0); seen |= 1 << g_place[Hand()]; } CHECK(seen == 7); }
static void Begin(int p) { Fresh(0, 1, 0); g_ew_on = 1; Run(100); Pick(0, 2); Run(400); Hold(p); }
static void Leave(void) { g_trip = N3TRIP_KEEPGEAR_NONE; Run(400); CHECK(Keys() && IniKeys()); Cycle(); Off(); Run(9000); CHECK(Is(0, 0, 1)); }
static void Trips(void) {
    static const int gap[] = {0, 10, 50, 60, 90, 130, 200, 500, 1100};
    for (int p = 0; p < 3; ++p) {
        // Boss Rush, Training, a dojo: his own bag. All three weapons work, through a death (a load) too, and Leave may come at any moment
        for (int v = N3TRIP_KEEPGEAR_TRIP; v <= N3TRIP_KEEPGEAR_GEAR_ONLY; ++v) for (int g = 0; g < 9; ++g) for (int ctrl = 0; ctrl < 2; ++ctrl) {
            snprintf(g_what, sizeof g_what, "trip %d with weapon %d, leave after %d, ctrl %d", v, p + 1, gap[g], ctrl);
            Begin(p); g_trip = v; Load(700); Run(400); Cycle(); Load(3000); Run(400); Cycle();
            g_ew_ctrl = ctrl; Run(400); if (ctrl) Press(); SetHand(1 - Hand()); Run(gap[g]);
            Load(1500); g_ew_ctrl = 0; Leave();
        }
        // the game puts his things away (a lesson, Roguelike) and gives others, one of them in weapon 3's place in the bag: none of it is touched or kept
        for (int g = 0; g < 9; ++g) {
            snprintf(g_what, sizeof g_what, "foreign weapons, came with weapon %d, %d ms after a switch", p + 1, gap[g]);
            Begin(p); SetHand(1 - Hand()); Run(gap[g]);
            const uint32_t a = *SlotP(0, 0), b = *SlotP(0, 1); const int hand = Hand();
            g_trip = N3TRIP_KEEPGEAR_HANDS_OFF; Bag(1); *SlotP(0, 0) = *SlotP(0, 1) = EW_NONE; Wear(0, 0, g & 1 ? 2 : 3); Wear(0, 1, 4);
            { const int e = g_equips; for (int k = 0; k < 6; ++k) { SetHand(1 - Hand()); Run(300); Two(); } g_menuOpen = 1; Run(300); Two();
              if (g == 3) { g_ew_on = 0; Run(3000); g_ew_on = 1; }
              Nioh3Training_EwSnapshot(&g_sn, sizeof g_sn); Run(400); Nioh3Training_EwSnapshot(&g_sn, sizeof g_sn); CHECK(!g_sn.ok && g_sn.status == EW_SNAP_AWAY);
              CHECK(Nioh3Training_EwSetRing(0, 2, 5) == 1); Run(100); CHECK(!g_ew_reqOn); g_menuOpen = 0; Run(3000); CHECK(g_equips == e && Is(0, g & 1 ? 2 : 3, 4)); }
            CHECK(Keys() && IniKeys());
            Load(500); Bag(0); *SlotP(0, 0) = *SlotP(0, 1) = EW_NONE; Wear(0, 0, a); Wear(0, 1, b); SetHand(hand);
            Leave();
        }
        // a run with his own weapons (Boss run): they work, he may change them, and at the end the save from before it is there again
        for (int w = 0; w < 6; ++w) {
            snprintf(g_what, sizeof g_what, "own run %d with weapon %d", w, p + 1);
            Begin(p); const uint32_t a = *SlotP(0, 0), b = *SlotP(0, 1);
            g_trip = N3TRIP_KEEPGEAR_HANDS_OFF; Run(2000); SetHand(1 - Hand()); Run(2000); Two(); CHECK(Is(0, a, b)); Load(500); SetHand(1 - Hand());
            g_trip = N3TRIP_KEEPGEAR_OWN_RUN; Run(400); Cycle();
            if (w == 1) { Wear(0, 0, 4); Run(400); Wear(0, 1, 5); Run(400); CHECK(!Keys() && IniKeys()); }  // the game's equipment menu
            if (w == 2) { Off(); Run(9000); CHECK(Is(0, 0, 1)); }
            if (w == 3) { Off(); Run(9000); Wear(0, 0, 4); g_ew_on = 1; Run(500); }
            if (w == 4) { SetHand(1 - Hand()); Run(50); }
            if (w == 5) { Load(2000); Run(400); Cycle(); }
            g_trip = N3TRIP_KEEPGEAR_HANDS_OFF; Load(2000);
            Wear(0, 0, EW_NONE); Wear(0, 1, EW_NONE); Wear(0, 0, a); Wear(0, 1, b); SetHand(0);  // his save; the game may put slot 1 in his hands
            { const int e = g_equips; Run(6000); Two(); CHECK(g_equips == e && Is(0, a, b)); }     // it is compared: nothing may move
            if (w == 2) { g_trip = 0; Run(9000); CHECK(Is(0, 0, 1) && IniInt("HomeSamurai") == 0 && IniInt("RestoreSamurai") == 0); } else Leave();
        }
        // weapon 3 picked anew in the mod menu during such a run: that stays
        snprintf(g_what, sizeof g_what, "pick in a run with weapon %d", p + 1);
        Begin(p); { const uint32_t a = *SlotP(0, 0), b = *SlotP(0, 1); g_trip = N3TRIP_KEEPGEAR_OWN_RUN; Run(400); Pick(0, 3); Run(400);
        g_trip = N3TRIP_KEEPGEAR_HANDS_OFF; Load(500); Wear(0, 0, EW_NONE); Wear(0, 1, EW_NONE); Wear(0, 0, a); Wear(0, 1, b); Run(500); g_trip = 0; Run(500);
        CHECK(g_ew_key[0][0].idx == 0 && g_ew_key[0][1].idx == 1 && g_ew_key[0][2].idx == 3); Off(); Run(9000); CHECK(Is(0, 0, 1)); }
        // switched on for the first time while a run is on: weapons 1 and 2 are read at home
        snprintf(g_what, sizeof g_what, "switched on in a run, hand %d", p & 1);
        Fresh(0, 1, p & 1); g_trip = p == 2 ? N3TRIP_KEEPGEAR_HANDS_OFF : N3TRIP_KEEPGEAR_OWN_RUN; Run(100); g_ew_on = 1; Run(500); if (p < 2) Wear(0, 0, 4); Run(500);
        g_trip = N3TRIP_KEEPGEAR_HANDS_OFF; Load(500); Wear(0, 0, EW_NONE); Wear(0, 1, EW_NONE); Wear(0, 0, 0); Wear(0, 1, 1); Run(500); g_trip = 0; Run(400);
        CHECK(g_ew_key[0][0].idx == 0 && g_ew_key[0][1].idx == 1); Off(); Run(9000); CHECK(Is(0, 0, 1));
        // online: the game's two diamonds, whichever weapon is in the slots
        snprintf(g_what, sizeof g_what, "online with weapon %d", p + 1);
        Begin(p); *(int32_t*)(g_pmO + 0x34) = 1; { const int e = g_equips; for (int k = 0; k < 4; ++k) { Run(300); Two(); SetHand(1 - Hand()); } g_menuOpen = 1; Run(200); Two(); g_menuOpen = 0; Run(200); CHECK(g_equips == e); }
        *(int32_t*)(g_pmO + 0x34) = 0; Run(400); Cycle(); Off(); Run(9000); CHECK(Is(0, 0, 1));
    }
}
static void Page(void) {
    snprintf(g_what, sizeof g_what, "page");
    Fresh(0, 1, 0);
    Snap(); CHECK(g_sn.ok == 1 && g_sn.ringIdx[0][0] == 0 && g_sn.ringIdx[0][1] == 1 && g_sn.ringId[0][0] == 0x100 && g_sn.ringState[0][0] == EW_ST_OK);  // off: what he wears
    CHECK(Nioh3Training_EwSetRing(0, 2, 1) == 1); Run(100); Snap(); CHECK(g_sn.ringIdx[0][2] != 1);  // a weapon he wears is not weapon 3
    g_gs[3] = 1; g_menuOpen = 1;  // the menu is open and the game is paused
    g_ew_on = 1; Run(60);
    CHECK(g_ew_key[0][0].id == 0x100 && g_ew_key[0][1].id == 0x101 && IniInt("HomeSamurai") == 1 && IniInt("HomeNinja") == 1);
    Snap(); CHECK(g_sn.on && g_sn.ringIdx[0][0] == 0 && g_sn.ringIdx[0][1] == 1 && g_sn.ringId[0][1] == 0x101 && g_sn.ringState[0][1] == EW_ST_OK && g_sn.ringIdx[1][0] == *SlotP(1, 0));
    Pick(0, 2); Snap(); CHECK(g_sn.ringIdx[0][2] == 2 && g_sn.ringState[0][2] == EW_ST_OK);
}
static int Start(char** a) {  // on home restore slot1 slot2 hand: the game starts like this, the list is 0, 1, 2; then it is off (or goes off) and 0, 1 are back
    snprintf(g_what, sizeof g_what, "start on %s home %s restore %s slots %s %s hand %s", a[0], a[1], a[2], a[3], a[4], a[5]);
    WritePrivateProfileStringA("ExtraWeapons", "Enabled", a[0], g_ew_ini); WritePrivateProfileStringA("ExtraWeapons", "HomeSamurai", atoi(a[1]) < 0 ? NULL : a[1], g_ew_ini);
    WritePrivateProfileStringA("ExtraWeapons", "RestoreSamurai", a[2], g_ew_ini);
    for (int p = 0; p < 3; ++p) { char k[16], v[40]; snprintf(k, sizeof k, "Samurai%d", p + 1); snprintf(v, sizeof v, "%X,%X,%d", 0x100 + p, 1000 + p, p); WritePrivateProfileStringA("ExtraWeapons", k, v, g_ew_ini); }
    Wear(0, 0, (uint32_t)atoi(a[3])); Wear(0, 1, (uint32_t)atoi(a[4])); SetHand(atoi(a[5]));
    { char ini[MAX_PATH]; strcpy(ini, g_ew_ini); EwLoadIni(ini); }
    g_ew_flOn = 0;
    const int touched = atoi(a[0]) || atoi(a[1]) == 1 || atoi(a[2]);
    Run(2000); if (atoi(a[0])) { SetHand(1 - Hand()); Run(700); } Off(); Run(9000);
    if (touched) CHECK(Is(0, 0, 1)); else CHECK(Is(0, (uint32_t)atoi(a[3]), (uint32_t)atoi(a[4])) && !g_equips);
    return bad != 0;
}
int main(int argc, char** argv) {
    char dir[MAX_PATH]; GetTempPathA(sizeof dir, dir);
    snprintf(g_ew_ini, sizeof g_ew_ini, "%sew_restore_%lu.ini", dir, GetCurrentProcessId());
    Game();
    int r;
    if (argc == 8 && !strcmp(argv[1], "start")) r = Start(argv + 2);
    else {
        g_ew_home[0] = g_ew_home[1] = 0; Wear(0, 0, 0); Wear(0, 1, 1); SetHand(0); Run(100);
        Page(); Display(); AllSlots(); Special(); Trips(); g_noIni = 1; AllMoments(); g_noIni = 0;
        static const char* const slots[] = {"0 1", "1 0", "2 1", "0 2", "2 0", "1 2", "3 0"};
        for (int on = 0; on < 2; ++on) for (int home = -1; home < 2; ++home) for (int rs = 0; rs < 2; ++rs) for (int k = 0; k < 7; ++k) for (int hand = 0; hand < 2; ++hand) {
            if ((home == 0 && (on || rs)) || (k == 6 && !(rs || home == 1))) continue;  // home 0 = the slots count as they are: AllMoments
            if (k == 6 && on) continue;  // 3 = a spare one from a restore that was cut off
            char c[600]; snprintf(c, sizeof c, "\"\"%s\" start %d %d %d %s %d\"", argv[0], on, home, rs, slots[k], hand);
            snprintf(g_what, sizeof g_what, "%s", c); CHECK(system(c) == 0);
        }
        r = bad != 0;
        printf("ew_restore_test: %d checks, %d failed, %d equips\n", n, bad, g_equips);
    }
    WritePrivateProfileStringA(NULL, NULL, NULL, g_ew_ini); DeleteFileA(g_ew_ini);
    return r;
}
