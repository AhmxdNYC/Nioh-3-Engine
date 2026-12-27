// late_tick.h - the game side of late_wave.h. Part of elite.h (its queue, its groups); the entrance lookup is also what entrance_test.h uses.
#pragma once
static LwEnt g_lw[LW_N]; static volatile LONG g_lw_ncame, g_lw_nplay;
static uint32_t (*g_lw_map)(uint64_t ctrl, uint32_t start);
static struct { uint32_t h; ULONGLONG t, end; int played, mo, seen; } g_lw_in[8]; static struct { uint32_t h; ULONGLONG t, last; } g_lw_wk[8];   // g_lw_wk: he was in the fight when the ground took him: told about you until he knows, he is not in his own target list yet in his first frames
//   // who is coming in right now
static uint32_t LwLook(uint64_t ctrl) { __try { return g_lw_map && ctrl ? g_lw_map(ctrl, LW_START) & 0xFFFF : 0xFFFF; } __except (EXCEPTION_EXECUTE_HANDLER) { g_lw_map = 0; Log("LATE start-action lookup faulted: no more entrances"); return 0xFFFF; } }
// has he an entrance of his own? Asked of everybody of ours while he is there (clip_tick.h), so it is known when he has to come again. 1 = yes, 0 = no, -1 = never seen
static struct { uint32_t chr; int can; } g_lw_can[96]; static int g_lw_ncan;
static int LwKnown(uint32_t chr) { for (int i = 0; i < g_lw_ncan; ++i) if (g_lw_can[i].chr == chr) return g_lw_can[i].can; return g_lw_map ? -1 : 0; }
static int LwSafe(uint64_t c, uint64_t ct, uint32_t* a) { *a = LwLook(ct); const int am = *a != 0xFFFF ? RpnOwnMotion(c, *a) : -1; return am >= 0 && !RxEngineMotion(am); }
static void LwNote(uint64_t c, uint32_t chr) { if (!g_lw_map || g_lw_ncan >= 96 || LwKnown(chr) >= 0) return; const uint64_t ct = RxCtrl(c); uint32_t a; if (!ct || !RxRow(ct)) return; g_lw_can[g_lw_ncan].can = LwSafe(c, ct, &a); g_lw_can[g_lw_ncan++].chr = chr; }
static void LwInstall(void) { AiPat P[1]; P[0].p = "48 83 EC 28 48 81 C1 78 01 00 00 E8 ?? ?? ?? ?? 48 85 C0 74 06 0F B7 40 02 EB 05 B8 FF FF 00 00"; AiFind(P, 1);
    if (P[0].hits == 1) g_lw_map = (void*)P[0].at; ElLog("LATE arrivals: %d%% of the add events in the field, %d ms after half of the fight is dead; the game's wave entrance %s", g_lw_pct, g_lw_delay, g_lw_map ? "found" : "NOT found (they fade in)"); }
