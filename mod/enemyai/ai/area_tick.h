// area_tick.h - area_punish.h in the game. After AlTick, before SlotTick: it uses the leap, the carry and the stabs of spin_punish.h, and stands aside while that or axe_loop.h has an answer running.
#pragma once
#include "area_punish.h"
static int g_gc_on = 1, g_gc_win = 7000; static uint8_t g_gc_skip[GC_MOVES + 1];
static struct { uint32_t use; int on, area, recent, any, need, hitActs, stabs, done, leaps, shots, kind, st[SP_N], hits, far_, noStab[SP_N], tries[SP_N]; uint8_t pick[SP_N]; uint32_t act; float first, was; const GcAct* r; ULONGLONG t0, endT, stabT, shotT, shot[SP_N]; } g_gc; static volatile LONG g_gc_n[6];   // uses, repeated ones, stabs, leaps, answers, you were thrown out of it
static void GcLoadIni(const char* ini) {
    char off[512]; g_gc_on = GetPrivateProfileIntA("AreaPunish", "Enable", 1, ini) != 0; g_gc_win = EcClamp((int)GetPrivateProfileIntA("AreaPunish", "WindowMs", 7000, ini), 1000, 60000);
    GetPrivateProfileStringA("AreaPunish", "Free", "", off, sizeof off, ini); int n = 0; for (int i = 0; i < GC_MOVES; ++i) n += g_gc_skip[i + 1] = (uint8_t)GcOff(off, kGcMove[i].name); memset(&g_gc, 0, sizeof g_gc);
    Log("AREAPUNISH ini: Enable %d, %d martial arts that clear groups (%d of them free): seen once, answered at every other one within %d ms by who has seen it (fewer than %d enemies: like any other art)", g_gc_on, GC_MOVES, n, g_gc_win, GC_CROWD); }
static void GcSay(ULONGLONG now) { static int nl; if (nl++ < 400) Log("AREAPUNISH %s is over after %d ms: %s | %s | %d hits while you wound up, %d leaps, %d shots, %d answers after it | it hit %d enemies, the furthest %d cm away; so far %ld uses, %ld repeated, %ld times thrown out of it",
    kGcMove[g_gc.area - 1].name, (int)(now - g_gc.t0), g_gc.any ? "answered by who knew it" : g_gc.need > 1 ? "too few enemies for the strict rule" : "new to them", g_gc.kind ? "you were hit" : "nobody hit you", g_gc.stabs, g_gc.leaps, g_gc.shots, g_gc.done, g_gc.hits, g_gc.far_, g_gc_n[0], g_gc_n[1], g_gc_n[5]); }
// log only: an art that is on no list and hits three and more at once
static void GcWatch(uint64_t me, const GcAct* r, ULONGLONG now) {
    static struct { uint16_t skill; uint64_t c[SP_N]; int n; } w; static uint16_t said[32]; static int ns; static ULONGLONG last; if (r && r->skill == w.skill && now - last < 60) return; last = now;
    if (!r || r->area || r->skill != w.skill) { if (w.skill && w.n >= 3 && ns < 32) { int k = 0; while (k < ns && said[k] != w.skill) ++k; if (k == ns) { said[ns++] = w.skill; Log("AREAPUNISH martial art %04X has hit %d enemies at once and is on no list", w.skill, w.n); } } memset(&w, 0, sizeof w); if (!r || r->area) return; w.skill = r->skill; }
    uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, me, 700); for (int i = 0; i < n; ++i) { if (RxStateOf(l[i], (DWORD)now) != RX_ST_REACT) continue; int k = 0; while (k < w.n && w.c[k] != l[i]) ++k; if (k == w.n && w.n < SP_N) w.c[w.n++] = l[i]; } }
