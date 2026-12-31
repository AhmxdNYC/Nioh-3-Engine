// arena_row_abi.h - one row of the arena table (Nioh3Training_arenas.tsv, common/arena_tsv.h) as Training, DarkRealm and the Arena Trip
// tool (Nioh3Trips.dll) hand it to each other by pointer. Moved here from training/dr_api.h (batch C) so no module includes another's
// folder for it. Layout unchanged.
#ifndef N3_ARENA_ROW_ABI_H
#define N3_ARENA_ROW_ABI_H
#include <stdint.h>
#define N3_ARENA_MAXROWS 512  // rows in the arena table (room for future DLC)
typedef struct {
    uint32_t mission, start, chr, placement, bgm;
    uint8_t world;
    float p[4], b[3];
    char kind[8], id[16], name[64];
    uint32_t cells[32], wcells[32];
    int ncells, nwcells, wlOwn;
} ArenaRow;
#endif
