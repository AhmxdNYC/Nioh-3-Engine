// pursuit_tick.h - [Pursuit], the game side of pursuit.h. Four times a second. The game keeps a countdown in every enemy's target list during which he forgets nothing (+570, it sets 10 s when you hit him):
// it is topped up while he is after you. No hook but the one on "how big is his territory".
#pragma once
enum { PQ_N = 48, PQ_HOLD = 120 };   // 120 of the AI's sixtieths: two seconds after the last top-up the game's own rules are back
static int g_pq_enable = 1, g_pq_hold = 25000, g_pq_near_on = 1, g_pq_hear_on = 1, g_pq_ready; static float g_pq_range = 4500.0f, g_pq_home = 7000.0f, g_pq_reach = 1200.0f;
static uint32_t g_pq_keep, g_pq_off, g_pq_ret, g_pq_row, g_pq_st, g_pq_stbit;   // offsets, read from the game's code
#define PQ_SCROLL 2000.0f
#define PQ_ACTIVE 15000u   // cm: in a battle scroll the game must not put away who follows you (character +8D8, his own range; 0 = the general one, 48 to 87 m)
typedef struct { uint32_t own; int far_; uint64_t c, who, seen, began, near_, hear, noT; PqHold h; int boss, looks, no; } PqMem;   // near_: the last look at which you ran past him, looks: how many; no, noT: the game did not take it
static PqMem g_pq_m[PQ_N]; static volatile LONG64 g_pq_sel[PQ_N]; static LONG g_pq_n[6]; static LONG g_pq_nnear, g_pq_nhear;
static float (*o_pq_terr)(uint64_t sel);
static float h_pq_terr(uint64_t sel) { const float r = o_pq_terr(sel); if (r > 0 && g_pq_enable) for (int i = 0; i < PQ_N; ++i) if ((uint64_t)g_pq_sel[i] == sel) return PqTerritory(r); return r; }
static void PqInstall(void) {
    if (!g_pq_enable) return; AiPat P[7] = {{"48 8B C4 48 89 58 08 48 89 70 10 57 48 83 EC 70 83 B9 ?? ?? 00 00 00 48 8B F1"} /* how fast he forgets */, {"39 B7 ?? ?? 00 00 7E 12 33 D2 48 8B CF E8 ?? ?? ?? ?? 8B 07 29 87"} /* he is made to forget */,
        {"44 89 A6 ?? ?? 00 00 45 33 C0 48 8B CE 41 8D 50 06 E8 ?? ?? ?? ?? 84 C0"} /* time away from home */, {"48 8B 45 08 8B 88 ?? ?? 00 00 41 3B 49 04"} /* his row of sight */,
        {"48 8B 8F A0 03 00 00 48 85 C9 74 15 8B 81 ?? ?? 00 00 48 0F BA E0 0F 72 29 F3 0F 59 B1 ?? ?? 00 00"} /* how well you hide */, {"40 53 48 83 EC 30 48 8B D9 0F 29 74 24 20 48 8B 49 08 BA 01 00 00 00 0F 57 F6 E8 ?? ?? ?? ?? 48 85 C0 75 05 0F 57 C0"} /* his territory */, {"40 53 48 83 EC 20 48 8B D9 C6 81 ?? ?? ?? ?? 01 E8 ?? ?? ?? ?? F3 0F 11 83 ?? ?? ?? ??"} /* who asks for it: game 3.1.1 rewrote the function itself */};
    AiFind(P, 7); uint32_t* const o[4] = {&g_pq_keep, &g_pq_off, &g_pq_ret, &g_pq_row}; static const uint8_t at[4] = {18, 2, 3, 6}; int ok = 1;
    for (int i = 0; i < 4; ++i) { if (P[i].hits == 1) memcpy(o[i], P[i].at + at[i], 4); if (*o[i] < 0x10 || *o[i] > 0x4000) *o[i] = 0; } if (P[4].hits == 1) { memcpy(&g_pq_stbit, P[4].at + 14, 4); memcpy(&g_pq_st, P[4].at + 29, 4); if (g_pq_st > 0x10000 || g_pq_stbit > 0x10000) g_pq_st = 0; }
    ok = g_pq_keep && g_pq_off; if (!ok) { g_pq_enable = 0; Log("PURSUIT off: the game's target list is not what it was on the known version"); return; }
    if (P[5].hits != 1 && P[6].hits == 1) { P[5].hits = 1; P[5].at = (const uint8_t*)AiRel(P[6].at + 16); }
    if (P[5].hits == 1) { static const uint8_t s[14] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xD9, 0x0F, 0x29, 0x74, 0x24, 0x20}; AI_HOOK(o_pq_terr, P[5].at, s, 9, h_pq_terr, "PURSUIT his territory"); }
    if (!g_pq_row || !g_pq_st || !g_rx_wake) g_pq_near_on = g_pq_hear_on = 0;
    g_pq_ready = 1; Log("PURSUIT in a battle scroll or a mission: whoever has noticed you never lets go"); Log("PURSUIT on: once he fights you he stays on you for %d s without seeing you, up to %.0f m from you and %.0f m from where it began%s%s; notices you running past within %.0f m: %s, hears a fight beside him: %s", g_pq_hold / 1000, g_pq_range / 100.0f, g_pq_home / 100.0f, g_pq_ret ? "" : " (going home early: not found)", o_pq_terr ? "" : " (territory: not found)", g_pq_reach / 100.0f, g_pq_near_on ? "yes" : "no", g_pq_hear_on ? "yes" : "no"); }
