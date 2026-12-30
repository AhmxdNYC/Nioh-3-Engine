// dojo_test.c - where nobody of ours comes: the dojo missions, free training, the lessons, the building (ai/dojo.h), and that Edo Castle round it keeps its adds.
#include <stdio.h>
#define RX_PURE_ONLY 1
#include "../../ai/dojo.h"
#include "../../ai/spawn_seed_gen.h"
static int fails; 
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    const float in[3] = {76162, 3560, 55677}, start[3] = {76529, 3555, 56560}, fuku[3] = {75515, 1271, 39273}, tut[3] = {10346, 1429, 9398}, gate[3] = {79900, 3500, 54100}, field[3] = {227000, 11800, 249000}; const uint32_t castle = 0x2C93E9E4, train = 0x7F35446A;
    for (int i = 0; i < 9; ++i) { CK(DojoAt(kDojoMission[i], 0, 0, in) == 1 && DojoAt(kDojoMission[i], castle, 1, 0) == 1 && DojoAt(kDojoMission[i], 0, 0, fuku) == 1); }   // whatever stands there
    CK(DojoAt(0, 0, 0, in) == 3 && DojoAt(0, 0, 0, start) == 3 && DojoAt(0, train, 0, in) == 2 && DojoAt(0, train, 1, in) == 2 && DojoAt(0, 0x98E88584, 0, in) == 2 && DojoAt(0, 0x817A3636, 0, in) == 2);   // free training, before and after somebody stands there; the lessons
    CK(!DojoAt(0xC1D9, castle, 0, in) && !DojoAt(0xC1D9, 0, 1, in) && !DojoAt(0xC1D9, 0x99F732BA, 0, start) && !DojoAt(0, castle, 1, gate) && !DojoAt(0, 0, 0, gate) && !DojoAt(0, 0, 0, field) && !DojoAt(0, train, 0, field) && !DojoAt(0, 0, 0, 0));   // the castle, the open field, nobody knows where you are
    CK(DojoAt(0, 0, 0, fuku) == 3 && !DojoAt(0xC1D9, castle, 0, fuku) && !DojoAt(0xC1D9, 0, 1, fuku) && DojoAt(0, 0, 0, tut) == 3 && DojoAt(0, 0, 1, tut) == 3);   // the hall of Saito Fuku is the castle's too, the tutorial's room is nobody else's
    int found = 0, all = 0, inside = 0; for (int i = 0; i < SD_NTABLE; ++i) for (int k = 0; k < 3; ++k) found += kSdTable[i] == kDojoTable[k] || kSdTable[i] == kDojoCastle[k]; CK(found >= 5);
    for (int i = 0; i < SD_NPID; ++i) { const uint32_t t = kSdTable[kSdPid[i].tab]; const float p[3] = {(float)kSdPid[i].x, 3560, (float)kSdPid[i].z}; if (DojoTab(t)) { ++all; CK(DojoIn(p, 0)); } else if (DojoIn(p, 0)) { ++inside; CK(DojoCastle(t) || t == 0x817A3636); } } CK(all >= 5);   // every trainee stands in it; of all the game's enemies only the castle's have places there too
    printf("dojo_test: %d of its own enemies, %d of the castle's in the same building, %d failed\n", all, inside, fails); return fails != 0; }
