// seen_test.c - each enemy has his own memory (ai/seen.h): who has not seen it knows nothing, what counts as one use, how long it is kept.
#include <stdio.h>
#include "../../ai/seen.h"
static int fails;
#define CK(c) do { if (!(c)) { if (++fails < 20) printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static SeMan M[SE_N];
int main(void) {
    const GcAct *ts = GcFind(0x5766, 0x6319), *tf = GcFind(0x5F98, 0x63A8), *sp = GcFind(0xAC06, 0x6334), *te = GcFind(0xDD8A, 0x63BD), *ws = GcFind(0x19D8, 0x62ED); CK(ts && tf && sp && te && ws); if (fails) return 1;
    CK(SeKey(ts) == SeKey(tf) && SeKey(ts) != SeKey(ws) && SeKey(sp) == SE_SPIN && SeKey(te) == SE_TORNADO); int own = 0; for (int i = 0; i < GC_ACTS; ++i) { CK(SeKey(&kGcAct[i])); own += kGcAct[i].area == GC_OWN; } CK(own);   /* a variant is the same move, every spin has a key */
    SeUse u; memset(&u, 0, sizeof u); const uint32_t K = SeKey(ts); uint64_t t = 1000;
    // the first group sees it twice, the second comes later: it knows nothing
    CK(SeNext(&u, K, 0x6319, 0, t)); for (int i = 0; i < 4; ++i) SeNote(SeOf(M, 0x1000 + (uint64_t)i, 7, t, 1), K, u.use, t); CK(!SeNext(&u, K, 0x6319, 20, t += 300) && !SeNext(&u, K, 0x631A, 120, t += 300)); for (int i = 0; i < 4; ++i) CK(!SeCount(SeOf(M, 0x1000 + (uint64_t)i, 7, t, 0), K, u.use, t, 7000) && SeSaw(SeOf(M, 0x1000 + (uint64_t)i, 7, t, 0), u.use));
    SeEnd(M, u.use, t += 2000); const uint32_t first = u.use; CK(SeNext(&u, K, 0x6319, 0, t += 100) && u.use == first + 1); for (int i = 2; i < 6; ++i) SeNote(SeOf(M, 0x1000 + (uint64_t)i, 7, t, 1), K, u.use, t);
    CK(SeCount(SeOf(M, 0x1002, 7, t, 0), K, u.use, t, 7000) == 1 && SeCount(SeOf(M, 0x1000, 7, t, 0), K, u.use, t, 7000) == 1 && SeCount(SeOf(M, 0x1004, 7, t, 0), K, u.use, t, 7000) == 0 && SeSaw(SeOf(M, 0x1004, 7, t, 0), u.use) && !SeSaw(SeOf(M, 0x1000, 7, t, 0), u.use) && !SeSaw(0, u.use) && !SeCount(0, K, 0, t, 7000));
    CK(!SeCount(SeOf(M, 0x1002, 7, t, 0), SeKey(ws), u.use, t, 7000));   /* another art */
    // somebody else at the same address, or with his handle, is not him
    CK(!SeOf(M, 0x1002, 8, t, 0) && !SeOf(M, 0x2002, 7, t, 0)); SeMan* n = SeOf(M, 0x1002, 8, t, 1); CK(n && !SeCount(n, K, 0, t, 7000) && !SeOf(M, 0x1002, 7, t, 0));
    // kept for the time from the END of it
    SeMan* a = SeOf(M, 0x1000, 7, t, 0); CK(a && SeCount(a, K, 999, 3600 + 6999, 7000) == 1 && SeCount(a, K, 999, 3600 + 7000, 7000) == 0);
    // one use: a loop is none of its own, the first act from its beginning is, and so is the same act twice
    memset(&u, 0, sizeof u); CK(SeNext(&u, 5, 1, 0, 1) && !SeNext(&u, 5, 1, 30, 2) && !SeNext(&u, 5, 2, 0, 3) && !SeNext(&u, 5, 2, 40, 4) && !SeNext(&u, 5, 2, 0, 5) && SeNext(&u, 5, 1, 0, 6) && SeNext(&u, 5, 1, 0, 7) == 0); CK(!SeNext(&u, 5, 1, 50, 8) && SeNext(&u, 5, 1, 2, 9) && SeNext(&u, 6, 1, 3, 10) && u.use == 4);
    // more enemies than pages: the one seen longest ago goes
    memset(M, 0, sizeof M); for (int i = 0; i < SE_N + 3; ++i) SeNote(SeOf(M, 0x5000 + (uint64_t)i, 1, 100 + (uint64_t)i, 1), K, 1, 100); CK(!SeOf(M, 0x5000, 1, 900, 0) && !SeOf(M, 0x5002, 1, 900, 0) && SeOf(M, 0x5003, 1, 900, 0) && SeOf(M, 0x5000 + SE_N + 2, 1, 900, 0));
    // more uses than lines
    SeMan* q = SeOf(M, 0x5003, 1, 900, 0); for (uint32_t i = 10; i < 40; ++i) SeNote(q, K, i, 1000); CK(SeCount(q, K, 39, 1001, 7000) == SE_H - 1);
    printf("seen_test: %d failed\n", fails); return fails != 0; }
