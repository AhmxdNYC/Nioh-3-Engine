// breakout_test.c - gcc -O0 -Isrc tests/breakout_test.c -o /tmp/bk
#define RX_PURE_ONLY
#include <stdio.h>
#include "../../ai/breakout.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    int l = 0;
    // the player's swing
    CK(BkPlayerAttacks(2100) && BkPlayerAttacks(4310) && BkPlayerAttacks(5020) && !BkPlayerAttacks(2000) && !BkPlayerAttacks(4020) && !BkPlayerAttacks(4061) && !BkPlayerAttacks(30010) && !BkPlayerAttacks(9100) && !BkPlayerAttacks(56));
    CK(BkPhase(0, 20, 5, &l) == BK_P_OPEN && l == -1);
    CK(BkPhase(1, -1, 5, &l) == BK_P_BLIND && BkPhase(1, 20, -1, &l) == BK_P_BLIND);
    CK(BkPhase(1, 20, 5, &l) == BK_P_SWING && l == 15);
    CK(BkPhase(1, 20, 20, &l) == BK_P_BLIND && l == -1 && BkPhase(1, 20, 28, &l) == BK_P_BLIND && BkPhase(1, 20, 29, &l) == BK_P_AFTER);
    // the choice: a poke only when it lands first
    CK(BkPick(BK_P_SWING, 30, 27, 1, 99, 60) == BK_POKE && BkPick(BK_P_SWING, 30, 28, 1, 99, 60) == BK_DODGE);
    CK(BkPick(BK_P_SWING, 30, 20, 1, 10, 60) == BK_DODGE);                                       // the share still lets him dodge
    CK(BkPick(BK_P_SWING, 5, 25, 0, 99, 60) == BK_NONE && BkPick(BK_P_BLIND, -1, 25, 0, 99, 60) == BK_NONE);   // no dodge, losing poke: waits
    CK(BkPick(BK_P_BLIND, -1, 25, 1, 99, 60) == BK_DODGE);
    CK(BkPick(BK_P_OPEN, -1, 25, 1, 99, 60) == BK_POKE && BkPick(BK_P_OPEN, -1, 25, 1, 0, 60) == BK_DODGE && BkPick(BK_P_AFTER, -1, 25, 0, 0, 60) == BK_POKE);
    CK(BkPick(BK_P_OPEN, -1, -1, 1, 99, 60) == BK_DODGE && BkPick(BK_P_OPEN, -1, -1, 0, 99, 60) == BK_NONE);
    // the window between swings: standing, walking, guard only
    CK(BkNeutralMotion(0) && BkNeutralMotion(31) && BkNeutralMotion(56) && BkNeutralMotion(2004) && BkNeutralMotion(4000) && BkNeutralMotion(2061) && BkNeutralMotion(3032));
    CK(!BkNeutralMotion(21) && !BkNeutralMotion(81) && !BkNeutralMotion(1000) && !BkNeutralMotion(1120) && !BkNeutralMotion(2063) && !BkNeutralMotion(2081) && !BkNeutralMotion(2110) && !BkNeutralMotion(4020) && !BkNeutralMotion(5020) && !BkNeutralMotion(9120) && !BkNeutralMotion(20052) && !BkNeutralMotion(30010) && !BkNeutralMotion(-1));
    CK(BkDodgeMotion(81) && BkDodgeMotion(1082) && BkDodgeMotion(1096) && BkDodgeMotion(4021) && !BkDodgeMotion(4000) && !BkDodgeMotion(2110) && !BkDodgeMotion(1100));
    if (!fails) printf("breakout_test: all ok\n"); return fails ? 1 : 0;
}
