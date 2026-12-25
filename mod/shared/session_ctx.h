// session_ctx.h - session / menu-pause / pad-block state as Core v4 ctx keys (n3engine/src/core_api.h ctx_set / ctx_get).
// 2.0.28 layers audit (rules 12 / 13): each owner publishes its own keys; the readers (the menu's open page and freeze, the outfits gate,
// pad debug, the hitch log) look up no mod's exports. Without the owner every key reads 0 = "none" / "not allowed".
// C and C++. The pure readers take values, not the Core table (tests: Nioh3EngineFix/tests/session_ctx_test.cpp).
//   session.mode          Training: 0 none, 1 Boss Match, 2 Practice (= Nioh3Training_SessionMode; Boss Rush reads it too)
//   training.active       Training: bit 0 a session runs, bit 1 a summoned boss is alive (= Nioh3Training_SessionActive)
//   training.beat         Training: GetTickCount64 ms of its last publish (every N3SESS_REFRESH_MS from the pump); the two keys
//                         above count only while this is younger than N3SESS_FRESH_MS (Training off / unloaded = none)
//   training.menu_pause   Training's menu-pause thread: GetTickCount64 ms of the last sample that allowed a menu freeze (a live
//                         boss, no load / swap / summon running), 0 = not allowed. Allowed only while younger than 250 ms.
//   session.fight_held    whoever runs a fight session or keeps a summoned boss alive: GetTickCount64 ms of its last look, 0 = none. A mod that
//                         cleans up stale fight state leaves it alone while this is younger than N3SESS_FRESH_MS.
//   session.match_held    whoever runs a boss match as its own mission: GetTickCount64 ms of its last look (from the start of the load to the
//                         way home), 0 = none. No other mod summons, warps or offers its own exits while this is younger than N3SESS_FRESH_MS.
//                         Both keys name no owner: a reader never learns or needs to know which mod it is.
//   soulcores.pad_block   Soul Cores: GetTickCount64 ms of the last tick that saw FormBlockPad hiding the pad from the game
//                         (= Nioh3SoulCores_PadBlockActive), 0 = not. Active only while younger than N3SESS_PADBLOCK_MS.
#ifndef N3_SESSION_CTX_H
#define N3_SESSION_CTX_H
#include <stdint.h>

#define N3CTX_SESSION_MODE "session.mode"
#define N3CTX_TR_ACTIVE "training.active"
#define N3CTX_TR_BEAT "training.beat"
#define N3CTX_TR_MENU_PAUSE "training.menu_pause"
#define N3CTX_SC_PAD_BLOCK "soulcores.pad_block"
#define N3CTX_FIGHT_HELD "session.fight_held"
#define N3CTX_MATCH_HELD "session.match_held"

#define N3SESS_REFRESH_MS 250
#define N3SESS_FRESH_MS 2000
#define N3SESS_MENU_PAUSE_MS 250
#define N3SESS_PADBLOCK_MS 500
#define N3SESS_PADBLOCK_REFRESH_MS 100

// 1 when stamp (a GetTickCount64 ms value, 0 = never / off) is younger than maxMs at now.
static inline int N3SessStampLive(int64_t stamp, uint64_t now, uint64_t maxMs) {
    return stamp > 0 && (uint64_t)stamp <= now + 1000 && now - (uint64_t)stamp < maxMs;
}
// Training's session mode / active bits as the old exports gave them; -1 each when Training publishes nothing (no Core v4,
// Training absent, off or stalled).
static inline void N3SessRead(int64_t beat, int64_t mode, int64_t active, uint64_t now, int* modeOut, int* activeOut) {
    const int live = N3SessStampLive(beat, now, N3SESS_FRESH_MS);
    if (modeOut) *modeOut = live ? (int)mode : -1;
    if (activeOut) *activeOut = live ? (int)active : -1;
}
// The menu's "open the current mode's page" pick: 1 Boss Match, 2 Practice (or summoned bosses alive), 0 otherwise.
static inline int N3SessMenuMode(int mode, int active) {
    if (mode > 0) return mode;
    return active > 0 && (active & 2) ? 2 : 0;
}
#endif