static __attribute__((noinline)) void GcTick(void) {
    if (!g_gc_on || !g_sp_on || !g_am_state) { g_gc.on = 0; g_gc.endT = 0; return; }
    const uint64_t me = PlayerChar(), pc = me ? RxCtrl(me) : 0, row = pc ? RxRow(pc) : 0; const ULONGLONG now = GetTickCount64(); const DWORD now32 = (DWORD)now; uint16_t mo = 0; uint32_t sk = 0; if (!me) { g_gc.on = 0; g_gc.endT = 0; return; }
    const uint32_t act = row ? ActIdOf(pc) : 0; const GcAct* r = row && RxRd16(row + 0x20, &mo) && RxRd32(row + 0xDC, &sk) && (sk & 0xFFFF) ? GcFind(sk, act) : 0; const int react = row && !r && (mo >= 30000 || RxIsReact(mo)); GcWatch(me, r, now);
    const int in = r && r->area && r->area != GC_OWN && !g_gc_skip[r->area]; if (g_sp.on || g_sp.endT || g_al.on || g_al.endT) { g_gc.on = 0; g_gc.endT = 0; return; }
    int pct = 100; float fr = 0; if (in) { RxRdF(pc + 0x78, &fr); uint16_t p = 0, b = 1, n = 0; if (RxRd16(row + 0xA0, &p) && RxRd16(row + 0xA2, &b) && RxRd16(row + 0xA4, &n)) pct = AlPct(p, (int16_t)b, (int16_t)n); }
    const int back = in && g_gc.on && act == g_gc.act && fr + 5.0f < g_gc.was;
    if (!in || g_gc.use != g_se.use || !g_gc.on) {
        if (g_gc.on) { g_gc.on = 0; g_gc.endT = now; g_gc.kind = react; if (react) InterlockedIncrement(&g_gc_n[5]); if (in) { GcSay(now); g_gc.endT = 0; } }
        if (!in) { if (!g_gc.endT) return; if (react || now - g_gc.endT > AL_AFTER) { GcSay(now); g_gc.endT = 0; return; } if (!g_gc.any || !g_gc.r) return; }
        else { if (g_gc.endT) GcSay(now); SpInstall(); memset(g_sp.e, 0, sizeof g_sp.e); if (!g_sp.rng) g_sp.rng = (uint32_t)now ^ 0x5E5E1234u; memset(&g_gc, 0, sizeof g_gc); g_gc.on = 1; g_gc.use = g_se.use; g_gc.area = r->area; g_gc.t0 = now; g_gc.need = g_se.crowd >= GC_CROWD ? 1 : g_rpn_rc.repeatMin; InterlockedIncrement(&g_gc_n[0]); } }
    if (in) { g_gc.was = fr; if (act != g_gc.act || !g_gc.r || back) { g_gc.act = act; g_gc.first = fr; memset(g_gc.noStab, 0, sizeof g_gc.noStab); g_gc.hitActs += r->first != GC_NOHIT; } g_gc.r = r; fr = GcFrame(r, g_gc.first, fr); }
    const GcMove* const M = &kGcMove[g_gc.area - 1]; const int over = !in || GcOver(r, fr); uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, me, 1300); if (!n) return; float pp[4]; if (!PlayerPos(pp)) return;
    const uint32_t key = 0x20000u | (uint32_t)g_gc.area; const int chain = g_gc.need == 1 && g_gc.hitActs >= GC_CHAIN;   // a chain without an end: who has seen its first two swings knows it
    if (in && g_gc.any && GcArmour(r, fr + 16.0f)) { int boss = 0; for (int i = 0; i < n; ++i) boss |= RxHasBossBar(l[i]); if (!boss) g_if_safe = 1; }   // nobody else runs into the armour
    int ways = 0; for (int used = 0; used < n; ++used) {   // the nearest first
        int b = -1, bd = 1 << 30; for (int i = 0; i < n; ++i) if (l[i]) { const int d = RxDist(l[i], me); if (d < 0) { l[i] = 0; continue; } if (d < bd) { bd = d; b = i; } } if (b < 0) return; const uint64_t c = l[b]; l[b] = 0; if (!RxAliveEnemy(c, me)) continue;
        int s = -1; for (int i = 0; i < SP_N && s < 0; ++i) if (g_sp.e[i].c == c || !g_sp.e[i].c) s = i; if (s < 0) continue; SpEn* e = &g_sp.e[s]; e->c = c; int f = -1;
        const int hit = RxStateOf(c, now32) == RX_ST_REACT; if (in && hit && !g_gc.st[s]) { ++g_gc.hits; if (bd > g_gc.far_ && bd < 1000) g_gc.far_ = bd; } g_gc.st[s] = hit; { const SeMan* const m = SeMine(c, now, 0); g_gc.recent = SeCount(m, key, g_gc.use, now, g_gc_win) >= g_gc.need || (chain && SeSaw(m, g_gc.use)); if (g_gc.recent && !g_gc.any) { g_gc.any = 1; InterlockedIncrement(&g_gc_n[1]); } } if (!g_gc.recent || hit || (in && now - g_gc.t0 < GC_REACT)) continue;   // new to him; the stunned ones do nothing
        // 1. out of the wind-up
        if (!over && e->stab != 3 && !g_gc.noStab[s] && g_gc.stabs < GC_STABS && now - g_gc.stabT >= 90 && bd <= 900 && SpAble(c, e, now, &f)) {
            if (!e->mv) { const int room = GcRoom(r, fr, pct); e->mv = room > 8 ? SpStabOf(c, f, room, 0, &e->fh, &e->brk) : 0; if (e->mv) e->at = SpAtOf(c, e->brk); else g_gc.noStab[s] = 1; }
            const int go = e->mv ? GcStab(r, fr, e->fh, pct) : -1; if (go < 0) g_gc.noStab[s] = 1; else if (go && SpGets(c, pp, bd, e->fh, e->at) && SpGo(c, e->mv, pp, now32)) { e->stab = 3; ++g_gc.stabs; g_gc.stabT = now; InterlockedIncrement(&g_gc_n[2]); SpIn(c, e, pp, bd, e->fh * 1000 / 60 - 20, 1, now);
                static int nl; if (nl++ < 300) Log("AREAPUNISH enemy %p at %d cm: 0x%X into %s (its first hit at frame %d, you are at %.0f, his after %d)", (void*)c, bd, e->mv, M->name, r->first, fr, e->fh); continue; } }
        // 2. out of its way
        if (in && !over && e->stab != 3 && bd < M->reach + 60 && ways < 3 && now - e->lpT > 380 && now - e->noT > 150 && g_gc.tries[s] < 8 && GcLeave(r, fr, pct) && SpLeapable(c, now, 0, &f)) { ++ways;
            float q[4] = {pp[0], pp[1], pp[2], 0}; int qd = bd, ms = GcEta(fr, r->first, pct) - 20; if (M->line) { float x, z; if (RxRdF(c + 0x110, &x) && RxRdF(c + 0x118, &z)) { const float dx = x - pp[0], dz = z - pp[2], k = hypotf(dx, dz), v = (s & 1) ? 1.0f : -1.0f; if (k > 1) { q[0] = x - v * dz / k * 250.0f; q[2] = z + v * dx / k * 250.0f; qd = 250; } } }   /* as if you stood beside him: away from there is out of the line */
            e->left = 0; if (SpLeap(c, e, f, q, qd, ms < 120 ? 300 : ms, now, "out of its way")) { ++g_gc.tries[s]; ++g_gc.leaps; InterlockedIncrement(&g_gc_n[3]); continue; } }
        // 3. a shot
        if (in && !over && e->stab != 3 && bd >= 400 && now >= g_gc.shotT && now >= g_gc.shot[s] && SpAble(c, e, now, &f)) { const uint32_t id = SpShotOf(c, f); g_gc.shot[s] = now + (id ? AL_SHOT_EACH : 5000); if (id && SpGo(c, id, pp, now32)) { g_gc.shotT = now + AL_SHOT_GAP; e->left = 0; ++g_gc.shots; continue; } }
        // 4. it is over
        if (!over || e->after || g_gc.done >= SpMost(n) || !SpAble(c, e, now, &f)) continue;
        if (!g_gc.pick[s]) { g_gc.pick[s] = 1; e->mv = SpStabOf(c, f, 45, 0, &e->fh, &e->brk); if (e->mv) e->at = SpAtOf(c, e->brk); } if (!e->mv) { e->after = 2; continue; }
        if (in && !GcAnswer(r, fr, e->fh, g_gc.done, pct)) continue; if (e->brk > 0 && e->at < SP_AT_CM && !SpGets(c, pp, bd, e->fh, e->at)) e->at = SP_AT_CM; if (!SpGets(c, pp, bd, e->fh, e->at) || !SpGo(c, e->mv, pp, now32)) { e->after = 2; continue; }
        e->after = 3; ++g_gc.done; InterlockedIncrement(&g_gc_n[4]); SpIn(c, e, pp, bd, e->fh * 1000 / 60 - 20, 1, now); static int nl; if (nl++ < 300) Log("AREAPUNISH enemy %p at %d cm: 0x%X after %s (first hit frame %d, you are at frame %.0f)", (void*)c, bd, e->mv, M->name, e->fh, in ? fr : -1.0f);
    } }