static float PqStealth(uint64_t me) { uint64_t s = 0; uint32_t b = 0; float f = 1; if (!Rd64(me + 0x3A0, &s) || !s || !GameRead32(s + g_pq_stbit, &b) || !RxRdF(s + g_pq_st, &f)) return 0; return (b >> 15 & 1) || !(f >= 0 && f < 100) ? 0 : f; }
static int PqShrine(const float* pp) { const int m = g_ab.map; for (int i = 0; i < AB_NKEEP; ++i) if (kAbKeep[i].r == 35 && kAbKeep[i].map == m && hypotf(kAbKeep[i].x * 10.0f - pp[0], kAbKeep[i].z * 10.0f - pp[2]) < 1500.0f) return 1; return 0; }
static int PqClear(const float* a, const float* b) { return !g_sc_fn || ScClear(ScGameRay, a[0], a[1] + 150.0f, a[2], b[0], b[1] + 120.0f, b[2]); }   // eye to chest, both ways
static uint64_t PqSel(uint64_t c, uint64_t* br) { uint64_t s = 0; *br = RxBrain(c); return *br && Rd64(*br + 0x10, &s) ? s : 0; }
static int SnAsleep(uint64_t c);   // base_tick.h: a man of a base who stays at his post
static __attribute__((noinline)) void PqTick(void) {
    static ULONGLONG last; const ULONGLONG now = GetTickCount64(); if (now - last < 250) return; last = now; const uint64_t me = PlayerChar(); float pp[4];
    if (!g_pq_enable || !g_pq_ready || !g_am_state || !me || !PlayerPos(pp) || AiLoading()) { for (int i = 0; i < PQ_N; ++i) g_pq_sel[i] = 0; memset(g_pq_m, 0, sizeof g_pq_m); return; }
    uint64_t list[RX_LIST_GUARD]; const int scroll = g_ps_known && (uint32_t)g_ps_place && !ElNoAddMode() && !AiSession(), cnt = RxNear(list, RX_LIST_GUARD, me, scroll ? 14000 : 6000); const DWORD now32 = (DWORD)now; static uint8_t used[PQ_N]; memset(used, 0, sizeof used); const int safe = PqShrine(pp); const float speed = hypotf(g_el_vel[0], g_el_vel[1]), hide = g_pq_st ? PqStealth(me) : 0;
    uint64_t hp0 = 1, hp1 = 0; const int gone = PlayerHp(&hp0, &hp1) && !hp0; const float reach = scroll && g_pq_reach > 0 ? PQ_SCROLL : g_pq_reach;   // he runs past whole groups in there: they notice him from further away
    struct { int s; uint64_t c, sel, br; float p[3], d; int aware; } e[PQ_N]; int n = 0, fighting = 0, woke = 0;
    for (int i = 0; i < cnt && n < PQ_N; ++i) { const uint64_t c = list[i], who = ActorWho(c); if (!RxAliveEnemy(c, me)) continue; int s = -1, old = -1;
        for (int k = 0; k < PQ_N; ++k) { if (g_pq_m[k].c == c && g_pq_m[k].who == who) s = k; else if (old < 0 && now - g_pq_m[k].seen > 1500) old = k; }
        if (s < 0) { if (old < 0) continue; s = old; memset(&g_pq_m[s], 0, sizeof g_pq_m[s]); g_pq_sel[s] = 0; g_pq_m[s].c = c; g_pq_m[s].who = who; }
        PqMem* m = &g_pq_m[s]; m->seen = now; used[s] = 1; const int ex = RxExclOf(c, RxFileOf(c, RxRow(RxCtrl(c)), now32)); m->boss |= RxHasBossBar(c) || ex == RX_EX_BOSS || ex == RX_EX_NEVER;   // a boss, or something nobody should touch: the game's own rules, for good
        uint64_t br; const uint64_t sel = PqSel(c, &br); uint32_t off = 1; if (m->boss || !sel || !GameRead32(sel + g_pq_off, &off) || (int)off > 0 || (g_rx_entering && g_rx_entering(c))) { g_pq_sel[s] = 0; if (!scroll || m->boss) m->h.on = 0; continue; }   // he is made to forget you (he fled, a crucible you left): that wins
        __typeof__(e[0])* q = &e[n]; q->s = s; q->c = c; q->sel = sel; q->br = br; if (!RxRdF(c + 0x110, &q->p[0]) || !RxRdF(c + 0x114, &q->p[1]) || !RxRdF(c + 0x118, &q->p[2])) continue; q->d = sqrtf(ScD2(q->p, pp)); q->aware = RxAwareRead(c) == 1; ++n;
        m->h.wave = 0; for (int k = 0; k < g_ws.nm && g_ws.on; ++k) m->h.wave |= g_ws.m[k].st == 1 && g_ws.m[k].c == c;
        // a battle scroll: he never lets go. Did the game take you out of his mind all the same, he is told again
        m->h.always = scroll; if (scroll && m->h.on && !q->aware && !gone) { if (!RxWake(c)) { g_pq_sel[s] = 0; continue; }   /* not taken now: asked again, he is not given up */ q->aware = 1; }
        if (scroll && m->h.on && !m->far_ && RxRd32(c + 0x8D8, &m->own) && m->own < PQ_ACTIVE) { m->far_ = 1; __try { *(volatile uint32_t*)(c + 0x8D8) = PQ_ACTIVE; } __except (EXCEPTION_EXECUTE_HANDLER) { m->far_ = 0; } }
        const int was = m->h.on, r = PqStep(&m->h, now, q->aware, q->aware && q->d < g_pq_range && PqClear(q->p, pp), q->d, q->p[0], q->p[2], safe, g_pq_hold, g_pq_range, g_pq_home);
        if (r == PQ_ON) { if (!was) { m->began = now; ++g_pq_n[PQ_ON]; } InterlockedExchange64(&g_pq_sel[s], (LONG64)sel); volatile int* const keep = (volatile int*)(sel + g_pq_keep); if (*keep < PQ_HOLD) *keep = PQ_HOLD; if (g_pq_ret) *(volatile int*)(br + g_pq_ret) = 0; if (q->d < 2000.0f) ++fighting; }
        else { g_pq_sel[s] = 0; if (was) { ++g_pq_n[r]; static int nl; if (nl < 300) { ++nl; static const char* const w[6] = {"he forgot you", "", "he has not seen you for too long", "you are too far away", "too far from where it began", "you are at a shrine"}; Log("PURSUIT enemy %p lets go after %.0f s, %.0f m from you: %s", (void*)c, (double)(now - m->began) / 1000.0, q->d / 100.0f, w[r]); } } }
    }
    for (int k = 0; k < PQ_N; ++k) if (!used[k]) { g_pq_sel[k] = 0; if (now - g_pq_m[k].seen > 1500) g_pq_m[k].c = 0; }
    // you are dead: they forget you, and nobody is to notice you any more (log of 2026-12-24: 8 calls after each death)
    static ULONGLONG heard; { uint64_t cur = 1, max = 0; if (PlayerHp(&cur, &max) && !cur) return; }
    for (int i = 0; i < n && !woke && !safe; ++i) { PqMem* m = &g_pq_m[e[i].s]; uint32_t row = 0xFF; if (e[i].aware) { m->no = 0; continue; } if ((m->no && now - m->noT < (m->no >= 3 ? 30000u : 700u)) || e[i].d > (scroll ? 2200.0f : 1800.0f) || !(g_pq_near_on || g_pq_hear_on) || !GameRead32(e[i].br + g_pq_row, &row) || !PqOrdinary(row)) continue; const int beside = g_pq_hear_on && PqBeside(e[i].d, pp[1] - e[i].p[1], fighting), post = e[i].d > PQ_BESIDE && SnAsleep(e[i].c); if (post) m->hear = 0; float fx = 0, fz = 0; if (!RxRdF(e[i].c + 0x140, &fx) || !RxRdF(e[i].c + 0x148, &fz)) continue;
        const float dx = pp[0] - e[i].p[0], dz = pp[2] - e[i].p[2], off = fabsf(remainderf(atan2f(dx, dz) - atan2f(fx, fz), 6.2831853f)) * 57.29578f; int why = 0;
        if (g_pq_near_on && PqNear(hypotf(dx, dz), pp[1] - e[i].p[1], off, speed, hide, reach) && PqClear(e[i].p, pp)) { m->looks = now - m->near_ <= 600 ? m->looks + 1 : 1; m->near_ = now; if (m->looks >= (scroll ? 2 : 3)) why = 1; }   // three looks; one that failed in between (a post, a hanging frame, you turn) does not start it anew
        if (!why && beside) { if (!m->hear || m->hear > now + PQ_BESIDE_MS) m->hear = now + PQ_BESIDE_MS; else if (now >= m->hear) why = 2; }   // one after the other, 250 ms apart (woke)
        else if (!why && !post && g_pq_hear_on && hide > 0) { int f = -1; for (int k = 0; k < n && f < 0; ++k) { const PqMem* q = &g_pq_m[e[k].s]; if (k != i && q->h.on && e[k].aware && e[k].d <= PQ_FIGHT && PqHears(hypotf(e[k].p[0] - e[i].p[0], e[k].p[2] - e[i].p[2]), e[k].p[1] - e[i].p[1], e[i].d, (int)(now - q->began), fighting) && PqClear(e[k].p, e[i].p)) f = k; }
            if (f < 0) m->hear = 0; else if (!m->hear) m->hear = now + 500 + (e[i].c >> 6) % 1500; else if (now >= m->hear && now - heard >= 600) { why = 2; heard = now; } }
        if (!why) continue; m->near_ = m->hear = 0; m->looks = 0; const int ok = RxWake(e[i].c);
        if (!ok) { ++m->no; m->noT = now; heard = 0; if (m->no != 1 && m->no != 3) continue; } else { m->no = 0; woke = 1; ++*(why == 1 ? &g_pq_nnear : &g_pq_nhear); }   // refused = he has no eyes of his own (the mount of a rider) or looks at somebody else: he must not take the turn of the others

        static int nl; if (nl < 300) { ++nl; Log("PURSUIT enemy %p notices you (%s), %.0f m, %.0f deg off his nose%s", (void*)e[i].c, why == 1 ? "you run past him" : "a fight beside him", e[i].d / 100.0f, off, ok ? "" : m->no >= 3 ? ", the game does not take it: left alone for 30 s" : ", the game does not take it yet"); } }
    static ULONGLONG said; static LONG was2; if (now - said > 60000) { said = now; const LONG a = g_pq_n[1] + g_pq_nnear + g_pq_nhear; if (a != was2) Log("PURSUIT so far: %ld after you; let go: %ld not seen, %ld far, %ld from home, %ld shrine; noticed: %ld running past, %ld a fight beside them", g_pq_n[1], g_pq_n[2], g_pq_n[3], g_pq_n[4], g_pq_n[5], g_pq_nnear, g_pq_nhear); was2 = a; }
}
static void PqLoadIni(const char* ini) {
    g_pq_enable = GetPrivateProfileIntA("Pursuit", "Enable", 1, ini) != 0; g_pq_hold = EcClamp((int)GetPrivateProfileIntA("Pursuit", "HoldSec", 25, ini), 3, 120) * 1000; g_pq_range = 100.0f * (float)EcClamp((int)GetPrivateProfileIntA("Pursuit", "RangeM", 45, ini), 20, 60); g_pq_home = 100.0f * (float)EcClamp((int)GetPrivateProfileIntA("Pursuit", "HomeM", 70, ini), 20, 200);
    g_pq_reach = 100.0f * (float)EcClamp((int)GetPrivateProfileIntA("Pursuit", "NoticeM", 12, ini), 0, 18); g_pq_near_on = g_pq_reach > 0; g_pq_hear_on = GetPrivateProfileIntA("Pursuit", "HearFight", 1, ini) != 0; }
static int SnMostRead(const char* ini) { const int v = (int)GetPrivateProfileIntA("Pursuit", "BaseSection", 6, ini); return v <= 0 ? 0 : EcClamp(v, 3, 16); }   // base_tick.h
