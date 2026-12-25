// force_lock_test.c - pure part of src/force_lock.h: gcc -O0 -Wall -Isrc tests/force_lock_test.c -o /tmp/frc
#define RX_PURE_ONLY
#include <stdio.h>
#include <string.h>
#include "../../ai/force_lock.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    FrcTable t; memset(&t, 0, sizeof t);
    const uint64_t c1 = 0x1000, c2 = 0x2000;
    // nobody owns c1 yet: every priority may force it
    CK(!FrcOwnedPure(&t, c1, FRC_PRI_DEFLECT, 1000));
    CK(!FrcOwnedPure(&t, c1, FRC_PRI_FLANK, 1000));
    // squad claims c1 for 600 ms starting at t=1000
    FrcClaimPure(&t, c1, FRC_PRI_SQUAD, 1000, 600);
    // a lower-or-equal priority (pressure, flank) is blocked while the claim is active
    CK(FrcOwnedPure(&t, c1, FRC_PRI_PRESSURE, 1100));
    CK(FrcOwnedPure(&t, c1, FRC_PRI_FLANK, 1100));
    CK(FrcOwnedPure(&t, c1, FRC_PRI_SQUAD, 1100));          // equal priority also blocked (serialises, same as SqForce's old single-force-at-a-time rule)
    // a higher priority (deflect, punish) is NOT blocked - it may still force the enemy
    CK(!FrcOwnedPure(&t, c1, FRC_PRI_DEFLECT, 1100));
    CK(!FrcOwnedPure(&t, c1, FRC_PRI_PUNISH, 1100));
    // the claim expires at t=1600: by t=1600 nobody owns it any more
    CK(FrcOwnedPure(&t, c1, FRC_PRI_FLANK, 1599));
    CK(!FrcOwnedPure(&t, c1, FRC_PRI_FLANK, 1600));
    // deflect preempts: forcing at a higher priority overwrites squad's claim, now blocking squad/pressure/flank too
    FrcClaimPure(&t, c1, FRC_PRI_DEFLECT, 1200, 600);
    CK(FrcOwnedPure(&t, c1, FRC_PRI_SQUAD, 1300));
    CK(FrcOwnedPure(&t, c1, FRC_PRI_PRESSURE, 1300));
    CK(FrcOwnedPure(&t, c1, FRC_PRI_FLANK, 1300));
    // (deflect's own call site never checks FrcOwned - it always forces and reclaims unconditionally, being top priority)
    // a second character is tracked independently
    CK(!FrcOwnedPure(&t, c2, FRC_PRI_FLANK, 1300));
    FrcClaimPure(&t, c2, FRC_PRI_FLANK, 1300, 600);
    CK(FrcOwnedPure(&t, c2, FRC_PRI_FLANK, 1400));
    CK(FrcOwnedPure(&t, c1, FRC_PRI_SQUAD, 1400));           // c1's claim from c1's own test above is independent and still active
    // table overflow: filling every slot with distinct characters still tracks new ones (evicts the stalest claim)
    { FrcTable full; memset(&full, 0, sizeof full);
      for (int i = 0; i < FRC_LIST_N; ++i) FrcClaimPure(&full, (uint64_t)(0x10000 + i), FRC_PRI_FLANK, (uint64_t)i, 100000);
      CK(full.n == FRC_LIST_N);
      // slot 0 is the stalest (claimed at t=0): a new character should reuse it rather than fail to track
      const int before = full.n;
      FrcClaimPure(&full, 0x99999, FRC_PRI_DEFLECT, 50000, 600);
      CK(full.n == before);                                   // table size unchanged: it evicted, not grew
      CK(FrcOwnedPure(&full, 0x99999, FRC_PRI_FLANK, 50100));  // the new entry is tracked and owns its claim
    }
    printf(fails ? "force_lock_test: %d FAILED\n" : "force_lock_test: all ok\n", fails);
    return fails != 0;
}
