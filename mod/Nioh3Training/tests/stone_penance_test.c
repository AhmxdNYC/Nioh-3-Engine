// stone_penance_test.c - pure-logic tests for src/stone_penance.h (human 2026-12-17 Stone of Penance +value row).
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../training/stone_penance.h"
int main(void) {
    // caps per Stone kind (fn 241E130): Shogun 5, Enlightened 7, Nioh 9; unknown kinds never write
    assert(SopKindMax(2) == 5 && SopKindMax(3) == 7 && SopKindMax(4) == 9 && SopKindMax(1) == -1 && SopKindMax(5) == -1);
    // legal max = the Stone's own cap, whatever the record (human 2026-12-17: higher levels must be selectable)
    assert(SopLegalMax(4, 0, 0) == 9);
    assert(SopLegalMax(4, 6, 7) == 9);
    assert(SopLegalMax(3, 0, 0) == 7);
    assert(SopLegalMax(4, 9, 0) == 9);
    assert(SopLegalMax(3, 99, 0) == 7);
    assert(SopLegalMax(2, 3, 9) == 5);
    assert(SopStep(0, 1, SopLegalMax(4, 0, 0)) == 1 && SopStep(8, 1, SopLegalMax(4, 0, 0)) == 9);  // record 0 no longer stops at +0
    assert(SopStep(SOP_OFF, -1, SopLegalMax(4, 0, 0)) == 9 && SopStep(9, -1, 9) == 8);           // Left wraps to +9, then down
    assert(SopLegalMax(0, 9, 9) == -1);
    // stepping: OFF, 0..max, wraps both ways
    assert(SopStep(SOP_OFF, 1, 3) == 0 && SopStep(0, 1, 3) == 1 && SopStep(3, 1, 3) == SOP_OFF);
    assert(SopStep(SOP_OFF, -1, 3) == 3 && SopStep(0, -1, 3) == SOP_OFF && SopStep(2, -1, 3) == 1);
    assert(SopStep(SOP_OFF, 0, 0) == 0 && SopStep(0, 0, 0) == SOP_OFF);
    assert(SopStep(9, 1, 2) == SOP_OFF);       // stored pick above the max is clamped first
    assert(SopStep(5, 1, -1) == SOP_OFF);      // no legal value: OFF
    // target: nothing when off / no Stone / already there; clamp to the Stone's cap (record not a limit)
    assert(SopTarget(0, 4, 3, 9, 0) == -1);        // no Stone in use
    assert(SopTarget(1, 4, 3, 9, SOP_OFF) == -1);  // row OFF
    assert(SopTarget(1, 4, 0, 9, 0) == -1);        // already +0
    assert(SopTarget(1, 4, 5, 9, 0) == 0);         // Nioh +5 -> +0
    assert(SopTarget(1, 4, 0, 4, 9) == 9);         // pick +9, record +4 -> +9
    assert(SopTarget(1, 4, 0, 0, 6) == 6);         // record 0 (only +0 offered so far) -> +6
    assert(SopTarget(1, 4, 9, 0, 2) == 2);         // down from +9 to +2
    assert(SopTarget(1, 3, 7, 6, 7) == -1);        // greater pain put you at +7 above record 6: stays
    assert(SopTarget(1, 3, 2, 7, 9) == 7);         // Enlightened Stone capped at 7
    assert(SopTarget(1, 7, 0, 9, 3) == -1);        // unknown kind
    // effect line from the game's raw table values (Nioh's Journey +9 rows, v3.00.01)
    assert(SopGroupKey(4, 1) == 0xA33F && SopGroupKey(4, 0) == 0x21CB && SopGroupKey(3, 1) == 0x4510 && SopGroupKey(2, 0) == 0x09B6 && SopGroupKey(5, 1) == 0);
    assert(SopHundredths(14210.f) == 242 && SopHundredths(1750.f) == 118 && SopHundredths(0.f) == 100 && SopHundredths(5000.f) == 150);
    {
        const float b9[4] = {14210.f, 3500.f, 5000.f, 5000.f}, e9[4] = {12210.f, 1750.f, 5000.f, 5000.f};
        char line[256];
        SopFormatEffect(line, sizeof line, 9, 1, b9, 1, e9);
        assert(!strcmp(line, "+9: Bosses HP x2.42, Ki x1.50, damage to you x1.35. Enemies HP x2.22, Ki x1.50, damage to you x1.18."));
        const float b5[4] = {17080.f, 6000.f, 3000.f, 2750.f};  // Enlightened bosses +5: Ki A 1.30, Ki B 1.275
        SopFormatEffect(line, sizeof line, 5, 1, b5, 0, e9);
        assert(!strcmp(line, "+5: Bosses HP x2.71, Ki x1.28-1.30, damage to you x1.60."));
        SopFormatEffect(line, sizeof line, 3, 0, b5, 0, e9);
        assert(!strcmp(line, "+3: the game's multipliers are not readable here."));
    }
    // human 2026-12-25: the Stone block shift read from the game's code (build 0x6B2D0427 moved it +0x10: the menu row showed "?")
    assert(SopShiftFromDisp(0x7389, 0x738C) == 0);      // v3.00.01 / 3.0.2
    assert(SopShiftFromDisp(0x7399, 0x739C) == 0x10);   // 2026-12-25 build
    assert(SopShiftFromDisp(0x7399, 0x73A0) == -1);     // kind / +value not 3 apart: not the Stone layout
    assert(SopShiftFromDisp(0x7380, 0x7383) == -1);     // below the known block
    assert(SopShiftFromDisp(0x738A, 0x738D) == -1);     // not an 8-byte shift
    assert(SopShiftFromDisp(0x7889, 0x788C) == -1);     // too far
    puts("stone_penance_test: all passed");
    return 0;
}
