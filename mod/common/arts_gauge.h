// arts_gauge.h - the player's Arts Proficiency gauge (the "AP object" inside the status, [character+3A0]): where it is, and keeping it full.
// Combat Colors reads it (is it full?), Training keeps it full in practice. Everything is read out of the game's own code, found by pattern;
// if one place does not look as expected nothing is written. Needs B, Log, Grva; ApgKeep also ap_status_read.h and GrFn.
//
// The AP object (all three known game versions): +10 now, +14 maximum, +28 its character, +38 seconds since the last gain, +40 seconds of AP left.
//   AP tick (v2.02 358D04, 3.00.02 18B918): once +38 reaches the wait time the gauge drains; so +38 = 0 keeps it. While AP is on (status 36D8)
//     +40 counts down and AP ends below 0.
//   Setter 601FC8(gauge, value, quiet): writes "now", never above the maximum. quiet 1 = without the sound and tutorial of a gauge that just got full.
//   Weapon glow: with a full gauge the tick asks the player's controller for test EE, "is any enemy engaged with a character" (v2.02 358EC2). Only
//     then it adds status 3F78 and, with status 480D and the weapon out, starts the glow and sets +44; without it the tick ends the glow itself.
//     ApgGlowTest answers that question with yes for the player while the gauge is kept full, here and in the places of ApgSites.
//   Status 480D is not given and taken by code: its data row has a condition the status tick asks every frame, and condition 328 is the same
//     "is any enemy engaged" (3.00.02 6FB3BC -> 6FB50E, asked from 6FB351). No fight = the row is there but not active (ApgCond).
//   AP itself starts when a strong attack hits with a full gauge, again only if EE says yes (7C3D63); a full gauge also makes the charge
//     instant (AA1043), and AP ends at the next action when EE says no (6FC39C). Without a fight none of it works, so all of them are asked here.
//   AP start (v2.02 1A5F3C7): "+40 = AP length(object)"; the same function is the full length of the HUD's AP countdown.
#ifndef N3_ARTS_GAUGE_H
#define N3_ARTS_GAUGE_H
#define APG_CHAR 0x28
#define APG_GLOW 0x44
static int32_t ApgGauge(void) {  // offset of "now" in the status ("maximum" is 4 behind it), 0 = not found. The game's own "is the gauge full" test names both.
    static int done; static int32_t at; if (done) return at;
    done = 1;
    const uint32_t r = Grva(0x23AA5A1);
    if (r) { __try {
        const uint8_t* p = (const uint8_t*)(B + r); int32_t a, b; memcpy(&a, p + 4, 4); memcpy(&b, p + 11, 4);
        if (p[0] == 0xF3 && p[8] == 0x0F && b == a + 4 && a > 0x10 && a < 0x10000) at = a;
    } __except (EXCEPTION_EXECUTE_HANDLER) { at = 0; } }
    return at;
}
#ifdef N3_ARTS_GAUGE_KEEP
#define APG_FILLED 1   // it was below the maximum
#define APG_WAITING 2  // it will not drain
#define APG_AP_HELD 4  // AP is on and its time is back at the full length
static struct { int state; uint8_t since, left; void (*set)(float*, float, uint8_t); float (*length)(uint8_t*); } g_apg;  // state 0 not looked yet, 1 ok, -1 other code
static int ApgFind(void) {
    if (g_apg.state) return g_apg.state;
    const uint32_t rDrain = Grva(0x358D67), rSet = Grva(0x601FC8), rStart = Grva(0x1A5F3C7); int ok = 0;
    __try {
        // movss xmm0,[obj+since]; comiss xmm0,[obj+wait]; jb; movss xmm1,[obj+max]
        const uint8_t* d = rDrain ? (const uint8_t*)(B + rDrain) : 0;
        // mov byte [rdi],1; call length; movss [obj+left],xmm0
        const uint8_t* s = rStart ? (const uint8_t*)(B + rStart) : 0;
        if (d && s && rSet && ApgGauge() && d[0] == 0xF3 && d[3] == 0x43 && d[14] == 0x4B && d[15] == 0x14 && s[3] == 0xE8 && s[8] == 0xF3 && s[11] == 0x43) {
            int32_t rel; memcpy(&rel, s + 4, 4);
            g_apg.since = d[4]; g_apg.left = s[12];
            g_apg.set = (void (*)(float*, float, uint8_t))(B + rSet); g_apg.length = (float (*)(uint8_t*))(s + 8 + rel); ok = 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    g_apg.state = ok ? 1 : -1;
    Log("ARTS PROFICIENCY gauge: %s (gauge +%X, drain test %X, setter %X, AP start %X)", ok ? "found" : "not found on this game version, nothing is changed", ApgGauge(), rDrain, rSet, rStart);
    return g_apg.state;
}
// The tick's own test, called instead of the game's from that one place. orig = the game's; everybody but the player always gets its answer.
static volatile uint64_t g_apg_ctrl; static volatile LONG g_apg_at; static uint8_t (*g_apg_test)(uint64_t, uint32_t);
#define APG_FRESH_MS 500  // nobody keeps the gauge any more (switched off, left, Training stopped): the game's answer again
static uint8_t ApgGlowTest(uint64_t ctrl, uint32_t id) {
    const uint8_t r = g_apg_test(ctrl, id);
    return r || !ctrl || ctrl != g_apg_ctrl || (DWORD)(GetTickCount() - (DWORD)g_apg_at) >= APG_FRESH_MS ? r : 1;
}
// AP that is on is not ended because no enemy is engaged: while the gauge is kept full or AP is kept on.
static volatile LONG g_apg_holdAt;
static uint8_t ApgEndTest(uint64_t ctrl, uint32_t id) {
    const uint8_t r = ApgGlowTest(ctrl, id);
    return r || !ctrl || ctrl != g_apg_ctrl || (DWORD)(GetTickCount() - (DWORD)g_apg_holdAt) >= APG_FRESH_MS ? r : 1;
}
// The status tick's "does the condition of this row hold". status: +8 its character, +1C its id. Only the player's 480D gets another answer, and
// only for "an enemy is engaged" (328) and "these other statuses are active" (1E96, should 480D hang on one that asks 328).
#define APG_C_ENGAGED 0x328
#define APG_C_STATUS 0x1E96
static volatile uint64_t g_apg_me; static uint8_t (*g_apg_cond)(uint64_t, uint32_t, int32_t, int32_t);
static const uint32_t kApgSeen[4] = {0x480D, 0x3F78, 0x36D8, 0x7011};
static struct { volatile LONG seen; uint32_t cond; int32_t a, b; } g_apg_seen[4];  // for the log: the condition each of them has, 2 = filled
static uint8_t ApgCond(uint64_t status, uint32_t cond, int32_t a, int32_t b) {
    const uint8_t r = g_apg_cond(status, cond, a, b); const uint64_t me = g_apg_me;
    if (!me || !status || *(const uint64_t*)(uintptr_t)(status + 8) != me) return r;
    const uint32_t id = *(const uint32_t*)(uintptr_t)(status + 0x1C);
    for (int i = 0; i < 4; ++i) if (id == kApgSeen[i] && !g_apg_seen[i].seen && !InterlockedCompareExchange(&g_apg_seen[i].seen, 1, 0)) {
        g_apg_seen[i].cond = cond; g_apg_seen[i].a = a; g_apg_seen[i].b = b; InterlockedExchange(&g_apg_seen[i].seen, 2);
    }
    if (r || id != 0x480D || (cond != APG_C_ENGAGED && cond != APG_C_STATUS)) return r;
    return (DWORD)(GetTickCount() - (DWORD)g_apg_at) < APG_FRESH_MS ? 1 : r;
}
// Who the answers are for, from the next question on: the player's character and controller, and which of the two switches run. ctrl 0 = nobody:
// the game's own answer everywhere at once, AP's end included (AP then runs its normal time, or ends at the next action without a fight).
static void ApgAnswer(uint64_t me, uint64_t ctrl, int full, int hold) {
    const LONG now = (LONG)GetTickCount(), old = now - 2 * APG_FRESH_MS;
    if (!me || !ctrl || !(full || hold)) { g_apg_ctrl = 0; g_apg_me = 0; full = hold = 0; }
    InterlockedExchange(&g_apg_at, full ? now : old); InterlockedExchange(&g_apg_holdAt, hold ? now : old);
    if (full || hold) { g_apg_me = me; g_apg_ctrl = ctrl; }
}
static int ApgGlowSiteOk(void) {  // Grva(358EC2) = mov edx,EE; call test; test al,al; je; mov rcx,[obj+28]; mov edx,3F78: the call is at +5
    const uint32_t r = Grva(0x358EC2); const uint8_t* p = r ? (const uint8_t*)(B + r) : 0; int ok = 0;
    __try { ok = p && p[0] == 0xBA && p[1] == 0xEE && p[5] == 0xE8; } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    return ok;
}
// Read only, for the log: which of the glow's conditions hold. The tick's own test and its status lookup (the call right after 3F78) are read
// from the game's code once, before anything is hooked. Returns APG_S_*, -1 = cannot tell.
#define APG_S_READY 1    // status 3F78, the tick adds it when the gauge is full and an enemy is engaged
#define APG_S_480D 2     // status 480D, needed for the glow: active only while its row's condition holds (a fight)
#define APG_S_ENGAGED 4  // the game's own answer to EE
#define APG_S_GLOW 8
#define APG_S_AP 16      // status 36D8: Arts Proficiency is on
static uint64_t (*g_apg_look)(uint64_t, uint32_t);
static int ApgWatchFind(void) {
    static int done; if (done) return done;
    done = -1;
    if (ApgGlowSiteOk() && ApgGauge()) { __try {
        const uint8_t* p = (const uint8_t*)(B + Grva(0x358EC2)); int32_t t, l; memcpy(&t, p + 6, 4); memcpy(&l, p + 28, 4);
        if (p[27] == 0xE8) { g_apg_test = (uint8_t (*)(uint64_t, uint32_t))(p + 10 + t); g_apg_look = (uint64_t (*)(uint64_t, uint32_t))(p + 32 + l); done = 1; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { done = -1; } }
    return done;
}
// The other calls that ask, each found and checked on its own: a missing one is 0 and only that part keeps the game's rule. After ApgWatchFind.
#define APG_AT_START 0   // AP starts
#define APG_AT_END 1     // AP ends because there is no fight
#define APG_AT_CHARGE 2  // the instant charge of a strong attack
#define APG_AT_COND 3    // a status row's condition
#define APG_AT_N 4
static uintptr_t ApgCallTo(const uint8_t* p) { int32_t rel; if (p[0] != 0xE8) return 0; memcpy(&rel, p + 1, 4); return (uintptr_t)p + 5 + rel; }
static void ApgSites(uint8_t* at[APG_AT_N]) {
    const uint32_t rS = Grva(0x1A5F3C7), rE = Grva(0x968A5F), rG = Grva(0x1A59B60), rC = Grva(0xA41FF); const uintptr_t test = (uintptr_t)g_apg_test;
    memset(at, 0, APG_AT_N * sizeof *at); if (!test) return;
    __try {
        // the start: the one EE test right before "mov byte [rdi],1; call length" (24h before it on 2.02, 20h on 3.00)
        for (int d = 0x20; rS && d <= 0x24 && !at[APG_AT_START]; d += 4) { uint8_t* p = (uint8_t*)(B + rS - d); if (ApgCallTo(p) == test) at[APG_AT_START] = p; }
        if (rE && ApgCallTo((uint8_t*)(B + rE + 5)) == test) at[APG_AT_END] = (uint8_t*)(B + rE + 5);
        if (rG && ApgCallTo((uint8_t*)(B + rG + 12)) == test) at[APG_AT_CHARGE] = (uint8_t*)(B + rG + 12);
        if (rC && ApgCallTo((uint8_t*)(B + rC + 18))) at[APG_AT_COND] = (uint8_t*)(B + rC + 18);
    } __except (EXCEPTION_EXECUTE_HANDLER) { memset(at, 0, APG_AT_N * sizeof *at); }
}
static __attribute__((noinline)) int ApgWatch(uint64_t me, float* now, float* max) {  // game thread
    static int bad; int s = 0; if (!me || bad || ApgWatchFind() != 1) return -1;
    __try {
        const uint64_t st = *(const uint64_t*)(uintptr_t)(me + 0x3A0), ai = *(const uint64_t*)(uintptr_t)(me + 0x3B0); if (!st || !ai) return -1;
        const uint8_t* o = (const uint8_t*)(uintptr_t)(st + (uint64_t)ApgGauge() - 0x10); if (*(const uint64_t*)(o + APG_CHAR) != me) return -1;
        *now = *(const float*)(o + 0x10); *max = *(const float*)(o + 0x14);
        s = (g_apg_look(me, 0x3F78) ? APG_S_READY : 0) | (g_apg_look(me, 0x480D) ? APG_S_480D : 0) | (g_apg_test(ai, 0xEE) ? APG_S_ENGAGED : 0) | (o[APG_GLOW] ? APG_S_GLOW : 0) | (g_apg_look(me, 0x36D8) ? APG_S_AP : 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) { bad = 1; Log("ARTS PROFICIENCY glow watch: fault %08lX, stopped", GetExceptionCode()); return -1; }
    return s;
}
static int ApgGlowing(uint64_t me) {  // 1 = the game says the weapon glow runs
    const int32_t at = ApgGauge(); int on = 0;
    __try { const uint64_t st = me && at ? *(const uint64_t*)(uintptr_t)(me + 0x3A0) : 0; on = st && *(const uint8_t*)(uintptr_t)(st + (uint64_t)at - 0x10 + APG_GLOW) == 1; } __except (EXCEPTION_EXECUTE_HANDLER) { on = 0; }
    return on;
}
// Game thread, a few times a second. full: the gauge is at its maximum and does not drain. hold: while AP is on its time does not run out.
// Not called any more = the game goes on by itself: the gauge drains after its normal wait, AP ends after its normal time. Returns APG_*, -1 = cannot.
static __attribute__((noinline)) int ApgKeep(uint64_t me, int full, int hold) {
    if (ApgFind() != 1) return -1;
    int r = 0;
    __try {
        const uint64_t st = me ? *(const uint64_t*)(uintptr_t)(me + 0x3A0) : 0; if (!st) return 0;
        uint8_t* const o = (uint8_t*)(uintptr_t)(st + (uint64_t)ApgGauge() - 0x10); float* const g = (float*)(o + 0x10);
        if (*(const uint64_t*)(o + APG_CHAR) != me || !(g[1] > 0.f && g[1] < 1e6f)) return 0;  // not (yet) the object we know
        if (full) {
            *(float*)(o + g_apg.since) = 0.f; r |= APG_WAITING;
            if (g[0] < g[1]) { g_apg.set(g, g[1], 1); r |= APG_FILLED; }
        }
        if (hold && ApCodeOk() && ((uint64_t (*)(uint64_t, uint32_t))GrFn(0x357818))(me, 0x36D8)) {
            const float len = g_apg.length(o);
            if (len > 0.f && len < 3600.f && *(const float*)(o + g_apg.left) >= 0.f) { *(float*)(o + g_apg.left) = len; r |= APG_AP_HELD; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_apg.state = -1; Log("ARTS PROFICIENCY gauge: fault %08lX, not touched again", GetExceptionCode()); return -1; }
    return r;
}
#endif
#endif
