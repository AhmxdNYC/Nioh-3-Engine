// realm_probe.h - OBSERVE-ONLY (user 2026-12-16 14:37): find the action a yokai uses to put down its pool (Tokoyo area / Yokai Realm).
// RE (v3.00.01): script fn Player::IsEnterTokoyo = 0x262ADE8 -> 0x22D2138(chr): [chr+0x3A0]+0x2DC0 container, map lookup (0x18779C) true = "inside a Tokoyo area".
// It works for any character, so every enemy is polled too. On every flip we log the flipping character and the last actions of every enemy within 40 m (what created the pool).
#pragma once
static int g_cfg_realmlog, g_cfg_cursediag;   // dev ini [Debug] RealmLog / CurseDiag (developer only, default 0)
#define RM_N 64
static struct { uint64_t chr; uint32_t act[6]; DWORD t[6]; int n; int flag; int kiOut; DWORD kiT, kiRecT; int kiRecFlag; float km; } g_rm[RM_N]; static volatile LONG g_rm_kilog;
static volatile LONG g_rm_flip; static int g_rm_pflag = -1; static DWORD g_rm_last; static volatile LONG g_rm_log;
static __attribute__((noinline)) int RmFlag(uint64_t c) { int r = -1; __try { r = ((uint8_t (*)(uint64_t))(B + Gv(0x22D2138)))(c) & 1; } __except (EXCEPTION_EXECUTE_HANDLER) { r = -1; } return r; }
static void RmDump(uint64_t pl, const char* why, uint64_t who, DWORD now) {
    Log("REALM %s (chr %p)", why, (void*)who);
    for (int i = 0; i < RM_N; ++i) { if (!g_rm[i].chr) continue; const int d = RxDist(g_rm[i].chr, pl); if (d < 0 || d > 4000) continue;
        const int fi = RxFileOf(g_rm[i].chr, RxRow(RxCtrl(g_rm[i].chr)), now); char b[200]; int o = 0;
        for (int k = 0; k < g_rm[i].n && o < 170; ++k) o += snprintf(b + o, sizeof b - o, " %.1fs:0x%X", (double)(int)(now - g_rm[i].t[k]) / 1000.0, g_rm[i].act[k]);
        Log("REALM   enemy %p file %d key %08X dist %d cm realm-flag %d recent acts (age:act):%s", (void*)g_rm[i].chr, fi, (fi >= 0 && fi < RX_NFILES) ? kRxFileKey[fi] : 0u, d, g_rm[i].flag, b); }
}
static void RealmTick(void) {
    if (!g_cfg_realmlog || !g_gr_port) return; const DWORD now = GetTickCount(); if (now - g_rm_last < 50) return; g_rm_last = now;
    const uint64_t pl = PlayerChar(); if (!pl) return;
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD); int flips = 0; uint64_t flipper = 0; const char* why = 0;
    const int pf = RmFlag(pl); if (pf >= 0 && pf != g_rm_pflag) { if (g_rm_pflag >= 0) { why = pf ? "PLAYER entered a pool" : "PLAYER left a pool"; flips = 1; flipper = pl; } g_rm_pflag = pf; }
    for (int i = 0; i < n; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, pl)) continue; int s = -1;
        for (int q = 0; q < RM_N; ++q) if (g_rm[q].chr == c) { s = q; break; }
        if (s < 0) for (int q = 0; q < RM_N; ++q) if (!g_rm[q].chr) { s = q; memset(&g_rm[q], 0, sizeof g_rm[q]); g_rm[q].chr = c; g_rm[q].flag = -1; break; }
        if (s < 0) continue;
        const uint64_t ct = RxCtrl(c); uint32_t act = 0xFFFFFFFFu; if (ct) { __try { act = ((uint32_t (*)(uint64_t))GrFn(0x358528))(ct); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
        if (act != 0xFFFFFFFFu && act != 2 && (g_rm[s].n == 0 || g_rm[s].act[g_rm[s].n - 1] != act)) { if (g_rm[s].n == 6) { memmove(g_rm[s].act, g_rm[s].act + 1, 5 * 4); memmove(g_rm[s].t, g_rm[s].t + 1, 5 * 4); g_rm[s].n = 5; } g_rm[s].act[g_rm[s].n] = act; g_rm[s].t[g_rm[s].n++] = now; }
        {   // ki: [[chr+0x3A0]+0xAC] cur / +0xB0 max (same offsets the Ki regen uses); an enemy at 0 Ki is the trigger the user named for yokai pools
            float kc = -1, km = -1; __try { uint64_t st = 0; if (Rd64(c + 0x3A0, &st) && st) { kc = *(volatile float*)(st + 0xAC); km = *(volatile float*)(st + 0xB0); } } __except (EXCEPTION_EXECUTE_HANDLER) {}
            if (km > 0 && km < 100000.0f && kc >= 0) { g_rm[s].km = km;
                if (kc <= 0.5f && !g_rm[s].kiOut) { g_rm[s].kiOut = 1; g_rm[s].kiT = now; if (InterlockedIncrement(&g_rm_kilog) <= 80) { const int fi1 = RxFileOf(c, RxRow(RxCtrl(c)), now); Log("REALM KI OUT: enemy %p file %d key %08X ki 0/%.0f act 0x%X (watching 6 s)", (void*)c, fi1, (fi1 >= 0 && fi1 < RX_NFILES) ? kRxFileKey[fi1] : 0u, km, act); } }
                else if (kc > km * 0.3f && g_rm[s].kiOut) { if (InterlockedIncrement(&g_rm_kilog) <= 80) Log("REALM ki recovered: enemy %p ki %.0f/%.0f %d ms after running out", (void*)c, kc, km, (int)(now - g_rm[s].kiT)); g_rm[s].kiOut = 0; g_rm[s].kiRecT = now; g_rm[s].kiRecFlag = g_rm[s].flag; } }
            if (g_rm[s].kiOut && now - g_rm[s].kiT < 6000 && act != 0xFFFFFFFFu && act != 2 && (g_rm[s].n == 0 || g_rm[s].act[g_rm[s].n - 1] != act) && InterlockedIncrement(&g_rm_kilog) <= 80) { int ph3 = -1, bh3 = -1; const uint64_t br3 = RxBrain(c); if (br3) { __try { ph3 = *(volatile int*)(br3 + OFF_PHASE); bh3 = *(volatile int*)(br3 + OFF_BEH); } __except (EXCEPTION_EXECUTE_HANDLER) {} } Log("REALM kiwatch: enemy %p act 0x%X +%d ms after Ki out, pool flag %d, phase %d beh %d", (void*)c, act, (int)(now - g_rm[s].kiT), g_rm[s].flag, ph3, bh3); }
        }
        { const int f0 = RmFlag(c); if (g_rm[s].kiRecT && f0 >= 0 && now - g_rm[s].kiRecT < 4000 && f0 != g_rm[s].kiRecFlag) { Log("REALM POOL-AFTER-KI: enemy %p pool flag %d -> %d at +%d ms after its Ki recovered (act 0x%X)", (void*)c, g_rm[s].kiRecFlag, f0, (int)(now - g_rm[s].kiRecT), act); g_rm[s].kiRecFlag = f0; } if (g_rm[s].kiRecT && now - g_rm[s].kiRecT >= 4000) g_rm[s].kiRecT = 0; }
        const int f = RmFlag(c); if (f == 1 && g_rm[s].flag < 0 && InterlockedIncrement(&g_rm_log) <= 60) { const int fi0 = RxFileOf(c, RxRow(RxCtrl(c)), now); Log("REALM first sight already inside a pool: enemy %p file %d key %08X dist %d", (void*)c, fi0, (fi0 >= 0 && fi0 < RX_NFILES) ? kRxFileKey[fi0] : 0u, RxDist(c, pl)); }
        if (f >= 0 && f != g_rm[s].flag && g_rm[s].flag >= 0 && InterlockedIncrement(&g_rm_flip) <= 200) {   // every enemy flip gets its own line (the dump below is skipped when the player flips on the same tick)
            const int fi2 = RxFileOf(c, RxRow(RxCtrl(c)), now); int ph = -1, bh = -1, md = -1; const uint64_t br = RxBrain(c); if (br) { __try { ph = *(volatile int*)(br + OFF_PHASE); bh = *(volatile int*)(br + OFF_BEH); md = *(volatile int*)(br + OFF_MODE); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
            uint64_t hc = 0, hm = 0; ActorHp(c, &hc, &hm); char b2[200]; int o2 = 0; for (int k = 0; k < g_rm[s].n && o2 < 170; ++k) o2 += snprintf(b2 + o2, sizeof b2 - o2, " %.1fs:0x%X", (double)(int)(now - g_rm[s].t[k]) / 1000.0, g_rm[s].act[k]);
            Log("REALM POOLFLIP enemy %p file %d key %08X: pool flag %d -> %d, act now 0x%X, phase %d beh %d mode %d, HP %llu/%llu, ki %s (%d ms since Ki out), dist %d cm, recent acts:%s", (void*)c, fi2, (fi2 >= 0 && fi2 < RX_NFILES) ? kRxFileKey[fi2] : 0u, g_rm[s].flag, f, act, ph, bh, md, hc, hm, g_rm[s].kiOut ? "OUT" : "ok", g_rm[s].kiT ? (int)(now - g_rm[s].kiT) : -1, RxDist(c, pl), b2); }
        if (f >= 0 && f != g_rm[s].flag) { if (g_rm[s].flag >= 0 && !flips) { why = f ? "ENEMY now stands in a pool" : "ENEMY left a pool"; flips = 1; flipper = c; } g_rm[s].flag = f; }
    }
    for (int q = 0; q < RM_N; ++q) if (g_rm[q].chr) { int f = 0; for (int j = 0; j < n; ++j) if (list[j] == g_rm[q].chr) { f = 1; break; } if (!f) g_rm[q].chr = 0; }
    if (flips && InterlockedIncrement(&g_rm_log) <= 60) RmDump(pl, why, flipper, now);
}

// ---- curse diagnostics (user 2026-12-16 14:53: a grapple still removed the status icon; our cared-bit / suppress-bit re-assert never fired): log every 4-byte change in the character's
// status block around the curse structures, for every cursed enemy (natural or ours), so a grapple shows which field it clears.
static struct { uint64_t chr; uint32_t a[48], b[40]; int have; } g_cd[24]; static volatile LONG g_cd_log; static DWORD g_cd_last;
static __attribute__((noinline)) int CdRead(uint64_t c, uint32_t* a, uint32_t* b, uint32_t* cared) {
    __try { uint64_t st = 0; if (!Rd64(c + 0x3A0, &st) || !st) return 0; memcpy(a, (void*)(st + 0x3100), 48 * 4); memcpy(b, (void*)(st + 0x3760), 40 * 4); *cared = *(volatile uint32_t*)(st + 0x3768 + 0x4C); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void CurseDiagTick(void) {
    if (!g_cfg_cursediag || !g_gr_port) return; const DWORD now = GetTickCount(); if (now - g_cd_last < 50) return; g_cd_last = now;
    const uint64_t pl = PlayerChar(); if (!pl) return;
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, pl)) continue;
        uint32_t a[48], b[40], cared = 0; if (!CdRead(c, a, b, &cared)) continue;
        int s = -1; for (int q = 0; q < 24; ++q) if (g_cd[q].chr == c) { s = q; break; }
        const int cursed = (cared & 0x8000u) != 0;
        if (s < 0) { if (!cursed) continue; for (int q = 0; q < 24; ++q) if (!g_cd[q].chr) { s = q; break; } if (s < 0) continue; g_cd[s].chr = c; memcpy(g_cd[s].a, a, sizeof a); memcpy(g_cd[s].b, b, sizeof b); g_cd[s].have = 1; Log("CURSEDIAG track %p: cared 0x%X (first sight)", (void*)c, cared); { static volatile LONG nDump; if (InterlockedIncrement(&nDump) <= 8) { char d[1500]; int o2 = 0; for (int q = 0; q < 48 && o2 < 1400; ++q) if (a[q]) o2 += snprintf(d + o2, sizeof d - o2, " [+%X]=%X", 0x3100 + 4 * q, a[q]); for (int q = 0; q < 40 && o2 < 1400; ++q) if (b[q]) o2 += snprintf(d + o2, sizeof d - o2, " [+%X]=%X", 0x3760 + 4 * q, b[q]); Log("CURSEDIAG state dump %p (non-zero dwords):%s", (void*)c, d); } } continue; }
        char buf[900]; int o = 0; int nd = 0;
        for (int k = 0; k < 48; ++k) if (a[k] != g_cd[s].a[k] && o < 800) { o += snprintf(buf + o, sizeof buf - o, " [+0x%X %08X>%08X]", 0x3100 + k * 4, g_cd[s].a[k], a[k]); ++nd; }
        for (int k = 0; k < 40; ++k) if (b[k] != g_cd[s].b[k] && o < 800) { o += snprintf(buf + o, sizeof buf - o, " [+0x%X %08X>%08X]", 0x3760 + k * 4, g_cd[s].b[k], b[k]); ++nd; }
        if (nd && InterlockedIncrement(&g_cd_log) <= 300) Log("CURSEDIAG chr %p cared 0x%X: %d change(s):%s", (void*)c, cared, nd, buf);
        memcpy(g_cd[s].a, a, sizeof a); memcpy(g_cd[s].b, b, sizeof b);
    }
    for (int q = 0; q < 24; ++q) if (g_cd[q].chr) { int f = 0; for (int j = 0; j < n; ++j) if (list[j] == g_cd[q].chr) { f = 1; break; } if (!f) g_cd[q].chr = 0; }
}
