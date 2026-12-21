// vanishdiag.h - d69 (user 16:43: a red-named Revenant / Master add "visibly disappeared mid run" without being hit; log: spawned 16:41:08.966, last seen 16:41:22.466, gone 16:41:22.518 = 13.5 s, HP full a second before, no
// mission reload, no Despawn call of ours). The game's delete path is not ported to v3.00.01, so instead of guessing the cause this keeps a 1 s ring of snapshots (actor 0..0xFFF, actor 0xA800..0xAFFF, state [actor+0x3A0] 0x3000..0x38FF)
// of every mod-spawned team-1 actor and, when one leaves the actor table with HP > 0, logs the dwords that were stable for ~0.3 s and then changed in the last frames ("late flips") + the last HP samples. No game writes.
#pragma once
static int g_cfg_vanishdiag;   // dev ini [Debug] VanishDiag (developer only, default 0): snapshots + the actor-delete hook
#define VD_N 6
#define VD_RING 32
#define VD_R1 0x1000
#define VD_R2 0x800
#define VD_R3 0x900
#define VD_SZ (VD_R1 + VD_R2 + VD_R3)
static struct { uint64_t a; uint32_t ch; float sp[3]; DWORD t0, tl; int n; uint64_t hp[VD_RING]; uint8_t buf[VD_RING][VD_SZ]; } g_vd[VD_N];
static volatile LONG g_vd_logged;
// respawn watch (user 16:53: "could it be a chain that respawns the boss at its original spawn point?"): after a vanish, for 90 s every actor that was NOT in the table at the vanish moment is logged with its char id (+0x2B8),
// position and distance to the vanished boss's spawn point / last position; a same-char-id actor is flagged "SAME TYPE".
static uint64_t g_vdw_known[1024]; static int g_vdw_n; static DWORD g_vdw_until; static uint32_t g_vdw_ch; static float g_vdw_sp[3], g_vdw_last[3]; static int g_vdw_logs;
static __attribute__((noinline)) int VdSnap(uint64_t a, uint8_t* o) {
    __try { memcpy(o, (const void*)a, VD_R1); memcpy(o + VD_R1, (const void*)(a + 0xA800), VD_R2); uint64_t st = 0; if (!Rd64(a + 0x3A0, &st) || !st) memset(o + VD_R1 + VD_R2, 0, VD_R3); else memcpy(o + VD_R1 + VD_R2, (const void*)(st + 0x3000), VD_R3); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void VdName(int off, char* s, size_t n) { if (off < VD_R1) snprintf(s, n, "actor+0x%X", off); else if (off < VD_R1 + VD_R2) snprintf(s, n, "actor+0x%X", 0xA800 + off - VD_R1); else snprintf(s, n, "state+0x%X", 0x3000 + off - VD_R1 - VD_R2); }
static void VdWatchStart(int s, DWORD now) {
    uint64_t cur[1024]; const int nc = Actors(cur, 1024); g_vdw_n = nc < 1024 ? nc : 1024; memcpy(g_vdw_known, cur, (size_t)g_vdw_n * 8); g_vdw_until = now + 90000; g_vdw_ch = g_vd[s].ch; g_vdw_logs = 0; memcpy(g_vdw_sp, g_vd[s].sp, sizeof g_vdw_sp);
    const int k = g_vd[s].n ? (g_vd[s].n - 1) % VD_RING : 0; float lp[3] = {0, 0, 0}; if (g_vd[s].n) for (int q = 0; q < 3; ++q) memcpy(&lp[q], &g_vd[s].buf[k][0x110 + 4 * q], 4); memcpy(g_vdw_last, lp, sizeof lp);
    float pp[4] = {0, 0, 0, 0}; PlayerPos(pp);
    Log("VANISH %p char id %u: spawned at %.0f %.0f %.0f, last seen at %.0f %.0f %.0f (%.1f m from the spawn point), player at %.0f %.0f %.0f (%.1f m); respawn watch 90 s armed, %d actors known", (void*)g_vd[s].a, g_vd[s].ch, g_vd[s].sp[0], g_vd[s].sp[1], g_vd[s].sp[2], lp[0], lp[1], lp[2],
        sqrtf((lp[0] - g_vd[s].sp[0]) * (lp[0] - g_vd[s].sp[0]) + (lp[2] - g_vd[s].sp[2]) * (lp[2] - g_vd[s].sp[2])) / 100.0f, pp[0], pp[1], pp[2], sqrtf((lp[0] - pp[0]) * (lp[0] - pp[0]) + (lp[2] - pp[2]) * (lp[2] - pp[2])) / 100.0f, g_vdw_n);
}
static void VdWatchTick(DWORD now) {
    if (!g_vdw_until) return; if ((int)(now - g_vdw_until) > 0) { g_vdw_until = 0; Log("VANISH respawn watch over (%d new actors logged)", g_vdw_logs); return; }
    uint64_t cur[1024]; const int nc = Actors(cur, 1024);
    for (int i = 0; i < nc; ++i) { int known = 0; for (int j = 0; j < g_vdw_n; ++j) if (g_vdw_known[j] == cur[i]) { known = 1; break; } if (known) continue; if (g_vdw_n < 1024) g_vdw_known[g_vdw_n++] = cur[i];
        uint32_t ch = 0; float p[3] = {0, 0, 0}; RxRd32(cur[i] + 0x2B8, &ch); for (int q = 0; q < 3; ++q) RxRdF(cur[i] + 0x110 + 4 * q, &p[q]);
        if (g_vdw_logs < 30) { ++g_vdw_logs; Log("VANISH watch: new actor %p char id %u team %d at %.0f %.0f %.0f (%.1f m from the vanished boss's spawn point, %.1f m from its last position)%s", (void*)cur[i], ch, ActorTeam(cur[i]), p[0], p[1], p[2],
            sqrtf((p[0] - g_vdw_sp[0]) * (p[0] - g_vdw_sp[0]) + (p[2] - g_vdw_sp[2]) * (p[2] - g_vdw_sp[2])) / 100.0f, sqrtf((p[0] - g_vdw_last[0]) * (p[0] - g_vdw_last[0]) + (p[2] - g_vdw_last[2]) * (p[2] - g_vdw_last[2])) / 100.0f, (ch && ch == g_vdw_ch) ? "  *** SAME TYPE AS THE VANISHED BOSS ***" : ""); } }
}
static void VdReport(int s, DWORD now) {
    VdWatchStart(s, now);
    const int n = g_vd[s].n; if (n < 4) { Log("VANISH %p: left the actor table %lu ms after tracking began (too short for a diff)", (void*)g_vd[s].a, (unsigned long)(now - g_vd[s].t0)); return; }
    const int L = (n - 1) % VD_RING, P = (n - 2) % VD_RING; const uint64_t hl = g_vd[s].hp[L];
    Log("VANISH %p: left the actor table %.1f s after it was spawned, last HP %llu (%s), last 6 HP samples %llu %llu %llu %llu %llu %llu", (void*)g_vd[s].a, (now - g_vd[s].t0) / 1000.0, (unsigned long long)hl, hl ? "ALIVE - removed by the game" : "dead",
        (unsigned long long)g_vd[s].hp[(n - 6 + 64) % VD_RING], (unsigned long long)g_vd[s].hp[(n - 5 + 64) % VD_RING], (unsigned long long)g_vd[s].hp[(n - 4 + 64) % VD_RING], (unsigned long long)g_vd[s].hp[(n - 3 + 64) % VD_RING], (unsigned long long)g_vd[s].hp[P], (unsigned long long)hl);
    if (!hl) return;
    int shown = 0, span = n >= 12 ? 10 : n - 2;
    for (int o = 0; o + 4 <= VD_SZ && shown < 40; o += 4) { const uint32_t vl = *(uint32_t*)&g_vd[s].buf[L][o]; int stable = 1; const uint32_t vo = *(uint32_t*)&g_vd[s].buf[(n - 2 - span + 64) % VD_RING][o];
        for (int q = 2; q <= span + 1 && stable; ++q) if (*(uint32_t*)&g_vd[s].buf[(n - q + 64) % VD_RING][o] != vo) stable = 0;
        if (stable && vl != vo) { char nm[40]; VdName(o, nm, sizeof nm); Log("VANISH %p late flip %s: 0x%08X -> 0x%08X", (void*)g_vd[s].a, nm, vo, vl); ++shown; } }
    if (!shown) Log("VANISH %p: no dword in the snapshotted ranges changed in the final frames (removal was a plain delete, no flag set first)", (void*)g_vd[s].a);
}

// d72 (user 17:23: "hook it in, we need to identify the demon slayer despawn"): hook of the game's actor delete funnel at image RVA 0x158CD8
// (v3.00.01; Character delete = wrapper 0x158CA8 and 6 direct callers all end here, rcx = manager+0xB98, rdx = actor). When the actor is one we
// track (a mod-spawned team-1 actor) the log gets the full call stack (exe RVAs / module+offset) of whoever deletes it, so the vanish names its cause.
static void* g_dl_orig; static volatile LONG g_dl_logs, g_dl_all;
static void DlWhere(uint64_t a, char* o, size_t n) {
    HMODULE m = 0; char nm[64] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)a, &m) && m) { char full[MAX_PATH] = ""; GetModuleFileNameA(m, full, sizeof full); const char* b = strrchr(full, '\\'); snprintf(nm, sizeof nm, "%s", b ? b + 1 : full); }
    else m = 0;
    snprintf(o, n, "%s+0x%llX", nm, (unsigned long long)(m ? a - (uint64_t)m : a));
}
static void DlDetour(uint64_t mgr, uint64_t actor) {
    int tracked = 0; for (int i = 0; i < VD_N; ++i) if (g_vd[i].a == actor && actor) tracked = 1;
    if (tracked || (InterlockedIncrement(&g_dl_all) <= 60 && actor && ActorTeam(actor) != 0)) {
        if (InterlockedIncrement(&g_dl_logs) <= 80) {
            void* fr[16]; const USHORT nf = RtlCaptureStackBackTrace(0, 16, fr, 0); char line[1200]; int p = 0; line[0] = 0;
            for (USHORT k = 0; k < nf && p < 1100; ++k) { char w[100]; DlWhere((uint64_t)fr[k], w, sizeof w); p += snprintf(line + p, sizeof line - (size_t)p, "%s%s", k ? " < " : "", w); }
            uint32_t ch = 0; float pos[3] = {0, 0, 0}; RxRd32(actor + 0x2B8, &ch); for (int q = 0; q < 3; ++q) RxRdF(actor + 0x110 + 4 * q, &pos[q]);
            Log("DELETE %s actor %p (team %d, at %.0f %.0f %.0f) thread %lu called by: %s", tracked ? "TRACKED" : "other team-1", (void*)actor, actor ? ActorTeam(actor) : -1, pos[0], pos[1], pos[2], (unsigned long)GetCurrentThreadId(), line);
        }
    }
    ((void (*)(uint64_t, uint64_t))g_dl_orig)(mgr, actor);
}
static void DlInstall(void) {
    static int done; if (done) return; done = 1;
    uint8_t* site = (uint8_t*)(B + Gv(0x158CD8)); static const uint8_t pro[14] = {0x48, 0x85, 0xD2, 0x0F, 0x84, 0xC2, 0x00, 0x00, 0x00, 0x48, 0x89, 0x5C, 0x24, 0x08};
    if (memcmp(site, pro, 14)) { Log("DELETE hook: prologue at 158CD8 differs (other game build), not hooked"); return; }
    uint8_t* tr = (uint8_t*)VirtualAlloc(0, 128, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!tr) { Log("DELETE hook: trampoline allocation failed"); return; }
    int p = 0; const uint8_t a[] = {0x48, 0x85, 0xD2, 0x75, 0x0E}; memcpy(tr + p, a, sizeof a); p += (int)sizeof a;   /* test rdx,rdx; jne L1 */
    const uint8_t j[] = {0xFF, 0x25, 0, 0, 0, 0}; uint64_t t1 = (uint64_t)site + 9 + 0xC2;
    memcpy(tr + p, j, 6); p += 6; memcpy(tr + p, &t1, 8); p += 8;                       /* null actor path: the original je target */
    const uint8_t m[] = {0x48, 0x89, 0x5C, 0x24, 0x08}; memcpy(tr + p, m, sizeof m); p += (int)sizeof m;   /* L1: mov [rsp+8], rbx */
    uint64_t t2 = (uint64_t)site + 14; memcpy(tr + p, j, 6); p += 6; memcpy(tr + p, &t2, 8); p += 8;
    FlushInstructionCache(GetCurrentProcess(), tr, 128); g_dl_orig = tr;
    DWORD old; if (!VirtualProtect(site, 14, PAGE_EXECUTE_READWRITE, &old)) { Log("DELETE hook: protection failed"); return; }
    uint8_t patch[14]; patch[0] = 0x48; patch[1] = 0xB8; uint64_t d = (uint64_t)DlDetour; memcpy(patch + 2, &d, 8); patch[10] = 0xFF; patch[11] = 0xE0; patch[12] = 0x90; patch[13] = 0x90;
    memcpy(site, patch, 14); VirtualProtect(site, 14, old, &old); FlushInstructionCache(GetCurrentProcess(), site, 14);
    Log("DELETE hook installed at image 158CD8 (actor delete funnel): deletes of tracked spawns log their call stack");
}
static void VdTick(void) {
    if (!g_cfg_vanishdiag) return;
    DlInstall();
    static DWORD last; const DWORD now = GetTickCount(); if (now - last < 33) return; last = now; VdWatchTick(now);
    uint64_t cur[1024]; int nc = -1;
    for (int i = 0; i < g_nsp; ++i) { const uint64_t a = g_sp_actor[i]; if (!a || ActorTeam(a) == 0) continue; int have = 0, fr = -1; for (int s = 0; s < VD_N; ++s) { if (g_vd[s].a == a) have = 1; else if (!g_vd[s].a && fr < 0) fr = s; }
        if (!have && fr >= 0) { memset(&g_vd[fr], 0, offsetof(__typeof__(g_vd[0]), buf)); g_vd[fr].a = a; g_vd[fr].t0 = now; RxRd32(a + 0x2B8, &g_vd[fr].ch); for (int q = 0; q < 3; ++q) RxRdF(a + 0x110 + 4 * q, &g_vd[fr].sp[q]); } }
    for (int s = 0; s < VD_N; ++s) { const uint64_t a = g_vd[s].a; if (!a) continue; if (nc < 0) nc = Actors(cur, 1024); int f = 0; for (int i = 0; i < nc; ++i) if (cur[i] == a) { f = 1; break; }
        if (!f) { if (InterlockedIncrement(&g_vd_logged) <= 16) VdReport(s, now); g_vd[s].a = 0; continue; }
        uint64_t hc = 0, hm = 0; ActorHp(a, &hc, &hm); const int k = g_vd[s].n % VD_RING; if (VdSnap(a, g_vd[s].buf[k])) { g_vd[s].hp[k] = hc; ++g_vd[s].n; } }
}
