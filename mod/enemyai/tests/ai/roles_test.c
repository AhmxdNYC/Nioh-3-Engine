#include <stdio.h>
#include <assert.h>
#include "../../ai/roles.h"
static int fileOf(uint32_t key) { for (int i = 0; i < RX_NFILES; ++i) if (kRxFileKey[i] == key) return i; return -1; }
int main(void) {
    assert(sizeof kRoData / sizeof kRoData[0] == RX_NFILES);
    const int jailer = fileOf(0x4D7175D7u), gaki = fileOf(0x4F99765Fu), dog = fileOf(0x404C06A6u), kyo = fileOf(0xF2B2E582u), biwa = fileOf(0x19C545EEu);
    assert(jailer >= 0 && gaki >= 0 && dog >= 0 && kyo >= 0 && biwa >= 0);
    assert(RoPrimary(jailer) == RO_BREAKER && RoSecond(jailer) == RO_ANCHOR && RoFixed(jailer));
    assert(RoPrimary(dog) == RO_SWARM && RoPrimary(kyo) == RO_SKIRM && RoSecond(kyo) == RO_BREAKER && RoFixed(kyo) && RoPrimary(biwa) == RO_DISRUPT);
    assert(RoPrimary(-1) == 0 && !RoFixed(-1) && RoPrimary(RX_NFILES) == 0);
    { int f[3] = {jailer, gaki, dog}, r[3]; RoAssign(3, f, r); assert(r[0] == RO_BREAKER && r[1] == RO_PRESSER && r[2] == RO_SWARM); }
    { int f[2] = {-1, -1}, r[2]; RoAssign(2, f, r); assert(r[0] == RO_PRESSER && r[1] == RO_PRESSER); }   // unknown = Presser
    // composition: find a flexible file with primary Presser and secondary Breaker; four of them get one Breaker, three Pressers
    int flex = -1; for (int i = 0; i < RX_NFILES; ++i) if (!RoFixed(i) && RoPrimary(i) == RO_PRESSER && RoSecond(i) == RO_BREAKER) { flex = i; break; }
    if (flex >= 0) { int f[4] = {flex, flex, flex, flex}, r[4], b = 0, p = 0; RoAssign(4, f, r); for (int i = 0; i < 4; ++i) { b += r[i] == RO_BREAKER; p += r[i] == RO_PRESSER; } assert(b == 1 && p == 3 && r[0] == RO_BREAKER); }
    { int f[2] = {flex, flex}, r[2]; if (flex >= 0) { RoAssign(2, f, r); assert(r[0] == RO_PRESSER && r[1] == RO_PRESSER); } }  // pairs stay as they are
    // Support is uncapped: three Supports stay three
    int sup = -1; for (int i = 0; i < RX_NFILES; ++i) if (RoPrimary(i) == RO_SUPPORT) { sup = i; break; }
    if (sup >= 0) { int f[3] = {sup, sup, sup}, r[3], s = 0; RoAssign(3, f, r); for (int i = 0; i < 3; ++i) s += r[i] == RO_SUPPORT; assert(s == 3); }
    { const int onibi = fileOf(0xB46C2B99u), bolt = fileOf(0xBB272FEBu); assert(RoPrimary(onibi) == RO_MAGNET && RoSecond(onibi) == RO_SUPPORT && RoFixed(onibi)); assert(RoPrimary(bolt) == RO_SKIRM && RoSecond(bolt) == RO_SUPPORT); }
    int fixedN = 0, withP = 0; for (int i = 0; i < RX_NFILES; ++i) { fixedN += RoFixed(i) != 0; withP += RoPrimary(i) != 0; }
    printf("roles_test: ALL OK (%d files, %d fixed, %d with a role, flexible Presser/Breaker file %d, Support file %d)\n", RX_NFILES, fixedN, withP, flex, sup);
    return 0;
}
