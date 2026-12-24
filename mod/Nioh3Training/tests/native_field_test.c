// native_field_test.c - human 2026-12-23 the native field-boss route's pure decisions (native_field_calc.h).
#include <stdio.h>
#include "../../training/native_field_calc.h"
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
int main(void) {
    // wanted: only an asked-for 'field' row with a real placement + character, never on a native-load fallback
    CHECK(NativeFieldWanted(1, "field", 555, 810814, 0));
    CHECK(!NativeFieldWanted(0, "field", 555, 810814, 0));
    CHECK(!NativeFieldWanted(1, "start", 555, 810814, 0));
    CHECK(!NativeFieldWanted(1, "arena", 555, 810814, 0));
    CHECK(!NativeFieldWanted(1, "field", 0, 810814, 0));
    CHECK(!NativeFieldWanted(1, "field", 555, 0, 0));
    CHECK(!NativeFieldWanted(1, "field", 555, 810814, 1));
    CHECK(!NativeFieldWanted(1, 0, 555, 810814, 0));
    CHECK(NativeFieldWaitClamp(0) == 2000 && NativeFieldWaitClamp(10000) == 10000 && NativeFieldWaitClamp(999999) == 60000);
    // the game's own boss wins at any time in the row's world, even before control is released
    CHECK(NativeFieldStep(1, 1, 0, 0, 500, 10000) == NF_NATIVE);
    CHECK(NativeFieldStep(1, 1, 1, 9000, 12000, 10000) == NF_NATIVE);
    // not released yet: wait, up to 60 s
    CHECK(NativeFieldStep(1, 0, 0, 0, 30000, 10000) == NF_WAIT);
    CHECK(NativeFieldStep(1, 0, 0, 0, 60001, 10000) == NF_STUCK);
    // released, no native boss: wait the full NativeFieldWaitMs, then fall back to the mod's spawn
    CHECK(NativeFieldStep(1, 0, 1, 9999, 15000, 10000) == NF_WAIT);
    CHECK(NativeFieldStep(1, 0, 1, 10000, 16000, 10000) == NF_FALLBACK);
    // the player left the world after release: nothing is spawned anywhere
    CHECK(NativeFieldStep(0, 0, 1, 20000, 30000, 10000) == NF_LEFT);
    CHECK(NativeFieldStep(0, 1, 1, 20000, 30000, 10000) == NF_LEFT);
    // a cross-world trip before release (still loading into the world) keeps waiting
    CHECK(NativeFieldStep(0, 0, 0, 0, 5000, 10000) == NF_WAIT);
    if (fails) { printf("native_field_test: %d failure(s)\n", fails); return 1; }
    printf("native_field_test: all checks passed\n");
    return 0;
}
