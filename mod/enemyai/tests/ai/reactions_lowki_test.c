// reactions_lowki_test.c - the low-Ki trigger of src/reactions.h (2026-12-12): gcc -O0 -Isrc tests/reactions_lowki_test.c -o /tmp/rxk
#define RX_PURE_ONLY
#include <stdio.h>
#include <stdint.h>
#include "../../ai/reactions.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    int armed = 1;
    CK(!RxLowKiEdge(100, 100, 15, 40, &armed) && armed);        // full Ki: nothing
    CK(!RxLowKiEdge(20, 100, 15, 40, &armed) && armed);         // above the line
    CK(RxLowKiEdge(15, 100, 15, 40, &armed) && !armed);         // reaches the line: ONE opening
    CK(!RxLowKiEdge(5, 100, 15, 40, &armed) && !armed);         // still low: no stream
    CK(!RxLowKiEdge(30, 100, 15, 40, &armed) && !armed);        // recovering but below rearm
    CK(!RxLowKiEdge(41, 100, 15, 40, &armed) && armed);         // above rearm: armed again, no opening
    CK(RxLowKiEdge(10, 100, 15, 40, &armed) && !armed);         // second dip: a new opening
    armed = 1; CK(!RxLowKiEdge(0, 0, 15, 40, &armed) && armed); // unreadable max: never fires
    CK((RX_T_ALL & RX_T_LOWKI) == 0 && (RX_T_ALL & RX_T_DODGE) == 0 && RX_T_LOWKI == 256 && !strcmp(RxTriggerName(RX_T_LOWKI), "low Ki"));
    CK(RxTriggerBit(0x1FA7) == RX_T_HEAL && RxTriggerBit(0x5DC) == 0);
    printf(fails ? "reactions_lowki_test: %d FAILED\n" : "reactions_lowki_test: all ok\n", fails);
    return fails != 0;
}
