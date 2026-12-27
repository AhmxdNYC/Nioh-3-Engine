// cc_look_game.h - the rows Lasts, Size and Thickness of each effect, and the switch in front of each group. In percent, 100 = the game's own; they do not
// need a colour. [KiColor] Size, [KiPulse] / [PerfectKiPulse] / [Shockwave] Lasts, Size, [SlashSamurai] / [SlashNinja] Lasts, Size (sparks and
// flashes), Thickness (the band), [MartialArts] and [GuardianSpirit] Lasts, Size, Thickness, [HandGlow] Size, [Talisman] Size, Thickness, [AfterImageSamurai] / [AfterImageNinja] Lasts. Use=0 (one switch per group, the slash and the after image have
// one for both modes: [Slash], [AfterImage]) = this effect is the game's own in everything, and the picks stay saved.
// How: cc_look.h. The effect is changed in ApFxSetup (ap_fx_game.h) as it starts, so a change of a row counts from the next effect on. No Lasts for
// Arts and talismans: a glow runs until the game ends it. The sign before a pulse (10530, 65300) keeps its time too, it shows how long the pulse is possible.
// Included by ap_fx_game.h after ap_kp_color.h.
#ifndef N3_CC_LOOK_GAME_H
#define N3_CC_LOOK_GAME_H
#include "cc_look.h"
enum { CCLK_ARTS = KPC_N, CCLK_AFTER, CCLK_AFTER_NINJA, CCLK_N };  // after the KPC_ ones
static const struct { const char *section, *name; int lasts, size, thick; } k_lk[CCLK_N] = {
    {"KiPulse", "KI PULSE", 1, 1, 0}, {"PerfectKiPulse", "PERFECT KI PULSE", 1, 1, 0}, {"Shockwave", "SHOCKWAVE", 1, 1, 0}, {"SlashSamurai", "SLASH, SAMURAI", 1, 1, 1}, {"SlashNinja", "SLASH, NINJA", 1, 1, 1},
    {"MartialArts", "MARTIAL ARTS", 1, 1, 1}, {"HandGlow", "HAND GLOW", 0, 1, 0}, {"GuardianSpirit", "GUARDIAN SPIRIT", 1, 1, 1}, {"Talisman", "TALISMAN", 0, 1, 1}, {"KiColor", "ARTS PROFICIENCY", 0, 1, 0}, {"AfterImageSamurai", "AFTER IMAGE, SAMURAI", 1, 0, 0}, {"AfterImageNinja", "AFTER IMAGE, NINJA", 1, 0, 0}};
static volatile LONG g_lk[CCLK_N], g_lk_any, g_lk_seen[CCLK_N];  // life | size << 10 | thick << 20, 0 = all as the game has it; 1 = an effect got it, 2 = said
static CcLookSeen g_lk_blocks[CCLK_SEEN]; static uint32_t g_lk_next, g_lk_until[CCLK_LONG];
static volatile LONG g_lk_lock, g_lk_full;

