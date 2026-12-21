// flank.h - enemies spread around the player and close in (user 2026-12-04: "whatever enemy the player is fighting, everyone else should try to flank the
// player evenly and close in"; magnet types (Oni-bi) just close in). SIGNED OFF (DESIGN_VISION 8): `[Flank] Enable 1`, `MoveId 20052`, running in game.
// (This comment was stale "EXPERIMENTAL, default OFF, never run in game" until the 2026-12-08 small-issues pass - fixed to match reality.)
// Planner (pure, tests/flank_test.c): the enemies within reach have an angle around the player; evenly spaced slots are laid out from the first enemy; spare
// (idle, not attacking, not in hit-stun) enemies are assigned the nearest free slot. Mover: only when [Flank] MoveId is set (a locomotion / side-step move id of the
// enemy's own file); the enemy is turned toward its slot point (instant yaw write, proven) and the move is forced, at most every StepMs. With MoveId = 0 the
// module only LOGS what it would do ("FLANK plan"), which is the first test. "fk try <id>" forces one move id on the nearest spare enemy so the walk id can be found.
#ifndef FLANK_H
#define FLANK_H
#include <stdint.h>
#include <math.h>
#include "force_lock.h"   // FrcOwned/FrcClaim - shared priority lock vs deflect/punish/squad/pressure (2026-12-07)
enum { FK_MAX = 12 };
static float FkNorm(float a) { while (a < 0) a += 360.0f; while (a >= 360.0f) a -= 360.0f; return a; }
static float FkDiff(float a, float b) { float d = fabsf(FkNorm(a) - FkNorm(b)); return d > 180.0f ? 360.0f - d : d; }   // 0..180
// angle (deg, 0..360) of point (ex,ez) around the player (px,pz); same yaw convention as the rest of the mod: atan2(dx, dz)
static float FkAngle(float px, float pz, float ex, float ez) { return FkNorm(atan2f(ex - px, ez - pz) * 57.2957795f); }
// n enemies at angles a[]; spare[i] = may be moved. Output slot[i] = target angle for each spare enemy (else its own angle). Slots start at the first non-spare enemy
// (the one fighting you), or at a[0], spaced 360/n; each spare takes the nearest slot that is still free (greedy by smallest error first).
static void FkPlan(const float* a, const uint8_t* spare, int n, float* slot) {
    if (n <= 0) return; if (n > FK_MAX) n = FK_MAX;
    int first = 0; for (int i = 0; i < n; ++i) if (!spare[i]) { first = i; break; }
    float s[FK_MAX]; uint8_t used[FK_MAX] = {0};
    for (int k = 0; k < n; ++k) s[k] = FkNorm(a[first] + 360.0f * (float)k / (float)n);
    for (int i = 0; i < n; ++i) slot[i] = a[i];
    // fixed (non-spare) enemies occupy their nearest slot first
    for (int i = 0; i < n; ++i) if (!spare[i]) { int b = 0; float be = 1e9f; for (int k = 0; k < n; ++k) { const float e = FkDiff(a[i], s[k]); if (!used[k] && e < be) { be = e; b = k; } } used[b] = 1; }
    uint8_t done[FK_MAX] = {0};
    for (;;) {
        int bi = -1, bk = -1; float be = 1e9f;
        for (int i = 0; i < n; ++i) { if (!spare[i] || done[i]) continue; for (int k = 0; k < n; ++k) { if (used[k]) continue; const float e = FkDiff(a[i], s[k]); if (e < be) { be = e; bi = i; bk = k; } } }
        if (bi < 0) break; done[bi] = 1; used[bk] = 1; slot[bi] = s[bk];
    }
}
// ---- 2026-12-05 sector planner (user design): the enemy the player fights (ref bearing) holds the FRONT; the next enemies take the SIDES, then BEHIND;
// with more enemies than sectors the pass repeats (capacity +1). Priority per spare enemy: front, its own nearer side, the other side, back.
// Spare enemies are served in order of how close they already are to the front, fixed (attacking) enemies occupy their nearest sector first.
// rel angle = world bearing minus ref (0 = front, 90 = one side, 180 = back, 270 = other side). Output slot[i] = world bearing for each spare enemy.
static int FkSectorOf(float rel) { const float r = FkNorm(rel); return (r < 45.0f || r >= 315.0f) ? 0 : r < 135.0f ? 1 : r < 225.0f ? 3 : 2; }   // 0 front, 1 side A (+90), 2 side B (270), 3 back
// prevSector[i] (optional, pass 0 to skip): the sector (0-3, or -1 unknown) this enemy held last tick, from the CALLER's own per-enemy memory
// (flank.h's g_fk[].sector) - fixes "slots not sticky" (2026-12-08 TODO E): without this, a tiny angle/distance jitter between ticks can change
// which enemy gets served first in the loop below, flipping two enemies' sectors even though neither actually moved meaningfully. An enemy keeps
// its previous sector as long as that sector isn't already holding more than its fair share this tick (ceil(n/4)); outSector[i] (optional) gets
// the sector finally assigned, for the caller to remember for next tick.
static void FkPlanSectors(const float* a, const uint8_t* spare, int n, float ref, float* slot, const int* prevSector, int* outSector) {
    if (n <= 0) return; if (n > FK_MAX) n = FK_MAX;
    static const float kCenter[4] = {0.0f, 90.0f, 270.0f, 180.0f};
    int used[4] = {0, 0, 0, 0}; uint8_t done[FK_MAX] = {0};
    const int fairShare = (n + 3) / 4;
    for (int i = 0; i < n; ++i) slot[i] = a[i];
    for (int i = 0; i < n; ++i) if (outSector) outSector[i] = -1;
    for (int i = 0; i < n; ++i) if (!spare[i]) { const int s = FkSectorOf(a[i] - ref); ++used[s]; done[i] = 1; if (outSector) outSector[i] = s; }
    for (int left = 0; left < n; ++left) {
        int bi = -1; float bd = 1e9f;
        for (int i = 0; i < n; ++i) if (!done[i]) { const float d = FkDiff(a[i], ref); if (d < bd) { bd = d; bi = i; } }
        if (bi < 0) break;
        done[bi] = 1;
        const float rel = FkNorm(a[bi] - ref); const int sideA = rel < 180.0f;   // nearer side first
        const int order[4] = {0, sideA ? 1 : 2, sideA ? 2 : 1, 3};
        int pick = -1;
        if (prevSector && prevSector[bi] >= 0 && prevSector[bi] < 4 && used[prevSector[bi]] < fairShare) pick = prevSector[bi];   // keep last tick's sector if it still has room
        if (pick < 0) for (int cap = 1; cap <= FK_MAX && pick < 0; ++cap) for (int k = 0; k < 4; ++k) if (used[order[k]] < cap) { pick = order[k]; break; }
        if (outSector) outSector[bi] = pick;
        ++used[pick];
        // an enemy already inside the sector it picked keeps its own bearing (no shuffling inside a sector)
        slot[bi] = FkSectorOf(rel) == pick ? a[bi] : FkNorm(ref + kCenter[pick]);
    }
}
// 2026-12-07 user: an enemy must NEVER cross past the player to reach a slot on the other side (it destroys the illusion). The old step aimed straight at the slot point,
// a chord that cuts through / right past the player when the slot is far round. Now every step is an ARC step: at most maxStep degrees along the SHORT arc round the
// player, at a radius that never goes inside the ring, raised to go OUTSIDE any other enemy standing on that arc (round him, not through him).
static float FkSigned(float from, float to) { float d = FkNorm(to) - FkNorm(from); if (d > 180.0f) d -= 360.0f; if (d < -180.0f) d += 360.0f; return d; }
static void FkArcStep(float a, float slot, int d, int ring, int maxStep, const float* oa, const int* od, int n, int self, float* outAng, float* outR) {
    float sd = FkSigned(a, slot), st = sd > (float)maxStep ? (float)maxStep : sd < -(float)maxStep ? -(float)maxStep : sd;
    float r = d > ring ? (float)(d + ring) / 2.0f : (float)ring;
    for (int j = 0; j < n; ++j) { if (j == self) continue; const float oj = FkSigned(a, oa[j]);
        if (((st >= 0.0f && oj > -8.0f && oj <= st + 8.0f) || (st < 0.0f && oj < 8.0f && oj >= st - 8.0f)) && fabsf((float)od[j] - r) < 170.0f && (float)od[j] + 170.0f > r) r = (float)od[j] + 170.0f; }
    *outAng = FkNorm(a + st); *outR = r;
}
// should this spare enemy move? error to its slot above errDeg, still farther than minCm from the player (does not walk into a melee), not too far to matter (maxCm)
static int FkWants(float angle, float slot, int distCm, int errDeg, int minCm, int maxCm) { return FkDiff(angle, slot) >= (float)errDeg && distCm >= minCm && distCm <= maxCm; }
// the point an enemy should walk to: player + r cm at angle (deg)
static void FkPoint(float px, float pz, float angDeg, float rCm, float* ox, float* oz) { const float a = angDeg * 0.0174532925f; *ox = px + sinf(a) * rCm; *oz = pz + cosf(a) * rCm; }
#ifndef RX_PURE_ONLY
static int ElFindChr(uint32_t chr);   // elite.h (later in the unit)
static int g_fk_motion = 1080;   /* d152 [Flank] MoveMotion */
static int g_fk_on, g_fk_log = 1, g_fk_move, g_fk_step = 2000, g_fk_busymin = 2, g_fk_err = 40, g_fk_min = 450, g_fk_max = 1500, g_fk_ring = 350, g_fk_magnets = 1, g_fk_nlog;
static struct { uint64_t chr, lastT, winT, pauseT; int steps; float err0; int sector; } g_fk[FK_MAX * 3];
static volatile LONG g_fk_n_plan, g_fk_n_move, g_fk_n_fault;
static void FkLog(const char* fmt, ...) { if (!g_fk_log || g_fk_nlog >= 1200) return; ++g_fk_nlog; char m[400]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("FLANK %s", m); }
static void FkLoadIni(const char* ini) {
    g_fk_on = GetPrivateProfileIntA("Flank", "Enable", 0, ini) != 0; g_fk_log = GetPrivateProfileIntA("Flank", "Log", 1, ini) != 0;
    g_fk_move = (int)GetPrivateProfileIntA("Flank", "MoveId", 0, ini); g_fk_motion = (int)GetPrivateProfileIntA("Flank", "MoveMotion", 1080, ini); g_fk_step = EcClamp((int)GetPrivateProfileIntA("Flank", "StepMs", 2000, ini), 200, 5000); g_fk_busymin = EcClamp((int)GetPrivateProfileIntA("Flank", "BusyMin", 2, ini), 0, 6);
    g_fk_err = EcClamp((int)GetPrivateProfileIntA("Flank", "ErrDeg", 40, ini), 15, 120); g_fk_min = EcClamp((int)GetPrivateProfileIntA("Flank", "MinCm", 450, ini), 100, 2000);
    g_fk_max = EcClamp((int)GetPrivateProfileIntA("Flank", "MaxCm", 1500, ini), 300, 4000); g_fk_ring = EcClamp((int)GetPrivateProfileIntA("Flank", "RingCm", 350, ini), 150, 1500);
    Log("FLANK ini: Enable %d, MoveId 0x%X (%s), step %d ms, move when > %d deg off its slot, %d..%d cm from you, ring %d cm", g_fk_on, g_fk_move, g_fk_move ? "forces it" : "LOG ONLY", g_fk_step, g_fk_err, g_fk_min, g_fk_max, g_fk_ring);
}
static int FkSlotOf(uint64_t c, uint64_t now) {
    int fr = -1, old = 0;
    for (int i = 0; i < FK_MAX * 3; ++i) { if (g_fk[i].chr == c) return i; if (!g_fk[i].chr && fr < 0) fr = i; if (g_fk[i].lastT < g_fk[old].lastT) old = i; }
    const int k = fr >= 0 ? fr : old; g_fk[k].chr = c; g_fk[k].lastT = 0; g_fk[k].winT = g_fk[k].pauseT = 0; g_fk[k].steps = 0; g_fk[k].sector = -1; (void)now; return k;
}
static __attribute__((noinline)) void FkTurnTo(uint64_t a, float tx, float tz) {   // instant yaw write toward a world point (the native matrix builder, as AgDrillFace)
    uint64_t b01 = 0, b23 = 0; if (!Rd64(a + 0x110, &b01) || !Rd64(a + 0x118, &b23)) return;
    float b[4]; memcpy(b, &b01, 8); memcpy(b + 2, &b23, 8);
    const float dx = tx - b[0], dz = tz - b[2]; if (dx * dx + dz * dz < 1.0f) return;
    const float yaw = atan2f(dx, dz) * 57.2957795f;
    __attribute__((aligned(16))) float m[16];
    __try { ((void* (*)(float*, float))(B + Grva(0x5ECE50)))(m, yaw * 0.0174532925f); memcpy((void*)(a + 0x120), m, sizeof m); } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_fk_n_fault); }
}
// d152 (2026-12-19 test pass): MoveId is a FILE-LOCAL row id. 0x4E54 is the side-step (motion 1080) only in the katana file it was found in
// (TF2a); FLANK forced it on every enemy, so other files played whatever their row 4E54 is - on the sword ninja the held bow-aim loop (motion 5215:
// the "bow aimed like a gun", 18:46:35 log), on a crow file a crow move. Now the row is looked up in the enemy's own table first (ctrl+E8 -> node
// +30 = table, lookup at +1E8 / count +1F0, row at node +20, motion row +20, item flag row +1D bit 0) and forced only when its motion is
// [Flank] MoveMotion (1080; 0 = no check) and it is no item row. One log line per table that is skipped.
static int FkRowOk(uint64_t ctrl, uint32_t id) {
    if (g_fk_motion <= 0) return 1;
    uint64_t node = 0, desc = 0, look = 0, nd = 0, rw = 0; uint32_t n = 0, v = 0; uint16_t mo = 0; uint8_t f1d = 0;
    if (!Rd64(ctrl + 0xE8, &node) || !node || !Rd64(node + 0x30, &desc) || !desc) return 0;
    if (!Rd64(desc + 0x1E8, &look) || !look || !RxRd32(desc + 0x1F0, &n) || n > 4000) return 0;
    for (uint32_t i = 0; i < n; ++i) { uint64_t x = 0; if (Rd64(look + (uint64_t)i * 8, &x) && x && RxRd32(x, &v) && (v & 0xFFFF) == (id & 0xFFFF)) { nd = x; break; } }
    int ok = 0;
    if (nd && Rd64(nd + 0x20, &rw) && rw && RxRd16(rw + 0x20, &mo)) { __try { f1d = *(volatile uint8_t*)(rw + 0x1D); } __except (EXCEPTION_EXECUTE_HANDLER) { f1d = 1; } ok = mo == (uint16_t)g_fk_motion && !(f1d & 1); }
    static uint64_t seen[64]; static int ns; int dup = 0; for (int i = 0; i < ns; ++i) dup |= seen[i] == desc;
    if (!dup && ns < 64) { seen[ns++] = desc; Log("FLANK table %p: row 0x%X %s (motion %u, +1D %02X) -> %s", (void*)desc, id, nd ? "found" : "missing", (unsigned)mo, f1d, ok ? "flank steps allowed" : "this enemy type is never flank-forced"); }
    return ok;
}
static __attribute__((noinline)) int FkForce(uint64_t c, uint32_t id) {
    const uint64_t ctrl = RxCtrl(c); if (!ctrl || !id) return 0; int ok = 1;
    __try { MV_PREFORCE(ctrl); MV_FORCE(ctrl, id); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; InterlockedIncrement(&g_fk_n_fault); }
    return ok;
}
// ---- fk goto: PROBE of the game's own "go to this position" message (SetAlgoTargetPosition body, FINDINGS 2026-12-05 17:50). Placed enemies only (needs the placement wrapper = entry).
static int FkProto(uint64_t rva, const char* hex) { const uint8_t* f = (const uint8_t*)(B + Grva((uint32_t)rva)); for (int i = 0; hex[i] && hex[i + 1]; i += 2) { char t[3] = {hex[i], hex[i + 1], 0}; if (f[i / 2] != (uint8_t)strtoul(t, 0, 16)) return 0; } return 1; }
static uint64_t FkEntryOf(uint64_t actor) {   // placement registry [[0x45B9E40]+0x48]: 16-byte entries (id, wrapper); wrapper[0] = actor
    uint64_t w = 0;
    __try {
        uint64_t cm = 0, c0 = 0; Rd64(B + Grva(0x45B9E40), &cm); if (!cm) return 0; Rd64(cm, &c0); if (!c0) return 0;
        uint64_t* reg = *(uint64_t**)(c0 + 0x48); if (!reg) return 0;
        const uint64_t arr = reg[0], cnt = reg[1];
        for (uint64_t i = 0; i < cnt && i < 20000; ++i) { const uint64_t ww = *(uint64_t*)(arr + i * 16 + 8); uint64_t a0 = 0; if (ww && Rd64(ww, &a0) && a0 == actor) { w = ww; break; } }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return w;
}
static __attribute__((noinline)) int FkSendGoto(uint64_t entry, float x, float y, float z) {
    if (!FkProto(0x2385E64, "40534883ec404c894c2420") || !FkProto(0x66BBF4, "48895c240848896c2410") || !FkProto(0x23BB06C, "4883ec28488b4908")) { Log("CMD fk goto: a native prologue differs - refusing (fail closed)"); return 0; }
    __attribute__((aligned(16))) uint8_t out[64]; memset(out, 0, sizeof out); void* m[2] = {0, 0}; int ok = 1;
    __try {
        void** r = ((void** (*)(void*, float*, float*, float*))(B + Grva(0x2385E64)))(out, &x, &y, &z);
        m[0] = r[0]; m[1] = r[1]; r[0] = 0; r[1] = 0;
        ((void (*)(uint64_t, void**))(B + Grva(0x66BBF4)))(entry, m);
        const uint64_t cb = (uint64_t)m[1];
        if (cb && InterlockedExchangeAdd((volatile LONG*)(cb + 8), -1) == 1) {
            ((void (*)(uint64_t))(*(void***)cb)[0])(cb);
            if (InterlockedExchangeAdd((volatile LONG*)(cb + 0xC), -1) == 1) ((void (*)(uint64_t))(*(void***)cb)[1])(cb);
        }
        ((void (*)(void*))(B + Grva(0x23BB06C)))(out);
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; InterlockedIncrement(&g_fk_n_fault); }
    return ok;
}
static struct { uint64_t chr; float x, z; ULONGLONG t0; int step; } g_fk_gp;
static void FkProbeTick(void) {   // after fk goto: log how far the enemy still is from the point at 0.5 / 1.5 / 3 / 5 s
    if (!g_fk_gp.chr) return; const ULONGLONG el = GetTickCount64() - g_fk_gp.t0; static const int T[4] = {500, 1500, 3000, 5000};
    if (g_fk_gp.step >= 4) { g_fk_gp.chr = 0; return; } if (el < (ULONGLONG)T[g_fk_gp.step]) return;
    float e[4]; __try { memcpy(e, (void*)(g_fk_gp.chr + 0x110), 16); } __except (EXCEPTION_EXECUTE_HANDLER) { g_fk_gp.chr = 0; return; }
    const float dx = e[0] - g_fk_gp.x, dz = e[2] - g_fk_gp.z; Log("FLANK goto probe +%d ms: enemy %p is %d cm from the point, at (%.0f, %.0f)", T[g_fk_gp.step], (void*)g_fk_gp.chr, (int)sqrtf(dx * dx + dz * dz), e[0], e[2]); ++g_fk_gp.step;
}
static void FkGoto(void) {
    const uint64_t me = PlayerChar(); float pp[4]; if (!me || !PlayerPos(pp)) { Log("CMD fk goto: no player"); return; }
    uint64_t list[RX_LIST_GUARD]; const int cnt = RxList(list, RX_LIST_GUARD); uint64_t best = 0, entry = 0; int bd = 1 << 30; const DWORD now32 = GetTickCount();
    for (int i = 0; i < cnt; ++i) { const uint64_t c = list[i]; if (!RxAliveEnemy(c, me)) continue; const int d = RxDist(c, me); if (d < 250 || d > g_fk_max || d >= bd || RxStateOf(c, now32) != RX_ST_FREE) continue; const uint64_t en = FkEntryOf(c); if (en) { bd = d; best = c; entry = en; } }
    // 2026-12-07 (TF2a-d bug): this scan had no upper bound, so a just-spawned target that briefly failed RxAliveEnemy/RxDist/FREE (load race) could fall through to ANY
    // other free placed enemy anywhere in the level, however far - e.g. a 21-24 m enemy for an intended 9 m dummy, well outside Flank's own working range. Clamped to
    // g_fk_max (same ceiling FkTick already enforces, [Flank] MaxCm, default 1500) so a miss now fails loudly instead of silently grabbing a far wrong target.
    if (!best) { Log("CMD fk goto: no PLACED free enemy 2.5..%d m away (spawned enemies have no entry)", g_fk_max / 100); return; }
    float ex[4]; __try { memcpy(ex, (void*)(best + 0x110), 16); } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    const float a = FkAngle(pp[0], pp[2], ex[0], ex[2]) + 60.0f; float tx, tz; FkPoint(pp[0], pp[2], a, 350.0f, &tx, &tz);
    const int ok = FkSendGoto(entry, tx, ex[1], tz);
    g_fk_gp.chr = best; g_fk_gp.x = tx; g_fk_gp.z = tz; g_fk_gp.t0 = GetTickCount64(); g_fk_gp.step = 0;
    Log("CMD fk goto: enemy %p (entry %p) at %d cm sent to a point 60 deg round you (%.0f, %.0f)%s - WATCH whether it walks there", (void*)best, (void*)entry, bd, tx, tz, ok ? "" : " FAULTED");
}
static void FkTick(void) {
    FkProbeTick();
    if (!g_fk_on) return;
    static ULONGLONG last; const ULONGLONG now = GetTickCount64(); if (now - last < 250) return; last = now;
    const uint64_t me = PlayerChar(); float pp[4]; if (!me || !PlayerPos(pp)) return;
    const DWORD now32 = (DWORD)now;
    uint64_t list[RX_LIST_GUARD]; const int cnt = RxList(list, RX_LIST_GUARD);
    uint64_t ch[FK_MAX]; float ang[FK_MAX], pos[FK_MAX][2]; uint8_t spare[FK_MAX]; int dist[FK_MAX]; int n = 0, busy = 0;
    for (int i = 0; i < cnt && n < FK_MAX; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, me)) continue;
        if (PrSkip(c, now32)) continue;   // never-touch yokai, yokai boss fights (PrSkip honours [Pressure] Bosses for human bosses; same rule here)
        // d72 (17:3x, PROVEN in the log): the forced step 0x4E54 is NOT a side step in every move file. Both Demon Slayer vanishes were exactly 3.6 s after
        // "FLANK move: enemy ... forced 0x4E54" (16:41:18.884 -> 16:41:22.52, 17:03:59.605 -> 17:04:03.27), the only flank move either actor ever got; 918 other
        // flank moves on regular humans never vanished anyone. In the Revenant / Master move file (key 98F9DCE2, shared by 31 of the 35 elite rows, chr 23239) it is
        // something else and the actor is removed when it ends. So: never force a flank step on that file, nor on any actor we spawned from the elite roster.
        { const uint64_t ct = RxCtrl(c), rw = ct ? RxRow(ct) : 0; const int f = rw ? RxFileOf(c, rw, now32) : -1;
          if (f >= 0 && f < RX_NFILES && kRxFileKey[f] == 0x98F9DCE2u) continue;
          int el = 0; for (int q = 0; q < g_nsp; ++q) if (g_sp_actor[q] == c && ElFindChr(g_sp_chr[q]) >= 0) { el = 1; break; }
          if (el) continue; }
        float xyz[4]; __try { memcpy(xyz, (void*)(c + 0x110), 16); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        const float dx = xyz[0] - pp[0], dz = xyz[2] - pp[2]; const int d = (int)sqrtf(dx * dx + dz * dz); if (d > g_fk_max) continue;
        const int st = RxStateOf(c, now32);
        ch[n] = c; pos[n][0] = xyz[0]; pos[n][1] = xyz[2]; ang[n] = FkAngle(pp[0], pp[2], xyz[0], xyz[2]); dist[n] = d;
        spare[n] = (uint8_t)(st == RX_ST_FREE && d >= g_fk_min); if (st == RX_ST_BUSY) ++busy; ++n;
    }
    if (n < 2) return;   // flanking only means something with 2+ enemies
    // golden rule (user 2026-12-07): attacking is priority 1 - never reposition while a punish on the player is queued / waiting for a free attacker
    if (g_rx_pending) { static ULONGLONG lastSk; if (now - lastSk > 2000) { lastSk = now; FkLog("hold: a punish is pending, nobody flanks"); } return; }
    // pressure first (user 21:44 'they idle / rush to places, not aggressive enough'): reposition ONLY the enemies that cannot attack anyway - i.e. when the attackers slots are taken
    // (FlankBusyMin enemies are in an attack right now, at most n - 1). While fewer attack, every free enemy is a spare attacker and stays put.
    { const int need = g_fk_busymin < n - 1 ? g_fk_busymin : n - 1; if (busy < need) return; }
    // 2026-12-08 (TODO E "slots not sticky"): fetch each enemy's sector from last tick (g_fk[].sector) before planning, so a harmless angle jitter
    // doesn't flip two enemies' sides every 250 ms; write the newly-picked sectors back after, so it carries into the next tick.
    int fkSlotIdx[FK_MAX], prevSec[FK_MAX], newSec[FK_MAX];
    for (int i = 0; i < n; ++i) { fkSlotIdx[i] = FkSlotOf(ch[i], now); prevSec[i] = g_fk[fkSlotIdx[i]].sector; }
    float slot[FK_MAX]; { int ri = 0; for (int i = 0; i < n; ++i) if (!spare[i]) { ri = i; break; } FkPlanSectors(ang, spare, n, ang[ri], slot, prevSec, newSec); }   // 2026-12-05: front -> sides -> back (the fighting enemy is the front)
    for (int i = 0; i < n; ++i) g_fk[fkSlotIdx[i]].sector = newSec[i];
    for (int i = 0; i < n; ++i) {
        if (!spare[i] || !FkWants(ang[i], slot[i], dist[i], g_fk_err, g_fk_min, g_fk_max)) continue;
        const int k = FkSlotOf(ch[i], now); if (now - g_fk[k].lastT < (ULONGLONG)g_fk_step) continue;
        if (now < g_fk[k].pauseT) continue;   // stall guard: this enemy is left alone to attack
        { const float er = FkDiff(ang[i], slot[i]);
          if (!g_fk[k].winT || now - g_fk[k].winT > 8000) { g_fk[k].winT = now; g_fk[k].steps = 0; g_fk[k].err0 = er; }
          if (++g_fk[k].steps >= 4 && er > g_fk[k].err0 - 15.0f) { g_fk[k].pauseT = now + 8000; g_fk[k].winT = 0; FkLog("stall: enemy %p did not get closer to its slot in %d steps, paused 8 s (free to attack)", (void*)ch[i], g_fk[k].steps); continue; } }
        g_fk[k].lastT = now;
        float tx, tz, stepAng, stepR; FkArcStep(ang[i], slot[i], dist[i], g_fk_ring, 50, ang, dist, n, i, &stepAng, &stepR); FkPoint(pp[0], pp[2], stepAng, stepR, &tx, &tz);   // arc step, never across the player
        InterlockedIncrement(&g_fk_n_plan);
        if (!g_fk_move) { FkLog("plan: enemy %p at %.0f deg, %d cm -> slot %.0f deg (point %.0f %.0f), %d enemies (LOG ONLY, MoveId 0)", (void*)ch[i], ang[i], dist[i], slot[i], tx, tz, n); continue; }
        if (FrcOwned(ch[i], FRC_PRI_FLANK, now32)) { FkLog("plan: enemy %p: skipped (a higher-priority system already owns this enemy)", (void*)ch[i]); continue; }
        { const uint64_t ct0 = RxCtrl(ch[i]); if (!ct0 || !FkRowOk(ct0, (uint32_t)g_fk_move)) continue; }   // d152: only where the row is the side-step
        FkTurnTo(ch[i], tx, tz); const int ok = FkForce(ch[i], (uint32_t)g_fk_move); if (ok) { InterlockedIncrement(&g_fk_n_move); FrcClaim(ch[i], FRC_PRI_FLANK, now32); }
        FkLog("move: enemy %p at %.0f deg, %d cm -> slot %.0f deg: turned, forced 0x%X%s", (void*)ch[i], ang[i], dist[i], slot[i], g_fk_move, ok ? "" : " FAULTED");
    }
}
// fk try <id>: turn the nearest FREE enemy (> 2.5 m away) toward the player's LEFT side point and force move <id> once, to find which id walks / strafes
static void FkTry(uint32_t id) {
    const uint64_t me = PlayerChar(); float pp[4]; if (!me || !PlayerPos(pp) || !id) { Log("CMD fk try: no player / id"); return; }
    uint64_t list[RX_LIST_GUARD]; const int cnt = RxList(list, RX_LIST_GUARD); uint64_t best = 0; int bd = 1 << 30; const DWORD now32 = GetTickCount();
    for (int i = 0; i < cnt; ++i) { const uint64_t c = list[i]; if (!RxAliveEnemy(c, me)) continue; const int d = RxDist(c, me); if (d >= 250 && d <= g_fk_max && d < bd && RxStateOf(c, now32) == RX_ST_FREE) { bd = d; best = c; } }
    // 2026-12-07 (TF2a-d bug, see fk goto above): same missing upper bound, same fix - clamp to g_fk_max so a load-race on the intended near target can't silently
    // hand the probe a far wrong enemy instead.
    if (!best) { Log("CMD fk try 0x%X: no free enemy 2.5..%d m away", id, g_fk_max / 100); return; }
    float ex[4]; __try { memcpy(ex, (void*)(best + 0x110), 16); } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    const float a = FkAngle(pp[0], pp[2], ex[0], ex[2]) + 60.0f; float tx, tz; FkPoint(pp[0], pp[2], a, 350.0f, &tx, &tz);
    { const uint64_t ct0 = RxCtrl(best); if (ct0) (void)FkRowOk(ct0, id); }   // probe command: any id may be tried; the table line only reports what that row is
    FkTurnTo(best, tx, tz); const int ok = FkForce(best, id);
    Log("CMD fk try 0x%X: enemy %p at %d cm turned toward a point 60 deg round you, forced%s - WATCH what it does", id, (void*)best, bd, ok ? "" : " FAULTED");
}
static void FkCmd(const char* key, int v) {
    if (!strcmp(key, "on")) g_fk_on = v != 0; else if (!strcmp(key, "log")) g_fk_log = v != 0; else if (!strcmp(key, "move")) g_fk_move = v < 0 ? 0 : v;
    else if (!strcmp(key, "step")) g_fk_step = EcClamp(v, 200, 5000); else if (!strcmp(key, "busymin")) g_fk_busymin = EcClamp(v, 0, 6); else if (!strcmp(key, "err")) g_fk_err = EcClamp(v, 15, 120); else if (!strcmp(key, "min")) g_fk_min = EcClamp(v, 100, 2000);
    else if (!strcmp(key, "max")) g_fk_max = EcClamp(v, 300, 4000); else if (!strcmp(key, "ring")) g_fk_ring = EcClamp(v, 150, 1500); else if (!strcmp(key, "try")) { FkTry((uint32_t)v); return; } else if (!strcmp(key, "goto")) { FkGoto(); return; }
    else if (!strcmp(key, "reset")) { memset(g_fk, 0, sizeof g_fk); g_fk_nlog = 0; } else { Log("CMD fk: unknown key '%s'", key); return; }
    Log("CMD fk %s %d -> on %d, move 0x%X, step %d, err %d, min %d, max %d, ring %d; plans %ld, moves %ld, faults %ld", key, v, g_fk_on, g_fk_move, g_fk_step, g_fk_err, g_fk_min, g_fk_max, g_fk_ring, g_fk_n_plan, g_fk_n_move, g_fk_n_fault);
}
#endif
#endif
