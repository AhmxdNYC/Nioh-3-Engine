// an_read.h - the game reads behind the move names: where a character's current move is, its row, and that row's move table. Shared by
// Attack Names and Combo Trials (moved out of attacknames.cpp unchanged). Reads only; every read is guarded.
// Needs common/gamerva.h (GrPat, GrParse, GrScan) before it. Static tool header: one copy per DLL.
#ifndef N3_AN_READ_H
#define N3_AN_READ_H
#include <windows.h>
#include "an_sites.h"
#include "an_row_calc.h"

// The offsets out of the game's code. n[] = how often each place was found (1 = right). 1 = o is filled.
static int AoFindOffsets(AoOffs* o, int n[ANS_N]) {
    const uint8_t* at[ANS_N] = {0};
    int ok = 1;
    for (int i = 0; i < ANS_N; ++i) { GrPat p; n[i] = GrParse(kAnSites[i].pat, &p) ? GrScan(&p, &at[i]) : -1; ok &= n[i] == 1; }
    return ok && AoOffsets(at[ANS_SKILL], at[ANS_ROWID], o);
}
// The row of the current move act. 0 = not readable, or the game is in another action already (that row is never read).
static __attribute__((noinline)) int AoReadRow(const AoOffs* o, uint64_t ctrl, uint32_t act, uint32_t* word, uint32_t* id, uintptr_t* row) {
    __try {
        const uint8_t* p = *(uint8_t* volatile*)(ctrl + o->act);
        if ((uintptr_t)p < 0x10000 || *(const volatile uint32_t*)p != act) return 0;
        const uint8_t* r = *(uint8_t* volatile*)(p + o->row);
        if ((uintptr_t)r < 0x10000) return 0;
        *word = *(const volatile uint32_t*)(r + o->skill);
        *id = *(const volatile uint16_t*)(r + o->id);
        *row = (uintptr_t)r;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) int AoFindTable(uintptr_t row, AoTable* t) {
    __try { return AoTableOf(row, t) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// The weapon of a move row (index into k_ao_weapons, -1 unknown). *own = the row is in that weapon's own table; *fresh = the table was new.
static int AoWeaponOfRow(AoTables* c, uintptr_t row, int* own, const AoTable** fresh) {
    const AoTable* t = AoTableKnown(c, row);
    AoTable n;
    *fresh = 0;
    if (!t && AoFindTable(row, &n)) *fresh = t = AoTableAdd(c, &n);
    return AoWeaponIn(c, t, own);
}
#endif