static int CcLookRead1(const char* f, int i, const char* key, int has, int lo, int hi) {
    const int v = has ? (int)GetPrivateProfileIntA(k_lk[i].section, key, 100, f) : 100; return v < lo ? lo : v > hi ? hi : v;
}
static uint32_t CcLookRead(const char* f, int i) {
    if (!CcUse(f, k_lk[i].section)) return 0;
    const int l = CcLookRead1(f, i, "Lasts", k_lk[i].lasts, CCLK_SIZE_LO, CCLK_LASTS), s = CcLookRead1(f, i, "Size", k_lk[i].size, CCLK_SIZE_LO, 200), t = CcLookRead1(f, i, "Thickness", k_lk[i].thick, CCLK_SIZE_LO, CCLK_SIZE_HI);
    return l == 100 && s == 100 && t == 100 ? 0 : (uint32_t)l | (uint32_t)s << 10 | (uint32_t)t << 20;
}
static int CcLookWant(const char* f) { for (int i = 0; i < CCLK_AFTER; ++i) if (CcLookRead(f, i)) return 1; return 0; }  // the after image has hooks of its own
static CcLook CcLookOf(int i) {
    const uint32_t w = i >= 0 ? (uint32_t)g_lk[i] : 0; CcLook k = {100, 100, 100};
    if (w) { k.life = (int)(w & 1023); k.size = (int)(w >> 10 & 1023); k.thick = (int)(w >> 20 & 1023); if (!(i < CCLK_AFTER && k_lk[i].thick)) k.thick = k.size; }  // a band outside of a slash goes with the size
    return k;
}
static void CcLookLoad(const char* f, int first, int hooked) {  // from ApFxLoad, after the hooks
    static uint32_t was[CCLK_N]; LONG any = 0;
    for (int i = 0; i < CCLK_N; ++i) {
        const uint32_t w = hooked || i >= CCLK_AFTER ? CcLookRead(f, i) : 0;
        InterlockedExchange(&g_lk[i], (LONG)w); if (i < CCLK_AFTER) any |= w != 0;
        if (w != was[i]) { const CcLook k = CcLookOf(i); Log("%s: lasts %d %%, size %d %%, thickness %d %%%s", k_lk[i].name, k.life, k.size, k.thick, w ? "" : " (the game's own)"); }
        was[i] = w;
    }
    (void)first; InterlockedExchange(&g_lk_any, any);
}
// Whose rows an effect of the player's follows, -1 = nobody's. Asked before KpcPainter or after, it only reads.
static int CcLookPart(uint32_t id, uint64_t me, DWORD now) {
    if (ApFxSlash(id)) { const int m = CcMode(me); return m < 0 ? -1 : KPC_SLASH + m; }
    if (KpcIsWave(id)) return KPC_WAVE;
    if (KpcIs(id)) return KpcKind(id, now);
    return ApFxNear(id) || ApFxHas(g_fx_ids, (int)g_fx_nids, id) ? CCLK_ARTS : -1;
}
static int CcLookTouches(uint32_t id) { return KpcIs(id) || ApFxSlash(id) || ApFxNear(id) || ApFxHas(g_fx_ids, (int)g_fx_nids, id); }
static CcLook CcLookFor(int part, uint32_t id) {
    CcLook k = CcLookOf(part); if (id == 10530 || id == 65300) k.life = 100;
    return k;
}
static int CcLookPut(const uint8_t* rec, CcLook k, int part, uint32_t now) {  // part CCLK_N = an outline, as long as its effect. Returns the length it has now, percent. Inside the caller's __try, after the game's own setup; the walk of ApFxWalk
    const uint8_t* p = *(uint8_t* const*)rec; if (!CcLookAny(&k) || !p || !(p = *(uint8_t* const*)(p + 0x28)) || !(p = *(uint8_t* const*)(p + 0xA0))) return 100;
    if (InterlockedCompareExchange(&g_lk_lock, 1, 0)) return 100;  // two effects at the same moment on two threads: rare, the second one stays the game's
    __try {
        if (part < CCLK_N && !CcLookRoom(g_lk_until, k.life, now)) { k.life = 100; InterlockedIncrement(&g_lk_full); }
        CcLookRun r; const uint32_t parts = *(const uint32_t*)(p + 0xC8);
        for (uint32_t i = 0; i < parts && i < 64; ++i) {
            uint8_t* const* items = *(uint8_t** const*)(p + 0x148 + 0xF0u * i); const uint32_t n = *(const uint32_t*)(p + 0x150 + 0xF0u * i);
            for (uint32_t j = 0; j < n && j < 256; ++j) {
                if (*(const int32_t*)(items[j] + 0x80) != 1) continue;
                uint8_t* const set = *(uint8_t**)(items[j] + 0x90); const ApSrcBlock b = {set, set + *(const uint32_t*)set};
                if (CcLookBlock(&k, &b, g_lk_blocks, &g_lk_next, &r) && part < CCLK_N && !g_lk_seen[part]) InterlockedCompareExchange(&g_lk_seen[part], 1, 0);
            }
        }
    } __finally { InterlockedExchange(&g_lk_lock, 0); }
    return k.life;
}
static void CcLookTick(DWORD now) {
    static DWORD t; static LONG said;
    for (int i = 0; i < CCLK_N; ++i) if (g_lk_seen[i] == 1) { g_lk_seen[i] = 2; Log("%s: first effect with your length and size", k_lk[i].name); }
    if (g_lk_full != said && now - t >= 10000) { t = now; said = g_lk_full; Log("LASTS: %ld effects so far kept the game's length, %d longer ones ran already", said, CCLK_LONG); }
}
#endif
