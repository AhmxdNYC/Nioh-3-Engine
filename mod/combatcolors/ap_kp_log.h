// ap_kp_log.h - Ki Pulse log: at every Ki Pulse of the player the time, normal or perfect, and every effect that started from 300 ms before to
// 1000 ms after it. Read only, only with [KiColor] Log=1. Included in ap_fx_game.h in front of ApFxSetup (uses its ring of starts).
// The pulse is seen two ways, each says so itself: "timer" = the Frame Meter's rule (common/player_read_calc.h FmKiPulseGrade: the Ki window
// timer [player+0x3A0]+0x10C ends early and Ki goes up, perfect = in its last 4 units) and "effect" = the game started its own pulse effect.
// The game picks that effect itself (v2.02 84422C, called by the pulse code 844674): 10500, and + 10 when its own perfect test (8440FC, the same
// timer <= 4) said yes. So 10500 = a normal pulse and 10510 = a perfect one.
// What each effect is made of and which parts take our colour: one line per effect, ap_fx_report.h.
#ifndef N3_AP_KP_LOG_H
#define N3_AP_KP_LOG_H
#include "../common/player_read_calc.h"
enum { KPL_NORMAL = 10500, KPL_PERFECT = 10510, KPL_BEFORE = 300, KPL_AFTER = 1000, KPL_LINES = 250 };
static struct { int have; float t74, ki, t7c; uint64_t who; } g_kpl_was;
static struct { int on, n, lines; LONG next; DWORD t, until; } g_kpl;
static LONG g_kpl_seen;  // starts already looked at for 10500 / 10510

// A pulse: opens the window (its effects from KPL_BEFORE ago on), or stretches the open one when it is the same pulse seen the other way.
static void KplPulse(DWORD t, int perfect, const char* by) {
    if (g_kpl.on && t - g_kpl.t < 150) { Log("KI PULSE LOG: t %lu pulse %d also seen by %s: %s", t, g_kpl.n, by, perfect ? "PERFECT" : "normal"); return; }
    const LONG head = g_fx_head;
    g_kpl.on = 1; ++g_kpl.n; g_kpl.lines = 0; g_kpl.t = t; g_kpl.until = t + KPL_AFTER;
    g_kpl.next = head > APFX_RING ? head - APFX_RING : 0;
    Log("KI PULSE LOG: t %lu pulse %d %s, seen by %s", t, g_kpl.n, perfect ? "PERFECT" : "normal", by);
}
static void KplTick(DWORD now) {  // game thread, every frame with Log=1
    const uint64_t me = PlayerChar(); uint64_t st = 0; float t74 = -9.f, ki = 0.f, t7c = 0.f; int ok = 0;
    if (me && Rd64((uintptr_t)me + 0x3A0, &st) && st) {
        __try { t74 = *(const float*)(uintptr_t)(st + 0x10C); ki = *(const float*)(uintptr_t)(st + 0xAC); t7c = *(const float*)(uintptr_t)(st + 0x114); ok = 1; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    if (ok && g_kpl_was.have && g_kpl_was.who == me) {
        const int g = FmKiPulseGrade(g_kpl_was.t74, t74, g_kpl_was.ki, ki, 1.f, g_kpl_was.t7c);
        if (g) { KplPulse(now, g == 2, "timer"); Log("KI PULSE LOG:   window timer %.2f -> %.2f, Ki %.1f -> %.1f", g_kpl_was.t74, t74, g_kpl_was.ki, ki); }
    }
    g_kpl_was.have = ok; g_kpl_was.who = me; g_kpl_was.t74 = t74; g_kpl_was.ki = ki; g_kpl_was.t7c = t7c;
    if (g_fx_head - g_kpl_seen > APFX_RING) g_kpl_seen = g_fx_head - APFX_RING;
    for (; g_kpl_seen != g_fx_head; ++g_kpl_seen) {
        const ApFxStart* s = &g_fx_ring[(uint32_t)g_kpl_seen % APFX_RING];
        if (s->seq != g_kpl_seen + 1) break;
        if ((s->id == KPL_NORMAL || s->id == KPL_PERFECT) && me && s->master == me) KplPulse(s->t, s->id == KPL_PERFECT, "effect");
    }
    if (!g_kpl.on) return;
    if (g_fx_head - g_kpl.next > APFX_RING) g_kpl.next = g_fx_head - APFX_RING;
    for (; g_kpl.next != g_fx_head; ++g_kpl.next) {
        const ApFxStart* s = &g_fx_ring[(uint32_t)g_kpl.next % APFX_RING];
        if (s->seq != g_kpl.next + 1) break;
        const ApFxStart e = *s; const int32_t dt = (int32_t)(e.t - g_kpl.t);
        if (dt < -KPL_BEFORE || dt > KPL_AFTER || ++g_kpl.lines > KPL_LINES) continue;
        Log("KI PULSE LOG:   %+ld ms id %u handle %u owner %s (kind %d) from %X fade %.0f/%.0f colour %.0f/%.0f/%.0f/%.0f groups %u of %u types %X", (long)dt, e.id, e.handle,
            !me || e.master != me ? e.owner ? "other" : "none" : e.owner == me ? "player" : "player's object", e.kind, e.from, e.fade[0], e.fade[1], e.flat[0], e.flat[1], e.flat[2], e.flat[3],
            e.hooked, e.groups, e.types);
    }
    if ((int32_t)(now - g_kpl.until) > 0) { Log("KI PULSE LOG: pulse %d done, %d effects%s", g_kpl.n, g_kpl.lines, g_kpl.lines > KPL_LINES ? " (not all shown)" : ""); g_kpl.on = 0; }
}
#endif
