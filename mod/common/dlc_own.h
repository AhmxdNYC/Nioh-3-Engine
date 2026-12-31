// dlc_own.h - which DLC a character or a place belongs to, and whether he may be used. One rule for every mod; C and C++, pure, no game access.
// The live half (what this account owns) is dlc_read.h: N3DlcShutBits, N3ChrDlcBlock, N3ScrollDlcBlock.
// mask: bit 0 = DLC 1 (Keian), bit 1 = DLC 2 (Shimabara, Battlefield of Carnage); 3 = in both, one of them is enough; 0 = base game or not known.
#ifndef N3_DLC_OWN_H
#define N3_DLC_OWN_H
#include <stdint.h>
#include "dlc_text.h"
#include "dlc_chars_gen.h"
#if defined(__cplusplus)
#define N3DO_FN static inline
#else
#define N3DO_FN static __attribute__((unused))
#endif
N3DO_FN uint32_t N3ChrDlcMask(uint32_t chr) {
    int a = 0, b = (int)(sizeof kN3DlcChr / sizeof kN3DlcChr[0]) - 1;
    while (a <= b) { const int m = (a + b) / 2; if (kN3DlcChr[m].chr == chr) return kN3DlcChr[m].mask; if (kN3DlcChr[m].chr < chr) a = m + 1; else b = m - 1; }
    return 0;
}
// The empty Picture Scroll arenas: records 17 to 19 (Dokanyama, Edo Castle, Chokodo) stand on map 0x35, which only DLC 1's missions and one Carnage floor use.
N3DO_FN uint32_t N3ScrollDlcMask(int record) { return record >= 17 && record <= 19 ? 1u : 0u; }
// shut = the DLCs that are confirmed not owned (same bits). A DLC that could not be read is not in it, so it never locks anything.
N3DO_FN uint32_t N3DlcShutOf(int owns8, int owns9) { return (owns8 == 0 ? 1u : 0u) | (owns9 == 0 ? 2u : 0u); }
N3DO_FN int N3DlcMaskShut(uint32_t mask, uint32_t shut) { return mask && !(mask & ~shut); }
// what a list says about a Picture Scroll arena, 0 = open
N3DO_FN const char* N3ScrollDlcWhy(int record, int owns8, int owns9) { return N3DlcMaskShut(N3ScrollDlcMask(record), N3DlcShutOf(owns8, owns9)) ? N3_WHY_BUY : 0; }
#endif
