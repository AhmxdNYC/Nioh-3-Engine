// deflect_snap.h - memory-compare PROBE for the native deflect flag (2026-12-05). TDF1-4 proved that an enemy forced into the guard RAISE
// act (motion 2080-2084) only BLOCKS when the hit lands, while the player's raise from the guard button deflects. So the game checks
// something besides the act (most likely a guard-press timestamp / counter / flag set by the input path). This probe saves raw memory
// snapshots of the PLAYER around a guard tap and of the ENEMY around a forced raise, for an offline diff:
//   player: phase 0 = the tick before the raise act appeared, 1 = the tick it appeared, 2 = +50 ms (inside the ~12-frame window), 3 = +300 ms (held guard)
//   enemy:  phase 0 = just before MV_FORCE of the raise, 1 = just after, 2 = +50 ms, 3 = +300 ms
// Regions per character: 0 chr (0xB000 bytes), 1 comp [chr+0x3B0] (0x200), 2 ctrl [comp+8] (0x1000), 3 act state [ctrl+0xE8] (0x800),
// 4 status [chr+0x3A0] (0x800, Ki at +0xAC), 5 brain [comp+0x50] (0x1000). Files: <mod dir>\Nioh3DeflectSnap_<P|E><n>_<phase>.bin
// (header "DSNP" v1: who, n, phase, ms since t0, act, motion, then 6 x {u64 base, u32 size}, then the bytes; unreadable pages = 0xCD).
// Console: ds on (arm: 3 player raises + 3 forced enemy raises) | ds evade (2026-12-08: same capture for the PERFECT EVADE: up to 6 player DODGES - motion 1080-1083 / 1090-1098, mix plain dodges
// and dodges into a boss attack - plus 3 enemy dodges forced by the evade hook; tools_ce/diff_evade_snaps.py finds the evade window fields) | ds off.
// POKE (to test a candidate without a rebuild): dp <region 0..5> <offset> <size 1|2|4|8> <value> [holdMs] -> written on the ENEMY right
// after every forced raise (and re-written each tick for holdMs); dp off.
#ifndef DEFLECT_SNAP_H
#include "evade_ai.h"   // EvIsDodgeMotion (ds evade)
#define DEFLECT_SNAP_H
#ifndef RX_PURE_ONLY
enum { DS_NREG = 6, DS_N = 3, DS_TOTAL = 0xB000 + 0x200 + 0x1000 + 0x800 + 0x800 + 0x1000 };
static const uint32_t kDsSize[DS_NREG] = { 0xB000, 0x200, 0x1000, 0x800, 0x800, 0x1000 };
static int g_ds_on, g_ds_np, g_ds_ne, g_ds_evade; enum { DS_NP_EV = 6 };
static uint8_t g_ds_prev[DS_TOTAL]; static uint64_t g_ds_prevBase[DS_NREG]; static uint32_t g_ds_prevAct; static uint16_t g_ds_prevMo; static int g_ds_prevOk;
static struct { uint64_t chr; ULONGLONG t0; int who, n, next; } g_ds_job[2];   // [0] player, [1] enemy: pending phases 2 and 3
static uint32_t g_ds_pact; static uint16_t g_ds_pmo;
static struct { int on, reg, size, holdMs; uint32_t off; uint64_t val; uint64_t chr; ULONGLONG t; } g_dp;
static void DsBases(uint64_t c, uint64_t b[DS_NREG]) {
    uint64_t comp = 0, ctrl = 0, st = 0, ast = 0, brain = 0;
    Rd64(c + 0x3B0, &comp); if (comp) { Rd64(comp + 8, &ctrl); Rd64(comp + 0x50, &brain); }
    if (ctrl) Rd64(ctrl + 0xE8, &ast); Rd64(c + 0x3A0, &st);
    b[0] = c; b[1] = comp; b[2] = ctrl; b[3] = ast; b[4] = st; b[5] = brain;
}
static __attribute__((noinline)) void DsCopyPage(uint8_t* dst, uint64_t src, uint32_t n) { __try { memcpy(dst, (const void*)src, n); } __except (EXCEPTION_EXECUTE_HANDLER) { memset(dst, 0xCD, n); } }
static void DsCopy(uint64_t c, uint8_t* out, uint64_t b[DS_NREG]) {
    DsBases(c, b); uint32_t o = 0;
    for (int r = 0; r < DS_NREG; ++r) {
        for (uint32_t k = 0; k < kDsSize[r]; k += 0x400) { const uint32_t n = kDsSize[r] - k < 0x400 ? kDsSize[r] - k : 0x400; if (b[r]) DsCopyPage(out + o + k, b[r] + k, n); else memset(out + o + k, 0xCD, n); }
        o += kDsSize[r];
    }
}
static void DsActMo(uint64_t c, uint32_t* act, uint16_t* mo) { const uint64_t ctrl = RxCtrl(c), row = ctrl ? RxRow(ctrl) : 0; *act = ctrl ? ActIdOf(ctrl) : 0; *mo = 0; if (row) RxRd16(row + 0x20, mo); }
static void DsWrite(int who, int n, int phase, ULONGLONG ms, uint32_t act, uint16_t mo, const uint64_t b[DS_NREG], const uint8_t* data) {
    char path[320]; snprintf(path, sizeof path, "%s\\Nioh3DeflectSnap_%c%d_%d.bin", g_dir, who ? 'E' : 'P', n, phase);
    FILE* f = fopen(path, "wb"); if (!f) { Log("DSNAP: cannot write %s", path); return; }
    const uint32_t hdr[6] = { 0x504E5344u /* DSNP */, 1u, (uint32_t)who, (uint32_t)n, (uint32_t)phase, (uint32_t)ms };
    fwrite(hdr, sizeof hdr, 1, f); fwrite(&act, 4, 1, f); const uint32_t mo32 = mo; fwrite(&mo32, 4, 1, f);
    for (int r = 0; r < DS_NREG; ++r) { fwrite(&b[r], 8, 1, f); fwrite(&kDsSize[r], 4, 1, f); }
    fwrite(data, DS_TOTAL, 1, f); fclose(f);
    Log("DSNAP: saved %s (act 0x%X motion %u, +%llu ms; chr %p comp %p ctrl %p actstate %p status %p brain %p)", path, act, mo, (unsigned long long)ms,
        (void*)b[0], (void*)b[1], (void*)b[2], (void*)b[3], (void*)b[4], (void*)b[5]);
}
static uint8_t g_ds_buf[DS_TOTAL];
static void DsSnapNow(uint64_t c, int who, int n, int phase, ULONGLONG ms) { uint64_t b[DS_NREG]; uint32_t act; uint16_t mo; DsActMo(c, &act, &mo); DsCopy(c, g_ds_buf, b); DsWrite(who, n, phase, ms, act, mo, b, g_ds_buf); }
static void DsJobs(ULONGLONG now) {
    for (int j = 0; j < 2; ++j) {
        if (!g_ds_job[j].chr || !g_ds_job[j].next) continue;
        const ULONGLONG el = now - g_ds_job[j].t0;
        if (g_ds_job[j].next == 2 && el >= 50) { DsSnapNow(g_ds_job[j].chr, j, g_ds_job[j].n, 2, el); g_ds_job[j].next = 3; }
        else if (g_ds_job[j].next == 3 && el >= 300) { DsSnapNow(g_ds_job[j].chr, j, g_ds_job[j].n, 3, el); g_ds_job[j].next = 0; }
    }
}
static void DpWrite(void) {
    uint64_t b[DS_NREG]; DsBases(g_dp.chr, b); const uint64_t a = b[g_dp.reg] ? b[g_dp.reg] + g_dp.off : 0; if (!a) return;
    __try { if (g_dp.size == 1) *(volatile uint8_t*)a = (uint8_t)g_dp.val; else if (g_dp.size == 2) *(volatile uint16_t*)a = (uint16_t)g_dp.val; else if (g_dp.size == 4) *(volatile uint32_t*)a = (uint32_t)g_dp.val; else *(volatile uint64_t*)a = g_dp.val; }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_dp.chr = 0; Log("DPOKE: write faulted at %p: off", (void*)a); }
}
// player side + pending phases + poke hold, every tick (from DaTick, before its Enable gate)
static __attribute__((noinline)) void DsTick(ULONGLONG now) {
    if (g_dp.on && g_dp.chr && g_dp.holdMs > 0) { if (now - g_dp.t <= (ULONGLONG)g_dp.holdMs) DpWrite(); else g_dp.chr = 0; }
    if (!g_ds_on) return;
    DsJobs(now);
    const uint64_t me = PlayerChar(); if (!me) return;
    uint32_t act; uint16_t mo; DsActMo(me, &act, &mo);
    if (act != g_ds_pact && (g_ds_evade ? EvIsDodgeMotion(mo) : (mo >= 2080 && mo <= 2084)) && g_ds_np < (g_ds_evade ? DS_NP_EV : DS_N) && !g_ds_job[0].next && g_ds_prevOk) {   // the player just entered a guard raise (ds evade: a dodge)
        const int n = g_ds_np++;
        DsWrite(0, n, 0, 0, g_ds_prevAct, g_ds_prevMo, g_ds_prevBase, g_ds_prev);
        DsSnapNow(me, 0, n, 1, 0);
        g_ds_job[0].chr = me; g_ds_job[0].t0 = now; g_ds_job[0].n = n; g_ds_job[0].next = 2;
    }
    g_ds_pact = act; g_ds_pmo = mo;
    DsCopy(me, g_ds_prev, g_ds_prevBase); g_ds_prevAct = act; g_ds_prevMo = mo; g_ds_prevOk = 1;   // rolling copy = "phase 0" of the next raise
}
// enemy side: called by DaTick around the forced raise
static void DsEnemyBefore(uint64_t c) { if (!g_ds_on || g_ds_ne >= DS_N || g_ds_job[1].next) return; DsSnapNow(c, 1, g_ds_ne, 0, 0); }
static void DsEnemyAfter(uint64_t c, ULONGLONG now) {
    if (!g_ds_on || g_ds_ne >= DS_N || g_ds_job[1].next) return;
    const int n = g_ds_ne++; DsSnapNow(c, 1, n, 1, 0); g_ds_job[1].chr = c; g_ds_job[1].t0 = now; g_ds_job[1].n = n; g_ds_job[1].next = 2;
}
static void DsOnForced(uint64_t c, ULONGLONG now) {   // poke after the forced raise
    if (!g_dp.on) return;
    g_dp.chr = c; g_dp.t = now; DpWrite();
    Log("DPOKE: enemy %p region %d +0x%X size %d <- 0x%llX (hold %d ms)", (void*)c, g_dp.reg, g_dp.off, g_dp.size, (unsigned long long)g_dp.val, g_dp.holdMs);
}
static void DsCmd(const char* key) {
    if (!strcmp(key, "on") || !strcmp(key, "evade")) { g_ds_evade = !strcmp(key, "evade"); g_ds_on = 1; g_ds_np = g_ds_ne = 0; memset(g_ds_job, 0, sizeof g_ds_job); g_ds_prevOk = 0; g_ds_pact = 0xFFFFFFFFu; }
    else if (!strcmp(key, "off")) g_ds_on = 0;
    else { Log("CMD ds: unknown key '%s' (on evade off)", key); return; }
    Log("CMD ds %s -> snapshots %s (player %s saved %d/%d, enemy forced raises saved %d/%d), dir %s", key, g_ds_on ? "ARMED" : "off", g_ds_evade ? "dodges" : "raises", g_ds_np, g_ds_evade ? DS_NP_EV : DS_N, g_ds_ne, DS_N, g_dir);
}
static void DpCmd(const char* line) {
    char k[16] = ""; sscanf(line, "%*s %15s", k);
    if (!strcmp(k, "off")) { memset(&g_dp, 0, sizeof g_dp); Log("CMD dp off"); return; }
    int reg = -1, size = 4, hold = 0; unsigned off = 0; unsigned long long val = 0;
    const int n = sscanf(line, "%*s %i %i %i %lli %i", &reg, (int*)&off, &size, (long long*)&val, &hold);
    if (n < 4 || reg < 0 || reg >= DS_NREG || off >= kDsSize[reg] || (size != 1 && size != 2 && size != 4 && size != 8)) { Log("CMD dp: usage dp <region 0..5> <offset> <size 1|2|4|8> <value> [holdMs] | dp off"); return; }
    memset(&g_dp, 0, sizeof g_dp); g_dp.on = 1; g_dp.reg = reg; g_dp.off = off; g_dp.size = size; g_dp.val = val; g_dp.holdMs = hold < 0 ? 0 : hold;
    Log("CMD dp: region %d +0x%X size %d value 0x%llX hold %d ms -> written on the enemy after every forced raise", reg, off, size, val, g_dp.holdMs);
}
#endif
#endif
