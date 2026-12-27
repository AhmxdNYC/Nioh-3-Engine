// ledge_tick.h - [Ledge], the game side of ledge.h. LdMove runs inside the game's walk function (steer_tick.h), LdTick 10 times a second.
#pragma once
enum { LD_N = 40 };
static int g_us_on;   // unstick_tick.h needs the same addresses
static int g_ld_on = 1, g_ld_ready; static uint32_t g_ld_direct, g_ld_sensor, g_ld_touch, g_ld_time; static uint64_t (*g_ld_press)(uint64_t brain, uint32_t button, uint32_t how);
// brain = 0: free. go: straight to you now; jump: press the button at the next step; walk: when the game last sent him to you (written by the game's AI)
static struct { volatile LONG64 brain; volatile LONG go, jump, moved; volatile ULONGLONG walk; } g_ld_l[LD_N];
typedef struct { uint64_t c, who, seen, cool, start, jumped, first; LdTrail t; int asked, kind, fails, jumps; float edge, size, sx, sz, sy, px, py, pz; } LdMem;
static LdMem g_ld_m[LD_N]; static LONG g_ld_n[4], g_ld_bad[6];   // went, got there, did not, no way; why not: LDB_
static int LdOf(uint64_t brain) { for (int i = 0; i < LD_N; ++i) if ((uint64_t)g_ld_l[i].brain == brain) return i; return -1; }
// 1 = the call was made here. The game's walk has a way without the path search of its own (brain +1401), taken when one of you is off the walkable map
static int LdMove(uint64_t brain, int kind, int a4, uint8_t a6, uint64_t* ret) {
    if (kind != 0 && kind != 2 && kind != ST_KIND) return 0; const int k = LdOf(brain); if (k < 0) return 0; g_ld_l[k].walk = AiPlay(); if (!g_ld_l[k].go) return 0; if (kind == ST_KIND) kind = 2;
    volatile uint8_t* const d = (volatile uint8_t*)(brain + g_ld_direct); const uint8_t was = *d; *d = 1; *ret = o_st_move(brain, kind, 5, a4, kStNoOff, a6); *d = was; g_ld_l[k].moved = 1;
    if (InterlockedExchange(&g_ld_l[k].jump, 0)) g_ld_press(brain, 0x3E, 1); return 1; }
