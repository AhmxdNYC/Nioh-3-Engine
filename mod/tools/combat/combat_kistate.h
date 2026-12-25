// combat_kistate.h - the pressure the boss Ki bar shows (combat_kibar.h). Included after combat_rush.h, whose state it only reads.
// 0 = a clean bar: the player's slow time, a Ki break, no fight. Heat = a wave runs. Called by the render thread: single whole numbers the game thread
// writes; a mix of two ticks shows for one frame at most.
#define KS_BACK_MS 250  /* this long before slow time ends the heat comes back in: he comes again */
#define KS_AHEAD_MS 40.0
static int KsSlowTime(const volatile N3RushBeat* b) { return b->why != N3BE_STAGGER && b->openLeft > KS_BACK_MS && N3BeatSlow((const N3RushBeat*)b, 0); }  // clean = he really lets go (not while his string still runs on); after a stagger the same wave goes on
static float CbRushHeat(void) {
    const volatile N3RushBeat* b = &g_rush_bt; int alive = 0, down = 0;
    { const int n = (int)g_ntg; for (int s = 0; s < n; ++s) if (g_tg[s].hc) { alive = 1; down |= b->useTimed && RushDown(g_tg[s].K); } }
    N3KcEvent(alive && !down && b->evOn && b->evKind > 0 ? b->evKind : 0, RushMs());
    if (alive && !down && b->mark && CbRushPressure() > 0) {                 // the gap or a cancel: over any speed event, and without one. The game thread says it about 60 times a second, between two of its ticks it runs on by itself
        double dt = RushMs() - b->markAt; dt = dt < 0 ? 0 : dt > KS_AHEAD_MS ? KS_AHEAD_MS : dt; N3KcMark(b->mark, b->markLeft - b->markRate * dt);
    } else N3KcMark(0, 0);
    if (!alive || down) return 0;
    if (b->evOn) return b->evKind > 0 && CbRushPressure() > 0 ? 0.18f + 0.82f * b->evLeft : 0;                                                      // the speed event he is in; clean at his normal speed
    if (b->useTimed) { const int k = b->kind; return k == N3R_OD ? 0.95f : k == N3R_FAST ? 0.6f : 0.15f; }  // his attacks cannot be read: no waves, the pressure stands still. The speed instead
    return KsSlowTime(b) ? 0 : CbRushPressure();
}
