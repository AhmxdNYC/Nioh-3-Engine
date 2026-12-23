// user #14150 / #14267 'Infinite health' (Player page, [Summon] PlayerCantDie): what a Training / Boss Match session does with the player's HP.
// Pure decision, no game access (tests/player_hp_test.c). Native NoDeath (SessionNoDeath) keeps the HP at 1 at worst, so 'dead' = the floor.
//   ON  (cantdie 1): any HP below max -> refill at once (the player never loses HP; 0 HP never happens).
//   OFF (cantdie 0): normal damage; HP at the floor (<= 1 or <= 1 % of max) -> beaten -> TrainTick respawns in the arena after
//                    [Summon] BeatenRespawnMs (default 0 = at once; was a fixed 2 s).
// #14267 live (19:46, cantdie OFF): the toggle took effect at once (read every tick), but the player HP stayed 2658/2658 for the whole test,
// so there was never a floor to react to; with the old ON (heal only at the floor) ON and OFF looked the same until the floor.
enum { PH_NONE = 0, PH_REFILL = 1, PH_BEATEN = 2 };
static int PhFloor(uint64_t c, uint64_t m) { return m && (c <= 1 || c * 100 <= m); }
// Three modes: 0 OFF, 1 Infinite health (no HP lost), 2 Can't die (human 2026-12-05): hits take HP as normal, so you see the damage, but
// never kill. Never 'beaten' in 1 and 2.
#define PH_CANTDIE 2
// The game's low-HP rule (v2.02 18868C, cur * 100 / max <= 30) and its "does this hit kill" decision are read from the RAW hit before any
// HP is taken, so cutting the damage alone saves the HP but not the reaction: the player still fell as if dead and lay there for seconds.
// PhSurviveHit is the hit as those two may see it (the Combat tool's N3CB_JUDGE stage, TrHpJudge): never lethal, never into the low band.
// In Can't die that same hit is also what lands (first made by Zack7214): the old 'leave 1 HP' ended deep in the low band.
#define PH_LOW_PCT 30      // the game's low band
#define PH_RESERVE_PCT 35  // what a hit that had to be softened leaves
static int PhLow(uint64_t c, uint64_t m) { return m && c * 100 <= (uint64_t)PH_LOW_PCT * m; }
// cur / max = the HP before the hit. Returns the damage; *preset = the HP to set first (0 = leave it).
static int PhSurviveHit(uint64_t cur, uint64_t max, int dmg, uint64_t* preset) {
    *preset = 0;
    if (dmg <= 0) return dmg;
    if (!max || cur > max) return (uint64_t)dmg >= cur ? (cur > 1 ? (int)(cur - 1) : 0) : dmg;  // max not readable: only never the last HP
    if (cur > (uint64_t)dmg && !PhLow(cur - (uint64_t)dmg, max)) return dmg;  // an ordinary hit: as it is
    uint64_t reserve = (max * PH_RESERVE_PCT + 99) / 100; if (reserve >= max) reserve = max - 1;
    if (cur < max) *preset = max;
    return (uint64_t)dmg > max - reserve ? (int)(max - reserve) : dmg;
}
static int PhDecide(int cantdie, int nodeath, int beaten, int lost, uint64_t c, uint64_t m) {
    (void)nodeath;  // native NoDeath is a separate floor-at-1. Infinite health must not depend on it.
    if (!m || beaten || lost) return PH_NONE;
    if (cantdie == PH_CANTDIE) return PhLow(c, m) ? PH_REFILL : PH_NONE;  // the damage stays visible until the low band
    if (cantdie) return c < m ? PH_REFILL : PH_NONE;  // ON: any lost HP, including 0, is a refill. Never 'beaten'.
    return PhFloor(c, m) ? PH_BEATEN : PH_NONE;
}
// user #22918: the per-tick refill above only ran for a Practice (g_tr) session; in a Boss Match / arena fight (g_bm / g_ar) nothing healed the player (live 03:12 HB lines:
// HP 1969 -> 1280 -> 591 -> 0 vs Yamagata, never refilled), and even in Practice one hit larger than the HP left kills before the next tick. So with Infinite health ON
// the HP damage itself is cut to 0 when the victim is the player and any session is live (hook 787268 at 329890), and the Boss Match tick refills a hurt, living player.
static int PhDamageCut(int cantdie, int session, int victimIsPlayer, int dmg) { return cantdie && session && victimIsPlayer && dmg > 0 ? 0 : dmg; }
// c == 0 is included: a hit that missed the damage hook already emptied the bar, and the next tick has to bring it back.
static int PhMatchRefill(int cantdie, int session, uint64_t c, uint64_t m) { return cantdie && session && m && (cantdie == PH_CANTDIE ? PhLow(c, m) : c < m); }
// human 2026-12-18: [Practice] CantDieEverywhere 1 (default) = the Can't die key (PlayerKeyCantDie, Shift + 9) works anywhere you
// control your character (missions, open field, Carnage / Depths), not only while a Training boss / Practice session is live. The damage hooks
// (787268 entry, 329890 hit-apply) and the floor refill already run on the saved toggle alone; only the key was session-gated. Online play
// (co-op / multiplayer, native check 85930: [pm]+0x34 == 1) outside a session: the key refuses ON and Can't die is not applied (mode 0).
// online: 1 = online, 0 = offline, -1 = unknown (bytes differ) -> treated as online (fail closed) outside a session.
static int PhEffMode(int cantdie, int online, int session) { return cantdie == PH_CANTDIE && online && !session ? 0 : cantdie; }
static int PhCantDieKeyOk(int live, int everywhere, int havePlayer, int online) { return live || (everywhere && havePlayer && !online); }
// The key: anything on -> OFF (it could never turn Infinite health off before); OFF -> the mode that was on last, Can't die at first.
static int PhKeyNext(int cur, int last) { return cur ? 0 : last ? last : PH_CANTDIE; }
