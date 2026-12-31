// an_sites.h - the game code that says where a character keeps its current move, as byte patterns (no game address anywhere in this mod).
// Each must match exactly once in the executable sections; every ?? is a field offset, read out of the match (an_row_calc.h AoOffsets).
// Checked on the game dumps by mod/attacknames/tests/an_patterns_test.py, which reads this table.
#ifndef N3_AN_SITES_H
#define N3_AN_SITES_H
enum { ANS_SKILL, ANS_ROWID, ANS_N };
typedef struct { const char* name; const char* pat; } AnSite;
static const AnSite kAnSites[ANS_N] = {
    // skill id of the current move: act = [ctrl+a]; row = [act+b]; word = dword [row+c]; bit 31 set = none, else its low 16 bits
    {"skill", "48 8B 89 ?? ?? 00 00 33 D2 48 85 C9 74 11 48 8B 49 ?? 8B 81 ?? ?? 00 00 C1 E8 1F 84 C0 74 04 0F B7 C2 C3 0F B7 81 ?? ?? 00 00"},
    // row id of the current move: act = [ctrl+a]; row = [act+b]; id = word [row+d]
    {"rowid", "48 8B 80 ?? ?? 00 00 48 85 C0 74 10 48 83 78 ?? 00 74 09 48 8B 40 ?? 0F B7 40 ?? C3 33 C0 C3"},
};
#endif
