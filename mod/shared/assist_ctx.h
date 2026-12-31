// assist_ctx.h - the player's assists as Core v4 ctx keys (rules 3 / 13: no mod looks another mod up). C and C++. No code that runs.
// Whoever owns an assist publishes it (today: Training's Player can't die, Practice stats, Practice freeze); a reader (Boss Rush's
// records: an assisted run is kept apart) only reads ctx. The publisher sets N3_ASSIST_BEAT (GetTickCount64 ms) with every refresh;
// a beat older than N3_ASSIST_FRESH_MS (or none) = no publisher = no assist (the module is off, not installed, or stopped ticking).
#pragma once
#define N3_ASSIST_BEAT      "assist.beat"      // GetTickCount64() of the publisher's last refresh
#define N3_ASSIST_CANT_DIE  "assist.cant_die"  // 0 off, 1 Infinite health ON, 2 Can't die
#define N3_ASSIST_FREEZE    "assist.freeze"    // the freeze state: < 0 none, else bit 0 = frozen
#define N3_ASSIST_PS_FMT    "assist.ps.%d"     // one key per Practice stat id (practice/practice_stats.h PS_*), its current value
#define N3_ASSIST_FRESH_MS  3000
#define N3_ASSIST_REFRESH_MS 500
// the Practice stat ids a record cares about (practice/practice_stats.h): inf Ki, damage dealt / taken, boss Ki drain, boss speed,
// inf ninjutsu, player speed, Ki dealt, one-hit Ki, hold Ki break, Ki floor, inf soul
#define N3_ASSIST_PS_IDS {0, 1, 2, 3, 4, 5, 6, 8, 9, 11, 16, 35}
