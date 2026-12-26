// ap_kp_color.h - the colour of the Ki Pulse and of the perfect Ki Pulse, two settings of their own: [KiPulse] with Preset, Hue, Saturation,
// Brightness as in [KiColor], and [PerfectKiPulse] with Color: 0 or no key = the same as the Ki Pulse, 1 = off, from 2 on Preset + 1. Uses the hook, the player test and the tint of ap_fx_game.h (included there).
// Which effects, and how we know (game 3.00.02; the counts are from the effect log of 12-22):
//   10500 normal, 10510 perfect: the game's pulse function 3F1C18 starts effect 10500 + (perfect ? 10 : 0) on the player. Nothing else in it
//     is drawn, but for a perfect pulse it also asks for the blur of the whole picture (what the script call RequestRadialBlur does): a blur
//     has no colour, so that part stays. The rest of the perfect branch (3F1F1C, 25E6374) sets state bits and starts the statuses of the
//     player's skills. The glow of the weapon model (ap_glow_game.h) is set by none of it, and in the log 10510 is the only effect that
//     comes with every perfect pulse.
//   10530 + 65300, always as a pair: the sign that a pulse is possible now. 3F31B4 opens the Ki window and starts it as effect set 99100; the
//     log has the pair before each of the 34 pulses it could hold. 10530 is 10 groups of type 7 outside of any list, 65300 one of type 1.
//   10490: with the pulse of a dodge. All 6 starts came in the moment of a pulse, followed by a second 10500.
// What of them is drawn and where its colour comes from: common/effect_source.h. In 10500, 10510 and 10490 the graphics card moves some parts and one
// is a light; the first version coloured only the parts the CPU moves, and the pulse on the screen kept its colour.
// 10490 and that second 10500 also follow a perfect pulse: started right after a 10510 they are part of it.
// [Shockwave], the same four keys: the shockwave of the player's own heavy moves, 600 .. 605. The game's effect table (id -> effect file) has them
// as one family: 601 (held heavy, seen in the game) is 6 particle groups, 600 / 602 are the same 6 in the same colours, 603 .. 605 the
// same and one group of dust. Not in it: 615 .. 620 (dust, only some of the groups), 622 .. 850 (other groups and colours: fire, mud, wind)
// and 203260 (same groups, but never seen from the player). An id that FxIds= also names is this row's while the row is on.
// [SlashSamurai] and [SlashNinja], the same four keys: the slash of the player's own swings, every weapon (which ids: ApFxSlash, ap_fx_calc.h). The
// mode the player is in when the slash starts picks the row (cc_mode.h), and the slash keeps it. While Arts Proficiency is on and the Arts
// colour too, the Arts colour goes first.
// [MartialArts], the same four keys: the effects of the player's martial arts, by the move (cc_martial.h). [GuardianSpirit]: of the Guardian Spirit attack (cc_spirit.h). [Talisman]: of talismans (cc_talisman.h).
#ifndef N3_AP_KP_COLOR_H
#define N3_AP_KP_COLOR_H
enum { KPC_NORMAL = 0, KPC_PERFECT = 1, KPC_WAVE = 2, KPC_SLASH = 3, KPC_SLASH_NINJA = KPC_SLASH + CC_NINJA, KPC_MARTIAL = 5, KPC_HAND = 6, KPC_SPIRIT = 7, KPC_TALISMAN = 8, KPC_N = 9, KPC_SAME_MS = 50 };
static const struct { const char *section, *name; } k_kpc[KPC_N] = {{"KiPulse", "KI PULSE COLOUR"}, {"PerfectKiPulse", "PERFECT KI PULSE COLOUR"}, {"Shockwave", "SHOCKWAVE COLOUR"}, {"SlashSamurai", "SLASH COLOUR, SAMURAI"}, {"SlashNinja", "SLASH COLOUR, NINJA"}, {"MartialArts", "MARTIAL ARTS COLOUR"}, {"HandGlow", "HAND GLOW COLOUR"}, {"GuardianSpirit", "GUARDIAN SPIRIT COLOUR"}, {"Talisman", "TALISMAN COLOUR"}};
static volatile LONG g_kpc_color[KPC_N], g_kpc_painted[KPC_N];  // colour word (0 = off); 1 = a particle got it, 2 = said
static volatile LONG g_kpc_perfectAt, g_kpc_perfectSeen;

