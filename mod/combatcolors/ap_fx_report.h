// ap_fx_report.h - says for each effect of ours, in one line, whether the colour of every drawn part comes from us (common/effect_source.h finds the
// places). Said at the first start of an effect, and again only when the answer changes. Included in ap_fx_game.h.
#ifndef N3_AP_FX_REPORT_H
#define N3_AP_FX_REPORT_H
enum { APRP_IDS = 48 };
typedef struct { volatile LONG id, fresh; volatile LONG lock; int on; ApSrc s; } ApFxPart;
static ApFxPart g_rp[APRP_IDS];
static void ApFxReport(uint32_t id, uint32_t c, const ApSrc* s) {  // any game thread
    for (int i = 0; i < APRP_IDS; ++i) {
        const LONG was = InterlockedCompareExchange(&g_rp[i].id, (LONG)id, 0);
        if (was && was != (LONG)id) continue;
        ApFxPart* p = &g_rp[i];
        if (InterlockedExchange(&p->lock, 1)) return;
        const int on = c != 0, same = was && p->on == on && p->s.groups == s->groups && p->s.missed == s->missed && p->s.missTypes == s->missTypes;
        if (!same) { p->on = on; p->s = *s; InterlockedExchange(&p->fresh, 1); }
        InterlockedExchange(&p->lock, 0); return;
    }
}
static void ApFxReportTick(void) {  // game thread
    for (int i = 0; i < APRP_IDS && g_rp[i].id; ++i) {
        ApFxPart* p = &g_rp[i]; char miss[96] = ""; int n = 0;
        if (!p->fresh || InterlockedExchange(&p->lock, 1)) continue;
        const ApSrc s = p->s; const int on = p->on; InterlockedExchange(&p->fresh, 0); InterlockedExchange(&p->lock, 0);
        for (int t = 0; t < 32; ++t) if (s.missTypes >> t & 1 && n < 80) n += snprintf(miss + n, sizeof miss - (size_t)n, " %d", t);
        Log("ARTS PROFICIENCY EFFECT %ld: %s, %u of %u parts %s (%u by the CPU, %u by the graphics card, %u lights; the game's own colour there %06X)%s%s", p->id, on ? "our colour" : "the game's colour",
            s.groups - s.missed, s.groups, on ? "take their colour from us" : "could take ours", s.each, s.card, s.light, s.was, s.missed ? ". Not ours, particle type" : "", miss);
    }
}
#endif
