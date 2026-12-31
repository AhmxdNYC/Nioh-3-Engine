// ap_glow_game.h - the ki colour on the weapon itself: the bluish shine on the blade while Arts Proficiency is on. It is no particle effect.
// Proven in the dumps (3.00.01 / 3.00.02 alike, 2.02 with the same record and table layout) and in the game log of 12-23 (nine AP starts):
//  - the AP code calls 7C3A20(character, on): it stores glow id ED39 (0 = off) at +358 of the object of the weapon in hand, and of its second one.
//  - each frame 6E66E8(object) sees that id change and has 722914 fill the glow record at +A0 of the object's model holder [object + 20]:
//    +0 id, +4 time, +8 / +C frames to fade in / out, +10 colour now, +20 colour at the start, +30 colour when full (floats, from the game's
//    glow table: 1.5 1.8 2.55), +40 "fades out", +41 "is fading out" (then +30 = the colour it had, so ours fades out as ours).
//  - 7218FC moves +10 between +20 and +30 each frame; the game log shows that colour again in the weapon's mesh data.
// ED39 is in the game's code at that one place only, so a record with it is the glow of Arts Proficiency and of nothing else.
// We tint +20 and +30 of the player's own weapons, keep what the game had there, and put it back when the colour is turned off or the weapon
// leaves the player's table. When AP ends the game empties or refills the record itself. Nothing is hooked; all places by pattern.
// Needs Log, B, Grva, ApFxFloats, g_fx_color. Included by ap_fx_game.h.
#ifndef N3_AP_GLOW_GAME_H
#define N3_AP_GLOW_GAME_H
enum { APGL_SLOTS = 0x31, APGL_MAX = 8 };  // 31 = the bound of the game's own slot getter 32902C
typedef struct { uint8_t* rec; float game[6], ours[6]; int seen; } ApGlowRec;  // red, green, blue at +20, then at +30
static ApGlowRec g_gl[APGL_MAX];
static int g_gl_bound, g_gl_said;            // bound: 0 not tried, 1 found, 2 not on this game version
static uint32_t g_gl_id, g_gl_table, g_gl_rec;  // ED39, A00, A0: read from the game's code

static void ApGlowFind(void) {
    const uint32_t rOn = Grva(0x7C3A4F), rRec = Grva(0x6E675C), rFade = Grva(0x72194B); g_gl_bound = 2;
    if (rOn && rRec && rFade) {
        memcpy(&g_gl_table, (const void*)(B + rOn + 5), 4); memcpy(&g_gl_id, (const void*)(B + rOn + 15), 4); memcpy(&g_gl_rec, (const void*)(B + rRec + 3), 4);
        if (g_gl_id && g_gl_id < 0x10000 && g_gl_table < 0x10000 && g_gl_rec < 0x1000) g_gl_bound = 1;
    }
    if (g_gl_bound == 1) Log("ARTS PROFICIENCY KI COLOUR: glow of the weapon itself found (glow %X, record +%X)", g_gl_id, g_gl_rec);
    else Log("ARTS PROFICIENCY KI COLOUR: the glow of the weapon itself is not found on this game version (%X %X %X): it keeps the game's colour", rOn, rRec, rFade);
}
static void ApGlowGet(const uint8_t* rec, float* v) { memcpy(v, rec + 0x20, 12); memcpy(v + 3, rec + 0x30, 12); }
static void ApGlowPut(uint8_t* rec, const float* v) { memcpy(rec + 0x20, v, 12); memcpy(rec + 0x30, v + 3, 12); }
static int ApGlowRuns(const uint8_t* rec) { return *(const uint32_t*)rec == g_gl_id && !rec[0x41]; }  // on, and not on its way out
static void ApGlowBack(ApGlowRec* g) {  // only what is still exactly ours; the object may be gone
    float v[6];
    __try { if (ApGlowRuns(g->rec)) { ApGlowGet(g->rec, v); if (!memcmp(v, g->ours, sizeof v)) ApGlowPut(g->rec, g->game); } } __except (EXCEPTION_EXECUTE_HANDLER) {}
    memset(g, 0, sizeof *g);
}
static void ApGlowOne(uint8_t* rec, uint32_t c) {
    ApGlowRec* g = 0; float v[6];
    for (int i = 0; i < APGL_MAX; ++i) if (g_gl[i].rec == rec) g = &g_gl[i];
    if (g) g->seen = 1;
    if (!ApGlowRuns(rec)) return;
    for (int i = 0; i < APGL_MAX && !g; ++i) if (!g_gl[i].rec) g = &g_gl[i];
    if (!g) return;
    ApGlowGet(rec, v);
    if (g->rec != rec || memcmp(v, g->ours, sizeof v)) memcpy(g->game, v, sizeof v);  // the game filled it anew
    g->rec = rec; g->seen = 1; memcpy(g->ours, g->game, sizeof v);
    ApFxFloats(c, &g->ours[0], &g->ours[1], &g->ours[2]); ApFxFloats(c, &g->ours[3], &g->ours[4], &g->ours[5]);
    if (memcmp(v, g->ours, sizeof v)) ApGlowPut(rec, g->ours);
    if (!g_gl_said) {
        g_gl_said = 1;
        Log("ARTS PROFICIENCY KI COLOUR: first weapon glow with our colour (the game's %.2f %.2f %.2f, ours %.2f %.2f %.2f)", g->game[3], g->game[4], g->game[5], g->ours[3], g->ours[4], g->ours[5]);
    }
}
static void ApGlowTick(uint64_t me, uint32_t c) {  // game thread, every frame; me = the player's character or 0, c = colour word or 0
    if (c && me && !g_gl_bound) ApGlowFind();
    if (g_gl_bound != 1) return;
    for (int i = 0; i < APGL_MAX; ++i) g_gl[i].seen = 0;
    if (c && me) {
        __try {  // the slot table: its array at +20, or at [+9F60] when +9F6C is set, 340 bytes each, +10 = the slot's object (3291DC, 32902C)
            const uint8_t* t = (const uint8_t*)(uintptr_t)(me + g_gl_table); const uint8_t* a = *(const uint8_t* const*)(t + 0x9F60);
            if (!a || !*(const uint32_t*)(t + 0x9F6C)) a = t + 0x20;
            for (int s = 0; s < APGL_SLOTS; ++s) {
                const uint8_t* o = *(const uint8_t* const*)(a + 0x340u * (uint32_t)s + 0x10); if (!o) continue;
                uint8_t* x = *(uint8_t* const*)(o + 0x20); if (x) ApGlowOne(x + g_gl_rec, c);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}  // between two areas: again in the next frame
    }
    for (int i = 0; i < APGL_MAX; ++i) if (g_gl[i].rec && !g_gl[i].seen) ApGlowBack(&g_gl[i]);
}
#endif
