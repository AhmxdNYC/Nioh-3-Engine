// slots_tick.h - [GroupAI], the game side of the attack slots (slots.h): once per frame measure who swings, call the next attacker, answer the forced moves, write the log.
// Included after squad_rules.h, readpunish.h and steer.h (grab and dodge tables, who stands on your flank).
#pragma once
// Is this act an attack, a move that can hit you? The busy table also holds dodges, steps and guards: those have no hit frame (last < 0) or are in the dodge list.
static int GaIsAttack(int f, uint32_t id, int motion, int* last) {
    *last = -1; if (RxAttackSet(motion)) { RxBusyLast(f, id, last); return 1; }
    if (f < 0 || f >= RX_NFILES || RxIsReact(motion) || !RxBusyLast(f, id, last) || *last <= 0) return 0;
    for (int i = kDmOff[f]; i < kDmOff[f + 1]; ++i) if (kDm[i].id == (id & 0xFFFF)) return 0;
    return 1;
}
static __attribute__((noinline)) int GaAtYou(uint64_t c, uint64_t me) { __try { return GaTarget(c) == me; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }   // is it you he fights?
static int GaStateOf(uint64_t c, int f, uint64_t row) {   // SL_ST_*
    uint16_t mo = 0, id = 0; float fr = 0; int last = -1; if (!row || !RxRd16(row + 0x20, &mo) || !RxRd16(row + 0x0C, &id)) return SL_ST_FREE;
    if (RxIsReact(mo)) return SL_ST_HIT;
    if (!GaIsAttack(f, id, mo, &last)) return SL_ST_FREE;
    RxRdF(RxCtrl(c) + 0x78, &fr); return last > 0 && fr > (float)last ? SL_ST_TAIL : SL_ST_SWING;
}
static uint64_t g_ga_free_c;   // spin_punish.h: he needs no turn for the move that is started right now
// RxForce / RxPick / squad rules ask: may he start this move now? id 0 = an attack in general
static __attribute__((noinline)) int GaNoGun(uint64_t c, uint32_t id) {
    const uint64_t row = c && id ? RxRow(RxCtrl(c)) : 0; uint16_t mo = 0; if (!row || !RxRd16(row + 0x20, &mo)) return 0; const int f = RxFileOf(c, row, GetTickCount());
    if (f < 0 || f >= RX_NFILES || !(HmGun(f) || kSqFlags[f] & SQF_HUMAN)) return 0; const int to = RpnOwnMotion(c, id); if (!SlNoGun(mo, to) || (!SlGun(to) && !HmGun(f))) return 0;   // a file without a gun: 14 is something else there
    static int nl; if (nl < 60) { ++nl; Log("FORCE refused: act 0x%X (motion %d) of file %08X does not go with what he holds, his motion is %u", id, to, kRxFileKey[f], mo); } return 1;
}
static int GaForceMay(uint64_t c, uint32_t id, int take) {
    if (GaNoGun(c, id)) return 0;
    if (!g_ga_enable || !g_ga_ready || (c && c == g_ga_free_c && !g_su_on)) return 1;
    const DWORD now32 = GetTickCount(); const uint64_t row = RxRow(RxCtrl(c)), pl = PlayerChar(); if (!row || !pl) return 1;
    const int f = RxFileOf(c, row, now32); int last = 0;
    const int att = !id || GaIsAttack(f, id, 0, &last), grab = id && (SqFind(SQ_B_GRAB, f, id) || GiIsInit(f, id));
    if (g_if_safe && (att || grab)) { if (take) InterlockedIncrement(&g_if_n); return 0; }   // iframe.h: neither a swing nor a grab at somebody who cannot be hit
    if (!att || grab) return 1;
    if (GaLeftAlone(GaLookup(g_ga_tc, c)) || GaShoots(f, RxDist(c, pl))) return 1;
    if (!GaLock()) return 0;
    const int ok = SlMay(&g_ga_tab, &g_ga_sl, c, GetTickCount64(), take); GaUnlock();
    if (take || !ok) InterlockedIncrement(ok ? &g_ga_n_force_ok : &g_ga_n_force_no);
    return ok;
}

static struct { double t, swing[6], live, liveMax; ULONGLONG from; LONG n0[10]; uint64_t callT, callC; double waitMs; int waitN, waitMax, came; } g_sl_s;
static void SlotLog(ULONGLONG now) {   // one line per 10 s of a fight with 3 or more: how many swung at once, what the slots answered, how fast a called enemy swung
    volatile LONG* const c[10] = {&g_ga_n_allow, &g_ga_n_cap, &g_ga_n_stag, &g_ga_n_far, &g_ga_n_shot, &g_ga_n_cast, &g_ga_n_call, &g_ga_n_force_ok, &g_ga_n_force_no, &g_ga_n_late};
    if (g_sl_s.t >= 3.0 && g_sl_s.liveMax >= 3) {
        const double t = g_sl_s.t;
        Log("SLOTS %.0f s: %.1f enemies (max %.0f), attacking at once 0: %.0f%% 1: %.0f%% 2: %.0f%% 3: %.0f%% 4: %.0f%% 5+: %.0f%% | allowed %ld, refused full %ld gap %ld far %ld, shots %ld, mages %ld | called frames %ld, swung after a call %d (mean %.0f ms, max %d) | forced attacks %ld, refused %ld, wishes without a turn taken back %ld | faults %ld",
            t, g_sl_s.live / t, g_sl_s.liveMax, 100 * g_sl_s.swing[0] / t, 100 * g_sl_s.swing[1] / t, 100 * g_sl_s.swing[2] / t, 100 * g_sl_s.swing[3] / t, 100 * g_sl_s.swing[4] / t, 100 * g_sl_s.swing[5] / t,
            *c[0] - g_sl_s.n0[0], *c[1] - g_sl_s.n0[1], *c[2] - g_sl_s.n0[2], *c[3] - g_sl_s.n0[3], *c[4] - g_sl_s.n0[4], *c[5] - g_sl_s.n0[5], *c[6] - g_sl_s.n0[6], g_sl_s.came, g_sl_s.waitN ? g_sl_s.waitMs / g_sl_s.waitN : 0.0, g_sl_s.waitMax,
            *c[7] - g_sl_s.n0[7], *c[8] - g_sl_s.n0[8], *c[9] - g_sl_s.n0[9], g_ga_n_fault);
    }
    const uint64_t cc = g_sl_s.callC, ct = g_sl_s.callT; memset(&g_sl_s, 0, sizeof g_sl_s); g_sl_s.from = now; g_sl_s.callC = cc; g_sl_s.callT = ct; for (int i = 0; i < 10; ++i) g_sl_s.n0[i] = *c[i];
}
static __attribute__((noinline)) void SlotTick(void) {
    if (!g_ga_enable || !g_ga_ready || !g_rx_ready) { g_ga_call_c = 0; return; }
    static ULONGLONG last; const ULONGLONG now = GetTickCount64(); if (now - last < 12) return; const double dt = last && now - last < 250 ? (double)(now - last) / 1000.0 : 0.0; last = now;
    const uint64_t me = PlayerChar(); float pp[4]; if (!me || !PlayerPos(pp)) { g_ga_call_c = 0; return; }
    const DWORD now32 = (DWORD)now; static struct { uint64_t c; int d, st, shot; float a; uint8_t aware, able, flank, boss, chase, blk; } w[RX_LIST_GUARD]; int n = 0, live = 0, swing = 0;
    uint64_t list[RX_LIST_GUARD]; const int cnt = RxNear(list, RX_LIST_GUARD, me, 2500);
    for (int i = 0; i < cnt; ++i) {   // everything that reads the game happens before the lock
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, me)) continue; const int d = RxDist(c, me); if (d < 0 || d > 2500 || RxSkip(c, now32)) continue;
        float x = 0, z = 0; if (!RxRdF(c + 0x110, &x) || !RxRdF(c + 0x118, &z)) continue; { uint64_t hp = 1, mx = 0; if (ActorHp(c, &hp, &mx) && mx && !hp) continue; }
        const uint64_t row = RxRow(RxCtrl(c)); const int f = row ? RxFileOf(c, row, now32) : -1; if (RxHandsOffFile(f)) continue;   // a mage: he takes no slot and is never called
        w[n].c = c; w[n].d = d; w[n].a = FkAngle(pp[0], pp[2], x, z); w[n].shot = GaShoots(f, d) || GaBowShot(RxBrain(c), d); w[n].st = GaStateOf(c, f, row); w[n].aware = (uint8_t)(RxAware(c, now32) && GaAtYou(c, me));   // who fights your companion takes no turn of yours
        w[n].able = (uint8_t)(!RxHandsOff(c) && !GaHeld(RxBrain(c), now)); w[n].flank = (uint8_t)StInPlace(c); w[n].blk = (uint8_t)StBlocked(c); w[n].boss = (uint8_t)DaIsBoss(c);
        w[n].chase = (uint8_t)(g_st_on && g_st_running && d > 450 && StDiff(w[n].a, g_st_rundir) > 80.0f);
        if (w[n].aware && d <= g_ga_range_cm) ++live; if (w[n].st == SL_ST_SWING && !w[n].shot && w[n].aware) ++swing; ++n;
    }
    int back = 0; { const uint64_t row = RxRow(RxCtrl(me)); uint16_t mo = 0; if (row && RxRd16(row + 0x20, &mo)) back = mo >= 2100 && mo < 5000; }   // you are in the middle of an attack
    if (!GaLock()) return;
    const uint64_t nowL = GetTickCount64();   // read under the lock: the AI's answers are never younger than this
    for (int i = 0; i < n; ++i) { SlMeasure(&g_ga_tab, w[i].c, w[i].st, w[i].shot || !w[i].aware, w[i].d, w[i].a, nowL); SlE* e = SlFind(&g_ga_tab, w[i].c); if (e) { e->aware = w[i].aware; e->able = w[i].able; e->flank = w[i].flank; e->boss = w[i].boss; e->chase = w[i].chase; e->blk = w[i].blk; } }
    g_ga_tab.live = live; SlForget(&g_ga_tab, nowL, 1000);
    const uint64_t next = g_if_safe ? 0 : SlNext(&g_ga_tab, &g_ga_sl, back, GaGap(), nowL);
    GaUnlock();
    if (next) { InterlockedExchange64(&g_ga_call_t, (LONG64)now); InterlockedExchange64(&g_ga_call_c, (LONG64)next); g_sl_s.callC = next; g_sl_s.callT = now; }
    if (g_sl_s.callC) for (int i = 0; i < n; ++i) if (w[i].c == g_sl_s.callC && w[i].st == SL_ST_SWING) { const int ms = (int)(now - g_sl_s.callT); if (ms < 3000) { g_sl_s.waitMs += ms; ++g_sl_s.waitN; ++g_sl_s.came; if (ms > g_sl_s.waitMax) g_sl_s.waitMax = ms; } g_sl_s.callC = 0; }
    if (live) { g_sl_s.t += dt; g_sl_s.live += dt * live; if (live > g_sl_s.liveMax) g_sl_s.liveMax = live; g_sl_s.swing[swing > 5 ? 5 : swing] += dt; }
    if (!g_sl_s.from) g_sl_s.from = now; if (now - g_sl_s.from >= 10000) SlotLog(now);
}
