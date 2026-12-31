// ap_fx_game.h - Arts Proficiency ki colour and the effect log that finds its effects, game side (math: ap_fx_calc.h).
// The game sets up every new effect in 4CB2D4(record): for each particle group it stores D14A0 at group+0x180 and the record at +0x188.
// D14A0(group, particle) then runs for each particle and frame and writes the effect's fade (and a flat colour, when the record has one).
// We hook 4CB2D4 only. For an effect whose id is ours, D14A0 at group+0x180 is replaced by ApFxPaint, which runs D14A0 and tints the
// particle. Every other effect keeps D14A0, so the cost is one id check per started effect, and a few multiplications per particle of ours.
// Record: +0x08 owner object, +0x60 effect id, +0x64 handle, +0x88 / +0x8C fade ranges (4CB2D4 does nothing while both are 0: for our
// effects without a fade we lend it one for that call, so the game itself puts D14A0 in; D14A0 with both ranges 0 leaves the effect as is).
// Only effects of the player or of the player's weapon are coloured (ApFxMine).
// The hook is written the first time the colour or the log is on; until then the game's code is untouched. All places by pattern (Grva).
// That call exists only for groups inside a list. The parts outside of one, the ones the graphics card moves and the lights get their colour
// from other places: common/effect_source.h. What a single group needs is in common/effect_paint.h.
// Settings [KiColor] in the mod's own ini: Preset (0 off, 1 .. 9 ready colours, 10 the sliders), Hue, Saturation, Brightness; Log (0: the
// effect log), FxIds (more ids to colour). On= of older test builds is not read: the row "Preset" says it all.
// Needs Log, B, Grva / GrFn / Rd64, HookChainIf, PlayerChar, MtModOn, ApCodeOk (common/ap_status_read.h), g_cc_ini (combatcolors.c).
#ifndef N3_AP_FX_GAME_H
#define N3_AP_FX_GAME_H
#include "ap_fx_calc.h"
#include "../common/effect_source.h"
#include "../common/effect_paint.h"
#include "cc_mode.h"
#include "../common/color_live.h"
// The effects of Arts Proficiency. 10560 = the burst when the gauge fills: the gauge setter 601FC8 plays it (event 1C73) as the gauge
// reaches its maximum; in the game it started with each fill and never else. The others: the effect logs of 12-22 (5 AP starts, 6 weapon glows).
// 11820 = on the weapon while the gauge is full and the weapon is drawn: the game's AP tick starts effect set 184E7 (3.00.02: ADF44C, stopped
// by 6FBAB4, both only from there), again after a change of weapon or style. 11810, 11890 = on the weapon as AP starts. 11800, 11802, 11804
// = on the player as the attack that starts AP begins; 11801, 11803, 11805, 11815 = on the player as AP starts. None ever started without AP.
static const uint32_t k_apfx_known[] = {10560, 11820, 11822, 11824, 11825, 11827, 11829, 11831, 11835, 11810, 11890, 11800, 11801, 11802, 11803, 11804, 11805, 11815};
// Effects that also exist without AP: ours only while AP is on (ApFxAp): the slashes (ApFxSlash, ap_fx_calc.h), every other 118xx (ApFxNear) and
// 65300, which comes with 10530, the sign that a pulse is possible (ap_kp_color.h).
// Not coloured: 1000 .. 1060 and 1850. They were taken for swing trails, but they start with every step, turn and dodge, also in actions
// without a swing, and the user saw no slash in them (12-23): effects of the feet on the ground. 1200 .. 1320, 1782, 2250 .. 2258, 11000 (not
// known what they are), 250 (a hit, it belongs to the one who is hit).
static const uint32_t k_apfx_inap[] = {65300};
enum { APFX_MAX_IDS = 32, APFX_RING = 1024, APFX_TYPES = EFX_TYPES };
typedef struct {
    volatile LONG seq;  // n + 1 of the start it holds, written last
    DWORD t; uint32_t id, handle, types, from; uint64_t owner, master; int kind; float fade[2], flat[4]; uint16_t groups, hooked;
    uint16_t still, solid; uint32_t solidType, solidClass;  // groups without a colour step (never handed to our painter); parts that are no particles (first: type, class)
} ApFxStart;
static volatile LONG g_fx_calls[APFX_TYPES];                 // log: particles the game handed to our painter, per particle type
static ApFxStart g_fx_ring[APFX_RING];
static volatile LONG g_fx_head;
static LONG g_fx_read;
static volatile LONG g_fx_color, g_fx_log, g_fx_painted;   // colour word (ap_fx_calc.h), log switch, 1 = a particle got our colour, 2 = said
static volatile LONG g_rb_swing;
static volatile LONG g_rb_on, g_rb_color;  // [StyleGlow] Rainbow; its colour in this frame while the style rank is S or more, else 0 (cc_rainbow.h)
// The colour to use now, for every row of this mod: the rainbow while it runs, else what the player picked (0 = the game's own).
// "RGB" of a row (color_calc.h): its colour goes round the wheel all the time, no weapon glow, no flashes. RGB of an outline is half a turn from it.
static uint32_t CcNow(volatile LONG* row) { const LONG r = g_rb_color; return r ? (uint32_t)r : ColorNow((uint32_t)*row, GetTickCount()); }
static int CcUse(const char* f, const char* section) {  // the switch in front of each group: Use=0 = the game's own look. One for both modes of a slash and of the after image
    const char* const group = !strncmp(section, "Slash", 5) ? "Slash" : !strncmp(section, "AfterImage", 10) ? "AfterImage" : section;
    return GetPrivateProfileIntA(group, "Use", 1, f) != 0;
}
static uint32_t CcRead(const char* f, const char* section) { if (!CcUse(f, section)) return 0; const ColorSlot s = COLOR_SLOT(section, "Preset", 1, 0); return ColorRead(&s, f); }  // the pick of one row now, 0 = off
static uint32_t FxC(void) { return CcNow(&g_fx_color); }
static uint32_t g_fx_ids[APFX_MAX_IDS]; static volatile LONG g_fx_nids;
static int g_fx_state;                                       // 0 not tried, 1 hooked, 2 not possible on this game version
static void (*g_fx_setup)(uint8_t* rec);                     // 4CB2D4
static void (*g_fx_fade)(uint8_t* group, uint8_t* particle); // D14A0
static const uint8_t* g_fx_types;                            // 3BE3CD8: per particle type (0x170 apart) the function that gives its colour
static int g_fx_gauge;                                       // the AP gauge in [player+0x3A0] (now, max), 0 = not found
static ApFxStats g_fx_stats;
static volatile LONG g_fx_other[8];                          // effects near our ids that started with a full gauge and are not in our list
static int g_fx_otherSaid;
static volatile LONG64 g_fx_ap;                              // the character whose AP is on, read from the game every frame; 0 = AP is off
static void (*g_fx_glowStop)(uint8_t* ap);                   // 6FBAB4 (3.00.02): ends the weapon glow; the game's AP tick starts it anew

