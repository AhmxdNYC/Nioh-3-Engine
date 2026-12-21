// encounter_cfg.h - [Encounter] live fight membership (EcFight) and [Roles] role lean (EcLeanFor / EcHonour), both used by squad_rules.h
// (DESIGN_VISION section 3). Pure helpers, unit-tested (tests/encounter_cfg_test.c). EcClamp is shared by every [section] loader.
#ifndef ENCOUNTER_CFG_H
#define ENCOUNTER_CFG_H
#include <stdint.h>
// ---- [Encounter]: who counts as part of the live fight (cm / ms) ----
static int g_ec_engage_cm = 1500;   // engaged: aware of the player (squad_rules.h SqAware) or within this distance
static int g_ec_link_cm = 1100;     // linked: within this distance of an engaged enemy (aggro or not)
static int g_ec_hold_ms = 5000;     // stays in the fight this long after leaving the ranges
// ---- [Roles] lean: how strongly roles steer the picks, by number of hostiles in the fight (percent) ----
static int g_ec_lean[4] = {0, 35, 70, 100};   // 1 enemy, 2, 3-4, 5+
static int EcClamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
// role lean (percent 0-100) for a fight with n hostiles
static int EcLeanFor(int n) { return n <= 1 ? g_ec_lean[0] : n == 2 ? g_ec_lean[1] : n <= 4 ? g_ec_lean[2] : g_ec_lean[3]; }
// ---- live fight membership (DESIGN 8.10, TODO 3.19; used by squad_rules.h since 2026-12-03 20:30) ----
// n enemies: d[i] = distance to the player (cm), x / z = ground position (cm), aware[i] = the enemy is aware of the player (game's own
// check +27E788, FINDINGS 27; may be 0 = unknown for all). inT[i] = last time (ms) enemy i was in the fight (0 = never); the caller keeps
// it per enemy, this function updates it. in[i]: 1 engaged, 2 linked, 3 held, 0 out. Returns the member count.
// Engaged: aware of the player, or d <= EngageM. Linked: within LinkM of an ENGAGED enemy (one hop, so a chain of camp members does not
// pull in the whole map). Hysteresis: a member that leaves both stays in for HoldMs.
static int EcFight(int n, const int* d, const float* x, const float* z, const uint8_t* aware, uint64_t* inT, uint64_t now, uint8_t* in) {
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
static int EcHonour(int lean, uint32_t roll) { return lean > 0 && (int)(roll % 100u) < lean; }
#ifndef RX_PURE_ONLY
static void EcLoadIni(const char* ini) {
    g_ec_engage_cm = EcClamp((int)GetPrivateProfileIntA("Encounter", "EngageM", 15, ini), 3, 100) * 100;
    g_ec_link_cm = EcClamp((int)GetPrivateProfileIntA("Encounter", "LinkM", 11, ini), 0, 60) * 100;
    g_ec_hold_ms = EcClamp((int)GetPrivateProfileIntA("Encounter", "HoldMs", 5000, ini), 0, 60000);
    g_ec_lean[0] = EcClamp((int)GetPrivateProfileIntA("Roles", "LeanSolo", 0, ini), 0, 100);
    g_ec_lean[1] = EcClamp((int)GetPrivateProfileIntA("Roles", "LeanPair", 35, ini), 0, 100);
    g_ec_lean[2] = EcClamp((int)GetPrivateProfileIntA("Roles", "LeanGroup", 70, ini), 0, 100);
    g_ec_lean[3] = EcClamp((int)GetPrivateProfileIntA("Roles", "LeanCrowd", 100, ini), 0, 100);
    Log("ENCOUNTER ini (fight membership and role lean, used by the squad rules): engage %d cm, link %d cm, hold %d ms | lean %d/%d/%d/%d",
        g_ec_engage_cm, g_ec_link_cm, g_ec_hold_ms, g_ec_lean[0], g_ec_lean[1], g_ec_lean[2], g_ec_lean[3]);
}
#endif
#endif
