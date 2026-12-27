// stone_penance_read.h - human 2026-12-18: read-only Stone of Penance state (the in-use Stone and its +value).
// Shared by Training (stone_penance_game.h, the +value row) and Nioh3StyleMeter.dll (the result card label). Needs Grva / GrRd64 /
// Rd64 / TrIsDlc2 (common/mod_base.h). Never writes.
#ifndef N3_STONE_PENANCE_READ_H
#define N3_STONE_PENANCE_READ_H
#include "stone_penance.h"
typedef struct { uint64_t st; int on, kind, cur, record, pen; } SopState;

// human 2026-12-25: the game build of 2026-12-25 (TimeDateStamp 0x6B2D0427) moved the whole Stone block +0x10 (+0x7389 kind -> +0x7399,
// +0x738C -> +0x739C, record +0x7908 -> +0x7918; the old exact pattern stopped matching, so the menu row showed "?"). The shift is read
// from the game's own code: Grva(0x241E167) = the anchor 'mov rcx,[g]; mov rax,[rcx]; mov dl,[rax+KIND]; mov r8d,[rax+KIND+3]' (same
// pattern as the global, kind / +value displacements wildcarded). sop_rules.h SopShiftFromDisp checks the two displacements.
static int g_sop_shift = -1;  // -1 = not read yet; else the byte shift added to every v3.00.01 Stone offset
static int SopShift(void) {
    if (g_sop_shift >= 0) return g_sop_shift;
    const uint32_t a = Grva(0x241E167);
    if (!a) return 0;  // anchor not found: keep the v3.00.01 offsets (the global entry would not have resolved either)
    int32_t kd = 0, vd = 0;
    __try {
        const uint8_t* c = (const uint8_t*)(g_gr_base + a);
        memcpy(&kd, c + 12, 4); memcpy(&vd, c + 19, 4);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    const int sh = SopShiftFromDisp(kd, vd);
    g_sop_shift = sh >= 0 ? sh : -2;
    return sh;
}
static __attribute__((noinline)) int SopRead(SopState* s) {
    memset(s, 0, sizeof *s); s->kind = -1;
    const int sh = SopShift();
    if (sh < 0) return 0;  // the kind / +value displacements are not a Stone layout we know: read nothing
    uint64_t p = 0;
    if (!GrRd64(Grva(0x4EB40D0), &p) || !p || !Rd64((uintptr_t)p, &s->st) || !s->st) return 0;  // g:StoneState ([[g]] +0x7388..)
    __try {
        const uint8_t* b = (const uint8_t*)(uintptr_t)s->st + sh;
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
