// user 2026-12-25: 'Repeat last move' chain history (move_chain_hist.h) on Rodrigo's live 17:39 sequence.
#include <stdio.h>
#include "../../training/moves/move_chain_hist.h"
static int fails;
#define CHECK(c, ...) do { if (!(c)) { ++fails; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
// event kinds as MlNote sees them: B = rest / idle / step (break), H = a new attack the boss started (take), P = a piece of the running attack
typedef struct { char k; uint32_t act; uint32_t t; } Ev;
static uint32_t pc[MCH_PC], pcms[MCH_PC], tpc; static int npc;
static void Feed(MchHist* h, const Ev* e, int n) {
    for (int i = 0; i < n; ++i) {
        if (npc > 0) pcms[npc - 1] = e[i].t - tpc;
        if (e[i].k == 'B') { MchBreak(h); }
        else if (e[i].k == 'H') { MchPieces(h, pc, pcms, npc); MchHead(h, e[i].act, e[i].t); pc[0] = e[i].act; pcms[0] = 0; npc = 1; tpc = e[i].t; }
        else if (e[i].k == 'P' && npc < MCH_PC) { pc[npc] = e[i].act; pcms[npc] = 0; ++npc; tpc = e[i].t; }
    }
}
int main(void) {
    // Nioh3Training.log 17:39:24-17:39:50 (ms of day): own AI, then Shift + 2 at 17:39:50.633
    static const Ev live[] = {
        {'B', 0x3FC, 64764078}, {'H', 0x52EE, 64765028}, {'H', 0x560E, 64767978}, {'H', 0x52DA, 64771044}, {'H', 0x61A8, 64775479},
        {'H', 0x52EE, 64778981}, /* 0x4E35 phase change: an attack, not captured, no break */ {'B', 0x2, 64785548},
        {'H', 0x55F0, 64785598}, {'P', 0x55F1, 64787466}, {'P', 0x55F2, 64789251},
    };
    MchHist h; memset(&h, 0, sizeof h); npc = 0;
    Feed(&h, live, (int)(sizeof live / sizeof live[0]));
    MchPieces(&h, pc, pcms, npc);  // what Shift + 2 reads for the newest chain (MlCombo, live)
    const MchChain* c0 = MchGet(&h, 0); const MchChain* c1 = MchGet(&h, 1);
    CHECK(h.n == 2, "two chains recorded, got %d", h.n);
    CHECK(c0 && c0->nh == 1 && c0->head[0] == 0x55F0, "newest chain = the 6-hit head 0x55F0");
    CHECK(c0 && c0->npc == 3 && c0->pc[1] == 0x55F1 && c0->pc[2] == 0x55F2 && c0->pcms[0] == 1868 && c0->pcms[1] == 1785,
          "newest chain keeps its pieces 0x55F0 (1868) > 0x55F1 (1785) > 0x55F2");
    CHECK(c1 && c1->nh == 5 && c1->head[0] == 0x52EE && c1->head[1] == 0x560E && c1->head[2] == 0x52DA && c1->head[3] == 0x61A8 && c1->head[4] == 0x52EE,
          "the chain before = 0x52EE > 0x560E > 0x52DA > 0x61A8 > 0x52EE (what the user wanted)");
    CHECK(c1 && c1->t0 == 64765028 && c1->npc == 0, "it started at 17:39:25.028 and is a sequence (no single-attack pieces)");
    CHECK(MchGet(&h, 2) == 0, "nothing older recorded");
    // a later attack after rest: the 6-hit chain moves to back 1 and keeps its pieces
    static const Ev more[] = { {'B', 0x2, 64792000}, {'H', 0x59D9, 64793000} };
    Feed(&h, more, 2);
    const MchChain* o = MchGet(&h, 1);
    CHECK(o && o->head[0] == 0x55F0 && o->npc == 3 && o->pc[2] == 0x55F2, "older one-attack chain keeps its combo pieces");
    CHECK(MchGet(&h, 2) && MchGet(&h, 2)->nh == 5, "the 5-attack chain is now back 2");
    // cap: 7 attacks back to back = a chain of MCH_HEADS, then a new one
    MchHist g; memset(&g, 0, sizeof g);
    for (int k = 0; k < 7; ++k) MchHead(&g, 0x5000 + k, 1000 + k);
    CHECK(g.n == 2 && g.c[1].nh == MCH_HEADS && g.c[0].nh == 1 && g.c[0].head[0] == 0x5006, "chain capped at %d attacks", MCH_HEADS);
    // ring keeps MCH_N chains, newest first
    MchHist r; memset(&r, 0, sizeof r);
    for (int k = 0; k < MCH_N + 2; ++k) { MchHead(&r, 0x6000 + k, 1 + k); MchBreak(&r); }
    CHECK(r.n == MCH_N && r.c[0].head[0] == 0x6000 + MCH_N + 1 && r.c[MCH_N - 1].head[0] == 0x6002, "ring of %d chains", MCH_N);
    printf(fails ? "chain_hist_test: %d FAILED\n" : "chain_hist_test: all passed\n", fails);
    return fails ? 1 : 0;
}
