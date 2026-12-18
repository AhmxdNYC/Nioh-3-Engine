// style_dodge_near.h: Samurai Dodge! distance rule and the late sidestep (human 2026-12-04).
#include <stdio.h>
#include "../../style_meter/style_dodge_near.h"
static int g_checks;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } ++g_checks; } while (0)
#define DT 16.7

// Runs: idle ticks standing at x0 with the boss at bossCm, then a window of winTicks; the player moves vx cm per tick from moveAt
// (tick index from the start, negative = before the window). Returns the close output.
static SmDnOut Run(float bossCm, int preTicks, int winTicks, int moveFrom, float vx) {
    SmDn s; SmDnCfg c; SmDnCfgDefaults(&c); SmDnReset(&s); SmDnOut o = {0};
    double t = 0; float x = 0.f;
    for (int i = -preTicks; i <= winTicks; ++i) {
        if (i >= moveFrom) x += vx;
        const int open = i >= 0 && i < winTicks;
        SmDnStep(&s, &c, t, open, 1, x, 0.f, bossCm, &o);
        if (o.closed) return o;
        t += DT;
    }
    o.closed = 0; return o;
}

int main(void) {
    SmDnOut o;
    // close boss, the player stands still: near, not stepped
    o = Run(200.f, 60, 20, 1000, 0.f); CHECK(o.closed && o.isNear && !o.stepped);
    // human 2026-12-05: I-Frame Dodge! distance (DodgeIFrameNearCm 150) is its own, tighter rule
    o = Run(140.f, 60, 20, 1000, 0.f); CHECK(o.closed && o.isNear && o.ifrNear);
    o = Run(200.f, 60, 20, 1000, 0.f); CHECK(o.closed && o.isNear && !o.ifrNear);
    o = Run(-1.f, 60, 20, 1000, 0.f); CHECK(o.closed && o.ifrNear);
    // far boss (6 m): not near
    o = Run(600.f, 60, 20, 1000, 0.f); CHECK(o.closed && !o.isNear);
    // late sidestep: starts moving 5 ticks before the window, 15 cm per tick -> well over 1 m by the close
    o = Run(200.f, 60, 20, -5, 15.f); CHECK(o.closed && o.isNear && o.stepped && o.step >= 100.f);
    // left the spot long before (moving from 60 ticks before, stopped? no: keeps moving) -> still stepped (moving through the window)
    o = Run(200.f, 60, 20, -60, 15.f); CHECK(o.stepped);
    // a tiny shuffle (2 cm per tick) is not a step
    o = Run(200.f, 60, 20, -5, 2.f); CHECK(o.closed && !o.stepped);
    // no boss distance known at all: near (old rule)
    o = Run(-1.f, 60, 20, 1000, 0.f); CHECK(o.closed && o.isNear && o.minD < 0.f);
    // the boss was close just before the window (the lead), then the player got far: still near
    {   SmDn s; SmDnCfg c; SmDnCfgDefaults(&c); SmDnReset(&s); double t = 0;
        for (int i = 0; i < 60; ++i) { SmDnStep(&s, &c, t, 0, 1, 0.f, 0.f, i < 55 ? 900.f : 250.f, &o); t += DT; }
        for (int i = 0; i < 10; ++i) { SmDnStep(&s, &c, t, 1, 1, 0.f, 0.f, 900.f, &o); t += DT; }
        SmDnStep(&s, &c, t, 0, 1, 0.f, 0.f, 900.f, &o); CHECK(o.closed && o.isNear && o.minD == 250.f);
    }
    // nearCm 0 = no distance rule; stepCm 0 = never stepped
    {   SmDn s; SmDnCfg c; SmDnCfgDefaults(&c); c.nearCm = 0; c.stepCm = 0; SmDnReset(&s); double t = 0;
        for (int i = 0; i < 20; ++i) { SmDnStep(&s, &c, t, i >= 5 && i < 15, 1, (float)i * 30.f, 0.f, 3000.f, &o); t += DT; if (o.closed) break; }
        CHECK(o.closed && o.isNear && !o.stepped);
    }
    // the window opens on the very first tick (no history): the first position is the start
    {   SmDn s; SmDnCfg c; SmDnCfgDefaults(&c); SmDnReset(&s); double t = 0;
        for (int i = 0; i < 10; ++i) { SmDnStep(&s, &c, t, i < 9, 1, (float)i * 20.f, 0.f, 100.f, &o); t += DT; }
        CHECK(o.closed && o.isNear && o.stepped && o.step >= 160.f);
    }
    printf("PASS style_dodge_near (%d checks)\n", g_checks);
    return 0;
}
