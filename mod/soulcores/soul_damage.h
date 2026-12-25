// soul_damage.h - how hard a soul core's yokai hits: the two percentages of the Soul Cores tab (Nioh3SoulCores.ini [SoulCore] SoulCoreDamagePct
// for summons, SoulCoreTransformDamagePct for transformations). Pure rules, no game access (tests/soul_damage_test.cpp).
// The yokai is the attacker of its own hits, also in a transformation, so a "my damage" percentage of another mod never reaches them.
#pragma once
enum { SCD_SUMMON = 0, SCD_FORM = 1, SCD_N = 2 };
#define SCD_MIN 10
#define SCD_MAX 1000
static inline int ScdDefault(int which) { return which == SCD_FORM ? 400 : 200; }  // 4x / 2x
static inline int ScdClamp(int v) { return v < SCD_MIN ? SCD_MIN : v > SCD_MAX ? SCD_MAX : v; }
static inline const char* ScdKey(int which) { return which == SCD_FORM ? "SoulCoreTransformDamagePct" : "SoulCoreDamagePct"; }
// Left / Right (dir -1 / +1) go to the next stop; A (0) goes up and from the last stop back to the first, so one button reaches every value.
static inline int ScdStep(int v, int dir) {
    static const int st[] = {10, 25, 50, 75, 100, 125, 150, 200, 300, 400, 500, 1000};
    const int n = (int)(sizeof st / sizeof st[0]);
    v = ScdClamp(v);
    if (dir < 0) { for (int i = n - 1; i >= 0; --i) if (st[i] < v) return st[i]; return st[0]; }
    for (int i = 0; i < n; ++i) if (st[i] > v) return st[i];
    return dir ? st[n - 1] : st[0];
}
// kind = 0 not a soul core's yokai, 1 a summon, 2 a transformation. The answer multiplies what other mods set for this hit before.
static inline int ScdHitPct(int pct, int kind, int summon, int form) {
    if (kind != 1 && kind != 2) return pct;
    const long long p = (long long)pct * (kind == 2 ? form : summon) / 100;
    return p > 100000 ? 100000 : (int)p;
}
