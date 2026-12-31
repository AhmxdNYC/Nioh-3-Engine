// stone_penance_read.h (common/, was training/; rule 12) - human 2026-12-18: read-only Stone of Penance state (the in-use Stone and its +value).
// Shared by Training (stone_penance_game.h, the +value row) and Nioh3StyleMeter.dll (the result card label). Needs Grva / GrRd64 /
// Rd64 / TrIsDlc2 (common/mod_base.h). Never writes.
// Where the Stone's fields are is read out of the game's code (3.01.01 moved them all by 10h, and they lie in data the game saves). Not proven = the
// Stone is neither read nor written.
#ifndef N3_STONE_PENANCE_READ_H
#define N3_STONE_PENANCE_READ_H
#include "stone_penance.h"
#include "game_field.h"
typedef struct { uint64_t st; int on, kind, cur, record, pen; } SopState;

static SopOff g_sop_o; static volatile LONG g_sop_o_st;  // 0 = not looked yet, 1 = known, -1 = not on this version
static int SopFields(void) {
    if (g_sop_o_st) return g_sop_o_st > 0;
    // the functions that put the Stone on (241E596, 241E645) and take it off (241EAE5, 241EB33), its level up (241E1CD), "is Penitence full"
    // (241DFC6), its fill rate (241D54E) and the record (23F88A0): each field from two of them
    const uint32_t on1 = Grva(0x241E596), on2 = Grva(0x241E645), off1 = Grva(0x241EAE5), off2 = Grva(0x241EB33), up = Grva(0x241E1CD), full = Grva(0x241DFC6), rate = Grva(0x241D54E), rec = Grva(0x23F88A0);
    if (!(on1 && on2 && off1 && off2 && up && full && rate && rec) && !g_gr_known && !g_gr_settled) return 0;  // the game's code is not all there yet: ask again
    SopOff o;
    o.on = GameField2(on1, 10, off2, 12); o.kind = GameField2(on1, 27, off1, 13); o.cur = GameField2(on2, 2, up, 3);
    o.pen = GameField2(up, 20, full, 2); o.made = GameField2(on2, 23, rate, 2); o.record = GameField2(rec, 16, rec, 16);
    const int ok = SopOffOk(&o) && o.cur == GameField2(rate, 11, full, 15);
    if (ok) g_sop_o = o;
    MemoryBarrier();
    if (InterlockedExchange(&g_sop_o_st, ok ? 1 : -1)) return ok;
    if (ok) Log("STONE OF PENANCE: fields read from the game's code: in use +%X, kind +%X, +value +%X, Penitence +%X, flag +%X, record +%X", o.on, o.kind, o.cur, o.pen, o.made, o.record);
    else { Log("STONE OF PENANCE: off on this game version: where the Stone keeps its values is not proven (%X %X %X %X %X %X). Nothing is read or written", o.on, o.kind, o.cur, o.pen, o.made, o.record); PSkip_Off(g_gr_mod, "Stone of Penance fields", NULL); }
    return ok;
}
static __attribute__((noinline)) int SopRead(SopState* s) {
    memset(s, 0, sizeof *s); s->kind = -1;
    uint64_t p = 0;
    if (!GrRd64(Grva(0x4EB40D0), &p) || !p || !Rd64((uintptr_t)p, &s->st) || !s->st || !SopFields()) return 0;  // g:StoneState ([[g]] + SopOff)
    __try {
        const uint8_t* b = (const uint8_t*)(uintptr_t)s->st;
        s->on = b[g_sop_o.on]; s->kind = b[g_sop_o.kind];
        s->cur = *(volatile int32_t*)(b + g_sop_o.cur); s->pen = (int)*(volatile uint32_t*)(b + g_sop_o.pen);
        s->record = s->kind >= 2 && s->kind <= 5 ? *(volatile int32_t*)(b + g_sop_o.record + 4 * s->kind) : 0;  // fn 23F88A0
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return s->on == 0 || s->on == 1;
}
// human 2026-12-18: the Stone in use for the style result card label (style_meter_game.h). Read only; DLC2 layout only (the Stone and its
// state block are DLC2-era: on an older layout nothing is read). 1 = read: kind 2/3/4 + its +value, or kind 0 = no Stone in use.
static int SopCardNow(int* kind, int* val) {
    *kind = *val = 0;
    if (!TrIsDlc2()) return 0;
    SopState s;
    if (!SopRead(&s)) return 0;
    if (s.on && SopKindIndex(s.kind) >= 0 && s.cur >= 0 && s.cur <= SopKindMax(s.kind)) { *kind = s.kind; *val = s.cur; }
    return 1;
}
#endif
