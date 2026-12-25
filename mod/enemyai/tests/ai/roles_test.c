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
    { const int sj = RoData(jailer, 144085), bj = RoData(jailer, 771222); assert((sj & 15) == RO_RANGED && (sj & 256) && (bj & 15) == RO_BREAKER); assert((RoData(gaki, 183574) & 15) == RO_BREAKER && (RoData(gaki, 784697) & 15) == RO_PRESSER && RoData(gaki, 0) == kRoData[gaki]); }   // the build decides
    { static const uint32_t boss[5] = {0x98F9DCE2u, 0x748E8B76u, 0xEC38D185u, 0xB1F2FCDDu, 0x95A50CA1u}; for (int i = 0; i < 5; ++i) assert(RoPrimary(fileOf(boss[i])) == RO_PRESSER && !RoFixed(fileOf(boss[i]))); }   // human bosses are no archers
    { static const uint32_t dlc[8] = {0x38CE6BC7u, 0x28900D68u, 0xFD292269u, 0x9EC60595u, 0x88643664u, 0x591BC770u, 0x2C7F6F72u, 0x46A235C8u}; for (int i = 0; i < 8; ++i) assert(RoPrimary(fileOf(dlc[i])) && RoFixed(fileOf(dlc[i]))); }   // DLC yokai: one role per type
    assert(RoClass(RO_PRESSER) == 0 && RoClass(RO_SKIRM) == 1 && RoClass(RO_SWARM) == 1 && RoClass(RO_ZONER) == 2 && RoClass(RO_ANCHOR) == 3 && RoClass(RO_NONE) == 0);
    int sup = -1; for (int i = 0; i < RX_NFILES; ++i) if (RoPrimary(i) == RO_SUPPORT) { sup = i; break; }
    if (sup >= 0) { int f[3] = {sup, sup, sup}, r[3], s = 0; RoAssign(3, f, r); for (int i = 0; i < 3; ++i) s += r[i] == RO_SUPPORT; assert(s == 3); }
    { const int onibi = fileOf(0xB46C2B99u), bolt = fileOf(0xBB272FEBu); assert(RoPrimary(onibi) == RO_MAGNET && RoSecond(onibi) == RO_SUPPORT && RoFixed(onibi)); assert(RoPrimary(bolt) == RO_SKIRM && RoSecond(bolt) == RO_SUPPORT); }
    int fixedN = 0, withP = 0; for (int i = 0; i < RX_NFILES; ++i) { fixedN += RoFixed(i) != 0; withP += RoPrimary(i) != 0; }
    printf("roles_test: ALL OK (%d files, %d fixed, %d with a role, flexible Presser/Breaker file %d, Support file %d)\n", RX_NFILES, fixedN, withP, flex, sup);
    return 0;
}
