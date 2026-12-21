// user #14150 / #14267 'Infinite health' (Player page, [Summon] PlayerCantDie): what a Training / Boss Match session does with the player's HP.
// Pure decision, no game access (tests/player_hp_test.c). Native NoDeath (SessionNoDeath) keeps the HP at 1 at worst, so 'dead' = the floor.
//   ON  (cantdie 1): any HP below max -> refill at once (the player never loses HP; 0 HP never happens).
//   OFF (cantdie 0): normal damage; HP at the floor (<= 1 or <= 1 % of max) -> beaten -> TrainTick respawns in the arena after
//                    [Summon] BeatenRespawnMs (default 0 = at once; was a fixed 2 s).
// #14267 live (19:46, cantdie OFF): the toggle took effect at once (read every tick), but the player HP stayed 2658/2658 for the whole test,
// so there was never a floor to react to; with the old ON (heal only at the floor) ON and OFF looked the same until the floor.
enum { PH_NONE = 0, PH_REFILL = 1, PH_BEATEN = 2 };
static int PhFloor(uint64_t c, uint64_t m) { return m && (c <= 1 || c * 100 <= m); }
// human 2026-12-05: cantdie 2 = "Can't die": hits take HP as normal (you see the damage), a hit that would kill leaves 1 HP (PhDamageMode),
// and HP at the floor refills to full. Never 'beaten'. 1 = the old Infinite health (no HP lost at all).
#define PH_CANTDIE 2
static int PhDecide(int cantdie, int nodeath, int beaten, int lost, uint64_t c, uint64_t m) {
    (void)nodeath;  // native NoDeath is a separate floor-at-1. Infinite health must not depend on it.
    if (!m || beaten || lost) return PH_NONE;
    if (cantdie == PH_CANTDIE) return PhFloor(c, m) ? PH_REFILL : PH_NONE;  // Can't die: refill only at the floor
    if (cantdie) return c < m ? PH_REFILL : PH_NONE;  // ON: any lost HP, including 0, is a refill. Never 'beaten'.
    return PhFloor(c, m) ? PH_BEATEN : PH_NONE;
}
// user #22918: the per-tick refill above only ran for a Practice (g_tr) session; in a Boss Match / arena fight (g_bm / g_ar) nothing healed the player (live 03:12 HB lines:
// HP 1969 -> 1280 -> 591 -> 0 vs Yamagata, never refilled), and even in Practice one hit larger than the HP left kills before the next tick. So with Infinite health ON
// the HP damage itself is cut to 0 when the victim is the player and any session is live (hook 787268 at 329890), and the Boss Match tick refills a hurt, living player.
static int PhDamageCut(int cantdie, int session, int victimIsPlayer, int dmg) { return cantdie && session && victimIsPlayer && dmg > 0 ? 0 : dmg; }
// c == 0 is included: a hit that missed the damage hook already emptied the bar, and the next tick has to bring it back.
static int PhMatchRefill(int cantdie, int session, uint64_t c, uint64_t m) { return cantdie && session && m && (cantdie == PH_CANTDIE ? PhFloor(c, m) : c < m); }
// human 2026-12-18: [Practice] CantDieEverywhere 1 (default) = the Can't die key (PlayerKeyCantDie, Shift + 9) works anywhere you
// control your character (missions, open field, Carnage / Depths), not only while a Training boss / Practice session is live. The damage hooks
// (787268 entry, 329890 hit-apply) and the floor refill already run on the saved toggle alone; only the key was session-gated. Online play
// (co-op / multiplayer, native check 85930: [pm]+0x34 == 1) outside a session: the key refuses and Can't die is not applied (mode 0).
// online: 1 = online, 0 = offline, -1 = unknown (bytes differ) -> treated as online (fail closed) outside a session.
static int PhEffMode(int cantdie, int online, int session) { return cantdie == PH_CANTDIE && online && !session ? 0 : cantdie; }
static int PhCantDieKeyOk(int live, int everywhere, int havePlayer, int online) { return live || (everywhere && havePlayer && !online); }
// The player's HP damage for a mode: 1 = cut to 0; PH_CANTDIE = normal, but never down to 0 (cur = HP before the hit; leaves 1 HP).
static int PhDamageMode(int cantdie, int64_t cur, int dmg) {
    if (dmg <= 0 || !cantdie) return dmg;
    if (cantdie != PH_CANTDIE) return 0;
    if (cur <= 1) return 0;
    return (int64_t)dmg >= cur ? (int)(cur - 1) : dmg;
}
