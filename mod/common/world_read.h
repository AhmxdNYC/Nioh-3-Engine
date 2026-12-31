// world_read.h - where the player is, game memory only (no game-code call, no hook, no gate). C and C++. T-static (tools plan 3.1).
// The reads Boss Rush needs to verify "the player stands in the run's arena" (bossrush_arena_calc.h InRunArena) and to see the title
// screen (n3cat::TitleWatch): the running mission id, player loaded, game manager / loading / paused, player position. Each is an
// existing reader: game_readers.h (PlayerChar, PlayerPos, GameState: [2] loading, [3]/[4] paused) and boss_hud_read.h (MsRead: the
// mission state's running mission id at +28, Boss Rematch Snap.ms28). Every address is a gamerva.h pattern (Grva), so any build.
// Needs, included before it: gamerva.h, mod_base.h (B, Rd64, GrRd64), game_readers.h, boss_hud_read.h.
// The "can a trip start now" gate is the Trips tool's (trips_abi.h can_start), not this file's.
#ifndef N3_WORLD_READ_H
#define N3_WORLD_READ_H
#include <stdint.h>
#include <string.h>

typedef struct N3World {
    int gm;          // the game manager is there (its state bytes were read)
    int loading;     // GameState [2]
    int paused;      // GameState [3] | [4]
    int player;      // a player character is loaded
    int missionOk;   // the mission state was read
    uint32_t mission;  // the running mission id (0 = none / unknown)
    int posOk;       // pos holds the player's x y z w
    float pos[4];
} N3World;

static __attribute__((unused)) void N3WorldRead(N3World* w) {
    memset(w, 0, sizeof *w);
    const uint8_t* st = GameState();
    if (st) {
        uint8_t b[8] = {0};
        if (Rd64((uintptr_t)st, (uint64_t*)(void*)b)) {  // bytes [0..5] (8-byte read; the struct is larger)
            w->gm = 1;
            w->loading = b[2] != 0;
            w->paused = (b[3] | b[4]) != 0;
        }
    }
    w->player = PlayerChar() != 0;
    uint8_t journey = 0;
    uint32_t mode = 0, mission = 0;
    if (MsRead(&mission, &journey, &mode)) { w->missionOk = 1; w->mission = mission; }
    if (w->player && !w->loading && PlayerPos(w->pos)) w->posOk = 1;
}
#endif
