// bossrush_acts.h - a run of bosses with cards: another arena for each boss (which: bossrush_acts_calc.h). While the cards are up after a kill, the next arena is
// loaded ahead by the Trips tool; the run's own trip then takes the player there with the boss placed on arrival. An arena that does not come is no end: the
// boss is fought in the last arena that worked. Included by bossrush_driver.h (BR_CARDS 1); without cards bossrush_nopicks.h answers.
#pragma once
std::vector<int> g_acts;               // the run's way: an arena row for each boss. Empty = one arena for the whole run
int g_actsAt = -1, g_actsGood = -1;    // the boss whose arena is set; the last arena where a fight began
uint64_t g_actsSaid = 0;
bool RushActsOn() { return g_rushCfg.arenaBoss.empty() || g_rushCfg.arenaBoss == brush::kArenaFirstBoss; }  // the choice for the next run
bool RushActsRun() { return !g_acts.empty(); }
void RushActsBegin() {  // the run is there with its bosses and its code, or the player changed the choice while it is on
    g_acts.clear(); g_actsSaid = 0;
    if (!RushActsOn() || !g_rush.Active()) return;
    std::vector<int> open, bosses;
    for (int i : RushArenaRows()) if (!RushTrainTripWhy(i)) open.push_back(i);
    for (const auto& e : g_rush.e) bosses.push_back(RushRowById(e.id));
    g_acts = brush::ActPlan(g_rows, open, bosses, (uint32_t)g_pk.code);
    if (!RushActsRun()) { Log(BR_LOG ": not enough arenas can be reached for a new one each time (%d): the whole run is in one", (int)open.size()); return; }
    std::string way; for (int i : g_acts) { way += way.empty() ? "" : " "; way += g_rows[(size_t)i].id; }
    Log(BR_LOG ": a new arena for each boss, %d bosses to a map: %s", brush::kActBosses, way.c_str());
    if (g_rush.phase == brush::kQueued && g_rush.cur == 0) { g_actsAt = 0; g_actsGood = -1; g_rushRunArena = g_acts[0]; }
}
void RushActsTick(uint64_t now) {  // every pass of a run, before the next boss is asked for
    brush::Run& r = g_rush;
    if (!RushActsRun() || r.cur < 0 || r.cur >= (int)g_acts.size()) return;
    if (r.phase == brush::kFighting) { g_actsGood = g_rushRunArena; return; }
    if (r.phase != brush::kQueued || g_rushTrip.on) return;
    if (g_actsAt != r.cur) {
        g_actsAt = r.cur;
        if (g_rushRunArena != g_acts[(size_t)r.cur]) {
            g_rushRunArena = g_acts[(size_t)r.cur];
            g_rushArenaRow.store(g_rushRunArena); g_rushInArena.store(0);  // he still stands in the last one
            if (r.readyAt < now + 600) r.readyAt = now + 600;              // until that was looked at anew
            g_actsSaid = 0;
        }
    }
    if (!r.cur || g_rushInArena.load() == 1 || now - g_actsSaid < 1000 || !N3_SVC_HAS(g_trips, N3TripsApi, run_move_state) || !g_trips->arena_ahead) return;
    g_actsSaid = now;
    const Row& a = g_rows[(size_t)g_rushRunArena]; const float* p = a.arenaOk ? a.arena : brush::ArenaPoint(a);
    if (!p) return;
    N3ArenaPlace q{}; q.size = sizeof q; q.world = a.world; for (int i = 0; i < 3; ++i) q.pos[i] = p[i];
    snprintf(q.name, sizeof q.name, "%.47s", a.name);
    g_trips->arena_ahead(BR_ID, &q);  // another map: refused, that one comes with its loading screen
}
// The arena did not come: the boss is asked for once more where the last fight was. false = there is no other place
bool RushActsBack(uint64_t now, const char* why) {
    brush::Run& r = g_rush;
    if (!RushActsRun() || g_actsGood < 0 || g_actsGood == g_rushRunArena) return false;
    Log(BR_LOG ": %s's arena did not come (%s): the fight is in the last one", g_rows[(size_t)g_rushRunArena].name, why ? why : "?");
    g_rushRunArena = g_acts[(size_t)r.cur] = g_actsGood;
    g_rushArenaRow.store(g_rushRunArena); g_rushInArena.store(0);
    g_rushArenaFails = 0; g_rushTravelFight = false; g_rushTravelBossRow.store(-1); g_rushWait[0] = 0;
    r.phase = brush::kQueued; r.readyAt = now + 1500;
    return true;
}
