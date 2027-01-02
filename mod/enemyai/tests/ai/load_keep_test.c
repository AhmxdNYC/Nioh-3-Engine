// load_keep_test.c - load_keep.h: who is written down when a load begins and who goes when it ends. gcc -O1 -I. tests/ai/load_keep_test.c
#include <stdio.h>
#include <string.h>
#define RX_PURE_ONLY
#include "../../ai/load_keep.h"
static int fails, n;
#define CK(c) do { ++n; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
enum { LOADING = 1, ALIVE, DEAD, GONE, FAILED, BYLOAD = 7 };
#define MAY(s, w, h) LkMay(s, w, h, LOADING, ALIVE, GONE, BYLOAD)
static int Has(const char* t, const char* a, const char* b) { const char* x = strstr(t, a); const char* y = strstr(t, b); return x && y && x < y; }
int main(void) {
    CK(MAY(ALIVE, 0, 5) && MAY(LOADING, 0, 5) && MAY(GONE, BYLOAD, 5)); CK(!MAY(ALIVE, 0, 0) && !MAY(LOADING, 0, 0) && !MAY(GONE, BYLOAD, 0));
    CK(!MAY(DEAD, 0, 5) && !MAY(FAILED, BYLOAD, 5) && !MAY(GONE, 0, 5) && !MAY(GONE, 3, 5));
    static LkList l; CK(LkAdd(&l, 0x1000, 0x10053D21, 138854, 1) && l.n == 1); CK(!LkAdd(&l, 0x1000, 7, 138854, 1) && !LkAdd(&l, 0x2000, 0x10053D21, 138854, 1) && l.n == 1);
    CK(!LkAdd(&l, 0, 8, 1, 0) && !LkAdd(&l, 0x3000, 0, 1, 0) && !LkAdd(&l, 0x3000, 8, 0, 0) && l.n == 1); CK(LkAdd(&l, 0x3000, 8, 877853, 0) && l.n == 2);
    CK(LkFind(&l, 0x1000) && LkFind(&l, 0x1000)->boss && LkFind(&l, 0x1000)->chr == 138854 && !LkFind(&l, 0x3000)->boss && !LkFind(&l, 0x2000));
    for (int i = 0; i < 200; ++i) LkAdd(&l, 0x10000 + i, 1000 + i, 1, 0); CK(l.n == LK_MAX);
    // the order of the frame: before the new bosses and the empty ground forget theirs and call new ones
    static char t[200000]; FILE* f = fopen("ai/ai_run.h", "rb"); CK(f != 0); if (f) { t[fread(t, 1, sizeof t - 1, f)] = 0; fclose(f); CK(Has(t, "AI_STEP(LkTick()", "AI_STEP(FbTick()") && Has(t, "AI_STEP(LkTick()", "AI_STEP(EgTick()")); }
    printf("%d checks, %d failed\n", n, fails); return fails != 0;
}
