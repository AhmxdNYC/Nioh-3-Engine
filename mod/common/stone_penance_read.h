// stone_penance_read.h (common/, was training/; rule 12) - human 2026-12-18: read-only Stone of Penance state (the in-use Stone and its +value).
// Shared by Training (stone_penance_game.h, the +value row) and Nioh3StyleMeter.dll (the result card label). Needs Grva / GrRd64 /
// Rd64 / TrIsDlc2 (common/mod_base.h). Never writes.
#ifndef N3_STONE_PENANCE_READ_H
#define N3_STONE_PENANCE_READ_H
#include "stone_penance.h"
typedef struct { uint64_t st; int on, kind, cur, record, pen; } SopState;

static __attribute__((noinline)) int SopRead(SopState* s) {
    memset(s, 0, sizeof *s); s->kind = -1;
    uint64_t p = 0;
    if (!GrRd64(Grva(0x4EB40D0), &p) || !p || !Rd64((uintptr_t)p, &s->st) || !s->st) return 0;  // g:StoneState ([[g]] +0x7388..)
    __try {
        const uint8_t* b = (const uint8_t*)(uintptr_t)s->st;
        s->on = b[0x7388]; s->kind = b[0x7389];
        s->cur = *(volatile int32_t*)(b + 0x738C); s->pen = (int)*(volatile uint32_t*)(b + 0x7390);
        s->record = s->kind >= 2 && s->kind <= 5 ? *(volatile int32_t*)(b + 0x7908 + 4 * s->kind) : 0;  // fn 23F88A0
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
