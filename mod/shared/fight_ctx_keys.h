// fight_ctx_keys.h - Fight Context keys (Core v4 ctx_set / ctx_get, n3engine/src/core_api.h) that Training writes and the meters read.
// They carry Training state the meters use for a combo bonus only: without Training every key reads 0 and each meter works alone
// (user rules 3 / 13). C and C++. Needs n3engine/src/core_api.h first.
//   training.frozen          1 while Training's Practice freeze / menu freeze / F9 freeze holds the fight (the meters' clocks stop)
//   training.step            1 while a Practice frame step runs inside that freeze (the clocks run for the step)
//   training.human.<actor>   1 while Training's automatic binding says the boss actor (hex address) is a composed human boss
//   training.kifloor.n       how many Training bosses have a Ki floor other than the game's (Practice KiFloorDepth != 100, hook on)
//   training.kifloor.k<i>    i < n: that boss's Ki struct address K (st + 0x98)
//   training.kifloor.v<i>    i < n: its Ki floor x1000 (the value Training's KiFloor hook gives the game); other actors: the stock floor
#ifndef N3_FIGHT_CTX_KEYS_H
#define N3_FIGHT_CTX_KEYS_H
#include <stdio.h>
#include <stdint.h>
#define N3CTX_TR_FROZEN "training.frozen"
#define N3CTX_TR_STEP "training.step"
static inline void N3CtxHumanKey(char out[48], uint64_t actor) { snprintf(out, 48, "training.human.%llx", (unsigned long long)actor); }
static inline int64_t N3CtxGet(const Nioh3CoreApi* core, const char* key) { return NIOH3_CORE_HAS_V4(core) && core->ctx_get ? core->ctx_get(key, 0) : 0; }
static inline int N3CtxHumanBoss(const Nioh3CoreApi* core, uint64_t actor) { char k[48]; if (!actor || !NIOH3_CORE_HAS_V4(core)) return 0; N3CtxHumanKey(k, actor); return N3CtxGet(core, k) != 0; }
#define N3CTX_KF_N "training.kifloor.n"
#define N3CTX_KF_MAX 26  // Training's boss slots A..Z
static inline void N3CtxKfKey(char out[48], char kv, int i) { snprintf(out, 48, "training.kifloor.%c%d", kv, i); }
// The Ki floor the game uses for Ki struct K: Training's value for its boss, else stock (no Training / depth 100 / another actor).
static inline float N3CtxKiFloor(const Nioh3CoreApi* core, uint64_t K, float stock) {
    if (!K || !NIOH3_CORE_HAS_V4(core) || !core->ctx_get) return stock;
    int64_t n = core->ctx_get(N3CTX_KF_N, 0);
    if (n <= 0) return stock;
    if (n > N3CTX_KF_MAX) n = N3CTX_KF_MAX;
    char k[48];
    for (int i = 0; i < (int)n; ++i) {
        N3CtxKfKey(k, 'k', i);
        if ((uint64_t)core->ctx_get(k, 0) != K) continue;
        N3CtxKfKey(k, 'v', i);
        const int64_t v = core->ctx_get(k, INT64_MIN);
        return v == INT64_MIN ? stock : (float)((double)v / 1000.0);
    }
    return stock;
}
#endif