static int LwEntering(uint64_t c) { if (!c) return 0; for (int i = 0; i < 8; ++i) if (g_lw_in[i].h && ActorByHandle(g_lw_in[i].h) == c) return 1; return 0; }
static void LwReset(void) { memset(g_lw, 0, sizeof g_lw); memset(g_lw_in, 0, sizeof g_lw_in); memset(g_lw_wk, 0, sizeof g_lw_wk); }
static void LwAdd(int owner, const uint32_t* chr, const int* ps, int n, float x, float y, float z, ULONGLONG now) {
    int k = -1; for (int i = 0; i < LW_N; ++i) { if (g_lw[i].st && g_lw[i].owner == owner) { k = i; break; } if (k < 0 && !g_lw[i].st) k = i; } if (k < 0 || n < 1) return; if (n > LW_ADDS) n = LW_ADDS;
    LwEnt* w = &g_lw[k]; memset(w, 0, sizeof *w); w->st = LW_WATCH; w->owner = owner; w->x = x; w->y = y; w->z = z; w->n = (uint8_t)n; w->place = g_ps_place; for (int i = 0; i < n; ++i) { w->chr[i] = chr[i]; w->ps[i] = ps ? ps[i] : 0; }
    w->t = now; char s[120] = ""; int o = 0; for (int i = 0; i < n && o < 100; ++i) { const int t = PlFind(chr[i]); o += snprintf(s + o, sizeof s - (size_t)o, "%s%s", i ? ", " : "", t >= 0 ? kPlName[kPlType[t].name] : "?"); }
    ElLog("LATE %s %d: %s will come when half of the fight is dead", owner < EL_NCAMP ? "camp" : "pocket", owner < EL_NCAMP ? owner : owner - EL_NCAMP, s);
}
static void LwCame(uint32_t h, int knew) { InterlockedIncrement(&g_lw_ncame); for (int i = 0; i < 8 && knew; ++i) if (!g_lw_wk[i].h) { g_lw_wk[i].h = h; g_lw_wk[i].t = GetTickCount64(); g_lw_wk[i].last = 0; break; } for (int i = 0; i < 8; ++i) if (!g_lw_in[i].h) { g_lw_in[i].h = h; g_lw_in[i].t = GetTickCount64(); g_lw_in[i].end = 0; g_lw_in[i].played = g_lw_in[i].seen = 0; return; } }
static void LwPs(int owner, const int* ps, int n) { for (int i = 0; i < LW_N; ++i) if (g_lw[i].st && g_lw[i].owner == owner) for (int k = 0; k < n && k < LW_ADDS; ++k) g_lw[i].ps[k] = ps[k]; }
// every frame: start the entrance in his first frame, and know when it is over
static __attribute__((noinline)) void LwEnterTick(void) {
    const ULONGLONG now = GetTickCount64();
    for (int i = 0; i < 8; ++i) if (g_lw_wk[i].h && now - g_lw_wk[i].last > 250) { g_lw_wk[i].last = now; const uint64_t c = ActorByHandle(g_lw_wk[i].h); if (now - g_lw_wk[i].t > 10000 || (c && RxWake(c))) g_lw_wk[i].h = 0; }
    for (int i = 0; i < 8; ++i) { __typeof__(g_lw_in[0])* e = &g_lw_in[i]; if (!e->h) continue; int ms = (int)(now - e->t);
        const uint64_t c = ActorByHandle(e->h), ct = RxCtrl(c), rw = RxRow(ct); uint16_t mo = 0; if (!c || !rw || !RxRd16(rw + 0x20, &mo)) { if (ms > 15000) e->h = 0; continue; }
        if (!e->seen) { e->seen = 1; e->t = now; ms = 0; }   // the clock starts when he is there, not when the game took the order
        if (!e->played) { uint32_t a; const int safe = LwSafe(c, ct, &a);   // his own table names this act for a wave start, so its motion may be 0 (standing, only the effects play: One-eyed Oni, Tesso, Ubume, Flying Bolt ..., refused until 2026-12-23 20:12) or above 30000 (wasps). 9000-9199 = acts only the game itself may start
            if (!safe && a != 0xFFFF && ms < 500) continue;   // his table is still loading
            e->played = 1; e->t = now; e->mo = (int)a; uint32_t k = 0; RxRd32(c, &k); const int t = PlFind(k >> 4); const int ok = safe && RxCall(ct, a); if (ok) InterlockedIncrement(&g_lw_nplay); e->end = now + (ok ? 6000 : 0);
            ElLog("LATE %s is here (0x%X): %s", t >= 0 ? kPlName[kPlType[t].name] : "?", e->h, ok ? "wave entrance" : "runs in"); if (!ok) { e->h = 0; continue; } }
        else if (now - e->t > 300 && (int)(ActIdOf(ct) & 0xFFFF) != e->mo) e->h = 0;   // the entrance is over: from here on he fights like everybody else
        if (e->h && now > e->end) e->h = 0; }
}
static void LwTick(const float* pp, uint64_t me, ULONGLONG now) {   // twice a second, from ElTick
    uint64_t list[RX_LIST_GUARD]; int n = -1;
    for (int q = 0; q < LW_N; ++q) { LwEnt* w = &g_lw[q]; if (!w->st) continue; const float dx = w->x - pp[0], dz = w->z - pp[2], d2 = dx * dx + dz * dz; const int pk = w->owner >= EL_NCAMP, no = pk ? w->owner - EL_NCAMP : w->owner;
        if (w->place != g_ps_place) { w->st = LW_FREE; continue; }
        if (d2 > 9000.0f * 9000.0f) { if (!w->far_) w->far_ = now; if (now - w->far_ > 10000) { ElLog("LATE %s %d: you left, nobody comes", pk ? "pocket" : "camp", no); w->st = LW_FREE; } continue; } w->far_ = 0;
        if (n < 0) n = RxList(list, RX_LIST_GUARD);
        int dead = LwDead(w);
        for (int i = 0; i < w->nm; ++i) { LwMan* m = &w->m[i]; if (m->st == 2) continue; int in = 0; for (int j = 0; j < n && !in; ++j) in = list[j] == m->c;
            if (in && ActorWho(m->c) == m->who && BxExtraAlive(m->c, me)) continue;
            if (in || d2 < 6000.0f * 6000.0f) { m->st = 2; ++dead; } else LwGone(w, i--); }
        for (int j = 0; j < n && w->st == LW_WATCH; ++j) { const uint64_t c = list[j]; float p[3]; int ok = BxExtraAlive(c, me); for (int k = 0; k < 3 && ok; ++k) ok = RxRdF(c + 0x110 + 4 * k, &p[k]); if (!ok || ActorTeam(c) == ActorTeam(me) || ActorTeam(c) == 2) continue;
            const float ex = p[0] - w->x, ez = p[2] - w->z; const uint32_t h = ActorHandle(c); int ours = 0; { PsRec* r = PsExact(g_ps_place, w->owner); for (int k = 0; r && k < r->na - r->nl; ++k) ours |= r->ha[k] && r->ha[k] == h; for (int k = 0; !r && k < 8; ++k) ours |= g_el_last[k].h == h && g_el_last[k].camp == w->owner; }
            if (ours || (!dead && !ElNotOriginal(c) && !ElAmbient(c) && ex * ex + ez * ez < 3000.0f * 3000.0f)) LwJoin(w, c, ActorWho(c)); }
        if (w->st == LW_WATCH) { if (!LwDue(w->nm, dead)) continue; w->st = LW_COMING; w->t = now + (ULONGLONG)g_lw_delay; ElLog("LATE %s %d: %d of %d are dead -> %d on the way", pk ? "pocket" : "camp", no, dead, w->nm, w->n); continue; }
        if (now < w->t || !ElQueueFor(w->owner, w->n) || AiStop() != 0) continue;
        float cx = 0, cz = 0; int alive = 0; for (int i = 0; i < w->nm; ++i) { float p[2]; if (w->m[i].st == 1 && RxRdF(w->m[i].c + 0x110, &p[0]) && RxRdF(w->m[i].c + 0x118, &p[1])) { cx += p[0]; cz += p[1]; ++alive; } }
        float fx = 0, fz = 0; if (alive) { fx = cx / (float)alive - pp[0]; fz = cz / (float)alive - pp[2]; } if (fx * fx + fz * fz < 1.0f && (!RxRdF(me + 0x140, &fx) || !RxRdF(me + 0x148, &fz))) fx = 1.0f;
        const float base = atan2f(fx, fz) * 57.2957795f; int put = 0;
        for (int k = 0; k < w->n; ++k) { __typeof__(g_elqa[0])* e = &g_elqa[g_elq_n]; memset(e, 0, sizeof *e); const int t = PlFind(w->chr[k]), hum = t >= 0 && kPlType[t].human; const float a = (hum ? LwBehind(base, k) : LwAngle(base, k)) / 57.2957795f, r = hum ? LW_RUN : LW_NEAR; float ox = pp[0] + sinf(a) * r, oz = pp[2] + cosf(a) * r;
            { const PsRec* pr = w->ps[k] > 0 && (w->ps[k] - 1) / 32 < g_ps_n ? &g_ps[(w->ps[k] - 1) / 32] : 0; if (pr && (w->ps[k] - 1) % 32 < PS_MAXA && PsAlive(pr->ha[(w->ps[k] - 1) % 32], w->chr[k])) continue; }   // he came already and still stands
            e->chr = w->chr[k]; e->p[1] = ElSnap(&ox, &oz, pp[1]); e->p[0] = ox; e->p[2] = oz; e->yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; e->camp = w->owner; e->add = 1; e->hp = LW_HP; e->ps = w->ps[k]; ++g_elq_n; ++put; }
        ElLog("LATE %s %d: %d called", pk ? "pocket" : "camp", no, put); w->st = LW_FREE; }
}
