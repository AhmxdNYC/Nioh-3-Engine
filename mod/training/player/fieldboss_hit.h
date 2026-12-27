// user 2026-12-23 'Field boss instant reset' ([Summon] FieldBossReset, default 0; hotkey Shift + P, [Practice] KeyFieldBossReset).
// The hit side: while a NATIVE field / story boss fight is live (a borrowed HUD boss slot, no Training / Boss Match / arena / Boss Rush
// session, offline, the switch on) a hit that would KILL the player is planned like Can't die (PhCantDieHit, player_hp.h: HP to max first,
// the hit lands capped so 35 % is left), before the game's own lethal check (930C20 pre-hook, training_nofinisher.h) and again at the HP
// damage entry 787268 (player_hp_entry.h) for hits that do not pass the hit apply. So there is no death fall, no death screen, no shrine
// respawn; instead g_fbr_beaten tells the game thread (fieldboss_reset_game.h FbrTick) to reset the fight. Non-lethal hits are untouched:
// the player can still be brought low, only the kill is turned into a reset. g_fbr_live is written by FbrTick only.
static volatile LONG g_fbr_live;    // 1 = armed (FbrArmed, fieldboss_reset_game.h)
static volatile LONG g_fbr_beaten;  // hook -> game thread: a lethal hit was caught
static volatile LONG g_fbr_saves;
#include "fieldboss_plan.h"  // FbrPlan / FbrArmedCalc (pure, tests/fieldboss_reset_test.c)
// On the player's HP object (stats + 0x38): plan, write the preset, flag the reset. Returns the damage to apply.
static int FbrApplyHp(uint64_t hp, int dmg, const char* where) {
    if (!DmFbrLethal(g_cfg_death_reset)) return dmg;  // user 2026-12-25: DeathInBossFight 0 = normal death (Shift + P still resets)
    int64_t cur = 0, mx = 0;
    __try { cur = *(volatile int64_t*)(hp + 0x20); mx = *(volatile int64_t*)(hp + 0x18); if (*(volatile int32_t*)(hp + 0x10) == 1) return dmg; } __except (EXCEPTION_EXECUTE_HANDLER) { return dmg; }
    uint64_t pre = 0; int lethal = 0;
    const int d = FbrPlan(cur > 0 ? (uint64_t)cur : 0, mx > 0 ? (uint64_t)mx : 0, dmg, &pre, &lethal);
    if (!lethal) return dmg;
    if (pre) { __try { *(volatile int64_t*)(hp + 0x20) = (int64_t)pre; } __except (EXCEPTION_EXECUTE_HANDLER) { } }
    InterlockedExchange(&g_fbr_beaten, 1);
    const LONG n = InterlockedIncrement(&g_fbr_saves);
    if (n <= 40 || n % 50 == 0) Log("FIELDBOSS RESET hit #%ld (%s): lethal hit %d on HP %lld / %lld -> HP %lld first, lands as %d (no death); fight reset queued", n, where, dmg, (long long)cur, (long long)mx, (long long)(pre ? (int64_t)pre : cur), d);
    return d;
}
