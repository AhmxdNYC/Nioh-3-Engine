// combat_mind.h - the service "runmind" in the Combat tool: it only passes the word on, no hook, no game access; whether the boss has a rhythm is combat_rush.h's. Rules: combat_mind_calc.h. Included once by combat.c.
#pragma once
#include "combat_mind_calc.h"
static MnState g_mn; static SRWLOCK g_mn_lk = SRWLOCK_INIT;
static int MindWant(const char* owner, const N3RunMind* m) {
    const uint64_t now = GetTickCount64(); static N3RunMind said; static int was;
    AcquireSRWLockExclusive(&g_mn_lk); const int r = MnWant(&g_mn, owner, m, now), have = m && r; const N3RunMind n = g_mn.m; const int news = r && (have != was || (have && memcmp(&n, &said, sizeof n))); if (r) { was = have; said = n; } ReleaseSRWLockExclusive(&g_mn_lk);
    if (news && have) Log("RUN MIND (%s): smarter enemies %s, %d attack at once, %d in a big fight, attack rate %d %%", owner, n.on ? "on" : "off", n.attackers, n.attackersBig, n.ratePct);
    else if (news) Log("RUN MIND (%s): the run is over", owner);
    return r;
}
static int MindGet(N3RunMind* out) {
    AcquireSRWLockShared(&g_mn_lk); const int r = MnGet(&g_mn, out, GetTickCount64()); ReleaseSRWLockShared(&g_mn_lk);
    if (r && out->size >= sizeof *out) { AcquireSRWLockShared(&g_rush_lock); out->bossRhythm = g_rush_live && N3BeatOn(&g_rush_in); ReleaseSRWLockShared(&g_rush_lock); }
    return r;
}
static int MindHere(const char* owner, int state) {
    AcquireSRWLockExclusive(&g_mn_lk); const uint64_t now = GetTickCount64(); const int was = MnNow(&g_mn, now), r = MnHere(&g_mn, owner, state, now), is = MnNow(&g_mn, now); ReleaseSRWLockExclusive(&g_mn_lk);
    if (was != is) Log("RUN MIND: %s %s", owner ? owner : "?", is == N3RM_RUNS ? "plays the run's enemies" : is == N3RM_READY ? "is ready for a run" : is == N3RM_CANNOT ? "cannot on this game version" : "is off");
    return r;
}
static int MindState(void) { AcquireSRWLockShared(&g_mn_lk); const int r = MnNow(&g_mn, GetTickCount64()); ReleaseSRWLockShared(&g_mn_lk); return r; }
static __attribute__((unused)) int MindRuns(void) { return MindState() == N3RM_RUNS; }   // somebody else gives the run's enemies their attack turns: a rule of this tool for the same thing stands aside
static const N3RunMindApi g_mn_api = {N3_SVC_HDR(N3RunMindApi, N3_RUNMIND_VERSION), MindWant, MindGet, MindHere, MindState};
