// user 2026-12-23 round items (training/round_items.h + inv_record.h record helpers), offline.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "../../training/inv_record.h"
#include "../../training/round_items.h"
static RiSnap S;
static void rec(uint8_t* r, uint16_t id, uint16_t base, uint32_t flags, uint32_t count) {
    memset(r, 0, MAT_REC); memcpy(r, &id, 2); memcpy(r + 2, &base, 2); memcpy(r + 0x18, &flags, 4);
    if (flags & MAT_F_BIG) memcpy(r + 4, &count, 4); else { uint16_t c = (uint16_t)count; memcpy(r + 4, &c, 2); }
}
int main(void) {
    // only a count that went down comes back, never above the start, never 0, never past the record's cap
    assert(RiTarget(3, 2, 99) == 3 && RiTarget(3, 0, 99) == 3);
    assert(RiTarget(3, 3, 99) == 0 && RiTarget(3, 5, 99) == 0);   // same / picked up more: left alone
    assert(RiTarget(0, 0, 99) == 0 && RiTarget(3, 1, 0) == 0);    // nothing at the start / gear (cap 0)
    assert(RiTarget(70000, 1, 65535) == 65535);
    // a soul core (u16 count, level at +6 kept) 3 -> 1 -> back to 3; an elixir-like big stack 10 -> 4 -> 10
    uint8_t core[MAT_REC], med[MAT_REC], gear[MAT_REC];
    rec(core, 0xF4F8, 0xF4F8, 0, 3); core[6] = 25;
    rec(med, 0x1234, 0x1234, MAT_F_BIG, 10);
    rec(gear, 0x5555, 0x5555, MAT_F_GEAR, 1);
    S.n = 2; S.valid = 1;
    S.e[0] = (RiEnt){0xF4F8, 0xF4F8, 7, 1, 0, 3};
    S.e[1] = (RiEnt){0x1234, 0x1234, 2, 0, 0, 10};
    MatRecSet(core, 1); MatRecSet(med, 4);
    uint8_t used[RI_MAX]; memset(used, 0, sizeof used);
    int k = RiMatch(&S, 1, 7, 0xF4F8, 0xF4F8, used); assert(k == 0); used[k] = 1;
    assert(MatRecSet(core, RiTarget(S.e[k].count, MatRecCount(core), MatRecCap(core, S.e[k].count))) && MatRecCount(core) == 3 && core[6] == 25);
    k = RiMatch(&S, 0, 5, 0x1234, 0x1234, used); assert(k == 1); used[k] = 1;  // the record moved (list compacted): matched by item id
    assert(MatRecSet(med, RiTarget(S.e[k].count, MatRecCount(med), MatRecCap(med, S.e[k].count))) && MatRecCount(med) == 10);
    assert(RiMatch(&S, 0, 2, 0x1234, 0x1234, used) == -1);        // a second record of the same item is not given the same entry twice
    assert(RiMatch(&S, 0, 9, 0x9999, 0x9999, used) == -1);        // picked up during the fight: not in the snapshot, left alone
    assert(MatRecCap(gear, 1) == 0 && !MatRecSet(gear, 2));        // gear is never written
    puts("round_items_test: ok");
    return 0;
}
