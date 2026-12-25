// reactions_dodge_test.c - the dodge trigger of src/reactions.h (2026-12-12): gcc -O0 -Isrc tests/reactions_dodge_test.c -o /tmp/rxd
#define RX_PURE_ONLY
#include <stdio.h>
#include <stdint.h>
#include "../../ai/reactions.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    // the game's dodge marker: row +0x02 bit 0x20 AND row +0xF8 bit 0x10 (plain dodge 0x20/0x10; the player's Evade rows 0x22/0x10 too)
    CK(RxDodgeBits(0x20, 0x10) && RxDodgeBits(0x22, 0x10) && RxDodgeBits(0x20, 0x50));
    CK(!RxDodgeBits(0x20, 0x00) && !RxDodgeBits(0x22, 0x00) && !RxDodgeBits(0x00, 0x10) && !RxDodgeBits(0x02, 0x10));   // enemy Evade rows (f8 = 0) are not player dodges
    // the old triggers are untouched and RX_T_ALL still excludes the dodge, so the default mask never punishes dodges
    CK(RxTriggerBit(0x1FA7) == RX_T_HEAL && RxTriggerBit(0x42DF) == RX_T_SPIRIT && RxTriggerBit(0x5DC) == 0);
    CK((RX_T_ALL & RX_T_DODGE) == 0 && RX_T_DODGE == 128 && !strcmp(RxTriggerName(RX_T_DODGE), "dodge"));
    printf(fails ? "reactions_dodge_test: %d FAILED\n" : "reactions_dodge_test: all ok\n", fails);
    return fails != 0;
}
