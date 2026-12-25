// cc_hand_glow.h - [HandGlow]: a round glow on the hands of the player, off by default. Hand: 0 off, 1 right, 2 left, 3 both; colour, Size and outline as in the
// other groups. It is effect 11815, the soft ball that comes with 11805 on each hand during Arts Proficiency; on its own it runs until it is ended. We start it as we
// start the flashes (cc_rainbow.h), keep its handle, and look every frame: row or mod off, no character (loading, a scene), another character object = ended
// with the game's own function; gone although it is wanted (the game cleared its effects) = started again. The size is written as it starts, so a change of that,
// of the outline or between "a colour" and "the game's own" ends it and starts it anew. Looks only: no status, no gauge, no hit. Game thread only.
// Joints 19 and 20 are the hands (the motion files). Which of the two is the right one was not seen in the game yet. Included by ap_fx_game.h.
#ifndef N3_CC_HAND_GLOW_H
#define N3_CC_HAND_GLOW_H
enum { CCHG_ID = 11815, CCHG_RIGHT = 19, CCHG_LEFT = 20, CCHG_AGAIN_MS = 500 };
static int g_hg_said; static uint64_t g_hg_me; static uint32_t g_hg_as; static DWORD g_hg_at[2];  // for whom; how it was started

static int CcHgRead(const char* f) { const int v = CcUse(f, "HandGlow") ? (int)GetPrivateProfileIntA("HandGlow", "Hand", 0, f) : 0; return v < 0 || v > 3 ? 0 : v; }
static int CcHgAlive(uint32_t handle) {
    const uint64_t mgr = *(const uint64_t*)g_rb_mgr; int yes = 0; if (!mgr || !handle) return 0;
    CcFxLock(mgr, 1);
    __try { const uint8_t* r = CcFxRec(mgr, handle); yes = r && !r[g_fxr.ending]; } __finally { CcFxLock(mgr, 0); }
    return yes;
}
static void CcHgTick(uint64_t me, int on, DWORD now) {
    const int want = on && me ? (int)g_hg_want : 0; if (!want && !g_hg_run[0] && !g_hg_run[1]) return;
    if (!g_ol_state && g_fx_state == 1) CcOlFind();
    if (g_ol_state != 1 || !g_rb_joint) { if (!g_hg_said) { g_hg_said = 1; Log("HAND GLOW: not possible on this game version"); } return; }
    const uint32_t as = (uint32_t)g_lk[KPC_HAND] ^ (uint32_t)g_ol_size[CCOL_HAND] << 1 ^ (KpcC(KPC_HAND) ? 1u : 0u);
    __try {
        for (int i = 0; i < 2; ++i) {
            const int run = want >> i & 1; const int alive = CcHgAlive((uint32_t)g_hg_run[i]);
            if (g_hg_run[i] && (!alive || !run || me != g_hg_me || as != g_hg_as)) { const uint32_t h = (uint32_t)g_hg_run[i]; g_hg_run[i] = 0; if (alive) g_rb_endFx(*(const uint64_t*)g_rb_mgr, h); }
            if (!run || g_hg_run[i] || now - g_hg_at[i] < CCHG_AGAIN_MS) continue;
            g_hg_at[i] = now; t_hg = 1;
            __try { InterlockedExchange(&g_hg_run[i], (LONG)RbSpawnOne(me, CCHG_ID, i ? CCHG_LEFT : CCHG_RIGHT)); } __finally { t_hg = 0; }
            if (g_hg_run[i] && g_hg_said != 2) { g_hg_said = 2; Log("HAND GLOW: started at joint %d", i ? CCHG_LEFT : CCHG_RIGHT); }
        }
        g_hg_me = me; g_hg_as = as;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_hg_run[0] = g_hg_run[1] = 0; InterlockedExchange(&g_hg_want, 0); Log("HAND GLOW: failed (%08lX), off until its row is changed", GetExceptionCode()); }
}
static void CcHgLoad(const char* f, int first) {
    static int was; const int v = CcHgRead(f); if (v == was) return;
    was = v; InterlockedExchange(&g_hg_want, v); if (v || !first) Log("HAND GLOW: %s", !v ? "off" : v == 1 ? "right hand" : v == 2 ? "left hand" : "both hands");
}
#endif
