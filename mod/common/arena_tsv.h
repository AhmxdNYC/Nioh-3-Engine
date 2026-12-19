// arena_tsv.h - one row of Nioh3Training_arenas.tsv (tools/auto_arena.py), split out of Training's LoadTable so the boss roster
// is read by one parser: Training (arena table + summon roster) and Nioh3Jumpscare (random boss picks). Pure C, no game access.
// Columns: mission, start point, world, boss char id, boss placement id, player x y z yaw, boss x y z, kind, id, name[, cells[, wl_cells]].
// kind: arena / start / field (a mission or open-field boss) or summon (roster only, no arena data). Tests: mod/jumpscare/tests.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define N3_ARENA_TSV_COLS 17
typedef struct {
    uint32_t mission, start, chr, placement;
    uint8_t world;
    float p[4], b[3];          // player x y z yaw, boss x y z
    const char *kind, *id, *name;
    const char *cells, *wcells; // optional columns 16 / 17 (NULL when absent)
    int ncol;
} N3ArenaTsvRow;

// Splits `line` in place (tabs -> NUL; the line end is cut off the last column). 1 = a data row (15+ columns), 0 = a comment,
// blank or short line. Pointers in *r point into `line`.
static int N3ArenaTsvParse(char* line, N3ArenaTsvRow* r) {
    char* col[N3_ARENA_TSV_COLS]; int n = 0; char* c = line;
    memset(r, 0, sizeof *r);
    if (!line || line[0] == '#' || line[0] == '\n' || line[0] == '\r' || line[0] == 0) return 0;
    while (n < N3_ARENA_TSV_COLS) { col[n++] = c; char* t = strchr(c, '\t'); if (!t) break; *t = 0; c = t + 1; }
    if (n < 15) return 0;
    { char* nl = strpbrk(col[n - 1], "\r\n"); if (nl) *nl = 0; }
    r->mission = (uint32_t)strtoul(col[0], 0, 0); r->start = (uint32_t)strtoul(col[1], 0, 0); r->world = (uint8_t)strtoul(col[2], 0, 0);
    r->chr = (uint32_t)strtoul(col[3], 0, 0); r->placement = (uint32_t)strtoul(col[4], 0, 0);
    for (int i = 0; i < 4; ++i) r->p[i] = (float)atof(col[5 + i]);
    for (int i = 0; i < 3; ++i) r->b[i] = (float)atof(col[9 + i]);
    r->kind = col[12]; r->id = col[13]; r->name = col[14];
    r->cells = n > 15 ? col[15] : 0; r->wcells = n > 16 ? col[16] : 0;
    r->ncol = n;
    return 1;
}
