// native_field_calc.h - pure decisions of the native field-boss route (native_field.h). No game access; tests/native_field_test.c.
#pragma once
#include <stdint.h>
#include <string.h>

enum { NF_WAIT = 0, NF_NATIVE = 1, NF_FALLBACK = 2, NF_LEFT = 3, NF_STUCK = 4 };

// The native route applies only to an open-field row ('field') with a real game placement and character, when Boss Rematch asked for
// it, and never on a native-load fallback (that path already gave up on the game's own boss).
static inline int NativeFieldWanted(int want, const char* kind, uint32_t placement, uint32_t chr, int nativeFallback) {
    return want && kind && !strcmp(kind, "field") && placement && chr && !nativeFallback;
}
static inline uint32_t NativeFieldWaitClamp(int ms) { return ms < 2000 ? 2000u : ms > 60000 ? 60000u : (uint32_t)ms; }
// One tick. sameWorld: the player is in the row's world. native: the game's own placement is live. released: the trip gave control back.
static inline int NativeFieldStep(int sameWorld, int native, int released, uint32_t sinceRelease, uint32_t sinceArm, uint32_t wait) {
    if (native && sameWorld) return NF_NATIVE;  // any time, also before release: the game made him
    if (released && !sameWorld) return NF_LEFT;
    if (!released) return sinceArm > 60000 ? NF_STUCK : NF_WAIT;
    return sinceRelease >= wait ? NF_FALLBACK : NF_WAIT;
}
