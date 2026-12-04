// encounter_cfg.h - configuration for the encounter / role-lean / spawn features (DESIGN 8.8 - 8.11, TODO 3.18, 3.19, 1.17, 5.6).
// [Encounter] and [Roles] Lean* are used by squad_rules.h (live fight membership EcFight = TODO 3.19, role lean EcHonour = 3.18; code
// 2026-12-03 20:30, untested). [Spawns] is still config only (spawn module = 1.17 / 5.6). Pure helpers are unit-tested.
#ifndef ENCOUNTER_CFG_H
#define ENCOUNTER_CFG_H
#include <stdint.h>
// ---- [Encounter]: who counts as part of the live fight (cm / ms) ----
static int g_ec_engage_cm = 1500;   // engaged: aware of the player (squad_rules.h SqAware) or within this distance
static int g_ec_link_cm = 1100;     // linked: within this distance of an engaged enemy (aggro or not)
static int g_ec_hold_ms = 5000;     // stays in the fight this long after leaving the ranges
// ---- [Roles] lean: how strongly roles steer the picks, by number of hostiles in the fight (percent) ----
static int g_ec_lean[4] = {0, 35, 70, 100};   // 1 enemy, 2, 3-4, 5+
// ---- [Spawns]: composition adds (pockets; OFF by default) and camp growth (ON by default) ----
static int g_ec_adds = 0;                                   // CompositionAdds
static int g_ec_share[3] = {25, 33, 50};                    // % of eligible solo / pair / group pockets that get adds
static int g_ec_addmax[3] = {3, 3, 2};                      // most adds per solo / pair / group pocket
static int g_ec_wt[3] = {3, 2, 1};                          // weights for 1 / 2 / 3 adds (toward fewer)
static int g_ec_cluster_m = 30;                             // at most one add pocket within this radius
static int g_ec_seed = 1;                                   // same seed = same adds
static int g_ec_camp = 1, g_ec_camp_pct = 40, g_ec_camp_max = 6, g_ec_camp_spread_m = 3;  // CampAdds, CampAddPct, CampAddMax, CampAddSpreadM
static int EcClamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
// role lean (percent 0-100) for a fight with n hostiles
static __attribute__((unused)) int EcLeanFor(int n) { return n <= 1 ? g_ec_lean[0] : n == 2 ? g_ec_lean[1] : n <= 4 ? g_ec_lean[2] : g_ec_lean[3]; }
// share of pockets of size n (1 = solo, 2 = pair, 3+ = group) that get adds, percent; 0 when the switch is off
static __attribute__((unused)) int EcShareFor(int n) { return !g_ec_adds ? 0 : g_ec_share[n <= 1 ? 0 : n == 2 ? 1 : 2]; }
static __attribute__((unused)) int EcAddMaxFor(int n) { return g_ec_addmax[n <= 1 ? 0 : n == 2 ? 1 : 2]; }
// number of adds for a pocket of size n from roll r in [0, 100): weights over 1..max, clamped
static __attribute__((unused)) int EcAddCount(int n, int r) {
    const int mx = EcAddMaxFor(n); if (mx <= 0) return 0;
    int tot = 0; for (int i = 0; i < mx; ++i) tot += g_ec_wt[i < 3 ? i : 2];
    if (tot <= 0) return 1;
    int x = (EcClamp(r, 0, 99) * tot) / 100, acc = 0;
    for (int i = 0; i < mx; ++i) { acc += g_ec_wt[i < 3 ? i : 2]; if (x < acc) return i + 1; }
    return mx;
}
// extra bodies for a camp whose live record set has n members
static __attribute__((unused)) int EcCampAdds(int n) { if (!g_ec_camp || n <= 0) return 0; int a = (n * g_ec_camp_pct + 99) / 100; if (a < 1) a = 1; return a > g_ec_camp_max ? g_ec_camp_max : a; }
// ---- live fight membership (DESIGN 8.10, TODO 3.19; used by squad_rules.h since 2026-12-03 20:30) ----
// n enemies: d[i] = distance to the player (cm), x / z = ground position (cm), aware[i] = the enemy is aware of the player (game's own
// check +27E788, FINDINGS 27; may be 0 = unknown for all). inT[i] = last time (ms) enemy i was in the fight (0 = never); the caller keeps
// it per enemy, this function updates it. in[i]: 1 engaged, 2 linked, 3 held, 0 out. Returns the member count.
// Engaged: aware of the player, or d <= EngageM. Linked: within LinkM of an ENGAGED enemy (one hop, so a chain of camp members does not
// pull in the whole map). Hysteresis: a member that leaves both stays in for HoldMs.
static __attribute__((unused)) int EcFight(int n, const int* d, const float* x, const float* z, const uint8_t* aware, uint64_t* inT, uint64_t now, uint8_t* in) {
    int k = 0;
    const float l2 = (float)g_ec_link_cm * (float)g_ec_link_cm;
    for (int i = 0; i < n; ++i) in[i] = d[i] >= 0 && (d[i] <= g_ec_engage_cm || (aware && aware[i]));
    for (int i = 0; i < n; ++i) {
        if (in[i] || d[i] < 0) continue;
        for (int j = 0; j < n; ++j) {
            if (j == i || in[j] != 1) continue;   // engaged only (one hop)
            const float dx = x[i] - x[j], dz = z[i] - z[j];
            if (dx * dx + dz * dz <= l2) { in[i] = 2; break; }
        }
    }
    for (int i = 0; i < n; ++i) {
        if (in[i]) inT[i] = now;
        else if (inT[i] && now - inT[i] < (uint64_t)g_ec_hold_ms) in[i] = 3;   // held
        if (in[i]) ++k;
    }
    return k;
}
// role lean: one roll per decision; 1 = honour the role-preferred performer this time (DESIGN 8.9). lean 0 = never, 100 = always.
static __attribute__((unused)) int EcHonour(int lean, uint32_t roll) { return lean > 0 && (int)(roll % 100u) < lean; }
#ifndef RX_PURE_ONLY
static void EcLoadIni(const char* ini) {
    g_ec_engage_cm = EcClamp((int)GetPrivateProfileIntA("Encounter", "EngageM", 15, ini), 3, 100) * 100;
    g_ec_link_cm = EcClamp((int)GetPrivateProfileIntA("Encounter", "LinkM", 11, ini), 0, 60) * 100;
    g_ec_hold_ms = EcClamp((int)GetPrivateProfileIntA("Encounter", "HoldMs", 5000, ini), 0, 60000);
    g_ec_lean[0] = EcClamp((int)GetPrivateProfileIntA("Roles", "LeanSolo", 0, ini), 0, 100);
    g_ec_lean[1] = EcClamp((int)GetPrivateProfileIntA("Roles", "LeanPair", 35, ini), 0, 100);
    g_ec_lean[2] = EcClamp((int)GetPrivateProfileIntA("Roles", "LeanGroup", 70, ini), 0, 100);
    g_ec_lean[3] = EcClamp((int)GetPrivateProfileIntA("Roles", "LeanCrowd", 100, ini), 0, 100);
    g_ec_adds = GetPrivateProfileIntA("Spawns", "CompositionAdds", 0, ini) != 0;
    g_ec_share[0] = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddShareSolo", 25, ini), 0, 100);
    g_ec_share[1] = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddSharePair", 33, ini), 0, 100);
    g_ec_share[2] = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddShareGroup", 50, ini), 0, 100);
    g_ec_addmax[0] = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddMaxSolo", 3, ini), 0, 8);
    g_ec_addmax[1] = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddMaxPair", 3, ini), 0, 8);
    g_ec_addmax[2] = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddMaxGroup", 2, ini), 0, 8);
    { char w[64] = ""; GetPrivateProfileStringA("Spawns", "AddWeights", "3,2,1", w, sizeof w, ini);
      int a = 3, b = 2, c = 1; if (sscanf(w, "%d , %d , %d", &a, &b, &c) >= 1) { g_ec_wt[0] = EcClamp(a, 0, 100); g_ec_wt[1] = EcClamp(b, 0, 100); g_ec_wt[2] = EcClamp(c, 0, 100); } }
    g_ec_cluster_m = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddClusterM", 30, ini), 0, 200);
    g_ec_seed = (int)GetPrivateProfileIntA("Spawns", "AddSeed", 1, ini);
    g_ec_camp = GetPrivateProfileIntA("Spawns", "CampAdds", 1, ini) != 0;
    g_ec_camp_pct = EcClamp((int)GetPrivateProfileIntA("Spawns", "CampAddPct", 40, ini), 0, 300);
    g_ec_camp_max = EcClamp((int)GetPrivateProfileIntA("Spawns", "CampAddMax", 6, ini), 0, 20);
    g_ec_camp_spread_m = EcClamp((int)GetPrivateProfileIntA("Spawns", "CampAddSpreadM", 3, ini), 1, 15);
    Log("ENCOUNTER ini (engage / link / hold / lean used by squad rules roles; adds / camp config only): engage %d cm, link %d cm, hold %d ms | lean %d/%d/%d/%d | adds %d share %d/%d/%d max %d/%d/%d weights %d,%d,%d cluster %d m seed %d | camp %d pct %d max %d spread %d m",
        g_ec_engage_cm, g_ec_link_cm, g_ec_hold_ms, g_ec_lean[0], g_ec_lean[1], g_ec_lean[2], g_ec_lean[3], g_ec_adds, g_ec_share[0], g_ec_share[1], g_ec_share[2],
        g_ec_addmax[0], g_ec_addmax[1], g_ec_addmax[2], g_ec_wt[0], g_ec_wt[1], g_ec_wt[2], g_ec_cluster_m, g_ec_seed, g_ec_camp, g_ec_camp_pct, g_ec_camp_max, g_ec_camp_spread_m);
}
#endif
#endif
