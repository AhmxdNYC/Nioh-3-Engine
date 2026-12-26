// trips_again.h - Fight again (trips_abi.h fight_again): the one place where a fight starts again, for every mod and every way in. The steps: trips_again_calc.h.
// Training's session is closed and started through the host table (trips_host_abi.h version 10), every other mod starts its own fight when it is told.
// What comes back in between: trips_refill.h. The page and the object: trips_gate.h.
#pragma once
static TfAgain g_tf;        // under g_tp_lock
static TpAgain g_tp_again;  // who offers it (under g_tp_lock)
static int AgHost(void) { return TH(AgainClose) && TH(AgainStart) && Session(N3TRIPS_SESSION_ACTIVE); }
static int TpSvcFightAgain(const char* owner, const char* why) {
    char o[25] = "";
    AcquireSRWLockExclusive(&g_tp_lock);
    const uint32_t now = GetTickCount();
    if (owner && *owner) snprintf(o, sizeof o, "%.24s", owner);
    else if (TpAgainLive(&g_tp_again, now)) snprintf(o, sizeof o, "%s", g_tp_again.owner);
    else if (AgHost() && !Session(N3TRIPS_SESSION_RUSH)) snprintf(o, sizeof o, "Training");
    const int r = !strcmp(o, "Training") && !AgHost() ? 0 : TfAsk(&g_tf, o, why, now);
    ReleaseSRWLockExclusive(&g_tp_lock);
    if (r == 1) InterlockedExchange(&g_tg_again, 1);  // the Return object goes at once
    if (r == 1) Log("FIGHT AGAIN: %s (%s)", o, why ? why : "");
    return r != 0;
}
static int TpSvcAgainOffer(const char* owner, int on) {
    AcquireSRWLockExclusive(&g_tp_lock); const int ok = TpAgainOffer(&g_tp_again, owner, on, GetTickCount()); ReleaseSRWLockExclusive(&g_tp_lock);
    return ok;
}
static int TpSvcAgainAsk(void) { return TpSvcFightAgain(0, "Return page"); }
static int TpSvcAgainTake(const char* owner) {
    AcquireSRWLockExclusive(&g_tp_lock); const int ok = TfTake(&g_tf, owner, GetTickCount()); ReleaseSRWLockExclusive(&g_tp_lock);
    return ok;
}
static int AgBegan(const char* owner) { AcquireSRWLockExclusive(&g_tp_lock); const int ok = TfBegan(&g_tf, owner, GetTickCount()); ReleaseSRWLockExclusive(&g_tp_lock); return ok; }
static void AgainTick(void) {
    if (!g_tf.st) return;
    const uint8_t* gs = GameState(); char o[25], w[48];
    AcquireSRWLockExclusive(&g_tp_lock);
    snprintf(o, sizeof o, "%s", g_tf.owner); snprintf(w, sizeof w, "%s", g_tf.why);
    const int host = !strcmp(o, "Training") && AgHost(), r = TfStep(&g_tf, !gs || gs[2] || g_rh.active || g_rh.want, host, GetTickCount());
    ReleaseSRWLockExclusive(&g_tp_lock);
    if (r == TF_LATE) { Log("FIGHT AGAIN: %s (%s): not started (a load that does not end, or the mod does not answer)", o, w); return; }
    if (r != TF_HOST && r != TF_TELL) return;
    TgSvcDrop(o);  // the Return object of the old fight; its owner asks for it again at the end of the new one
    if (r == TF_TELL) { Log("FIGHT AGAIN: %s starts its fight", o); return; }
    g_th.AgainClose(w);
    RefillSession(w);
    g_th.AgainStart(w);
}
