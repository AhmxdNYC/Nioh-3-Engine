// combat_foe_test.c - combat_foe_calc.h: human bosses and Ki floors as a mod reports them. Offline.
#include <stdio.h>
#include "../combat_foe_calc.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    static FoeState s;
    CK(!FoeHuman(&s, 0) && !FoeHuman(&s, 0x100) && !FoeHumanSet(&s, 0, 1));
    CK(FoeHumanSet(&s, 0x100, 1) && FoeHumanSet(&s, 0x100, 1) && FoeHumanSet(&s, 0x200, 1) && FoeHuman(&s, 0x100) && FoeHuman(&s, 0x200));
    CK(FoeHumanSet(&s, 0x100, 0) && !FoeHuman(&s, 0x100) && FoeHuman(&s, 0x200) && FoeHumanSet(&s, 0x100, 0));
    CK(FoeHumanSet(&s, 0x200, 1) && FoeHumanSet(&s, 0x200, 0) && !FoeHuman(&s, 0x200));   // a gap in front makes no second entry
    for (int i = 0; i < FOE_HUMANS; ++i) CK(FoeHumanSet(&s, 0x1000 + (uint64_t)i, 1));
    CK(!FoeHumanSet(&s, 0x9000, 1) && FoeHumanSet(&s, 0x1000, 0) && FoeHumanSet(&s, 0x9000, 1) && FoeHuman(&s, 0x9000));
    const uint64_t k[2] = {0xA0, 0xB0}; const float f[2] = {-500.0f, 0.0f};
    CK(FoeFloor(&s, 0xA0, -1000.0f) == -1000.0f && FoeFloorsSet(&s, k, f, 2) == 2);
    CK(FoeFloor(&s, 0xA0, -1000.0f) == -500.0f && FoeFloor(&s, 0xB0, -1000.0f) == 0.0f && FoeFloor(&s, 0xC0, -1000.0f) == -1000.0f && FoeFloor(&s, 0, 7.0f) == 7.0f);
    CK(FoeFloorsSet(&s, k, f, 1) == 1 && FoeFloor(&s, 0xB0, -1000.0f) == -1000.0f && FoeFloorsSet(&s, 0, 0, 3) == 0 && FoeFloor(&s, 0xA0, -1.0f) == -1.0f);
    printf(fails ? "combat_foe_test: %d FAILED\n" : "combat_foe_test: OK\n", fails); return fails != 0;
}
