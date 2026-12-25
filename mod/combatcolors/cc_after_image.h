// cc_after_image.h - [AfterImageSamurai], [AfterImageNinja]: the colour of the after image, the coloured copies of the player that stay behind for a moment (Ki Pulse
// with a stance change, Sword Ki and others). Same keys and choices as the other rows (ap_fx_calc.h); 0 = the game's own.
// How the game does it (3.00.02): every few frames AFC364 (character, .., kind) asks for one copy; when it is drawn, 86CA18 looks up the row of
// that kind (160E5C, a table all characters share) and hands +30 / +34 / +38 to the material as red, green, blue. That these three are the
// colour was seen in the game on 12-23: all rows written green gave green copies.
// Player only, and the table is never written: for the player's copies we ask with a number of ours instead of the kind, below -1, where the game
// has no row. It says which kind it was (g_ai_kind) and the mode the player was in (cc_mode.h), so a copy keeps the colour of the mode it was made
// in. The lookup of such a number gets a copy of the game's row with our colour. Off: the copies that still stand get the game's row as it is.
// +2C is the sharpness of that light: it goes to the material parameter with the name rmSharp, +30 .. +38 to rmScale3 (86CED8, 86CC08; the names are in the
// game's own list at 3CD9EC0, next to cRim), so a copy is drawn as light at the edge of the body and a higher sharpness leaves less of it: the
// outline of the after image. A second copy behind it is not possible: the character has room for one order of a copy per frame (AC432C).
// Two hooks, set the first time the colour is on. Needs Log, B, Grva, HookChainIf, PlayerChar, MtModOn. Included by ap_fx_game.h.
#ifndef N3_CC_AFTER_IMAGE_H
#define N3_CC_AFTER_IMAGE_H
enum { CCAI_ROW = 0x3C, CCAI_KINDS = 63, CCAI_FIRST = -128 };  // number = CCAI_FIRST + 2 * place in g_ai_kind + mode, -128 .. -3 (one signed byte)
static const char* const k_ai[CC_MODES][2] = {{"AfterImageSamurai", "AFTER IMAGE COLOUR, SAMURAI"}, {"AfterImageNinja", "AFTER IMAGE COLOUR, NINJA"}};
static volatile LONG g_ai_color[CC_MODES], g_ai_seen[CC_MODES];  // colour word (0 = off); 1 = a copy was drawn with it, 2 = said
static volatile LONG g_ai_kind[CCAI_KINDS];            // the kinds seen so far, + 1 (the game has 19); 0 = free
static volatile LONG g_ai_edge;                        // [AfterImage] Outline, 0 .. 100: 0 = the game's own, more = only a thinner and thinner edge
static int g_ai_state;                                 // 0 not tried, 1 hooked, 2 not possible on this game version
static uint8_t g_ai_row[2 * CCAI_KINDS][CCAI_ROW];         // the drawing reads the row right after the lookup; same kind = same bytes
static uint8_t* (*g_ai_find)(uint64_t, int);
static void (*g_ai_copy)(uint64_t, float, float, float, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);

