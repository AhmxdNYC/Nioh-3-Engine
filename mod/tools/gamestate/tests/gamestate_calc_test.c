// gamestate_calc_test.c - the pure rules of the GameState tool. The last part replays random input through a copy of the mod menu's
// PauseDetect (Nioh3EngineFix/src/menu/present.h) and wants the same answers on every sample.
#include <stdio.h>
#include <stdlib.h>
#include "../gamestate_calc.h"
#include "old_pausedetect.h"

static int pass, fail;
#define CHECK(c) do { if (c) ++pass; else { ++fail; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static GsIn Quiet(uint32_t frame) { GsIn in = {1, 0, frame, 1, 0, 1, 0, 0, 0}; return in; }
static uint32_t Rnd(uint32_t* s) { *s = *s * 1664525u + 1013904223u; return *s >> 8; }

int main(void) {
    N3GameState o;
    {   // layout from the code: 3.00.x (590 / 618 / 62C) and 2.02 (588 / 610 / 624); a changed shape is refused
        uint8_t st[40] = {0}, fr[8] = {0}; GsLayout l = {0, 0};
        #define PUT(p, v) do { uint32_t x_ = (v); memcpy((p), &x_, 4); } while (0)
        PUT(st + 2, 0x594); PUT(st + 11, 0x62C); PUT(st + 21, 0x593); PUT(st + 30, 0x62C); PUT(fr + 3, 0x618);
        CHECK(GsLayoutFrom(st, fr, &l) && l.stop == 0x590 && l.frame == 0x618);
        PUT(st + 2, 0x58C); PUT(st + 11, 0x624); PUT(st + 21, 0x58B); PUT(st + 30, 0x624); PUT(fr + 3, 0x610);
        CHECK(GsLayoutFrom(st, fr, &l) && l.stop == 0x588 && l.frame == 0x610);
        PUT(st + 21, 0x58A); CHECK(!GsLayoutFrom(st, fr, &l));
        PUT(st + 21, 0x58B); PUT(st + 30, 0x628); CHECK(!GsLayoutFrom(st, fr, &l));
        PUT(st + 30, 0x624); PUT(fr + 3, 0x900); CHECK(!GsLayoutFrom(st, fr, &l));
    }
    {   // PauseHintFlags: names of either game version, junk skipped, nothing usable = the default
        CHECK(GsPauseSetting("58B 58C") == 0x18 && GsPauseSetting("593,594") == 0x18 && GsPauseSetting("58d") == 0x20);
        CHECK(GsPauseSetting(" 0x58A ; 58B") == 0x0C && GsPauseSetting("588 595 58E 58F 596 7") == 0x21);
        CHECK(GsPauseSetting("") == 0x18 && GsPauseSetting("none") == 0x18 && GsPauseSetting("FFFFFFFFFFFFFFFFFFFF") == 0x18);
    }
    {   // unknown is not "none"
        GsMem m = {0}; GsIn in = {0}; in.blocks = -1;
        GsStep(&m, &in, N3GS_STOP_PAUSED, 1000, &o);
        CHECK(o.known == 0 && o.on == 0 && o.reason == N3GS_REASON_UNKNOWN && o.stop_flags == -1 && o.input_blocks == -1);
        in = Quiet(1); in.menuOk = 0;
        GsStep(&m, &in, N3GS_STOP_PAUSED, 1016, &o);
        CHECK(o.reason == N3GS_REASON_UNKNOWN && (o.known & N3GS_LOADING) && !(o.known & N3GS_MENU));
        in.flags = 4; in.frame = 2;  // a load is seen even when the menu signal is missing
        GsStep(&m, &in, N3GS_STOP_PAUSED, 1032, &o);
        CHECK(o.reason == N3GS_REASON_LOADING);
        in = Quiet(3);
        GsStep(&m, &in, N3GS_STOP_PAUSED, 1048, &o);
        CHECK(o.reason == N3GS_REASON_NONE && o.on == 0 && o.stop_flags == 0);
        GsUnknown(&o); CHECK(o.reason == -1 && o.stop_flags == -1 && o.input_blocks == -1 && !o.known && !o.samples);
    }
    {   // debounce edges
        GsMem m = {0}; GsIn in = Quiet(1); in.menuNow = 1; uint64_t t = 5000;
        GsStep(&m, &in, 0x18, t, &o); CHECK(!(o.on & N3GS_MENU) && (o.on & N3GS_MENU_NOW));
        GsStep(&m, &in, 0x18, t + 119, &o); CHECK(!(o.on & N3GS_MENU));
        GsStep(&m, &in, 0x18, t + 120, &o); CHECK((o.on & N3GS_MENU) && o.reason == N3GS_REASON_MENU);
        in.menuNow = 0;
        GsStep(&m, &in, 0x18, t + 269, &o); CHECK((o.on & N3GS_MENU) && !(o.on & N3GS_MENU_NOW));
        GsStep(&m, &in, 0x18, t + 270, &o); CHECK(!(o.on & N3GS_MENU) && o.reason == N3GS_REASON_NONE);
    }
    {   // a stop counts after 250 ms, only while frames advance, never with a system stop
        GsMem m = {0}; GsIn in = Quiet(0); in.flags = 8; uint64_t t = 9000;
        for (int i = 0; i <= 15; ++i, t += 16) { in.frame++; GsStep(&m, &in, 0x18, t, &o); }
        CHECK(!(o.on & N3GS_PAUSED));
        for (int i = 0; i < 2; ++i, t += 16) { in.frame++; GsStep(&m, &in, 0x18, t, &o); }
        CHECK((o.on & N3GS_PAUSED) && o.reason == N3GS_REASON_PAUSED && !(o.on & N3GS_GATE_OVERLAY) && (o.on & N3GS_GATE_PAD));
        GsStep(&m, &in, 0x18, t + 400, &o); CHECK(!(o.on & N3GS_PAUSED));  // frames stopped
        in.frame++; in.flags = 9;
        for (int i = 0; i < 40; ++i, t += 16) { in.frame++; GsStep(&m, &in, 0x18, t + 400, &o); }
        CHECK(!(o.on & N3GS_PAUSED) && o.stop_flags == 9);
    }
    {   // control-off: bit 0 only; input blocks
        GsMem m = {0}; GsIn in = Quiet(1); in.ctlMask = 0x1800; uint64_t t = 100;
        GsStep(&m, &in, 0x18, t, &o); GsStep(&m, &in, 0x18, t + 500, &o);
        CHECK(!(o.on & (N3GS_CONTROL_OFF | N3GS_CONTROL_NOW)) && o.control_mask == 0x1800);
        in.ctlMask = 0x2905; in.blocks = 2; in.stickBlock = 1;
        GsStep(&m, &in, 0x18, t + 600, &o); GsStep(&m, &in, 0x18, t + 720, &o);
        CHECK((o.on & N3GS_CONTROL_OFF) && (o.on & N3GS_STICK_SCREEN) && o.input_blocks == 2 && o.reason == N3GS_REASON_NONE);
    }
    {   // the search: nothing before a hit, two equal rounds or all sites end it, every site gets its turn as the probe
        GsSearch s = {0, 0};
        CHECK(!GsSearchDone(&s, 0, 11) && !GsSearchDone(&s, 0, 11));
        CHECK(!GsSearchDone(&s, 4, 11) && !GsSearchDone(&s, 10, 11) && GsSearchDone(&s, 10, 11));
        s.lastFound = 0; CHECK(GsSearchDone(&s, 11, 11));
        int seen = 0; for (s.round = 0; s.round < 11; ++s.round) seen |= 1 << GsSearchProbe(&s, 11);
        CHECK(seen == (1 << 11) - 1);
    }
    {   // same results as the old code: 60 sessions x 20000 samples, signals held for a random while, random frame times
        long bad = 0, paused = 0, menus = 0, loads = 0;
        for (uint32_t ses = 0; ses < 60; ++ses) {
            uint32_t r = 77 + ses * 7919; Old old = {0}; GsMem m = {0};
            const uint8_t mask = ses % 5 == 4 ? (uint8_t)(1 + Rnd(&r) % 63) : 0x18;
            uint64_t t = 1000 + Rnd(&r) % 100000; GsIn in = Quiet(Rnd(&r) % 3);
            for (int i = 0; i < 20000; ++i) {
                t += Rnd(&r) % 97 == 0 ? Rnd(&r) % 600 : Rnd(&r) % 34;
                if (Rnd(&r) % 12) in.frame++;
                if (Rnd(&r) % 25 == 0) in.flags = Rnd(&r) % 3 ? (uint8_t)((Rnd(&r) % 4) << 3) : (uint8_t)(Rnd(&r) & 0x3F);
                if (Rnd(&r) % 20 == 0) in.menuNow = !in.menuNow;
                if (Rnd(&r) % 20 == 0) in.ctlMask = Rnd(&r) % 2 ? 0 : Rnd(&r) & 0x3FFF;
                if (Rnd(&r) % 200 == 0) in.flagsOk = !in.flagsOk;
                if (Rnd(&r) % 900 == 0) in.menuOk = !in.menuOk;
                if (Rnd(&r) % 200 == 0) in.ctlOk = !in.ctlOk;
                OldStep(&old, in.flagsOk, in.flags, in.frame, in.menuOk, in.menuNow, in.ctlOk, in.ctlMask, mask, t);
                GsStep(&m, &in, mask, t, &o);
                const int same = (o.reason > 0 ? o.reason : 0) == old.reason && !(o.on & N3GS_GATE_PAD) == !old.gameMenuOpen &&
                    !(o.on & N3GS_GATE_OVERLAY) == !old.ovMenuGate && !(o.on & N3GS_CONTROL_OFF) == !old.ctlOff &&
                    !(o.on & N3GS_PAUSED) == !old.stopPaused && !(o.on & N3GS_MENU) == !old.menuShown && !(o.on & ~o.known);
                bad += !same; paused += old.stopPaused; menus += old.menuShown; loads += old.reason == 3;
            }
        }
        CHECK(bad == 0);
        CHECK(paused > 1000 && menus > 1000 && loads > 1000);  // the replay reached every state
    }
    printf("gamestate_calc_test: %d passed, %d failed\n", pass, fail);
    return fail != 0;
}
