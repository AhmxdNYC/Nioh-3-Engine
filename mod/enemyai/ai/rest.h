// rest.h - you kneel at a shrine (user 2026-12-23 20:12: he rested in the middle of a wave fight and the next wave stood at the shrine). A rest has no load screen: the game takes every enemy
// away 0.1 s after your kneeling action begins and deals its own ones anew 0.7 s after it; GameState's loading flag stays down (log 19:46:25, 20:03:02). So the action itself is the signal.
// Acts (39 rests of 2026-12-23): 5A8 (you step up to it) -> 2332 (you kneel, the menu) -> 2333 (you get up). The first prayer at a new shrine: 5A8 -> 2788 -> 7D0 -> 5A8 -> 2332.
// 2788 alone is no rest: 7 of its 8 times that day it was a step of your own fighting moves, and every group around the fight would have rolled again.
// Until 2026-12-24 a safety net also took "two or more of the game's own enemies within 60 m gone at once, alive" for a rest. It fired twice (18:59:41, 21:13:10), both times in the middle of a fight: the game had only
// put away enemies at the edge, and 1.2 s later we removed OUR enemies he was fighting (user 21:32: "He was close to death and he slowly disappeared": Sugitani Zenjubo). Only the action and a load count now.
// Who has to know keeps the last g_rest.n he has seen (RestNew).
#pragma once
static int RestAct(uint32_t prev, uint32_t act) { return act == 0x2332u || (act == 0x2333u && prev != 0x2332u) || (act == 0x2788u && prev == 0x5A8u); }
// one of ours who still stands after a rest (ai_host.h AiSpawnSweep): key = his first word, whose character he is now; began = as whom he began (+AB98); chr = whom we asked for
static int AiOurs(uint32_t key, uint32_t began, uint32_t chr) { return chr && (key >> 4 == chr || began == chr); }
#ifndef RX_PURE_ONLY
static struct { uint32_t act; int n; ULONGLONG t; } g_rest;
static void RestTick(void) {   // every frame, before the spawn rules
    const uint64_t me = PlayerChar(), ct = me ? RxCtrl(me) : 0; if (!ct) return; const uint32_t a = ActIdOf(ct); if (a == 0xFFFFFFFFu || a == g_rest.act) return;
    if (RestAct(g_rest.act, a)) { ++g_rest.n; g_rest.t = GetTickCount64(); Log("REST: you kneel at a shrine (act 0x%X) -> every enemy is dealt anew", a); } g_rest.act = a;
}
static int RestNew(int* seen) { if (*seen == g_rest.n) return 0; *seen = g_rest.n; return 1; }
#endif
