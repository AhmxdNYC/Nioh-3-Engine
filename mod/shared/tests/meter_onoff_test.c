// meter_onoff_calc.h: loaded = on, one-time migration from the old inner on/off, session latch, live toggle.
#include <stdio.h>
#include "../meter_onoff_calc.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main(void) {
    MeterOnPlan p;
    // stamp present: always on, nothing written, whatever the old inner key says
    p = MeterOnDecide(1, 0); CHECK(p.on == 1 && !p.writeModsOff && !p.writeStamp);
    p = MeterOnDecide(1, 1); CHECK(p.on == 1 && !p.writeModsOff && !p.writeStamp);
    p = MeterOnDecide(7, 0); CHECK(p.on == 1 && !p.writeModsOff && !p.writeStamp);
    // first run, old inner on: stays on, stamp written, [Mods] untouched
    p = MeterOnDecide(0, 1); CHECK(p.on == 1 && !p.writeModsOff && p.writeStamp);
    // first run, old inner off: off this session, [Mods] <Name>=0 for the next start, stamp written
    p = MeterOnDecide(0, 0); CHECK(p.on == 0 && p.writeModsOff && p.writeStamp);
    // a negative / garbage stamp counts as missing
    p = MeterOnDecide(-1, 0); CHECK(p.on == 0 && p.writeModsOff && p.writeStamp);

    int sess = -1;
    CHECK(MeterOnLatched(&sess) == -1);
    sess = 0; CHECK(MeterOnLatched(&sess) == 0);
    CHECK(MeterOnLive(&sess, -2) == 0 && sess == 0);  // query
    CHECK(MeterOnLive(&sess, -1) == 1 && sess == 1);  // flip
    CHECK(MeterOnLive(&sess, -1) == 0 && sess == 0);
    CHECK(MeterOnLive(&sess, 1) == 1);
    CHECK(MeterOnLive(&sess, 1) == 1);
    CHECK(MeterOnLive(&sess, 0) == 0);
    CHECK(MeterOnLive(&sess, 5) == 1);  // any non-zero = on
    sess = -1; CHECK(MeterOnLive(&sess, -2) == 0);  // undecided reads as off

    if (fails) { printf("meter_onoff_test: %d failure(s)\n", fails); return 1; }
    printf("meter_onoff_test: all passed\n");
    return 0;
}
