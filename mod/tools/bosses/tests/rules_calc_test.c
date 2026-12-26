// The Fight options of the Bosses tool (rules_calc.h).
#include <stdio.h>
#include <string.h>
#include "../rules_calc.h"
static int g_n, g_fail;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main(void) {
    BrRules b; BrInit(&b);
    CHECK(BrValue(&b, N3_BR_FINAL_BLOW, 1) == 1 && BrValue(&b, N3_BR_LOOT, 1) == 0 && BrValue(&b, N3_BR_FINAL_BLOW_MS, 1) == 6000 && BrValue(&b, N3_BR_COMBO_MS, 1) == 1000);
    CHECK(BrValue(&b, -1, 1) < 0 && BrValue(&b, N3_BR_OWN, 1) < 0 && BrSet(&b, N3_BR_OWN, 1, 0, 1) < 0);
    // an older settings file counts once, and only while the player has set nothing here
    { const int old[N3_BR_OWN] = {0, 1, 1, -1, 99999, 300}; const int other[N3_BR_OWN] = {1, 0, 0, 0, 6000, 1000};
      CHECK(BrCarry(&b, old, N3_BR_OWN) && !b.v[N3_BR_FINAL_BLOW] && b.v[N3_BR_NO_GRAPPLE] && b.v[N3_BR_LOOT] && !b.v[N3_BR_DEATH_ANIM] && b.v[N3_BR_FINAL_BLOW_MS] == 30000 && b.v[N3_BR_COMBO_MS] == 300);
      CHECK(!BrCarry(&b, other, N3_BR_OWN) && b.v[N3_BR_LOOT]); }
    CHECK(BrSet(&b, N3_BR_LOOT, 0, -1, 1) == 0 && BrSet(&b, N3_BR_LOOT, 0, -1, 1) == 0 && BrSet(&b, N3_BR_LOOT, 0, 1, 1) == 1 && BrSet(&b, N3_BR_LOOT, 0, 0, 1) == 0 && BrSet(&b, N3_BR_LOOT, 7, 0, 1) == 1);
    CHECK(BrSet(&b, N3_BR_COMBO_MS, 0, 1, 1) == 400 && BrSet(&b, N3_BR_COMBO_MS, 0, -1, 1) == 300 && BrSet(&b, N3_BR_COMBO_MS, 1, 0, 1) == 200 && BrSet(&b, N3_BR_COMBO_MS, 0, -1, 1) == 200);
    // a run that fixes them: the defaults, no change, and the player's own again after it
    b.fixAt = 1000; CHECK(BrValue(&b, N3_BR_LOOT, 1500) == 0 && BrSet(&b, N3_BR_LOOT, 0, 0, 1500) < 0 && BrValue(&b, N3_BR_LOOT, 1000 + BR_FRESH_MS + 1) == 1);
    // who carries them out: gone a few seconds after its last word
    b.hostAt = 5000; b.bits = 7; CHECK(BrReady(&b, 6000) == 7 && !BrReady(&b, 5000 + BR_FRESH_MS + 1)); b.hostAt = 0; CHECK(!BrReady(&b, 10));
    // the text of the way back: plain signs only, and it fits
    { char s[N3_BR_BEFORE + 1]; memset(s, 'A', sizeof s); s[N3_BR_BEFORE - 1] = 0; CHECK(BrPlain(s) && BrPlain(0) && BrPlain("") && BrPlain("N3FO1-07x") && !BrPlain("a\nb") && !BrPlain("\xE9")); s[N3_BR_BEFORE - 1] = 'A'; s[N3_BR_BEFORE] = 0; CHECK(!BrPlain(s)); }
    printf("rules_calc_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