// after his AI frame: he is to go, but his tree did not send him
static void LdAfter(uint64_t brain) { const int k = LdOf(brain); if (k < 0 || !g_ld_l[k].go) return; if (InterlockedExchange(&g_ld_l[k].moved, 0)) return; uint64_t r; if (!StIdle(brain)) { LdMove(brain, 2, 4, 0, &r); g_ld_l[k].moved = 0; } }
static void LdInstall(void) {
    static const struct { uint16_t at; uint8_t n, op[4]; } s[5] = {{0x280, 4, {0x44, 0x0F, 0xB6, 0xA7}} /* +1401 */, {0x891, 3, {0x48, 0x8B, 0x86}} /* +3C0 */, {0x89D, 3, {0x44, 0x38, 0xA0}} /* +12B */, {0x8A6, 4, {0xF3, 0x0F, 0x10, 0x80}} /* +12C */, {0x8C0, 1, {0xE8}}};
    static int once; if (once || (!g_ld_on && !g_us_on) || g_st_hooked != 1) return; once = 1; const uint8_t* f = (const uint8_t*)g_st_movefn; uint32_t v[4] = {0, 0, 0, 0}; int ok = f != 0;
    for (int i = 0; i < 5 && ok; ++i) { for (int k = 0; k < s[i].n; ++k) ok &= f[s[i].at + k] == s[i].op[k]; if (ok && i < 4) { memcpy(&v[i], f + s[i].at + s[i].n, 4); ok = v[i] >= 0x10 && v[i] < 0x10000; } }
    if (ok) { static const uint8_t b[6] = {0x41, 0xBE, 0x3E, 0, 0, 0}; ok = !memcmp(f + 0x805, b, 6); }   // the button is still the jump
    if (!ok) { Log("LEDGE off: the game's walk is not what it was on the known version"); return; }
    g_ld_direct = v[0]; g_ld_sensor = v[1]; g_ld_touch = v[2]; g_ld_time = v[3]; g_ld_press = (void*)AiRel(f + 0x8C0); g_ld_ready = 1; Log("LEDGE on: jump button exe+%llX", (unsigned long long)((uint64_t)g_ld_press - B));
}
static int LdTouch(uint64_t c) { uint64_t s = 0; uint8_t t = 0; float f = 0; __try { if (!Rd64(c + g_ld_sensor, &s) || !s) return 0; t = *(volatile uint8_t*)(s + g_ld_touch); f = *(volatile float*)(s + g_ld_time); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } return !t ? 0 : f >= 1.0f && f < 1e6f ? (int)f : 1; }   // LIKELY frames: the game asks for 25, 30, 60, 90, 120
static int LdGround(float x, float y, float z, float* g) { static const float o[3] = {0.0f, 170.0f, -240.0f}; for (int i = 0; i < 3; ++i) if (ScGround(ScGameRay, x, y + o[i], z, g)) return 1; return 0; }
enum { LDB_FAR, LDB_GROUND, LDB_WALL, LDB_WET, LDB_YOU, LDB_SIZE };
static int LdNo(int why) { ++g_ld_bad[why]; return LD_BAD; }
// 2026-12-26: you jump or dodge = you are above the ground there, that is no reason to leave him below; whoever stands in the water himself may walk through it
static int LdLook(LdMem* m, const float* a, const float* p) {   // the ground from him (a) to you (p)
    float h[LD_CELLS + 1]; uint8_t ok[LD_CELLS + 1]; const float dx = p[0] - a[0], dz = p[2] - a[2], len = sqrtf(dx * dx + dz * dz); int low = 0, n = (int)(len / LD_CELL); if (n < 2 || n > LD_CELLS) return LdNo(LDB_FAR); const int swim = AsWet(a);
    ok[0] = (uint8_t)LdGround(a[0], a[1], a[2], &h[0]); if (!ok[0]) return LdNo(LDB_GROUND);
    for (int i = 1; i <= n; ++i) { const float q = (float)i * LD_CELL / len, x = a[0] + dx * q, z = a[2] + dz * q; ok[i] = (uint8_t)LdGround(x, h[i - 1], z, &h[i]); if (!ok[i]) return LdNo(LDB_GROUND);
        const float q0 = (float)(i - 1) * LD_CELL / len, y = (h[i] > h[i - 1] ? h[i] : h[i - 1]) + 110.0f; if (!ScClear(ScGameRay, a[0] + dx * q0, y, a[2] + dz * q0, x, y, z)) return LdNo(LDB_WALL); if (!low && !ScClear(ScGameRay, a[0] + dx * q0, y - 70.0f, a[2] + dz * q0, x, y - 70.0f, z)) low = i; const float w[3] = {x, h[i], z}; if (!swim && AsWet(w)) return LdNo(LDB_WET); }
    { float g; if (h[n] - p[1] > 90.0f || p[1] - h[n] > 350.0f || (p[1] - h[n] > 90.0f && ScGround(ScGameRay, p[0], p[1], p[2], &g) && fabsf(g - h[n]) > 90.0f)) return LdNo(LDB_YOU); }   // on something else. Above that ground and nothing under your feet = in the air
    const int k = LdLine(h, ok, n, &m->edge, &m->size); if (k == LD_BAD) return LdNo(LDB_SIZE); if (k != LD_FLAT || !low) return k; m->edge = (float)(low - 1) * LD_CELL; m->size = 0; return LD_LOW; }
