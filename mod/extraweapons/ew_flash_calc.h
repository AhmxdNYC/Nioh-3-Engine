// ew_flash_calc.h - Flash Attack with weapon 3 under Control Direct. Pure logic (tests/extra_weapons_test.c). First made by Zack7214 (public
// v2.0.28). The game's Flash Attack is its own weapon swap pressed in the short move after an attack while RB is held: it plays another
// swap move with a skill of its own (44ACh Samurai, 7087h Ninja). Cycle control needs nothing: there the game does the swap itself. Direct
// starts the swap move, so it has to pick the flash move exactly where the game would. It learns that from the game: when the game plays a
// Flash Attack, that move and the move before it are kept ([ExtraWeapons] FlashSamurai / FlashNinja = "move:from,from,.."). Nothing is
// started as a flash until the game has shown one for that style: that is the proof that you have the skill.
#ifndef EW_FLASH_CALC_H
#define EW_FLASH_CALC_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EW_FLASH_MAX 16
#define EW_FLASH_LATE_MS 700  // the swap started this long after the press: too late for a flash, plain swap
typedef struct { uint32_t act; int seen, n; uint32_t from[EW_FLASH_MAX]; } EwFlash;
enum { EWF_NEW = 1, EWF_FROM = 2, EWF_REFUSED = 4 };  // EwFlashLearn result bits

// Skill word of a move row: bit 31 set = the move has no skill (the game tests that bit first), else the low 16 bits are the skill.
static inline int EwFlashSkill(uint32_t word) { const uint32_t w = word & 0xFFFFu; return !(word >> 31) && (w == 0x44ACu || w == 0x7087u); }

// Where the player object keeps its move and the move its row and the row its skill word: read from the game's own code
// (mov rax,[obj+?]; mov rcx,[rax+?]; test; jz; mov eax,[rcx+?]; movzx ebx,word [rcx+?]). 0 = not that code.
typedef struct { uint32_t move, row, word; } EwSkillAt;
#define EW_SKILL_CODE 29
static inline int EwSkillAtOf(const uint8_t* c, EwSkillAt* o) {
    uint32_t again;
    if (c[0] != 0x48 || c[1] != 0x8B || c[2] != 0x86 || c[7] != 0x48 || c[8] != 0x8B || c[9] != 0x48 || c[16] != 0x8B || c[17] != 0x81 ||
        c[22] != 0x0F || c[23] != 0xB7 || c[24] != 0x99) return 0;
    memcpy(&o->move, c + 3, 4); o->row = c[10]; memcpy(&o->word, c + 18, 4); memcpy(&again, c + 25, 4);
    return again == o->word && o->move && o->move < 0x1000 && o->word && o->word < 0x1000;
}

static inline int EwFlashHas(const EwFlash* f, uint32_t act) { for (int i = 0; i < f->n; ++i) if (f->from[i] == act) return 1; return 0; }
// Samurai starts with the moves the game was seen flashing from; still nothing is forced before the game shows a flash.
static inline void EwFlashSeed(EwFlash* f, int style) {
    static const uint32_t kSam[] = {25007, 25008, 25116, 25132, 25260, 25261};
    memset(f, 0, sizeof *f);
    if (style != 0) return;
    f->act = 1105;
    for (unsigned i = 0; i < sizeof kSam / sizeof kSam[0]; ++i) f->from[f->n++] = kSam[i];
}
// The game itself started flash move `act` from move `prev`. prevSwap: prev is a plain swap move, no use as a start (Direct could not tell
// it from a plain swap).
static inline int EwFlashLearn(EwFlash* f, uint32_t act, uint32_t prev, int prevSwap) {
    int r = 0;
    if (!act) return 0;
    if (!f->seen || f->act != act) { f->seen = 1; f->act = act; r |= EWF_NEW; }
    if (!prev || prev == act) return r;
    if (prevSwap) return r | EWF_REFUSED;
    if (!EwFlashHas(f, prev)) {
        if (f->n >= EW_FLASH_MAX) { memmove(f->from, f->from + 1, sizeof f->from[0] * (EW_FLASH_MAX - 1)); f->n = EW_FLASH_MAX - 1; }
        f->from[f->n++] = prev; r |= EWF_FROM;
    }
    return r;
}
// Direct press: the flash move to start, 0 = the plain swap move. on = the player's switch ([ExtraWeapons] DirectFlash). atPress = the move you were in at the press.
static inline uint32_t EwFlashPick(int on, const EwFlash* f, uint32_t atPress, uint32_t msSincePress) {
    return on && f->seen && atPress && msSincePress <= EW_FLASH_LATE_MS && EwFlashHas(f, atPress) ? f->act : 0;
}
static inline void EwFlashFormat(const EwFlash* f, char* b, size_t cap) {  // "" = nothing seen yet
    size_t o = 0; b[0] = 0;
    if (!f->seen || !f->act) return;
    o += (size_t)snprintf(b, cap, "%u:", f->act);
    for (int i = 0; i < f->n && o + 12 < cap; ++i) o += (size_t)snprintf(b + o, cap - o, i ? ",%u" : "%u", f->from[i]);
}
static inline int EwFlashParse(const char* s, EwFlash* f) {  // 1 = parsed; empty or wrong text keeps f as it is
    char* e = 0; unsigned long a;
    EwFlash t; memset(&t, 0, sizeof t);
    if (!s || !*s) return 0;
    a = strtoul(s, &e, 10);
    if (!a || a > 0xFFFFFu || *e != ':') return 0;
    t.act = (uint32_t)a; t.seen = 1;
    for (const char* p = e + 1; *p && t.n < EW_FLASH_MAX;) {
        const unsigned long v = strtoul(p, &e, 10);
        if (e == p) break;
        if (v && v <= 0xFFFFFu && !EwFlashHas(&t, (uint32_t)v)) t.from[t.n++] = (uint32_t)v;
        if (*e != ',') break;
        p = e + 1;
    }
    *f = t; return 1;
}
#endif