static uint32_t KpcC(int k) { return k == KPC_MARTIAL || k == KPC_SPIRIT || k == KPC_TALISMAN ? ColorNow((uint32_t)g_kpc_color[k], GetTickCount()) : CcNow(&g_kpc_color[k]); }  // a martial art, a Guardian Spirit attack and a talisman go before the style glow
static int KpcOn(void) { return g_kpc_color[KPC_NORMAL] || g_kpc_color[KPC_PERFECT] || g_kpc_color[KPC_WAVE] || g_kpc_color[KPC_SLASH] || g_kpc_color[KPC_SLASH_NINJA] || g_kpc_color[KPC_MARTIAL] || g_kpc_color[KPC_HAND] || g_kpc_color[KPC_SPIRIT] || g_kpc_color[KPC_TALISMAN]; }
static int KpcIsWave(uint32_t id) { return id >= 600 && id <= 605; }
static int KpcIs(uint32_t id) { return KpcIsWave(id) || id == 10500 || id == 10510 || id == 10490 || id == 10530 || id == 65300; }
static void KpcPaint(int k, uint8_t* group, uint8_t* particle) {
    ApFxFade(group, particle);
    if (ApFxTintBy(KpcC(k), group, particle) && !g_kpc_painted[k]) InterlockedCompareExchange(&g_kpc_painted[k], 1, 0);
}
static void KpcPaintNormal(uint8_t* group, uint8_t* particle) { KpcPaint(KPC_NORMAL, group, particle); }
static void KpcPaintPerfect(uint8_t* group, uint8_t* particle) { KpcPaint(KPC_PERFECT, group, particle); }
static void KpcPaintWave(uint8_t* group, uint8_t* particle) { KpcPaint(KPC_WAVE, group, particle); }
static void KpcPaintMartial(uint8_t* group, uint8_t* particle) { KpcPaint(KPC_MARTIAL, group, particle); }
static void KpcPaintSpirit(uint8_t* group, uint8_t* particle) { KpcPaint(KPC_SPIRIT, group, particle); }
static void KpcPaintTalisman(uint8_t* group, uint8_t* particle) { KpcPaint(KPC_TALISMAN, group, particle); }
static void KpcPaintHand(uint8_t* group, uint8_t* particle) { KpcPaint(KPC_HAND, group, particle); }
static void KpcPaintSamurai(uint8_t* group, uint8_t* particle);  // the slashes: ap_fx_game.h
static void KpcPaintNinja(uint8_t* group, uint8_t* particle);
static int KpcKind(uint32_t id, DWORD now) {  // an effect of a pulse: which of the two it belongs to
    return id == 10510 || ((id == 10500 || id == 10490) && g_kpc_perfectSeen && now - (DWORD)g_kpc_perfectAt <= KPC_SAME_MS) ? KPC_PERFECT : KPC_NORMAL;
}
// The painter for an effect of the player's; by = what the Arts Proficiency colour wants (it keeps 65300 while it is on and AP is active).
static void* KpcPainter(uint32_t id, uint64_t me, void* by, DWORD now) {
    if (ApFxSlash(id)) {
        const int m = CcMode(me); if (m < 0 || !KpcC(KPC_SLASH + m)) return by;
        return m == CC_NINJA ? (void*)KpcPaintNinja : (void*)KpcPaintSamurai;
    }
    if (!KpcIs(id)) return by;
    if (KpcIsWave(id)) return KpcC(KPC_WAVE) ? (void*)KpcPaintWave : by;
    if (id == 10510) { InterlockedExchange(&g_kpc_perfectAt, (LONG)now); InterlockedExchange(&g_kpc_perfectSeen, 1); }
    const int k = KpcKind(id, now);
    if ((by && FxC()) || !KpcC(k)) return by;
    return k == KPC_PERFECT ? (void*)KpcPaintPerfect : (void*)KpcPaintNormal;
}
// Color: 0 = the same as the Ki Pulse, 1 = off, then the shared colours
static uint32_t KpcPerfect(const char* f) { static const ColorSlot s = COLOR_SLOT_HUE("PerfectKiPulse", "Color", 2, 0, 45); return ColorRead(&s, f); }
static int KpcSame(const char* f) { return KpcPerfect(f) == 0 && CcUse(f, "PerfectKiPulse"); }
static uint32_t KpcRead(const char* f, int k) {
    if (k == KPC_PERFECT && KpcSame(f)) k = KPC_NORMAL;
    if (k != KPC_PERFECT) return CcRead(f, k_kpc[k].section);
    const uint32_t c = CcUse(f, "PerfectKiPulse") ? KpcPerfect(f) : 0; return c & COLOR_ON ? c : 0;
}
static int KpcWant(const char* f) { return KpcRead(f, 0) || KpcRead(f, 1) || KpcRead(f, KPC_WAVE) || KpcRead(f, KPC_SLASH) || KpcRead(f, KPC_SLASH_NINJA) || KpcRead(f, KPC_MARTIAL) || KpcRead(f, KPC_HAND) || KpcRead(f, KPC_SPIRIT) || KpcRead(f, KPC_TALISMAN); }
static void KpcLoad(const char* f, int first) {  // from ApFxLoad, after the hook
    static int wasOn[KPC_N] = {-1, -1, -1, -1, -1, -1, -1, -1, -1}; static uint32_t wasShade[KPC_N];
    for (int k = 0; k < KPC_N; ++k) {
        const uint32_t shade = KpcRead(f, k); const int on = shade != 0;
        if (on != wasOn[k] && (on || !first)) Log("%s: %s%s", k_kpc[k].name, !on ? "off (the game's own colour)" : g_fx_state == 1 ? "on" : "on, but not possible on this game version", on && k == KPC_PERFECT && KpcSame(f) ? " (the same as the Ki Pulse)" : "");
        if (!first && shade && !ColorIsTurn(shade) && shade != wasShade[k]) ApFxPreviewShow(shade);
        wasOn[k] = on; wasShade[k] = shade;
        InterlockedExchange(&g_kpc_color[k], on && g_fx_state == 1 ? (LONG)shade : 0);
    }
}
static void KpcTick(void) {
    for (int k = 0; k < KPC_N; ++k) if (g_kpc_painted[k] == 1) { g_kpc_painted[k] = 2; Log("%s: the game called us for its first particle", k_kpc[k].name); }
}
#endif