static void LdStop(LdMem* m, int k, ULONGLONG now, const char* how, int good) {
    if (k >= 0) { g_ld_l[k].go = 0; g_ld_l[k].jump = 0; } m->start = 0; m->asked = 0; m->t.n = 0; if (good) m->fails = 0; else if (m->fails < 4) ++m->fails; m->cool = now + (good ? 700 : 2000u * (unsigned)m->fails); ++g_ld_n[good ? 1 : 2];
    static int nl; if (nl < 400) { ++nl; float y = 0; RxRdF(m->c + 0x114, &y); Log("LEDGE enemy %p: %s, %.0f cm %s than at the start, %d jump(s)", (void*)m->c, how, fabsf(y - m->sy), y < m->sy ? "lower" : "higher", m->jumps); } }
static __attribute__((noinline)) void LdTick(void) {
    static ULONGLONG last; const ULONGLONG now = AiPlay(); if (now - last < 100) return; last = now; const uint64_t me = PlayerChar(); float pp[4];
    if (!g_ld_on || !g_ld_ready || !g_ga_enable || !g_am_state || !g_sc_fn || !me || !PlayerPos(pp)) { for (int i = 0; i < LD_N; ++i) { g_ld_l[i].go = 0; g_ld_l[i].brain = 0; } memset(g_ld_m, 0, sizeof g_ld_m); return; }
    uint64_t list[RX_LIST_GUARD]; const int cnt = RxNear(list, RX_LIST_GUARD, me, 1400); const DWORD now32 = GetTickCount(); static uint8_t used[LD_N]; memset(used, 0, sizeof used); int looked = 0;
    for (int i = 0; i < cnt; ++i) { const uint64_t c = list[i], brain = RxBrain(c); if (!brain || !RxAliveEnemy(c, me) || !RxAware(c, now32) || RxSkip(c, now32) || RxHandsOff(c)) continue;
        const uint64_t row = RxRow(RxCtrl(c)); const int f = row ? RxFileOf(c, row, now32) : -1; float a[3]; uint32_t key = 0; if (f < 0 || RxHandsOffFile(f) || StNever(kRxFileKey[f]) || !RxRdF(c + 0x110, &a[0]) || !RxRdF(c + 0x114, &a[1]) || !RxRdF(c + 0x118, &a[2])) continue;
        GameRead32(c, &key); if (StClassOf(StRoleOf(c, f, key >> 4)) == ST_C_NATIVE || !GaAtYou(c, me)) continue;   // shooters and casters keep their place
        const uint64_t who = ActorWho(c); int s = -1, old = -1; for (int k = 0; k < LD_N; ++k) { if (g_ld_m[k].c == c && g_ld_m[k].who == who) s = k; else if (old < 0 && now - g_ld_m[k].seen > 1500) old = k; }
        if (s < 0) { if (old < 0) continue; s = old; memset(&g_ld_m[s], 0, sizeof g_ld_m[s]); g_ld_m[s].c = c; g_ld_m[s].who = who; g_ld_l[s].go = 0; g_ld_l[s].jump = 0; g_ld_l[s].walk = 0; }
        LdMem* m = &g_ld_m[s]; if ((uint64_t)g_ld_l[s].brain != brain) InterlockedExchange64(&g_ld_l[s].brain, (LONG64)brain); used[s] = 1; m->seen = now;
        const int free_ = GaStateOf(c, f, row) == SL_ST_FREE && RxStateOf(c, now32) == RX_ST_FREE; LdPut(&m->t, a[0], a[1], a[2]); m->asked = free_ && now - g_ld_l[s].walk < 250 ? m->asked + 1 : 0; const float d = sqrtf(ScD2(a, pp));
        if (m->start) {   // on his way
            const float gone = hypotf(a[0] - m->sx, a[2] - m->sz); const int touch = LdTouch(c), since = m->jumped ? (int)(now - m->jumped) : 1 << 30;
            if (LdOver(m->kind, m->edge, m->size, gone, a[1] - m->sy) && since > 250) LdStop(m, s, now, "over it", 1);
            else if (!free_ && since > 1200) LdStop(m, s, now, "something else to do", 1);
            else if (d < 130.0f) LdStop(m, s, now, "at you", 1);
            else if (ScD2(pp, &m->px) > 300.0f * 300.0f && since > 700) {   // you move, as always in a fight: is there still a step between you? Then he goes on. (Until 2026-12-26 he gave up at once: 3 of his 7 tries)
                LdMem t = *m; const int kind = now - m->first < 8000 ? LdLook(&t, a, pp) : LD_BAD; if (kind == LD_FLAT || kind == LD_BAD) LdStop(m, s, now, "you went somewhere else", 1);
                else { m->kind = kind; m->edge = t.edge; m->size = t.size; m->sx = a[0]; m->sy = a[1]; m->sz = a[2]; m->start = now; memcpy(&m->px, pp, 12); } }
            else if (now - m->start > 2600 + (unsigned)(m->edge * 2.0f)) LdStop(m, s, now, "still stuck", 0);
            else if (LdJump(m->kind, m->edge, gone, touch, since)) { g_ld_l[s].jump = 1; m->jumped = now; ++m->jumps; }
            continue; }
        if (now < m->cool || !free_ || looked || d < 150.0f || d > 1400.0f || fabsf(a[1] - pp[1]) > 330.0f) continue;
        const int touch = LdTouch(c), why = LdStuck(&m->t, m->asked, pp[0], pp[2], pp[1] - a[1]); if (!why && !(touch >= 9 && m->asked >= 2)) continue;
        looked = 1; const int kind = LdLook(m, a, pp); if (kind == LD_FLAT || kind == LD_BAD) { m->cool = now + (touch ? 600 : 1500); ++g_ld_n[3]; continue; }
        m->kind = kind; m->start = m->first = now; m->jumped = 0; m->jumps = 0; m->sx = a[0]; m->sy = a[1]; m->sz = a[2]; memcpy(&m->px, pp, 12); g_ld_l[s].jump = 0; g_ld_l[s].go = 1; ++g_ld_n[0]; StDrop(brain);
        static int nl; if (nl < 400) { ++nl; Log("LEDGE enemy %p (type %u), %.1f m from you, you are %.0f cm %s: %s; %s (%.0f cm), %.1f m ahead -> straight to you", (void*)c, key >> 4, d / 100.0f, fabsf(pp[1] - a[1]), pp[1] < a[1] ? "lower" : "higher", why == 3 ? "he comes no nearer" : why == 2 ? "he walks to and fro" : why ? "he gets nowhere" : "he pushes against it", kind == LD_LOW ? "something low in the way" : kind == LD_STEP_UP ? "a step up" : "a step down", fabsf(m->size), m->edge / 100.0f); }
    }
    for (int k = 0; k < LD_N; ++k) if (!used[k] && g_ld_l[k].brain) { g_ld_l[k].go = 0; g_ld_l[k].jump = 0; g_ld_l[k].brain = 0; g_ld_m[k].start = 0; }
    static ULONGLONG said; static LONG was[4]; if (now - said > 30000) { said = now; if (memcmp(was, g_ld_n, sizeof was)) Log("LEDGE so far: %ld time(s) straight over a step, %ld worked, %ld did not; %ld time(s) no step to jump between you (level ground, too far %ld, no ground %ld, a wall %ld, water %ld, you on something else %ld, too high or too many %ld)", g_ld_n[0], g_ld_n[1], g_ld_n[2], g_ld_n[3], g_ld_bad[0], g_ld_bad[1], g_ld_bad[2], g_ld_bad[3], g_ld_bad[4], g_ld_bad[5]); memcpy(was, g_ld_n, sizeof was); }
}
static void LdLoadIni(const char* ini) { g_ld_on = GetPrivateProfileIntA("Ledge", "Enable", 1, ini) != 0; }   // the addresses come from the walk hook (StInstall)
