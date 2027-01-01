// The on / off shortcut's rules (style_meter/style_switch.h)
#define SM_SWITCH_PURE
#include <stdio.h>
#include "../../style_meter/style_switch.h"
static int bad;
#define CK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++bad; } } while (0)
int main(void) {
    CK(SmSwPlan(0, 0, 0) == -1 && SmSwPlan(0, 0, 1) == -1);   // no press, no change
    CK(SmSwPlan(1, 0, 0) == 1);                               // off, also when the game started that way: on
    CK(SmSwPlan(1, 0, 1) == 0 && SmSwPlan(1, 0, 7) == 0);     // on: off
    CK(SmSwPlan(2, 0, 1) == -1 && SmSwPlan(3, 0, 1) == 0);    // there and back is nothing
    CK(SmSwPlan(1, 1, 0) == -1 && SmSwPlan(1, 1, 1) == -1);   // pressed in the open mod menu
    CK(SmSwDone(1, 1, 0) == 1 && SmSwDone(0, 0, 0) == 1 && SmSwDone(1, 4, 9999) == 1);
    CK(SmSwDone(1, 0, 0) == 0 && SmSwDone(0, 1, 5000) == 0);
    CK(SmSwDone(1, 0, 5001) == -1 && SmSwDone(0, 1, 5001) == -1);
    printf(bad ? "style_switch_test: %d FAILED\n" : "style_switch_test: all passed\n", bad);
    return bad != 0;
}
