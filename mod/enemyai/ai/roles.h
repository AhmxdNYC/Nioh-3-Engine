// roles.h - runtime role assignment (DESIGN 8.2 / TODO 3.3). Pure logic, tested in tests/roles_test.c.
// Data: roles_data_gen.h (per AI file: primary / secondary role, fixed flag). Yokai with a reviewed role are FIXED (one role per type);
// everything else (humans, skeletons, unreviewed files) is FLEXIBLE: it starts as its primary and the group fills the roles it lacks
// from the secondary role. Support is uncapped (rule 45 dropped). Decided on aggro and whenever the set of living enemies changes, never per frame.
#pragma once
#include <stdint.h>
#include "roles_data_gen.h"
enum { RO_NONE = 0, RO_PRESSER, RO_BREAKER, RO_ANCHOR, RO_SKIRM, RO_RANGED, RO_DISRUPT, RO_SWARM, RO_ZONER, RO_SUPPORT, RO_SETUP, RO_MAGNET, RO_N };
static const char* const kRoName[RO_N] = {"-", "Presser", "Breaker", "Anchor", "Skirmisher", "Ranged", "Disruptor", "Swarmer", "Zoner", "Support", "Setup", "Magnet"};
// role bits of an enemy: his build decides for a few characters (kRoKey: small Jailer Oni, grown Gaki), else his move file
static int RoData(int file, uint32_t key) { if (key) for (int i = 0; i < RO_NKEY; ++i) if (kRoKey[i].key == key) return kRoKey[i].v; return file >= 0 && file < RX_NFILES ? kRoData[file] : 0; }
// classes for the make-up of a group (DESIGN 8.8): 0 presser, 1 skirmisher / swarmer, 2 control, 3 core. The same table as tools/gen_base_roles.py
enum { RO_NCLS = 4 };
static int RoClass(int role) { static const uint8_t c[RO_N] = {0, 0, 3, 3, 1, 2, 2, 1, 2, 2, 2, 2}; return role >= 0 && role < RO_N ? c[role] : 0; }
static __attribute__((unused)) int RoPrimary(int file) { return file >= 0 && file < RX_NFILES ? (kRoData[file] & 15) : 0; }
static __attribute__((unused)) int RoSecond(int file) { return file >= 0 && file < RX_NFILES ? ((kRoData[file] >> 4) & 15) : 0; }
static __attribute__((unused)) int RoFixed(int file) { return file >= 0 && file < RX_NFILES && (kRoData[file] & 256); }
// roles[i] for n enemies with move files file[i] (-1 unknown). Deterministic: ties go to the lower index (caller sorts by chr pointer).
static void RoAssignData(int n, const int* d, int* role) {   // d = RoData of every enemy
    int cnt[RO_N] = {0};
    for (int i = 0; i < n; ++i) { int p = d[i] & 15; role[i] = p ? p : RO_PRESSER; ++cnt[role[i]]; }
    // ONE Breaker per group (user 2026-12-07; grabs: only one enemy should be the dedicated grabber): a FLEXIBLE enemy that would be a second Breaker takes its secondary role
    // (Presser when that is none / also Breaker). Fixed-role yokai keep their reviewed role. The fixed Breaker, else the first flexible one, stays. When the Breaker dies the caller
    // re-runs this on the new set, and the composition fill below hands the role to a flexible enemy whose secondary is Breaker.
    if (n >= 2) {
        int keep = -1; for (int i = 0; i < n; ++i) if (role[i] == RO_BREAKER && (d[i] & 256)) { keep = i; break; }
        if (keep < 0) for (int i = 0; i < n; ++i) if (role[i] == RO_BREAKER) { keep = i; break; }
        for (int i = 0; i < n; ++i) if (role[i] == RO_BREAKER && i != keep && !(d[i] & 256)) {
            const int sec = d[i] >> 4 & 15; --cnt[RO_BREAKER]; role[i] = (sec && sec != RO_BREAKER) ? sec : RO_PRESSER; ++cnt[role[i]]; }
    }
    // Support is NOT capped (user decision 2026-12-03): every Support-role enemy keeps it; its purpose is met by companions (top-ups), not by a quota.
    // composition: a group of 3+ flexible enemies lacks Breaker / Skirmisher / Anchor -> a flexible enemy whose secondary is that role takes it
    // (only from a role held by 2+ enemies, so no role is emptied to fill another)
    static const int want[3] = {RO_BREAKER, RO_SKIRM, RO_ANCHOR};
    if (n >= 3) for (int w = 0; w < 3; ++w) {
        const int r = want[w]; if (cnt[r]) continue;
        for (int i = 0; i < n; ++i) if (!(d[i] & 256) && (d[i] >> 4 & 15) == r && cnt[role[i]] >= 2) { --cnt[role[i]]; role[i] = r; ++cnt[r]; break; }
    }
}
static __attribute__((unused)) void RoAssign(int n, const int* file, int* role) { int d[64]; if (n > 64) n = 64; for (int i = 0; i < n; ++i) d[i] = RoData(file[i], 0); RoAssignData(n, d, role); }