static int CcAiLasts(int m) { return m >= 0 && g_ai_state == 1 ? CcLookOf(CCLK_AFTER + m).life : 100; }  // [..] Lasts, percent (cc_look_game.h)
static uint32_t CcAiC(int m) { return g_ai_state == 1 ? CcNow(&g_ai_color[m]) : 0; }
static void CcAiShade(uint32_t c, float* rgb) {  // brightness 100 = 1.0, what most of the game's rows have in their strongest channel
    const float top = (float)(c >> 24 & 127) / 100.f;
    for (int i = 0; i < 3; ++i) rgb[i] = top * (float)(c >> (16 - 8 * i) & 255) / 255.f;
}
static float CcAiSharp(float game, int edge) {  // 1 .. 10 times the game's own
    if (!(game > 0.f && game < 1000.f)) return game;
    return game * (1.f + 9.f * (float)edge / 100.f);
}
static uint8_t* CcAiFind(uint64_t table, int kind) {  // the game's drawing, any thread
    const int k = kind - CCAI_FIRST;
    if (k < 0 || k >= 2 * CCAI_KINDS || !g_ai_kind[k / 2]) return g_ai_find(table, kind);
    uint8_t* const row = g_ai_find(table, (int)g_ai_kind[k / 2] - 1); const uint32_t c = CcAiC(k & 1);
    const int edge = g_ai_state == 1 ? (int)g_ai_edge : 0;
    if (!row || (!c && !edge) || !MtModOn()) return row;
    float rgb[3]; CcAiShade(c, rgb);
    memcpy(g_ai_row[k], row, c ? 0x30 : CCAI_ROW); if (c) memcpy(g_ai_row[k] + 0x30, rgb, sizeof rgb);
    if (edge) { float s; memcpy(&s, row + 0x2C, 4); s = CcAiSharp(s, edge); memcpy(g_ai_row[k] + 0x2C, &s, 4); }
    if (!g_ai_seen[k & 1]) InterlockedCompareExchange(&g_ai_seen[k & 1], 1, 0);
    return g_ai_row[k];
}
static int CcAiMark(int kind, int mode) {  // 0 = no place left: the copy stays the game's
    for (int i = 0; i < CCAI_KINDS; ++i) {
        const LONG was = InterlockedCompareExchange(&g_ai_kind[i], kind + 1, 0);
        if (!was || was == kind + 1) return CCAI_FIRST + 2 * i + mode;
    }
    return 0;
}
static void CcAiCopy(uint64_t chr, float every, float life, float strength, uint64_t a5, uint64_t kind, uint64_t src, uint64_t flag, uint64_t mask) {
    const int k = (int8_t)kind;
    if ((CcAiC(0) || CcAiC(1) || CcAiLasts(0) != 100 || CcAiLasts(1) != 100 || g_ai_edge) && k >= 0 && chr && MtModOn() && chr == PlayerChar()) {
        const int m = CcMode(chr), n = (m >= 0 && CcAiC(m)) || g_ai_edge ? CcAiMark(k, m >= 0 ? m : 0) : 0;
        if (n) kind = (kind & ~0xFFull) | (uint8_t)n;
        const float longer = CcLookCopies(life, every, CcAiLasts(m));
        if (longer != life) { life = longer; if (!g_lk_seen[CCLK_AFTER + m]) InterlockedCompareExchange(&g_lk_seen[CCLK_AFTER + m], 1, 0); }
    }
    g_ai_copy(chr, every, life, strength, a5, kind, src, flag, mask);
}
static void CcAiHook(void) {  // game thread, once. The lookup first: without it a marked kind would find no row
    static const uint8_t fd[24] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x59, 0x20};
    static const uint8_t cp[22] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0xF3, 0x0F, 0x11, 0x58, 0x20, 0xF3, 0x0F, 0x11, 0x50, 0x18, 0xF3, 0x0F, 0x11, 0x48, 0x10};
    int c = 0, rc = 0; const uint32_t draw = Grva(0x86CB14), find = Grva(0x160E5C), copy = Grva(0xAFC364);
    g_ai_state = 2;
    if (draw && find && copy && HookChainIf((void**)&g_ai_find, 0x160E5C, fd, sizeof fd, 5, (void*)CcAiFind, &c, &rc)
        && HookChainIf((void**)&g_ai_copy, 0xAFC364, cp, sizeof cp, 7, (void*)CcAiCopy, &c, &rc)) g_ai_state = 1;
    Log("AFTER IMAGE COLOUR: %s (drawing %X, lookup %X, copies %X, %d)", g_ai_state == 1 ? "ready" : "not found on this game version, the game's own colour stays", draw, find, copy, rc);
}
static uint32_t CcAiRead(const char* f, int m) { return CcRead(f, k_ai[m][0]); }
static int CcAiEdge(const char* f) { const int v = CcUse(f, "AfterImage") ? (int)GetPrivateProfileIntA("AfterImage", "Outline", 0, f) : 0; return v < 0 ? 0 : v > 100 ? 100 : v; }
static int CcAiWant(const char* f) { return CcAiEdge(f) || CcAiRead(f, 0) || CcAiRead(f, 1) || CcLookRead(f, CCLK_AFTER) || CcLookRead(f, CCLK_AFTER_NINJA); }
static void CcAiLoad(const char* f, int first, int rainbow) {
    static int wasOn[CC_MODES] = {-1, -1}; static uint32_t was[CC_MODES];
    if ((rainbow || CcAiWant(f)) && !g_ai_state) CcAiHook();
    const LONG edge = CcAiEdge(f); if (InterlockedExchange(&g_ai_edge, edge) != edge) Log("AFTER IMAGE OUTLINE: %ld %%%s", edge, edge ? "" : " (off)");
    for (int m = 0; m < CC_MODES; ++m) {
        const uint32_t shade = CcAiRead(f, m); const int on = shade != 0;
        if (on != wasOn[m] && (on || !first)) Log("%s: %s", k_ai[m][1], !on ? "off (the game's own colour)" : g_ai_state == 1 && g_cc_mode ? "on" : "on, but not possible on this game version");
        if (!first && shade && !ColorIsTurn(shade) && shade != was[m]) ApFxPreviewShow(shade);
        wasOn[m] = on; was[m] = shade; InterlockedExchange(&g_ai_color[m], g_ai_state == 1 ? (LONG)shade : 0);
    }
}
static void CcAiTick(void) { for (int m = 0; m < CC_MODES; ++m) if (g_ai_seen[m] == 1) { g_ai_seen[m] = 2; Log("%s: first copy of the player drawn with our colour", k_ai[m][1]); } }
#endif
