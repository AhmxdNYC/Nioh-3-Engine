// boss_swap_test.c - who stands where (ai/boss_swap.h) and which beaten bosses come back (ai/field_return.h)
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../../ai/boss_swap.h"
#include "../../ai/field_return.h"
#include "../../ai/jailer.h"
#include "../../../common/dlc_own.h"
#define CK(c) do { if (!(c)) { printf("boss_swap_test: line %d: %s (row %d)\n", __LINE__, #c, i); return 1; } } while (0)
static const BsRow* R(uint32_t p) { return &kBs[BsFind(p)]; }
int main(void) {
    int i = 0, why = 0, field = 0;
    for (i = 0; i < BS_N; ++i) { const BsRow* r = &kBs[i];
        CK(!i || kBs[i - 1].pid < r->pid); CK(BsFind(r->pid) == i && JoFind(r->pid) < 0); CK(r->was && r->now && r->now != r->was && r->alt != r->was); field += r->field; CK(!r->field == (FrFind(r->pid) < 0));
        CK(r->now != 510357 && r->alt != 510357 && r->now != 799359 && r->alt != 799359);       // the user: no Demon of Obsession, no Onmoraki
        { const uint32_t m = N3ChrDlcMask(r->now); CK(!m || (m & r->dlc)); CK(!N3ChrDlcMask(r->alt)); }   // the generated list never says something else; no stand-in needs a DLC
        CK(BsWant(r, 1, 3, 1, 1, &why) == r->now && why == BS_WHY_PICK);
        CK(BsWant(r, 1, 0, 1, r->alt != 0, &why) == (r->dlc ? r->alt ? r->alt : r->was : r->now));
        CK(BsWant(r, 1, 3 & ~r->dlc, 1, r->alt != 0, &why) == (r->dlc ? r->alt ? r->alt : r->was : r->now));   // only the other DLC
        CK(BsWant(r, 1, 3, 0, 1, &why) == (r->alt ? r->alt : r->was) && why == (r->alt ? BS_WHY_GONE : BS_WHY_NONE));
        CK(BsWant(r, 1, 3, 0, 0, &why) == r->was && why == BS_WHY_NONE);                         // nobody to put there: never an empty place
        CK(BsWant(r, 1, 3, -1, 1, &why) == 0 && why == BS_WHY_WAIT);
        CK(BsWant(r, 0, 3, 1, 1, &why) == r->was && BsWant(r, 0, 0, 0, 0, &why) == r->was && why == BS_WHY_OFF);   // off, or somebody else plays with you
        CK(BsKnown(r, r->was) && BsKnown(r, r->now) && !BsKnown(r, 0) && !BsKnown(r, 12345)); }
    i = -1; CK(field == 9 && BsFind(1) < 0 && BsFind(9999999) < 0);
    CK(R(52214)->now == 358668 && R(52214)->dlc == 2 && R(52214)->alt == 392871);   // Yatsu-no-Kami needs DLC 2, whatever the generated list says
    CK(R(8022607)->now == 747770 && R(8022607)->dlc == 2 && R(8022607)->alt == 269750);
    CK(R(48926)->dlc == 1 && R(4071605)->dlc == 1 && R(4013495)->dlc == 0 && R(8058636)->dlc == 2);
    // beaten bosses
    for (i = 0; i < FR_N; ++i) { CK(FrDead(1, 1, kFr[i], 0, 0, 1) == 0); CK(FrDead(1, 0, kFr[i], 0, 0, 1)); CK(!FrDead(0, 1, kFr[i], 0, 0, 1) && !FrDead(0, 0, kFr[i], 0, 0, 1)); CK(FrDead(1, 1, kFr[i], 5, 0, 1) && FrDead(1, 1, kFr[i], 0, 5, 1) && FrDead(1, 1, kFr[i], 0, 0, 0)); }
    i = -2; CK(FrDead(1, 1, 74751, 0, 0, 1) && FrDead(1, 1, 4096649, 0, 0, 1) && FrDead(1, 1, 1, 0, 0, 1));   // main missions, anybody else: stay dead
    CK(FrLatch(0, 1, 0) == 0 && FrLatch(0, 1, 1) == 1 && FrLatch(1, 0, 0) == 1 && FrLatch(1, 0, 1) == 0);      // a click counts with the next rest or load
    puts("boss_swap_test: ok"); return 0;
}
