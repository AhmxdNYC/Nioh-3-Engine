// user 2026-12-25 'When you die in a boss fight' ([Summon] DeathInBossFight, Player Training Tools row):
//   0 (default) = normal death: the game's own death, death screen and shrine respawn. No native NoDeath for Training / Boss Match
//                 sessions, a lethal hit in a game boss fight is not turned into the instant reset, the session ends right after the death.
//   1           = reset the round in the arena (the old behaviour: NoDeath floor at 1 HP, round reset / field boss instant reset).
// Boss Rush keeps its own rule (NoDeath, the run ends on a defeat). Infinite health (Shift + 9, PlayerCantDie) is separate and still wins
// when it is ON. Shift + P (reset now) still works in both modes. Pure decisions, no game access (tests/death_mode_test.c).
#ifndef DM_PURE_ONLY
static int g_cfg_death_reset = 0;  // [Summon] DeathInBossFight
#endif
#define DM_NORMAL_STOP_MS 1000  // the session ends this long after a normal death (well before the game's death reload)
// native NoDeath for a Training / Boss Match session
static int DmNoDeath(int playerNoDeath, int sessionNoDeath, int resetMode, int rush) { return (playerNoDeath || sessionNoDeath) && (resetMode || rush); }
// the field boss instant reset may turn a lethal hit into a reset (Shift + P is separate)
static int DmFbrLethal(int resetMode) { return resetMode != 0; }
// what a 'beaten' reading means. Returns 0 = nothing, 1 = reset path (old), 2 = normal death (the player is really dead: HP 0).
// Without NoDeath the floor reading (HP <= 1 % of max) is only low HP, not a death: only HP 0 counts.
enum { DM_NONE = 0, DM_RESET = 1, DM_DIED = 2 };
static int DmBeaten(int resetMode, int rush, int beatenReading, uint64_t cur) {
    if (!beatenReading) return DM_NONE;
    if (resetMode || rush) return DM_RESET;
    return cur == 0 ? DM_DIED : DM_NONE;
}
// the RetryGrace refill (a lethal reading right after a reset) only applies to the reset path; a normal death is never refilled
static int DmGraceApplies(int resetMode, int rush) { return resetMode || rush; }
// end the session after a normal death: the stop delay passed and no load is running (never despawn during a load)
static int DmStopDue(int died, uint32_t sinceMs, int loading) { return died && sinceMs >= DM_NORMAL_STOP_MS && !loading; }
