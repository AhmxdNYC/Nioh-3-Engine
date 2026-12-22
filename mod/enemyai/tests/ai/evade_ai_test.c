// evade_ai_test.c - pure part of src/evade_ai.h (perfect evade for ninja-weapon files): gcc -O0 -Wall -Isrc tests/evade_ai_test.c -o /tmp/ev
#include <stdio.h>
#include <string.h>
#include "../../ai/evade_ai.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    // the table covers exactly the 8 ninja-weapon move files; every file has a back dodge and two sides
    CK(EV_NNINJA == 13 && EV_NFILES == 13);
    for (int i = 0; i < EV_NFILES; ++i) { CK(kEvRows[i].file != 0); CK(kEvRows[i].act[0] && kEvRows[i].act[1] && kEvRows[i].act[2]); CK(EvHasDodge(kEvRows[i].file) == (kEvRows[i].ninja != 0)); }
    // samurai files (katana C36664C0, odachi 55B17131, spear B46AEA89, axe 9721535F, cestus F8306B0A, switchglaive 7922CF24, dual katana 29D407C5) are NOT evade files
    const uint32_t samurai[] = { 0xC36664C0u, 0x55B17131u, 0xB46AEA89u, 0x9721535Fu, 0xF8306B0Au, 0x7922CF24u, 0x29D407C5u };
    for (unsigned i = 0; i < sizeof samurai / sizeof samurai[0]; ++i) CK(!EvHasDodge(samurai[i]));
    CK(EvFindRow(0xC36664C0u) < 0 && EvFindRow(0x7922CF24u) < 0);   // no samurai file has an evade row
    // kusarigama (KAMA_NINJA 5AB52298): the game's Evade move rows (motions 1096-1098, action row flag 0x02): back = 0x61F7, sides 0x61F8 / 0x61F9
    CK(EvPickAct(0x5AB52298u, 100, 0) == 0x61F7 && EvPickAct(0x5AB52298u, 100, 99) == 0x61F7);   // 100 % back -> always back
    CK(EvPickAct(0x5AB52298u, 0, 0) == 0x61F8 && EvPickAct(0x5AB52298u, 0, 0x100) == 0x61F9);    // 0 % back -> side by bit 8
    CK(EvPickAct(0x5AB52298u, 60, 59) == 0x61F7 && EvPickAct(0x5AB52298u, 60, 60) == 0x61F8);    // the 60 / 40 split
    // tonfas 9D2DF011 used a plain-dodge mix before 2026-12-12: now all four are Evade rows; Ogin (talons) and the unlisted ninja sword / claws files
    CK(EvPickAct(0x9D2DF011u, 100, 0) == 0x61F1 && EvPickAct(0x9D2DF011u, 0, 0) == 0x61F2 && EvPickAct(0x9D2DF011u, 0, 0x100) == 0x61F3);
    CK(EvPickAct(0xB6BEDC40u, 100, 0) == 0x61F8 && EvPickAct(0x3684288Cu, 100, 0) == 0x61F7 && EvPickAct(0xC0FC7705u, 100, 0) == 0x61F6);
    CK(EvPickAct(0x238B2A24u, 100, 0) == 0x61F8 && EvPickAct(0xC6DA99EBu, 100, 0) == 0x61F9);
    // files with no Evade rows keep the plain dodge rows (back = motion 1091)
    CK(EvPickAct(0xFF2A2B40u, 100, 0) == 0x61D9 && EvPickAct(0x6380BA62u, 100, 0) == 0x4E97);
    // hatchets ninja set has only the 1095-1098 family: back = 1096 (0x61F5)
    CK(EvPickAct(0x3EDA8694u, 100, 0) == 0x61F5);
    CK(EvPickAct(0xDEADBEEFu, 60, 0) == 0);   // unknown file: nothing
    // dodge motions
    CK(EvIsDodgeMotion(1080) && EvIsDodgeMotion(1083) && EvIsDodgeMotion(1091) && EvIsDodgeMotion(1098) && !EvIsDodgeMotion(1084) && !EvIsDodgeMotion(1099) && !EvIsDodgeMotion(2061) && !EvIsDodgeMotion(3000));
    // can dodge: not in a hit reaction / guard-hit / already dodging; attack motions are fine (lockdown, like the deflect)
    CK(EvCanDodge(3000) && EvCanDodge(1110) && !EvCanDodge(30002) && !EvCanDodge(2064) && !EvCanDodge(1091) && EvCanDodge(2061));
    // due time: lead frames before the first hit frame at 60 fps, never negative
    CK(EvDueMs(20, 6) == 234 && EvDueMs(6, 6) == 0 && EvDueMs(3, 6) == 0 && EvDueMs(20, 0) == 334);
    // learned dodge acts (da evlearn 1): off = nothing learned; on = a file with no table row gets its own back / side acts
    CK(!EvLearn(0xABCD0001u, 1091, 0x6300) && !EvHasDodge(0xABCD0001u));
    g_ev_learn = 1; CK(EvLearn(0xABCD0001u, 1091, 0x6300) && EvHasDodge(0xABCD0001u) && !EvLearn(0xABCD0001u, 1091, 0x6300));
    CK(EvLearn(0xABCD0001u, 1092, 0x6301) && EvLearn(0xABCD0001u, 1093, 0x6302) && !EvLearn(0xABCD0001u, 2080, 0x6303) && !EvLearn(0xABCD0001u, 1091, 0x10000));
    CK(EvPickAct(0xABCD0001u, 100, 0) == 0x6300 && EvPickAct(0xABCD0001u, 0, 0) == 0x6301 && EvPickAct(0xABCD0001u, 0, 0x100) == 0x6302);
    CK(!EvHasDodge(0xABCD0002u) && EvLearn(0x7922CF24u, 1091, 0x6310));   // a learned file does not touch the table; (the hook itself never learns raise files, deflect_ai.h)
    g_ev_learn = 0;
    printf(fails ? "evade_ai_test: %d FAILED\n" : "evade_ai_test: all ok\n", fails);
    return fails != 0;
}