static int ApFxTintBy(uint32_t c, uint8_t* group, uint8_t* particle) {  // 1 = the particle has a colour and it is ours now
    if (!c || !particle || !MtModOn()) return 0;
    return EfxTint(g_fx_types, c, group, particle);
}
static void ApFxTint(uint8_t* group, uint8_t* particle) {
    if (g_fx_log) { const uint32_t type = *(const uint32_t*)(group + 4); if (type < APFX_TYPES) InterlockedIncrement(&g_fx_calls[type]); }
    if (ApFxTintBy(FxC(), group, particle) && !g_fx_painted) InterlockedCompareExchange(&g_fx_painted, 1, 0);
}
// The game's fade first. A group outside of a list has no record at +0x188: the game does not fade it, so we do not either.
static void ApFxFade(uint8_t* group, uint8_t* particle) { if (*(void**)(group + 0x188)) g_fx_fade(group, particle); }
#include "ap_kp_color.h"  // the Ki Pulse colours
#include "cc_martial.h"  // is it a martial art
#include "cc_spirit.h"  // is it a Guardian Spirit attack
#include "cc_talisman.h"  // is it one of a talisman
#include "cc_look_game.h"  // how long, how big, how thick
#include "cc_outline.h"  // the same effect once more, bigger, in another colour
static void ApFxPaint(uint8_t* group, uint8_t* particle) { ApFxFade(group, particle); ApFxTint(group, particle); }
static void KpcPaintSlash(int k, uint8_t* group, uint8_t* particle) {  // while AP is on the Arts colour goes first, if there is one
    if (g_fx_ap && FxC()) { ApFxFade(group, particle); ApFxTint(group, particle); } else KpcPaint(k, group, particle);
}
static void KpcPaintSamurai(uint8_t* group, uint8_t* particle) { KpcPaintSlash(KPC_SLASH, group, particle); }
static void KpcPaintNinja(uint8_t* group, uint8_t* particle) { KpcPaintSlash(KPC_SLASH_NINJA, group, particle); }
static void ApFxPaintAp(uint8_t* group, uint8_t* particle) { ApFxFade(group, particle); if (g_fx_ap) ApFxTint(group, particle); }  // until AP ends
static int ApFxIsPaint(const void* f) { return f == (const void*)ApFxPaint || f == (const void*)ApFxPaintAp || f == (const void*)KpcPaintNormal || f == (const void*)KpcPaintPerfect || f == (const void*)KpcPaintWave || f == (const void*)KpcPaintMartial || f == (const void*)KpcPaintHand || f == (const void*)KpcPaintSpirit || f == (const void*)KpcPaintTalisman || f == (const void*)KpcPaintSamurai || f == (const void*)KpcPaintNinja || CcOlIs(f); }
static uint32_t ApFxShade(const void* paint) {  // the colour a painter paints with now
    if (CcOlIs(paint)) return CcOlC(CcOlIs(paint) - 1);
    if (paint == (const void*)KpcPaintSamurai || paint == (const void*)KpcPaintNinja)
        return g_fx_ap && FxC() ? FxC() : KpcC(paint == (const void*)KpcPaintNinja ? KPC_SLASH_NINJA : KPC_SLASH);
    return paint == (const void*)KpcPaintNormal ? KpcC(KPC_NORMAL) : paint == (const void*)KpcPaintPerfect ? KpcC(KPC_PERFECT) : paint == (const void*)KpcPaintWave ? KpcC(KPC_WAVE) : paint == (const void*)KpcPaintMartial ? KpcC(KPC_MARTIAL) : paint == (const void*)KpcPaintHand ? KpcC(KPC_HAND) : paint == (const void*)KpcPaintSpirit ? KpcC(KPC_SPIRIT) : paint == (const void*)KpcPaintTalisman ? KpcC(KPC_TALISMAN) : paint ? FxC() : 0;
}
static int ApFxLoose(uint8_t* g, void* paint, const ApSrcBlock* b) { return EfxLoose(g_fx_types, g, paint, ApFxIsPaint(*(void**)(g + 0x180)), b); }
// One group: where its colour comes from, and ours put there. hooked = the game's per-particle call is in it (ours now).
static void ApFxSource(uint8_t* g, void* paint, int hooked, int loose, const ApSrcBlock* b, ApSrc* s) {
    const uint32_t type = *(const uint32_t*)(g + 4); uint32_t c = ApFxShade(paint); if (EfxIsList(g)) return;
    if (type == 10 && CcOlIs(paint)) c &= 0xFF000000u;  // the light of an outline is black: the first effect lights the place already
    ++s->groups;
    if (ApSrcIsGpu(g) || type == 10 || type == 11) {
        uint32_t was = 0;
        if (!ApSrcCard(c, g, b, &was)) { ApSrcMiss(s, type); return; }
        if (!s->card && !s->light) s->was = was;
        if (type == 10) ++s->light; else ++s->card;
    } else if (hooked ? *(void* const*)(g_fx_types + type * 0x170u) != 0 : loose && ApFxLoose(g, c ? paint : 0, b)) ++s->each;
    else ApSrcMiss(s, type);
}
static void ApFxGroups(uint8_t* list, void* paint, int depth, ApFxStart* e, const ApSrcBlock* b, ApSrc* s) {  // the walk of 4C9DE8
    const uint32_t n = *(const uint32_t*)(list + 0x220);
    for (uint32_t i = 0; i < n && i < 256; ++i) {
        uint8_t* g = EfxRel(list + 0x230, i);
        const uint32_t type = *(const uint32_t*)(g + 4);
        ++e->groups; if (type < 32) e->types |= 1u << type;
        // The game calls group+180 from the group's colour step only (6A288 / 7A868 in 3.00.02): offset at +200 for lists, +204 for the others.
        if (!*(const int32_t*)(g + (EfxIsList(g) ? 0x200 : 0x204))) ++e->still;
        const int hooked = *(void**)(g + 0x180) == (void*)g_fx_fade || ApFxIsPaint(*(void**)(g + 0x180));
        if (hooked) {
            ++e->hooked;
            if (paint) *(void* volatile*)(g + 0x180) = paint;
        }
        if (type < APFX_TYPES) ApFxSource(g, paint, hooked, 0, b, s);
        if (depth < 8 && EfxIsList(g)) ApFxGroups(g, paint, depth + 1, e, b, s);
    }
}
static void ApFxWalk(const uint8_t* rec, void* paint, ApFxStart* e, ApSrc* s) {  // the walk of 4CB2D4
    const uint8_t* p = *(uint8_t* const*)rec; if (!p || !(p = *(uint8_t* const*)(p + 0x28)) || !(p = *(uint8_t* const*)(p + 0xA0))) return;
    const uint32_t parts = *(const uint32_t*)(p + 0xC8);
    for (uint32_t i = 0; i < parts && i < 64; ++i) {
        uint8_t* const* items = *(uint8_t** const*)(p + 0x148 + 0xF0u * i); const uint32_t n = *(const uint32_t*)(p + 0x150 + 0xF0u * i);
        for (uint32_t j = 0; j < n && j < 256; ++j) {
            if (*(const int32_t*)(items[j] + 0x80) != 1) {  // a model part, not particles: nothing of ours reaches it
                if (!e->solid++) { e->solidType = *(const uint32_t*)(items[j] + 0x80); e->solidClass = (uint32_t)(*(const uint64_t*)items[j] - B); }
                continue;
            }
            uint8_t* set = *(uint8_t**)(items[j] + 0x90); const uint32_t m = *(const uint32_t*)(set + 0x10);
            const ApSrcBlock b = {set, set + *(const uint32_t*)set};  // its first word = its size
            const int card = s->card + s->light;
            for (uint32_t k = 0; k < m && k < 256; ++k) {
                uint8_t* g = EfxRel(set + 0x20, k);
                if (EfxIsList(g)) ApFxGroups(g, paint, 0, e, &b, s); else if (*(const uint32_t*)(g + 4) < APFX_TYPES) ApFxSource(g, paint, 0, 1, &b, s);
            }
            if (ApFxShade(paint) && s->card + s->light > card) ApSrcFactories(&b);
        }
    }
}
// The character an effect's owner object belongs to (rules of shared/hit_owner.h, plain reads inside the caller's __try). *kind = the object's
// type: 0 a character, 4 = +0x260, 3 = +0x1E0, 2 / 6 = [[+0x240]+0x690]. 0 = nobody found.
static uint64_t ApFxMaster(uint64_t o, int* kind) {
    #define APFX_Q(a) (*(const uint64_t*)(uintptr_t)(a))
    const int k = *kind = (int)(APFX_Q(o) & 15);
    uint64_t c = k == 4 ? APFX_Q(o + 0x260) : k == 3 ? APFX_Q(o + 0x1E0) : 0;
    if (!k) return o;
    if (k == 2 || k == 6) { c = APFX_Q(o + 0x240); c = c ? APFX_Q(c + 0x690) : 0; }
    if (c && k == 4 && (APFX_Q(c) & 15) == 3) c = APFX_Q(c + 0x1E0);
    return c && (APFX_Q(c) & 15) == 0 ? c : 0;
    #undef APFX_Q
}
static int ApFxGaugeFull(uint64_t me) {
    const uint64_t st = me && g_fx_gauge ? *(const uint64_t*)(uintptr_t)(me + 0x3A0) : 0;
    const float* g = (const float*)(uintptr_t)(st + (uint64_t)g_fx_gauge);
    return st && g[1] > 0.f && g[0] >= g[1];
}
static int ApFxGaugeAny(uint64_t me) {  // not empty
    const uint64_t st = me && g_fx_gauge ? *(const uint64_t*)(uintptr_t)(me + 0x3A0) : 0;
    const float* g = (const float*)(uintptr_t)(st + (uint64_t)g_fx_gauge);
    return st && g[1] > 0.f && g[0] > 0.f;
}
// 1 = an effect of the player or of the player's weapon. An object that leads to nobody counts while the player's gauge is full (it stays full
// until AP ends): the game starts the weapon glow for the player only.
static int ApFxMine(uint64_t owner, uint64_t me, uint64_t* master, int* kind) {
    *master = 0; *kind = -1;
    if (!owner || !me) return 0;
    if (owner == me) { *kind = 0; *master = me; return 1; }
    *master = ApFxMaster(owner, kind);
    return *kind && (*master ? *master == me : ApFxGaugeFull(me));
}
// The painter for an effect of the player's: 0 = the game's own look.
static void* ApFxPainter(uint32_t id, uint64_t me) {
    if (ApFxHas(g_fx_ids, (int)g_fx_nids, id)) return (void*)ApFxPaint;
    const int also = ApFxNear(id) || ApFxSlash(id) || ApFxHas(k_apfx_inap, (int)(sizeof k_apfx_inap / sizeof k_apfx_inap[0]), id);
    return also && me && (uint64_t)g_fx_ap == me ? (void*)ApFxPaintAp : 0;
}
static void ApFxOther(uint32_t id) {
    for (int i = 0; i < (int)(sizeof g_fx_other / sizeof g_fx_other[0]); ++i) {
        const LONG was = InterlockedCompareExchange(&g_fx_other[i], (LONG)id, 0);
        if (!was || was == (LONG)id) return;
    }
}
#include "ap_fx_report.h"  // which parts of each effect take our colour
#include "ap_kp_log.h"  // the Ki Pulse log
static __thread int t_hg; static volatile LONG g_hg_run[2], g_hg_want;  // this thread starts the hand glow; the two that run (cc_hand_glow.h)
static void ApFxSetupAt(uint8_t* rec, const uint8_t* at) {  // any game thread; at = where the return address to the game is
    const uint32_t from = (uint32_t)(*(const uintptr_t*)at - B);
    int lent = 0, part = -1, plain = 0; void* ours = 0; CcLook look = {100, 100, 100}; uint64_t me = 0; ApFxStart e; ApSrc s; memset(&e, 0, sizeof e); memset(&s, 0, sizeof s);
    if (rec && (g_fx_color || g_fx_log || g_rb_on || g_lk_any || g_ol_any || KpcOn()) && MtModOn()) {
        me = PlayerChar();
        __try {
            e.id = *(const uint32_t*)(rec + 0x60); e.owner = *(const uint64_t*)(rec + 8);
            const int outline = g_ol_any ? CcOlMine(*(const uint32_t*)(rec + 0x64), &look) : 0; if (outline) { part = CCLK_N; ours = (void*)k_olPaint[outline - 1]; }
            const uint32_t handle = *(const uint32_t*)(rec + 0x64); const int hand = !ours && e.id == 11815 && (t_hg || (handle && (handle == (uint32_t)g_hg_run[0] || handle == (uint32_t)g_hg_run[1])));
            if (hand) { ours = KpcC(KPC_HAND) ? (void*)KpcPaintHand : 0; look = CcLookFor(part = KPC_HAND, e.id); }
            void* const by = ApFxPainter(e.id, me); const int kin = ApFxNear(e.id);
            if (!ours && !hand && (by || kin || g_fx_log || (g_ma_on && ApFxMartial(e.id)) || (g_sp_on && ApFxSpirit(e.id, 1)) || g_ta_on || CcLookTouches(e.id))) {
                const int mine = ApFxMine(e.owner, me, &e.master, &e.kind);
                if (mine && g_rb_color && ApFxSlash(e.id)) InterlockedExchange(&g_rb_swing, 1);
                int talisman = CcTaOf(e.id, me, e.owner, e.kind, 1, GetTickCount());  // what it throws: also when its maker is a thing itself (mine = 0)
                const int spirit = !talisman && CcSpOf(e.id, handle, me, e.owner, e.kind, e.master, mine, GetTickCount());
                if (spirit) { ours = KpcC(KPC_SPIRIT) ? (void*)KpcPaintSpirit : mine ? KpcPainter(e.id, me, by, GetTickCount()) : 0; if (g_lk_any || g_ol_any) look = CcLookFor(part = KPC_SPIRIT, e.id); plain = CcSpBody(e.id); }
                else if (mine && !talisman) {
                    const int art = CcMaOf(e.id, handle, me, e.owner != me, GetTickCount()); if (!art) talisman = CcTaOf(e.id, me, e.owner, e.kind, 0, GetTickCount());
                    if (!talisman) ours = art && KpcC(KPC_MARTIAL) ? (void*)KpcPaintMartial : KpcPainter(e.id, me, by, GetTickCount());
                    if (g_lk_any || g_ol_any) look = CcLookFor(part = art ? KPC_MARTIAL : CcLookPart(e.id, me, GetTickCount()), e.id);
                }
                if (talisman) { ours = KpcC(KPC_TALISMAN) ? (void*)KpcPaintTalisman : mine ? KpcPainter(e.id, me, by, GetTickCount()) : 0; if (g_lk_any || g_ol_any) look = CcLookFor(part = KPC_TALISMAN, e.id); plain = talisman == CCTA_GLOW; }
                if (kin && mine && !by && (FxC() || g_fx_log) && ApFxGaugeFull(me)) ApFxOther(e.id);
            }
            if (ours && !(*(const float*)(rec + 0x88) > 0.f) && !(*(const float*)(rec + 0x8C) > 0.f)) { memcpy(e.fade, rec + 0x88, 8); *(float*)(rec + 0x8C) = 1.f; lent = 1; }
        } __except (EXCEPTION_EXECUTE_HANDLER) { ours = 0; part = -1; }
    }
    g_fx_setup(rec);
    if (lent) memcpy(rec + 0x88, e.fade, 8);
    if (part >= 0) { __try { look.life = CcLookPut(rec, look, part, GetTickCount()); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
    if (rec && g_ol_any && !CcOlIs(ours)) { __try { CcOlStart(rec, at, plain ? -1 : part, look); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
    if (!ours && !(rec && g_fx_log)) return;
    __try {
        ApFxWalk(rec, ours, &e, &s);
        if (!CcOlIs(ours) && (ours || (KpcIs(e.id) && me && e.master == me))) ApFxReport(e.id, ApFxShade(ours), &s);
        if (!g_fx_log) return;
        e.t = GetTickCount(); e.handle = *(const uint32_t*)(rec + 0x64); e.from = from;
        memcpy(e.fade, rec + 0x88, 8); memcpy(e.flat, rec + 0x1F0, 16);
        const LONG n = InterlockedIncrement(&g_fx_head) - 1; ApFxStart* s = &g_fx_ring[(uint32_t)n % APFX_RING];
        InterlockedExchange(&s->seq, 0);
        memcpy((uint8_t*)s + sizeof s->seq, (const uint8_t*)&e + sizeof e.seq, sizeof e - sizeof e.seq);
        InterlockedExchange(&s->seq, n + 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static void ApFxSetup(uint8_t* rec) { ApFxSetupAt(rec, (const uint8_t*)_AddressOfReturnAddress()); }
#include "ap_hud_game.h"  // the gauge in the HUD
#include "ap_glow_game.h"  // the shine of the weapon itself
#include "cc_rainbow.h"  // the rainbow of style rank S
#include "cc_hand_glow.h"  // a glow on the hands
#include "cc_body_outline.h"  // the rim of weapon, player and boss
#include "ap_weapon_log.h"  // Log=1: what changes on the weapon itself
#include "cc_after_image.h"  // the after image
#include "../common/arts_gauge.h"
static void ApFxGaugeFind(void) {  // the game's own "is the gauge full" test names the two fields
    static int done; if (done) return;
    done = 1; g_fx_gauge = ApgGauge();
    Log("ARTS PROFICIENCY KI COLOUR: gauge %s (+%X)", g_fx_gauge ? "found" : "not found", g_fx_gauge);
}
static uint64_t ApFxApObj(uint64_t me) {  // the game's own "is AP on" (status 36D8)
    uint64_t o = 0;
    if (me && ApCodeOk()) { __try { o = ((uint64_t (*)(uint64_t, uint32_t))GrFn(0x357818))(me, 0x36D8); } __except (EXCEPTION_EXECUTE_HANDLER) { o = 0; } }
    return o;
}
static void ApFxGlowFind(void) {  // the AP tick's call that ends the weapon glow when the weapon changed
    const uint32_t r = Grva(0x358F79); g_fx_glowStop = 0;
    if (r) {
        static const uint8_t head[10] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0x79, 0x44, 0x00};
        const uint8_t* p = (const uint8_t*)(B + r); int32_t d; memcpy(&d, p + 1, 4);
        __try { if (p[0] == 0xE8 && !memcmp(p + 5 + d, head, sizeof head)) g_fx_glowStop = (void (*)(uint8_t*))(p + 5 + d); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    if (!g_fx_glowStop) Log("ARTS PROFICIENCY KI COLOUR: weapon glow restart not found on this game version: a glow that already runs keeps its look until the next one");
}
// The colour was turned on or off while the weapon glows: end the glow with the game's own function (it does nothing when no glow runs). The
// AP tick sees "gauge full, no glow" in its next frame and starts it anew, now with (or without) our painter. AP object = gauge - 0x10, +28 its character.
static void ApFxGlowAgain(void) {  // game thread
    const uint64_t me = PlayerChar();
    if (!me || !g_fx_glowStop || !g_fx_gauge) return;
    __try {
        const uint64_t st = *(const uint64_t*)(uintptr_t)(me + 0x3A0); if (!st) return;
        uint8_t* ap = (uint8_t*)(uintptr_t)(st + (uint64_t)g_fx_gauge - 0x10);
        if (*(const uint64_t*)(ap + 0x28) == me) g_fx_glowStop(ap);
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_fx_glowStop = 0; Log("ARTS PROFICIENCY KI COLOUR: weapon glow restart failed (%08lX), not tried again", GetExceptionCode()); }
}
static void ApFxHook(void) {  // game thread, once
    static const uint8_t setup[21] = {0x48, 0x89, 0x4C, 0x24, 0x08, 0x53, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x28};
    static const uint8_t fade[3] = {0x48, 0x85, 0xC9};
    const uint32_t rSetup = Grva(0x4CB2D4), rFade = Grva(0xD14A0), rTypes = Grva(0x3BE3CD8);
    int chained = 0, rc = 0;
    g_fx_state = 2;
    if (!rSetup || !rFade || !rTypes || memcmp((const void*)(B + rFade), fade, sizeof fade)) {
        Log("ARTS PROFICIENCY KI COLOUR: not found on this game version (effect setup %X, particle fade %X, particle types %X): colour and effect log stay off",
            rSetup, rFade, rTypes);
        return;
    }
    g_fx_fade = (void (*)(uint8_t*, uint8_t*))(B + rFade); g_fx_types = (const uint8_t*)(B + rTypes);
    if (!HookChainIf((void**)&g_fx_setup, 0x4CB2D4, setup, sizeof setup, 5, (void*)ApFxSetup, &chained, &rc)) {
        Log("ARTS PROFICIENCY KI COLOUR: the effect setup at %X has other code or could not be hooked (%d): colour and effect log stay off", rSetup, rc);
        return;
    }
    g_fx_state = 1; ApFxGaugeFind(); ApFxGlowFind();
    Log("ARTS PROFICIENCY KI COLOUR: ready (effect setup %X%s, particle fade %X, particle types %X)", rSetup, chained ? ", behind another mod's hook" : "", rFade, rTypes);
}
// --- effect log ---
static void ApFxSummary(const char* why) {
    int shown = 0;
    Log("AP EFFECT LOG: %s. Effects started while AP was on (on = starts with AP on, own = of those the player's, off = starts with AP off):", why);
    for (int pass = 0; pass < 2; ++pass)  // ids never seen with AP off first
        for (int i = 0; i < g_fx_stats.n && shown < 80; ++i) {
            const ApFxStat* s = &g_fx_stats.s[i];
            if (!s->on || (s->off != 0) != pass) continue;
            Log("AP EFFECT LOG:   id %u: on %u, own %u, off %u%s", s->id, s->on, s->mine, s->off, pass ? "" : "  <- only with AP on"); ++shown;
        }
    Log("AP EFFECT LOG: %d ids seen in all%s", g_fx_stats.n, g_fx_stats.lost ? " (the table is full)" : "");
}
static void ApFxLogTick(DWORD now) {
    static int ap = -1; static DWORD tAp, tGauge; static float last = -1.f;
    const uint64_t me = PlayerChar(), obj = ApFxApObj(me); uint64_t st = 0; float g[2] = {0.f, 0.f};
    if (me && g_fx_gauge && Rd64((uintptr_t)me + 0x3A0, &st) && st) { __try { memcpy(g, (const void*)(uintptr_t)(st + (uint64_t)g_fx_gauge), 8); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
    const int on = obj != 0, was = ap;
    // The starts first, with the state before this frame's change: a start in the change frame says so by its time.
    for (int i = 0; i < 128 && g_fx_read != g_fx_head; ++i) {
        if (g_fx_head - g_fx_read > APFX_RING) { Log("AP EFFECT LOG: %ld starts not logged (too many at once)", g_fx_head - g_fx_read - APFX_RING); g_fx_read = g_fx_head - APFX_RING; }
        const ApFxStart* s = &g_fx_ring[(uint32_t)g_fx_read % APFX_RING];
        if (s->seq != g_fx_read + 1) break;  // still being written
        const ApFxStart e = *s; ++g_fx_read;
        const int mine = me && e.master == me, isAp = on || was > 0;
        if (!ApFxCount(&g_fx_stats, e.id, isAp, mine)) continue;
        Log("AP EFFECT LOG: t %lu id %u handle %u AP %s owner %s (%llX, kind %d of %llX) from %X fade %.1f/%.1f colour %.0f/%.0f/%.0f/%.0f groups %u of %u types %X, %u without a colour step, %u model parts (type %u class %X)", e.t, e.id, e.handle,
            on != was && was >= 0 ? "changing" : on ? "on" : "off", !mine ? e.owner ? "other" : "none" : e.owner == me ? "player" : "player's object", (unsigned long long)e.owner,
            e.kind, (unsigned long long)e.master, e.from, e.fade[0], e.fade[1], e.flat[0], e.flat[1], e.flat[2], e.flat[3], e.hooked, e.groups, e.types, e.still, e.solid, e.solidType, e.solidClass);
    }
    if (on != was) {
        Log("AP EFFECT LOG: t %lu AP %s after %lu ms, gauge %.1f of %.1f", now, on ? "ON" : "OFF", was < 0 ? 0ul : now - tAp, g[0], g[1]);
        char b[256]; int at = 0; b[0] = 0;
        for (int i = 0; i < APFX_TYPES; ++i) { const LONG n = InterlockedExchange(&g_fx_calls[i], 0); if (n && at < 220) at += snprintf(b + at, sizeof b - (size_t)at, " type %d: %ld", i, n); }
        Log("AP EFFECT LOG: particles painted since the last change:%s", at ? b : " none");
        if (was == 1) ApFxSummary("AP ended");
        ap = on; tAp = now;
    }
    if (now - tGauge >= 2000) { tGauge = now; if (g[0] != last) { last = g[0]; Log("AP EFFECT LOG: t %lu gauge %.1f of %.1f, AP %s", now, g[0], g[1], on ? "on" : "off"); } }
}
// --- settings ---
static void ApFxLoad(void) {
    static int first = 1; char b[256];
    const char* f = g_cc_ini;
    const int log = GetPrivateProfileIntA("KiColor", "Log", 0, f) != 0;
    const uint32_t shade = CcRead(f, "KiColor"); const int on = shade != 0;
    GetPrivateProfileStringA("KiColor", "FxIds", "", b, sizeof b, f);
    uint32_t ids[APFX_MAX_IDS]; int n = 0;
    for (int i = 0; i < (int)(sizeof k_apfx_known / sizeof k_apfx_known[0]); ++i) if (k_apfx_known[i] && n < APFX_MAX_IDS) ids[n++] = k_apfx_known[i];
    n += ApFxIds(b, ids + n, APFX_MAX_IDS - n);
    if (n != (int)g_fx_nids || memcmp(ids, g_fx_ids, sizeof ids[0] * (size_t)n)) { InterlockedExchange(&g_fx_nids, 0); memcpy(g_fx_ids, ids, sizeof ids[0] * (size_t)n); InterlockedExchange(&g_fx_nids, n); }
    const int rainbow = g_rb_rank && GetPrivateProfileIntA("StyleGlow", "Rainbow", 0, f) != 0;
    if (rainbow || KpcRead(f, KPC_SLASH) || KpcRead(f, KPC_SLASH_NINJA) || CcLookRead(f, KPC_SLASH) || CcLookRead(f, KPC_SLASH_NINJA) || CcOlWant(f) || CcAiWant(f)) CcModeFind();
    CcAiLoad(f, first, rainbow); CcBoLoad(f);
    const int art = KpcRead(f, KPC_MARTIAL) || CcLookRead(f, KPC_MARTIAL) || CcOlSize(f, CCOL_MARTIAL), spirit = KpcRead(f, KPC_SPIRIT) || CcLookRead(f, KPC_SPIRIT) || CcOlSize(f, CCOL_SPIRIT), talisman = KpcRead(f, KPC_TALISMAN) || CcLookRead(f, KPC_TALISMAN) || CcOlSize(f, CCOL_TALISMAN);
    if (art || spirit) CcMaFind();
    if (talisman) CcTaFind();
    InterlockedExchange(&g_ma_on, art); InterlockedExchange(&g_sp_on, spirit); InterlockedExchange(&g_ta_on, talisman);
    if ((on || log || rainbow || KpcWant(f) || CcLookWant(f) || CcOlWant(f) || CcHgRead(f)) && !g_fx_state) ApFxHook();
    if (rainbow != (g_rb_on != 0)) Log("RAINBOW: %s", rainbow ? "on (from style rank S)" : "off");
    InterlockedExchange(&g_rb_on, rainbow);
    KpcLoad(f, first); CcLookLoad(f, first, g_fx_state == 1); const int glow = CcOlLoad(f, first); CcHgLoad(f, first);
    const uint32_t c = on && n && g_fx_state == 1 ? shade : 0;
    static int wasOn = -1, wasLog; static uint32_t wasShade;
    if (on != wasOn)  // not at every step of a slider
        Log("ARTS PROFICIENCY KI COLOUR: %s", !on ? "off (the game's own colour)" : !n ? "on, but the effects of Arts Proficiency are not known yet: the game's own colour stays" : c ? "on" : "on, but not possible on this game version");
    if (log != wasLog) { if (!log && wasLog) ApFxSummary("log turned off"); else if (log) Log("AP EFFECT LOG: %s", g_fx_state == 1 ? "on" : "not possible on this game version"); }
    if (!first && shade && !ColorIsTurn(shade) && shade != wasShade) ApFxPreviewShow(shade);
    first = 0; wasOn = on; wasLog = log; wasShade = shade;
    const LONG had = InterlockedExchange(&g_fx_color, (LONG)c); InterlockedExchange(&g_fx_log, log && g_fx_state == 1);
    if (!had != !c || glow) ApFxGlowAgain();
}
static void ApFxTick(DWORD now) {  // game thread, every frame while the mod is on
    static DWORD t; static FILETIME seen; static int read;
    if (g_cc_ini[0] && (!read || now - t >= 250)) {  // the menu writes the ini: read it when the file changed
        WIN32_FILE_ATTRIBUTE_DATA a; FILETIME w = {0, 0};
        t = now; if (GetFileAttributesExA(g_cc_ini, GetFileExInfoStandard, &a)) w = a.ftLastWriteTime;
        if (!read || memcmp(&w, &seen, sizeof w)) { read = 1; seen = w; ApFxLoad(); }
    }
    const uint64_t me = g_fx_color || g_fx_log || g_bo_want || g_bo_was || g_ma_on || g_sp_on || g_ta_on || g_rb_on || g_rb_lit || g_rb_aura || g_rb_flashes || g_ol_ties || g_hg_want || g_hg_run[0] || g_hg_run[1] ? PlayerChar() : 0; int full = 0, filled = 0;
    InterlockedExchange64(&g_fx_ap, ApFxApObj(me) ? (LONG64)me : 0);
    if (me) { __try { full = ApFxGaugeFull(me); filled = ApFxGaugeAny(me); } __except (EXCEPTION_EXECUTE_HANDLER) { full = filled = 0; } }
    const uint32_t had = FxC(); RbTick(me, g_rb_on != 0, now);  // first: all that follows uses its colour
    if (!had != !FxC()) ApFxGlowAgain();  // the rainbow came or went and no row is set: the game's own aura starts anew with or without our painter
    ApHudTick(me, full, filled, now);
    ApGlowTick(me, FxC()); CcBoTick(me, 1); CcMaTick(me, now); CcSpTick(me, now); CcTaTick(me); CcHgTick(me, 1, now);
    if (g_fx_log) { ApFxLogTick(now); KplTick(now); ApWlTick(me, full, g_fx_ap != 0, now); }
    for (; g_fx_otherSaid < (int)(sizeof g_fx_other / sizeof g_fx_other[0]) && g_fx_other[g_fx_otherSaid]; ++g_fx_otherSaid)
        Log("ARTS PROFICIENCY KI COLOUR: effect %ld started with a full gauge before AP and is not in our list, it keeps the game's colour (FxIds= adds it)", g_fx_other[g_fx_otherSaid]);
    KpcTick(); ApFxReportTick(); CcAiTick(); CcLookTick(now); CcOlTick(); CcOlKeep(me, 0);
    if (g_fx_painted == 1) { g_fx_painted = 2; Log("ARTS PROFICIENCY KI COLOUR: first Arts Proficiency effect with our colour"); }
}
static void ApFxOff(void) {  // game thread, once when the Mods page turns the mod off: no forced glow, no flash and no colour of ours on the weapon stays
    const uint32_t had = FxC(); RbTick(PlayerChar(), 0, 0); ApGlowTick(0, 0); CcBoTick(PlayerChar(), 0); CcHgTick(PlayerChar(), 0, GetTickCount()); CcOlKeep(PlayerChar(), 1); if (had) ApFxGlowAgain();
}
static void ApFxRest(void) {  // game thread, every frame while the mod is off: the weapon still glows for the real AP, wait for its end
    if (!g_rb_lit) return;
    const uint64_t me = PlayerChar(); InterlockedExchange64(&g_fx_ap, ApFxApObj(me) ? (LONG64)me : 0);
    RbTick(me, 0, GetTickCount());
}
#endif
