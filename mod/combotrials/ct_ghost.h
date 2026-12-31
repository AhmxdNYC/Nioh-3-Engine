// ct_ghost.h - the ghost of "Show me": see-through copies of the player's body, clothes and weapons do the trial in front of him, while he stands and watches.
// The game can already make such copies (its after images): AC432C asks one model for one, 16171C makes it, and from then on it has a skeleton of its own that the game
// only fills in once. 7219CC looks after a model's copies in every frame; it is the one place hooked here, and right after it, on the same thread:
//   - while a trial is recorded (or performed by the player's own character) the body's and the weapons' poses are kept (ct_ghost_calc.h);
//   - while the ghost is shown, the copies are asked for, and the kept poses are written into them. The player himself is never touched.
// Not every model in his list is carried by his body: some are not in use, some are placed in another way. Those are left out (CgLook); when the body itself or most of
// what he wears is not where it is worked out to be, there is no ghost at all and his own character shows the trial (CgFit).
// The cloth of a copy is worked out by the game each frame, as for its copies that move along. It is told once that the pose has jumped (722E28), as the game does it.
// Our copies are known by the time they are asked to stay (CG_MARK). When the ghost is over their age is set past it, and the game takes them away itself.
// Needs B, Log, Rd64, GrParse/GrScan, HookChainBack (mod_base.h), g_ctGms, and CshCall / CshU32 of ct_show.h. Never online: only used by a recording or a performance.
#pragma once
#include "ct_ghost_calc.h"
#define CG_MARK 77123.f      // seconds
#define CG_PARTS 80
#define CG_ALPHA .55f
#define CG_IN_MS 500.0       // it comes in this long before the first press ..
#define CG_OUT_MS 400.0      // .. and goes away after the last pose
#define CG_AHEAD 260.f       // how far in front of him, and to the side, in cm
#define CG_ASIDE 90.f
enum { CGM_OFF, CGM_KEEP, CGM_SHOW, CGM_BODY };  // BODY: a summoned double does the recorded actions (ct_double.h); no copies, and no model is touched here
static void CdLeave(const char* why);

static struct {
    int found;                                          // 0 not looked for, 1 hooked, -1 not possible
    uintptr_t copy, table; uint32_t tableAt, alt, count, own, bytes, unused, thing, list, inst, flags;
    void (*settle)(uint64_t, float, char, char); float (*frame)(void); float settleN;
    uint8_t* (*row)(uint64_t, int);
    void (*orig)(uint64_t, float);
    volatile LONG mode, dead;                           // dead = something was not as expected: nothing more until the next start
    SRWLOCK lock;                                       // all below
    uint64_t m[CG_PARTS]; int8_t role[CG_PARTS]; int n; // the player's models now: 0 his body, -1 something he wears, else 1 + a weapon's place in his list
    uint64_t asked[CG_PARTS]; double askT[CG_PARTS]; uint8_t asks[CG_PARTS], force[CG_PARTS]; int nasked;
    CgClip rec, play; CgPose p; CgLocal tmp[CG_BONES];
    uint32_t act; double actT;                          // the last action kept, and when it began
    uint64_t out[CG_PARTS]; int nout;                   // left out of this ghost
    uint64_t gear[CG_TRACKS]; int gearT[CG_TRACKS], ngear; // what hangs on him, and its track (CgHangs)
    CgTrack bodyT; CgPose bodyP;                        // the body as it stands there now (CgLook)
    double t0; CgMove move; int moved, copies, kind, checks, apart, told, tell; float worst;  // told: ghosts described in the log so far; tell: this one is still to be
} g_cg;

