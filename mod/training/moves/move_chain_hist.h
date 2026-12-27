// 'Repeat last move' chain history (user 2026-12-25, Rodrigo 478923 live 17:39). Pure: no game reads, unit-tested offline.
#pragma once
#include <stdint.h>
#include <string.h>
// User: "I turned repeat move on but it repeated the 6-hit combo, even though the boss did another completely different combo right before
// that". Log 17:39:25..17:39:50: his own 0x52EE > 0x560E > 0x52DA > 0x61A8 > 0x52EE (> phase change 0x4E35), each piece a fresh AI plan
// straight into the next (no rest), then idle 0x2, then his own 6-hit 0x55F0 > 0x55F1 > 0x55F2 (17:39:45.6). Shift + 2 came at 17:39:50.6,
// 1.4 s into 0x55F2, so 'the last move' really was the 6-hit combo - and the earlier chain could not be picked at all: the recorder only kept
// the last 3 single attack starts, never the chain they formed.
// A chain = the attacks the boss started back to back by itself, with no rest / idle / step / hit reaction between them. The newest
// MCH_N chains are kept per boss, newest first. A one-attack chain also keeps that attack's own pieces (a combo like 0x55F0 > 0x55F1 >
// 0x55F2) and how long each ran.
#define MCH_N 4
#define MCH_HEADS 6
#define MCH_PC 6
typedef struct {
    uint32_t head[MCH_HEADS]; int nh; uint32_t t0;          // attacks the boss started, in order; tick of the first
    uint32_t pc[MCH_PC]; uint32_t pcms[MCH_PC]; int npc;    // one-attack chain: its pieces (pc[0] = head) and ms each ran
} MchChain;
typedef struct { MchChain c[MCH_N]; int n; int open; } MchHist;  // c[0] = newest; open = the newest chain can still grow
// rest / idle / step / reaction: the running chain is complete
static void MchBreak(MchHist* h) { h->open = 0; }
// pieces of the newest chain's attack (kept only while that chain is one attack long)
static void MchPieces(MchHist* h, const uint32_t* pc, const uint32_t* ms, int npc) {
    if (!h->n || h->c[0].nh != 1 || npc < 1 || pc[0] != h->c[0].head[0]) return;
    if (npc > MCH_PC) npc = MCH_PC;
    for (int k = 0; k < npc; ++k) { h->c[0].pc[k] = pc[k]; h->c[0].pcms[k] = ms[k]; }
    h->c[0].npc = npc;
}
// the boss started a new attack by itself
static void MchHead(MchHist* h, uint32_t act, uint32_t now) {
    if (!h->open || !h->n || h->c[0].nh >= MCH_HEADS) {
        memmove(&h->c[1], &h->c[0], sizeof h->c[0] * (MCH_N - 1));
        memset(&h->c[0], 0, sizeof h->c[0]);
        h->c[0].t0 = now ? now : 1;
        if (h->n < MCH_N) ++h->n;
        h->open = 1;
    } else h->c[0].npc = 0;  // a second attack: the chain is a sequence, its first attack's pieces no longer describe it
    h->c[0].head[h->c[0].nh++] = act;
}
// back 0 = newest chain, 1 = the one before ... NULL when not recorded
static const MchChain* MchGet(const MchHist* h, int back) { return back >= 0 && back < h->n && h->c[back].nh > 0 ? &h->c[back] : 0; }
