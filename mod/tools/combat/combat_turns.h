// combat_turns.h - how many enemies of a run may attack at the same time (ABI v8 run_attackers). The game asks one question before an enemy of a group attacks: does another
// one attack the same player already (A83D4)? Yes = he lets it be and waits again, so stock enemies come one after the other. For the enemies of a run list the answer is
// ours: yes when `cap` of them attack or are on their way to it, while the player is being hit, and right after another one was let go; no otherwise. A boss never waits
// for his helpers. Everybody else, a call for something else, and no run: the answer that was there before, the game's or another mod's.
// The state and the rule; who asks: combat_turns_hook.h. combat_level.h fills the state on the game thread, where the question is asked too. Idea and numbers: Hennadiy1's
// attack turns (mod/enemyai/ai/slots.h). Tests: tests/combat_level_game_test.c
#pragma once
#define N3TN_MOST 8        // of run_attackers
#define N3TN_WAY_MS 900    // so long one who was let go counts although his attack has not begun
#define N3TN_GAP_MS 300    // between two who are let go
#define N3TN_HIT_MS 2500   // the player being hit holds them off for so long at most: then one may come, or a chain of hits would never let him be attacked again
typedef struct { uint64_t ai; int attack, boss; uint64_t letAt; } TnFoe;
static TnFoe g_tn[N3RN_FOES];
static volatile LONG g_tn_cap;                        // 0 = off
static uint64_t g_tn_let, g_tn_hitFrom; static int g_tn_hit;
static volatile LONG g_tn_yes, g_tn_no;               // answers since the run began, for the log
static int TnAnswer(int before, uint64_t brain, uint64_t now) {
    const int cap = (int)g_tn_cap; int me = -1, n = 0;
    if (cap <= 0 || !brain) return before;
    for (int i = 0; i < N3RN_FOES && me < 0; ++i) if (g_tn[i].ai == brain) me = i;
    if (me < 0) return before;
    if (g_tn[me].boss) return 0;
    for (int i = 0; i < N3RN_FOES; ++i) n += i != me && g_tn[i].ai && (g_tn[i].attack || (g_tn[i].letAt && now - g_tn[i].letAt < N3TN_WAY_MS));
    if (n >= cap || (g_tn_let && now - g_tn_let < N3TN_GAP_MS && now >= g_tn_let) || (g_tn_hit && now - g_tn_hitFrom < N3TN_HIT_MS)) { InterlockedIncrement(&g_tn_yes); return 1; }
    g_tn[me].letAt = g_tn_let = now; InterlockedIncrement(&g_tn_no);
    return 0;
}
static __attribute__((noinline)) uint64_t TnBrain(uint64_t a) {
    __try { const uint64_t c = a ? *(volatile uint64_t*)(a + 0x3B0) : 0; return c ? *(volatile uint64_t*)(c + 0x50) : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void TnSet(int i, uint64_t a, int boss) {  // a 0 = nobody. Whoever takes the place of another one starts anew
    TnFoe* t = &g_tn[i]; const uint64_t ai = TnBrain(a); EaAct e;
    if (t->ai != ai) memset(t, 0, sizeof *t);
    if (!ai) return;
    memset(&e, 0, sizeof e); EaActRead(a, 100, &e);
    t->ai = ai; t->boss = boss; t->attack = e.attack != 0;
}
static void TnPlayer(uint64_t pl, uint64_t now) {
    EaAct e; memset(&e, 0, sizeof e); if (pl) EaActRead(pl, 100, &e);
    if (e.react && !g_tn_hit) g_tn_hitFrom = now;
    g_tn_hit = e.react != 0;
}
static void TnOff(void) {
    if (InterlockedExchange(&g_tn_cap, 0)) Log("RUN TURNS off: %ld attacks let go, %ld held back", (long)g_tn_no, (long)g_tn_yes);
    memset(g_tn, 0, sizeof g_tn); g_tn_let = g_tn_hitFrom = 0; g_tn_hit = 0; InterlockedExchange(&g_tn_yes, 0); InterlockedExchange(&g_tn_no, 0);
}