// ---- the player's models: as 53FA8 goes through them, and his weapons as AFC364 does
// all: also a weapon he does not have in his hands now.
static __attribute__((noinline)) int CgModels(uint64_t pl, uint64_t* m, int8_t* role, bool all) {
    int n = 0;
    __try {
        uint64_t x = *(const volatile uint64_t*)(pl + 0x20);
        if (!x) return 0;
        m[n] = x; role[n++] = 0;
        uint64_t s = *(const volatile uint64_t*)(pl + g_cg.alt);
        if (!s || !*(const volatile int32_t*)(pl + g_cg.count)) s = pl + g_cg.own;
        for (uint32_t o = 0; o < g_cg.bytes && n < CG_PARTS - 20; o += 0x340) if (!*(const volatile uint8_t*)(s + o + g_cg.unused) && (x = *(const volatile uint64_t*)(s + o + 0x10)) != 0 && (x = *(const volatile uint64_t*)(x + 0x20)) != 0) { m[n] = x; role[n++] = -1; }
        uint64_t c = *(const volatile uint64_t*)(pl + 0x3B0);
        if (!c || !(c = *(const volatile uint64_t*)(c + 8))) return n;
        const uint64_t head = *(const volatile uint64_t*)(c + g_cg.list); uint64_t e = head;
        int k = 0;
        for (int i = 0; e && i < 64 && (e = *(const volatile uint64_t*)e) != head && e && k < 60 && n < CG_PARTS; ++i) {
            const uint64_t o = *(const volatile uint64_t*)(e + 0x10), t = o ? *(const volatile uint64_t*)(o + 0x20) : 0;
            if (!t || (*(const volatile uint8_t*)t & 15) != 4) continue;
            ++k;
            if (!(all || *(const volatile uint8_t*)(t + g_cg.thing) & 0x10) || !(x = *(const volatile uint64_t*)(t + 0x20))) continue;  // the flag: in his hand, as AFC364 asks it
            m[n] = x; role[n++] = (int8_t)k;
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
typedef struct { uint64_t inst, sk; CgLocal* pose; const int16_t* map; volatile uint32_t* flags; int n, joints; } CgSkel;
static bool CgSkelOf(uint64_t handle, CgSkel* s) {  // may fault: the caller guards
    uint64_t sk, def;
    memset(s, 0, sizeof *s);
    if (!handle || !(s->inst = *(const uint64_t*)(handle + 0x28)) || !(sk = *(const uint64_t*)(s->inst + g_cg.inst)) || !(def = *(const uint64_t*)(sk + 8)) || !(def = *(const uint64_t*)def)) return false;
    s->sk = sk; s->pose = *(CgLocal**)(sk + 0x20); s->flags = (volatile uint32_t*)(sk + g_cg.flags);
    s->n = *(const int16_t*)(def + 4); s->joints = *(const int16_t*)(def + 6); s->map = (const int16_t*)(def + 0xC);
    return s->pose && s->n > 0 && s->n < 4096 && s->joints > 0 && s->joints <= CG_JOINTS;
}
static void CgGet(uint64_t inst, CgXf* x) {  // the model's own answers: place, turn, size
    __attribute__((aligned(16))) float v[4];
    const uint64_t vt = *(const uint64_t*)inst;
    ((void (*)(uint64_t, float*))*(const uint64_t*)(vt + 0x88))(inst, v); memcpy(x->p, v, 12);
    ((void (*)(uint64_t, float*))*(const uint64_t*)(vt + 0x90))(inst, v); memcpy(x->q, v, 16);
    ((void (*)(uint64_t, float*))*(const uint64_t*)(vt + 0x98))(inst, v); memcpy(x->s, v, 12);
}
static void CgSet(uint64_t inst, const CgXf* x) {
    __attribute__((aligned(16))) float p[4] = {x->p[0], x->p[1], x->p[2], 1}, q[4] = {x->q[0], x->q[1], x->q[2], x->q[3]}, s[4] = {x->s[0], x->s[1], x->s[2], 0};
    const uint64_t vt = *(const uint64_t*)inst;
    ((void (*)(uint64_t, const float*))*(const uint64_t*)(vt + 0x70))(inst, p);
    ((void (*)(uint64_t, const float*))*(const uint64_t*)(vt + 0x78))(inst, q);
    ((void (*)(uint64_t, const float*))*(const uint64_t*)(vt + 0x80))(inst, s);
}
// ---- keeping
static void CgKeep(uint64_t m, int i, int role, double now) {
    CgSkel s; CgXf at; CgClip& c = g_cg.rec; int track = 0;
    const int ms = (int)(now - g_cg.t0), last = c.frames ? CgTime(&c, c.frames - 1) : -100000;
    if (c.full || !CgSkelOf(*(const uint64_t*)(m + 0x1B0), &s)) return;
    if (role < 0) {  // clothes are worked out from the body later, here they are only compared, a few times. What hangs on him is kept, in the body's frames
        if (ms != last || s.n > CG_BONES) return;
        for (track = 1; track < c.tracks && !(c.t[track].slot == CG_GEAR + i && CgSame(&c.t[track], s.map, s.joints, s.n));) ++track;
        CgGet(s.inst, &at);
        if (track < c.tracks) { CgPut(CgPart(&c, CgFrame(&c, c.frames - 1), track), &at, s.pose, s.n); return; }
        if (i > CG_GEAR || (g_cg.checks >= 60 && s.n > CG_HANGS_BONES) || !CgAt(&c, 0, ms, &g_cg.p)) return;
        const float d = CgGap(&c.t[0], &g_cg.p, s.map, s.joints, s.n, &at);
        if (CgHangs(&g_cg.p.at, &at, s.n, d) && CgAdd(&c, CG_GEAR + i, s.map, s.joints, s.pose, s.n)) { CgPut(CgPart(&c, CgFrame(&c, c.frames - 1), c.tracks - 1), &at, s.pose, s.n); return; }
        if (g_cg.checks >= 60) return;
        if (d >= 0 && d <= CG_NEAR) { if (d > g_cg.worst) g_cg.worst = d; } else ++g_cg.apart;
        if (++g_cg.checks == 60) Log("ghost: of 60 looks at the clothes %d were at pieces the body does not carry, the others are %.2f away at most from where they were worked out to be", g_cg.apart, g_cg.worst);
        return;
    }
    while (track < c.tracks && !(c.t[track].slot == role && CgSame(&c.t[track], s.map, s.joints, s.n))) ++track;
    if (track == c.tracks) {  // a weapon that was not in his hand before
        if (!role || !c.frames || !CgAdd(&c, role, s.map, s.joints, s.pose, s.n)) return;
        Log("ghost: weapon %d is in his hand from %d ms on, %d bones", role, ms, s.n);
    }
    int f = c.frames - 1;
    if (ms != last) { if (ms - last < CG_STEP_MS || (f = CgNext(&c, ms)) < 0) return; }
    CgGet(s.inst, &at);
    CgPut(CgPart(&c, CgFrame(&c, f), track), &at, s.pose, s.n);
}
// ---- showing
static double CgEnd() { return g_cg.play.frames ? CgTime(&g_cg.play, g_cg.play.frames - 1) : 0; }
static float CgAlpha(double t) { const double a = (t + CG_IN_MS) / 300, b = (CgEnd() + CG_OUT_MS - t) / CG_OUT_MS, u = a < b ? a : b; return (float)(CG_ALPHA * (u < 0 ? 0 : u > 1 ? 1 : u)); }
static void CgAsk(uint64_t m, int i, int role, double now) {
    if (g_cg.asked[i] != m) { g_cg.asked[i] = m; g_cg.asks[i] = 0; g_cg.askT[i] = -1e9; }
    if (g_cg.asks[i] >= (role > 0 ? 40 : 8) || now - g_cg.askT[i] < 250 || *(const uint8_t*)(m + 0x24)) return;  // not over a request of the game's own
    ++g_cg.asks[i]; g_cg.askT[i] = now;
    uint64_t none[3] = {0, 0, 0};
    if (role > 0) *(uint8_t*)(m + 0xF1) = 1;  // as the game does for a weapon
    ((void (*)(uint64_t, float, float, float, int, uint64_t*, int, int, int, int, int, float, int, int))g_cg.copy)(m, CG_MARK, .1f, CG_ALPHA, g_cg.kind, none, 0, 0, 0, 0, 0, -1.f, 0, 0);
}
static int CgTrackNow(int role, double t) {  // the weapon that is in his hand at this moment, else the first one of this place in his list; -1 = none
    if (role <= 0) return 0;
    int track = -1;
    for (int k = 1; k < g_cg.play.tracks; ++k) if (g_cg.play.t[k].slot == role && (track < 0 || CgAt(&g_cg.play, k, t, &g_cg.p))) track = k;
    return track;
}
static int CgGearOf(uint64_t m) { for (int k = 0; k < g_cg.ngear; ++k) if (g_cg.gear[k] == m) return g_cg.gearT[k]; return -1; }
static void CgPlace(const CgXf* at, float ahead, float aside) {  // the kept start -> this place, and so far in front and to the side of it. g_cg.p = the first pose
    const float a = CgYaw(at->q);
    g_cg.move.yaw = a - CgYaw(g_cg.p.at.q);
    memcpy(g_cg.move.from, g_cg.p.at.p, 12); memcpy(g_cg.move.to, at->p, 12);
    g_cg.move.to[0] += sinf(a) * ahead + cosf(a) * aside; g_cg.move.to[2] += cosf(a) * ahead - sinf(a) * aside;
    g_cg.moved = 1;
    Log("ghost: it is measured from %.0f %.0f %.0f, facing %.2f; it starts at %.0f %.0f %.0f, turned by %.2f", at->p[0], at->p[1], at->p[2], a, g_cg.move.to[0], g_cg.move.to[1], g_cg.move.to[2], g_cg.move.yaw);
}
static void CgWrite(const CgSkel& s, int track, int role) {  // the pose in g_cg.p
    CgXf at;
    const int up = CgSpread(&g_cg.play.t[track], &g_cg.p, s.map, s.joints, s.pose, s.n, role < 0 ? 1 : 0);
    if (role < 0 && up >= 0) CgWorld(&g_cg.play.t[0], &g_cg.p, up, &at); else at = g_cg.p.at;
    CgMoved(&g_cg.move, &at);
    CgSet(s.inst, &at);
    *s.flags &= ~2u;                                                     // work the model out of these bones
}
static void CgShow(uint64_t m, int i, int role, double now) {
    CgClip& c = g_cg.play;
    const double t = now - g_cg.t0;
    for (int k = 0; k < g_cg.nout; ++k) if (g_cg.out[k] == m) return;
    const int gear = CgGearOf(m), track = gear >= 0 ? gear : CgTrackNow(role, t);
    if (track < 0) return;
    if (!g_cg.moved) {  // the body comes first: from where it stands and faces now, the ghost's place
        CgSkel s; CgXf at;
        if (role || !CgSkelOf(*(const uint64_t*)(m + 0x1B0), &s) || !CgAt(&c, 0, 0, &g_cg.p)) return;
        CgGet(s.inst, &at);
        if (!CgXfOk(&at)) return;
        CgPlace(&at, CG_AHEAD, CG_ASIDE);
    }
    int mine = 0;
    for (uint64_t e = *(const uint64_t*)(m + 0x60), end = *(const uint64_t*)(m + 0x68); e < end; e += 0x50) {
        if (*(const float*)(e + 8) != CG_MARK) continue;
        if (++mine > 1) { *(float*)(e + 0x14) = 2 * CG_MARK; continue; }  // one is enough
        if (*(const uint8_t*)(e + 0x1C)) continue;                      // the game has not filled it in yet
        CgSkel s;
        *(float*)(e + 0x14) = 0;
        *(float*)(e + 0x10) = 0;
        if (!CgSkelOf(*(const uint64_t*)e, &s) || !CgAt(&c, track, t, &g_cg.p)) continue;  // a weapon that was put away: not seen
        CgWrite(s, track, gear >= 0 ? 1 : role);
        *(float*)(e + 0x10) = CgAlpha(t);
        if (g_cg.asks[i] < 100) {  // its first frame in the ghost's place: up to now it stood in the player's
            g_cg.asks[i] = 100; ++g_cg.copies;
            g_cg.settle(s.sk, g_cg.frame() * g_cg.settleN, 1, 1);
        }
    }
    if (!mine) CgAsk(m, i, role, now);
}
static __attribute__((noinline)) bool CgAfter(uint64_t m, LONG mode) {
    __try {
        const uint64_t a = *(const uint64_t*)(m + 0x60), b = *(const uint64_t*)(m + 0x68);
        int i = -1;
        AcquireSRWLockExclusive(&g_cg.lock);
        __try {
            if (mode != CGM_OFF) for (int k = 0; k < g_cg.n && i < 0; ++k) if (g_cg.m[k] == m) i = k;
            if (i >= 0 && mode == CGM_KEEP) CgKeep(m, i, g_cg.role[i], *g_ctGms);
            if (i >= 0 && mode == CGM_SHOW) CgShow(m, i, g_cg.role[i], *g_ctGms);
            else for (uint64_t e = a; e < b; e += 0x50) if (*(const float*)(e + 8) == CG_MARK) { *(float*)(e + 0x14) = 2 * CG_MARK; *(float*)(e + 0x10) = 0; }  // left over: the game takes it away
        } __finally { ReleaseSRWLockExclusive(&g_cg.lock); }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static void CgHook(uint64_t m, float dt) {  // 7219CC: this model's copies, once per frame, before they are drawn
    g_cg.orig(m, dt);
    const LONG now = g_cg.mode, mode = g_cg.dead || now == CGM_BODY ? CGM_OFF : now;
    if (mode == CGM_OFF) { uint64_t a, b; if (!Rd64(m + 0x60, &a) || !Rd64(m + 0x68, &b) || a == b) return; }
    if (!CgAfter(m, mode) && !InterlockedExchange(&g_cg.dead, 1)) Log("ghost: a model is not as expected, no ghost this time");
}

// ---- finding it
static bool CgHas(const uint8_t* f, const uint8_t* what, size_t n) { for (int i = 0; i < 0x900; ++i) if (!memcmp(f + i, what, n)) return true; return false; }
static const uint8_t k_cgHead[30] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x70, 0x18, 0x55, 0x57, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x68, 0xB8, 0x48, 0x81, 0xEC, 0x20, 1, 0, 0};
static bool CgFind() {  // the worker's thread; once
    if (g_cg.found) return g_cg.found > 0;
    static const char* const pat[10] = {kCtSettlePat, kCtCopyPat, kCtPartsPat, kCtThingPat, kCtThingsPat, kCtKindPat, kCtSkelPat, kCtBuiltPat, kCtAgePat, kCtUnusedPat};
    const uint8_t* m[10]; int c[10], chained = 0, rc = 0; bool ok = Grva(0x5E8FBC) != 0;
    GrPat p;
    for (int i = 0; i < 10; ++i) { m[i] = nullptr; c[i] = GrParse(pat[i], &p) ? GrScan(&p, &m[i]) : -1; ok &= c[i] == 1; }
    if (ok) {
        const uint8_t* const pose = (const uint8_t*)(B + Grva(0x5E8FBC));  // 7219CC on 3.00.02
        g_cg.frame = (float (*)(void))CshCall(m[0]); g_cg.settle = (void (*)(uint64_t, float, char, char))CshCall(m[0] + 29); memcpy(&g_cg.settleN, m[0] + 13 + (int32_t)CshU32(m[0] + 9), 4);
        g_cg.copy = (uintptr_t)m[1]; g_cg.unused = CshU32(m[9] + 7) + 0x10;
        g_cg.alt = CshU32(m[2] + 3); g_cg.count = CshU32(m[2] + 19); g_cg.own = CshU32(m[2] + 29); g_cg.bytes = CshU32(m[2] + 40);
        g_cg.thing = CshU32(m[3] + 2); g_cg.list = CshU32(m[4] + 3);
        g_cg.table = (uintptr_t)m[5] + 7 + (intptr_t)(int32_t)CshU32(m[5] + 3); g_cg.tableAt = CshU32(m[5] + 38); g_cg.row = (uint8_t* (*)(uint64_t, int))CshCall(m[5] + 42);
        g_cg.inst = CshU32(m[6] + 7); g_cg.flags = CshU32(m[7] + 16);
        ok = g_cg.bytes % 0x340 == 0 && g_cg.bytes <= 0x340 * 64 && g_cg.alt < 1u << 17 && g_cg.count < 1u << 17 && g_cg.own < 1u << 17 && g_cg.thing < 0x4000 && g_cg.list < 0x4000 && g_cg.inst < 0x1000 && g_cg.flags < 0x400
            && g_cg.unused < 0x340 && CshU32(m[0] + 19) == g_cg.inst && g_cg.settleN > 0 && g_cg.settleN < 100;
        ok &= CgHas(pose, (const uint8_t*)"\xFF\x90\x88\0\0", 6) && CgHas(pose, (const uint8_t*)"\xFF\x90\x90\0\0", 6) && CgHas(pose, (const uint8_t*)"\xFF\x90\x98\0\0", 6);
        ok = ok && HookChainIf((void**)&g_cg.orig, 0x5E8FBC, k_cgHead, sizeof k_cgHead, 7, (void*)CgHook, &chained, &rc);
    }
    g_cg.found = ok ? 1 : -1;
    if (ok) Log("ghost: ready; the models are at +0x%X (%u) or +0x%X of the player, a skeleton at +0x%X of a model%s", g_cg.own, g_cg.bytes / 0x340, g_cg.alt, g_cg.inst, chained ? "; another mod is there, too" : "");
    else { Log("no ghost on this game version (%X, %d, %d / %d / %d / %d / %d / %d / %d / %d / %d / %d matches): the player's own character shows a trial", Grva(0x5E8FBC), rc, c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], c[8], c[9]); PSkip_Off("ComboTrials", "ghost", nullptr); }
    return ok;
}
static __attribute__((noinline)) int CgKind() {  // which of the game's colours for such copies: a plain one, rather blue than anything else
    int best = 0; float top = -1e9f;
    __try {
        uint64_t t = *(const volatile uint64_t*)g_cg.table;
        if (!t || !(t = *(const volatile uint64_t*)(t + g_cg.tableAt))) return 0;
        static bool told;
        for (int k = 0; k < 64; ++k) {
            const uint8_t* r = g_cg.row(t, k);
            if (!r) continue;
            float f[15]; int32_t i[15]; memcpy(f, r, sizeof f); memcpy(i, r, sizeof i);
            if (!told) Log("ghost: copy colour %d: type %d, every %.2f, fades %.2f, strength %.2f %.2f, red %.2f green %.2f blue %.2f", k, i[2], f[3], f[4], f[10], f[11], f[12], f[13], f[14]);
            const float s = i[2] ? -1e8f : f[14] * 2 - f[12];
            if (s > top) { top = s; best = k; }
        }
        told = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return best;
}

// ---- from outside
static void CgStep() {  // the feed: which models are his now
    if (g_cg.mode == CGM_OFF || g_cg.mode == CGM_BODY || g_cg.dead) return;
    uint64_t m[CG_PARTS]; int8_t role[CG_PARTS];
    uint64_t pl = 0;
    __try { pl = N3PlayerNow(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    const int n = pl ? CgModels(pl, m, role, g_cg.mode != CGM_KEEP) : 0;
    AcquireSRWLockExclusive(&g_cg.lock);
    memcpy(g_cg.m, m, sizeof m[0] * (size_t)n); memcpy(g_cg.role, role, (size_t)n); g_cg.n = n;
    ReleaseSRWLockExclusive(&g_cg.lock);
}
static bool CgRoom(CgClip* c) { if (!c->data && (c->data = (uint8_t*)VirtualAlloc(nullptr, CG_BYTES_MAX, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)) != nullptr) c->cap = CG_BYTES_MAX; return c->data != nullptr; }
static __attribute__((noinline)) int CgTracks(CgClip* c, uint64_t body) {  // his body; weapons come when he draws them (CgKeep)
    __try {
        CgSkel s;
        c->tracks = 0; c->frameBytes = 0;
        if (!CgSkelOf(*(const uint64_t*)(body + 0x1B0), &s) || !CgAdd(c, 0, s.map, s.joints, s.pose, s.n)) Log("ghost: this body is not kept (%d bones, %d joints)", s.n, s.joints);
        return c->tracks;
    } __except (EXCEPTION_EXECUTE_HANDLER) { c->tracks = 0; return 0; }
}
static bool CgKeepFrom(double t0) {  // the feed: from now on, times counted from t0. false = the game's places are not known yet or he is not there: ask again
    uint64_t m[CG_PARTS]; int8_t role[CG_PARTS]; uint64_t pl = 0;
    if (g_cg.found <= 0) return g_cg.found < 0;
    __try { pl = N3PlayerNow(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    const int n = pl ? CgModels(pl, m, role, false) : 0;
    if (!n) return false;
    AcquireSRWLockExclusive(&g_cg.lock);
    CgClip& c = g_cg.rec;
    c.frames = c.full = c.acts = 0; g_cg.act = 0; g_cg.actT = -1e18; g_cg.checks = g_cg.apart = 0; g_cg.worst = 0; g_cg.t0 = t0;
    const bool ok = CgRoom(&c) && CgTracks(&c, m[0]) > 0;
    ReleaseSRWLockExclusive(&g_cg.lock);
    InterlockedExchange(&g_cg.dead, 0);
    InterlockedExchange(&g_cg.mode, ok ? CGM_KEEP : CGM_OFF);
    static int lines;
    if (ok && lines++ < 20) Log("ghost: poses are kept, %d models, %d bones, %u bytes each", n, c.t[0].n, c.frameBytes);
    if (ok) CgStep();
    return true;
}
static void CgActNow(uint32_t act, double since) {  // the feed: the action he is in and when it began. The one of before the recording counts, too: he is in it when it begins
    if (g_cg.mode != CGM_KEEP || (act == g_cg.act && since == g_cg.actT)) return;
    AcquireSRWLockExclusive(&g_cg.lock);
    g_cg.act = act; g_cg.actT = since;
    const double ms = since - g_cg.t0;
    CgActAdd(&g_cg.rec, ms < -CG_MS_MAX ? -CG_MS_MAX : (int)floor(ms), act);
    ReleaseSRWLockExclusive(&g_cg.lock);
}
static void CgOff() { InterlockedExchange(&g_cg.mode, CGM_OFF); CdLeave("the show is over"); }
static double CgKept() { return g_cg.mode == CGM_KEEP && g_cg.rec.frames ? CgTime(&g_cg.rec, g_cg.rec.frames - 1) : 0; }
// What the test in the game needs when a ghost does not look right: one line for a model and one for its copy, for the first ghosts of a session. The numbers behind
// "seen" and "S" are fields of 3.00.02 and only read for these lines, nothing is decided by them.
static void CgTell(int i, int role, uint64_t m, uint64_t handle, const char* what, float gap) {
    __try {
        CgSkel s; CgXf at = {}; float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
        if (!CgSkelOf(handle, &s)) { Log("ghost: %s %d (%d): no skeleton", what, i, role); return; }
        CgGet(s.inst, &at);
        const uint32_t v = *(const uint32_t*)(s.sk + 0x90);
        const float* b = *(const float* const*)(s.sk + 0x28 + 8 * (v & 0x20 ? ~v & 1 : ((v & 3) + 2) % 3));  // as 174190: the bones as they are drawn
        for (int k = 0; b && k < s.n; ++k) for (int a = 0; a < 3; ++a) { const float x = b[k * 12 + 8 + a]; lo[a] = !(x >= lo[a]) ? x : lo[a]; hi[a] = !(x <= hi[a]) ? x : hi[a]; }
        #define CGB(o) *(const uint8_t*)(m + (o))
        #define CGF(o) *(const float*)(m + (o))
        Log("ghost: %s %d (%d): gap %.1f, %d bones, at %.0f %.0f %.0f size %.2f, drawn %.0f %.0f %.0f .. %.0f %.0f %.0f, S %X %.3f %.3f, opacity %.2f, seen %d %d %d %.2f %.2f %.2f %.2f %.2f %.2f %d %d", what, i, role, gap, s.n, at.p[0], at.p[1], at.p[2], at.s[0],
            lo[0], lo[1], lo[2], hi[0], hi[1], hi[2], *s.flags, *(const float*)(s.sk + 0x98), *(const float*)(s.sk + 0x9C), *(const float*)(s.inst + 0xB8), CGB(0x3AF), CGB(0x3B0), CGB(0x3B1), CGF(0x3A8), CGF(0x248), CGF(0x270), CGF(0x25C), CGF(0xC), CGF(4), CGB(0x78), CGB(0xF1));
        #undef CGB
        #undef CGF
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("ghost: %s %d (%d): cannot be read", what, i, role); }
}
static __attribute__((noinline)) bool CgLook(const uint64_t* m, const int8_t* role, int n) {  // which of his models the body carries; false = no ghost can be made of him now
    __try {
        CgSkel s; CgXf at, body; int near_ = 0, far_ = 0, alone = 0; float worst = 0;
        g_cg.nout = g_cg.ngear = 0;
        if (n < 1 || role[0] || !CgSkelOf(*(const uint64_t*)(m[0] + 0x1B0), &s)) return false;
        CgGet(s.inst, &at); body = at;
        if (!CgPoseOf(&g_cg.bodyT, &g_cg.bodyP, &at, s.map, s.joints, s.pose, s.n)) return false;
        for (int i = 0; i < n; ++i) {
            float gap = 0; bool use = true, has = false; int gear = 0;
            if (role[i] < 0) {
                gap = -1; use = has = CgSkelOf(*(const uint64_t*)(m[i] + 0x1B0), &s);
                if (use) { CgGet(s.inst, &at); gap = CgGap(&g_cg.bodyT, &g_cg.bodyP, s.map, s.joints, s.n, &at); use = gap >= 0 && gap <= CG_NEAR; }
                if (has) for (int k = 1; !use && !gear && k < g_cg.play.tracks; ++k) if (g_cg.play.t[k].slot == CG_GEAR + i && CgSame(&g_cg.play.t[k], s.map, s.joints, s.n) && CgHangs(&body, &at, s.n, gap)) gear = k;
                if (gear) { use = true; g_cg.gear[g_cg.ngear] = m[i]; g_cg.gearT[g_cg.ngear++] = gear; }
                else if (use) { ++near_; if (gap > worst) worst = gap; } else if (gap < 0) ++alone; else ++far_;
                if (!use) g_cg.out[g_cg.nout++] = m[i];
            }
            if (g_cg.tell) CgTell(i, role[i], m[i], *(const uint64_t*)(m[i] + 0x1B0), gear ? "model on his back or hip" : use ? "model" : "model left out", gap);
        }
        Log("ghost: his body carries %d of the things he wears (%.1f away at most from where they were worked out to be); %d hang on his back or hips as recorded; left out: %d that it does not carry, %d that are elsewhere", near_, worst, g_cg.ngear, alone, far_);
        return near_ && far_ <= near_;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static bool CgShowFrom(double t0) {  // the feed. false = it would not look like him: no ghost
    uint64_t m[CG_PARTS]; int8_t role[CG_PARTS]; uint64_t pl = 0;
    CgOff();
    __try { pl = N3PlayerNow(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    const int n = pl ? CgModels(pl, m, role, true) : 0;
    AcquireSRWLockExclusive(&g_cg.lock);
    memset(g_cg.asked, 0, sizeof g_cg.asked); g_cg.moved = g_cg.copies = g_cg.nout = 0; g_cg.t0 = t0; g_cg.kind = CgKind();
    g_cg.tell = g_cg.told < 3;
    const bool ok = CgLook(m, role, n);
    ReleaseSRWLockExclusive(&g_cg.lock);
    if (!ok) { Log("ghost: not shown, the player's models are not where they were worked out to be"); return false; }
    InterlockedExchange(&g_cg.dead, 0); InterlockedExchange(&g_cg.mode, CGM_SHOW);
    CgStep();
    Log("ghost: begins, %d poses over %.1f s, %d weapons and things that hang on him, colour %d", g_cg.play.frames, CgEnd() / 1000, g_cg.play.tracks - 1, g_cg.kind);
    return true;
}
static bool CgFit(double t) {  // the feed, while it is shown: false = it does not come, or something was not as expected
    if (g_cg.dead) return false;
    if (t > 800 && g_cg.tell) {  // the copies as they are now, once
        g_cg.tell = 0; ++g_cg.told;
        AcquireSRWLockExclusive(&g_cg.lock);
        Log("ghost: %d copies", g_cg.copies);
        for (int i = 0; i < g_cg.n; ++i) __try {
            for (uint64_t e = *(const uint64_t*)(g_cg.m[i] + 0x60), end = *(const uint64_t*)(g_cg.m[i] + 0x68); e < end; e += 0x50)
                if (*(const float*)(e + 8) == CG_MARK) CgTell(i, g_cg.role[i], g_cg.m[i], *(const uint64_t*)e, "copy", *(const float*)(e + 0x10));
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
        ReleaseSRWLockExclusive(&g_cg.lock);
    }
    return g_cg.copies || t < 1200;
}
// ---- its file, next to the trial's: "Sword trial 1.ghost". Not needed: a trial without one is shown by the player's own character, and gets one from that
static void CgPath(char* out, const char* dir, const char* trial) { CtPath(out, dir, trial); char* d = strrchr(out, '.'); if (d && !_stricmp(d, ".txt") && strlen(out) + 3 < MAX_PATH + 100) strcpy(d, ".ghost"); }
static bool CgSave(const char* dir, const char* trial, const CtTrial* t, double first, double last) {  // what was kept between these two times (first = the first press)
    CgOff();
    AcquireSRWLockExclusive(&g_cg.lock);
    CgClip& c = g_cg.rec;
    bool ok = false; char p[MAX_PATH + 110], tmp[MAX_PATH + 110];
    const int zero = (int)(first - g_cg.t0);
    CgCut(&c, zero - 400, (int)(last - g_cg.t0), zero);
    c.key = CgKey(t);
    const size_t n = CgFileBytes(&c);
    uint8_t* b = c.frames > 5 && n <= CG_BYTES_MAX ? (uint8_t*)malloc(n) : nullptr;
    if (b) {
        CgWrite(&c, b);
        CgPath(p, dir, trial); CtPath(tmp, dir, "new.tmp");
        HANDLE h = CreateFileA(tmp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD w = 0;
        ok = h != INVALID_HANDLE_VALUE && WriteFile(h, b, (DWORD)n, &w, nullptr) && w == n;
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        ok = ok && !CtRetry(tmp, p, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        if (!ok) DeleteFileA(tmp);
        free(b);
    }
    Log("ghost: %s, %d poses, %d actions, %u kB", ok ? "saved" : "not saved", c.frames, c.acts, (unsigned)(n / 1024));
    ReleaseSRWLockExclusive(&g_cg.lock);
    return ok;
}
static bool CgLoad(const char* dir, const char* trial, const CtTrial* t) {
    char p[MAX_PATH + 110]; bool ok = false; LARGE_INTEGER n;
    CgPath(p, dir, trial);
    HANDLE h = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    BY_HANDLE_FILE_INFORMATION i;
    if (GetFileInformationByHandle(h, &i) && !(i.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) && GetFileSizeEx(h, &n) && n.QuadPart > 0 && n.QuadPart <= (LONGLONG)CG_BYTES_MAX) {
        uint8_t* b = (uint8_t*)malloc((size_t)n.QuadPart); DWORD r = 0;
        CgOff();
        AcquireSRWLockExclusive(&g_cg.lock);
        ok = b && CgRoom(&g_cg.play) && ReadFile(h, b, (DWORD)n.QuadPart, &r, nullptr) && r == (DWORD)n.QuadPart && CgRead(&g_cg.play, b, r) && g_cg.play.key == CgKey(t);
        ReleaseSRWLockExclusive(&g_cg.lock);
        free(b);
        if (!ok) Log("ghost: the file next to this trial is not one of it");
    }
    CloseHandle(h);
    return ok;
}
static void CgFile(const char* dir, const char* trial, const char* to) {  // the trial was renamed, or deleted (to = null)
    char a[MAX_PATH + 110], b[MAX_PATH + 110];
    CgPath(a, dir, trial);
    if (GetFileAttributesA(a) == INVALID_FILE_ATTRIBUTES) return;
    if (to) CgPath(b, dir, to);
    if (!to || _stricmp(a, b)) if (const DWORD bad = CtRetry(a, to ? b : nullptr, MOVEFILE_REPLACE_EXISTING)) Log("ghost: its file could not be %s (error %lu)", to ? "renamed with the trial" : "deleted with the trial", bad);
}
