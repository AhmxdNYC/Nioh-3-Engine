// meter_onoff_calc.h: loaded = on, session latch, live toggle.
#include <stdio.h>
#include "../meter_onoff_calc.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main(void) {
    int sess = -1;
    CHECK(MeterOnLoad(&sess) == 1 && sess == 1);  // first load: loaded = on, no ini involved
    sess = 0; CHECK(MeterOnLoad(&sess) == 0 && sess == 0);  // turned off live: an ini reload does not turn it back on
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
