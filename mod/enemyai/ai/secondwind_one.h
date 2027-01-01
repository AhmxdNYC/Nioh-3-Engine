// secondwind_one.h - [SecondWind] AlwaysOne (user 2027-01-01: "a toggle to cause Second Wind to always appear for one enemy in the group so I can showcase easily"; off as shipped): every pack roll is won, and
// exactly one of each group gets up again. Whoever drops below HpPct first is chosen; if he dies before his countdown is over, the others are open again and the next one below HpPct is chosen, until one has turned.
// Then nobody else of that group, nor who joins it while one of them lives, until the usual reset (rest, death, warp, left behind). Off: nothing here is asked. Pure; the game's side is secondwind.h. Tests: tests/ai/secondwind_one_test.c.
#pragma once
typedef struct { int st, grp, done, live, near_; } SwOneE;   // st as g_sw: 1 counting, 2 / 3 cursed, 4 decided: not him, 5 chosen. done = one of his group has turned. near_ = within PackCm of the one asked about
static int SwWon(int one, int test, uint32_t r, int pct) { return one || test || (int)(r % 100u) < pct; }
static int SwOneHolds(const SwOneE* e) { return e->live && (e->st == 1 || e->st == 5); }
// is this one open again? His group has nobody who is about to turn and nobody who has
static int SwOneOpen(const SwOneE* e, int n, int i) {
    if (e[i].st != 4 || e[i].done || !e[i].grp) return 0;
    for (int j = 0; j < n; ++j) if (e[j].grp == e[i].grp && SwOneHolds(&e[j])) return 0;
    return 1; }
// somebody without an entry fell below HpPct: the group beside him that has its one already (he joins it, no roll), or 0. Sets *done
static int SwOneJoin(const SwOneE* e, int n, int* done) {
    int g = 0; *done = 0;
    for (int j = 0; j < n; ++j) if (e[j].near_ && e[j].live && e[j].grp) { if (e[j].done) { *done = 1; return e[j].grp; } if (SwOneHolds(&e[j])) g = e[j].grp; }
    return g; }
