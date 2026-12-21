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
// human 2026-12-20 'Can't die still leaves me downed for ages when the HP runs out'. The hit apply (3.0.2 92F828 = v2.02 327DEC) reads the
// victim's HP three times around the HP damage call, and every read feeds the hit reaction it builds (reaction flags at rbp+0xE90):
//   9312D2 18868C(hp) BEFORE the damage = the game's low-HP rule cur * 100 / max <= 30 -> rbp-0x7D -> reaction flag bit 20 (9339E0);
//   931862 / 933BBB 260B18(hp) AFTER it = dead ([hp+0x10] == 1) -> the lethal block (0x308 HP-floor motion, revive / near-death bit 0x36)
//            and reaction flag 0x2 / 0x10; 9320F2 18868C AFTER it = 'just fell into the low-HP band' event ABDC58.
// The old Can't die left a lethal hit at 1 HP (deep in the low band) and refilled only on the next pump tick, and the 2026-12-06 try
// refilled inside the damage call, AFTER the 'before' read (9312D2) had already seen the low HP. So Can't die now keeps the player's HP out
// of the game's low band for every hit: the pump tick refills at <= 30 % (PhLow), and a hit that would kill or end <= 30 % first gets the
// HP set to max, then lands from there capped so at least PH_CANTDIE_RESERVE_PCT % is left (PhCantDieHit). The hit, its damage number,
// its hit reaction and recoil stay the attack's own; only the HP-dependent branches (dying / low-HP reaction) can no longer fire.
#define PH_LOW_PCT 30               // 18868C: cur * 100 / max <= 30
#define PH_CANTDIE_RESERVE_PCT 35   // HP left after a hit Can't die had to save (above the low band)
static volatile uint32_t g_cd_hit_t __attribute__((unused)); static volatile int g_cd_hit_saved __attribute__((unused)); static volatile int g_cd_last_out __attribute__((unused)) = -1;  // damage the last saved hit was lowered to (the later passes of the same hit see it)  // last player hit under Can't die (CdTraceTick)
static int PhLow(uint64_t c, uint64_t m) { return m && c * 100 <= (uint64_t)PH_LOW_PCT * m; }
// Can't die hit plan: returns the damage to apply; *preset = HP to write before the hit (0 = leave it). cur / max = HP before the hit.
static int PhCantDieHit(uint64_t cur, uint64_t max, int dmg, uint64_t* preset) {
    *preset = 0;
    if (dmg <= 0) return dmg;
    if (!max || cur > max) return (int64_t)dmg >= (int64_t)cur ? (cur > 1 ? (int)(cur - 1) : 0) : dmg;  // unreadable max: the old 'leave 1 HP'
    if (cur > (uint64_t)dmg && !PhLow(cur - (uint64_t)dmg, max)) return dmg;  // ordinary hit: lands as it is
    uint64_t reserve = (max * PH_CANTDIE_RESERVE_PCT + 99) / 100; if (reserve >= max) reserve = max - 1;
    if (cur < max) *preset = max;
    const uint64_t room = max - reserve;
    return (uint64_t)dmg > room ? (int)room : dmg;
}
static int PhDecide(int cantdie, int nodeath, int beaten, int lost, uint64_t c, uint64_t m) {
    (void)nodeath;  // native NoDeath is a separate floor-at-1. Infinite health must not depend on it.
    if (!m || beaten || lost) return PH_NONE;
    if (cantdie == PH_CANTDIE) return PhLow(c, m) ? PH_REFILL : PH_NONE;  // Can't die: refill in the game's low band (was: only at the floor)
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
// (co-op / multiplayer, native check 85930: [pm]+0x34 == 1) outside a session: the key refuses and Can't die is not applied (mode 0).
// online: 1 = online, 0 = offline, -1 = unknown (bytes differ) -> treated as online (fail closed) outside a session.
static int PhEffMode(int cantdie, int online, int session) { return cantdie && online && !session ? 0 : cantdie; }  // human 2026-12-20: Infinite health ON is paused in online play outside a session too (Shift + 9 now sets it everywhere)
static int PhCantDieKeyOk(int live, int everywhere, int havePlayer, int online) { return live || (everywhere && havePlayer && !online); }
// The player's HP damage for a mode: 1 = cut to 0; PH_CANTDIE = normal, but never down to 0 (cur = HP before the hit; leaves 1 HP).
static __attribute__((unused)) int PhDamageMode(int cantdie, int64_t cur, int dmg) {  // the old Can't die rule (tests); hooks use PhCantDieHit
    if (dmg <= 0 || !cantdie) return dmg;
    if (cantdie != PH_CANTDIE) return 0;
    if (cur <= 1) return 0;
    return (int64_t)dmg >= cur ? (int)(cur - 1) : dmg;
}
