// enemies_ready.h - regular enemies, game side (game thread, under g_bsLock): telling an enemy that the player is here, and characters held
// loaded ahead of time. Pure rules: enemies_ready_calc.h. The game calls were found by Hennadiy1 (PR #359).
#pragma once
#include "enemies_ready_calc.h"
static EpTable g_ep;
// What the game's mission scripts do for their own ambushes (Character::SetAwareFlg): FC4EA0(target selector, 1, player 0). Its "who is there?"
// reaction is then called off; the function 2019F84 that clears it names the byte.
static struct { void (*tell)(uint64_t sel, uint8_t on, uint32_t player); uint8_t (*knows)(uint64_t ai, uint32_t player); uint32_t react; } g_kn;
static __attribute__((noinline)) void KnFind(void) {  // worker, once
    const uint32_t t = Grva(0xFC4EA0), k = Grva(0x27E788), r = Grva(0x2019F84);
    if (!t || !k) { Log("BOSSES enemies: \"it knows you\" is not on this game version: they notice you by themselves"); return; }
    __try { if (r) memcpy(&g_kn.react, (const void*)(B + r + 6), 4); } __except (EXCEPTION_EXECUTE_HANDLER) { g_kn.react = 0; }
    if (g_kn.react > 0x1000) g_kn.react = 0;
    g_kn.knows = (uint8_t (*)(uint64_t, uint32_t))GrFn(0x27E788);
    g_kn.tell = (void (*)(uint64_t, uint8_t, uint32_t))GrFn(0xFC4EA0);
}
static __attribute__((noinline)) int KnTell(uint64_t a, int* had) {  // 1 = it knows the player now; had: it did before
    uint64_t ai = 0, br = 0, sel = 0;
    if (!Rd64(a + 0x3B0, &ai) || !ai || !Rd64(ai + 0x50, &br) || !br || !Rd64(br + 0x10, &sel) || !sel) return 0;
    __try {
        if (g_kn.knows(ai, 0)) { *had = 1; return 1; }
        g_kn.tell(sel, 1, 0);
        if (g_kn.react) *(volatile uint8_t*)(sel + g_kn.react) = 0;
        return g_kn.knows(ai, 0) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_kn.tell = 0; Log("BOSSES enemies: \"it knows you\" raised an exception and is off"); return 0; }
}
static void KnStep(EnSlot* s, uint64_t now) {  // once per tick and enemy
    float me[4]; int had = 0;
    if (!(s->flags & N3_EF_KNOWS) || !g_kn.tell || s->knows == EN_KNOW_NO || (s->knows == EN_KNOW_YES && now - s->tAsk < EN_KNOW_LOOK_MS) || !PlayerPos(me)) return;
    const float x = s->at[0] - me[0], z = s->at[2] - me[2];
    if (s->knows == EN_KNOW_YES) {
        if (!EnAskAgain(s, x * x + z * z, now)) return;
        const int ok = KnTell(s->actor, &had);
        if (!had && EnSayAgain(++s->again)) Log("BOSSES enemy %d (chr %u) had lost you %.0f cm away: %s (%d. time)", s->id, s->chr, sqrtf(x * x + z * z), ok ? "told again" : "could not be told", s->again);
        return;
    }
    if (EnTellNow(s, x * x + z * z, now) && KnTell(s->actor, &had)) { s->knows = EN_KNOW_YES; s->tAsk = now; }
    if (s->knows == EN_KNOW_YES) Log("BOSSES enemy %d (way %d) knows you after %llu ms", s->id, s->way, (unsigned long long)(now - s->tAlive));
    else if (s->knows == EN_KNOW_NO) Log("BOSSES enemy %d (way %d) was not told about you within %u s", s->id, s->way, EN_KNOW_MS / 1000);
}
static void EpTick(int loading) {
    uint32_t c; int k;
    if (loading) return;
    while ((k = EpNext(&g_ep, &c)) != 0) { if (k == 1) ResRelease(c); else ResRequest(c); Log("BOSSES enemies: character %u %s", c, k == 1 ? "is no longer held ready" : "is loaded ahead of time"); }
    for (int i = 0; i < EP_HELD; ++i) if (g_ep.h[i].chr) g_ep.h[i].ready = ResReady(g_ep.h[i].chr);
}
