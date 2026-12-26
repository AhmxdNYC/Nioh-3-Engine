// ct_show.h - "Show me": the player's own character performs the trial, then goes back to where he stood and it is the player's turn.
// No code of the game is changed. The player's input object asks four questions of itself each frame through its method table; for the time of the performance
// this one object gets a copy of that table with four own answers, which put the trial's inputs in the place of an untouched controller. The game does the rest
// itself: what it keeps of an early press, how long something is held, where the stick points. One pointer is put back at the end: nothing can stay pressed.
// It ends at once on any real button or stick, a hit, death, a load, a menu, another window, online, another character, and when the frames do not come.
// The way back is the one after a mistake (ct_back.h). Needs ReadInput, Hand, ReadStance, StanceOf, g_play, g_trial, g_lock of combotrials.cpp.
#pragma once
#include "ct_show_calc.h"
static bool OneLive(uint64_t o);     // ct_one.h: a trial is played one by one, the game does not get every press
static bool OneAsk(const uint64_t real[4], const uint64_t went[4], uint64_t held[4], uint64_t pressed[4]);
static bool CgKeepFrom(double t0);  // ct_ghost.h: from now on his poses are kept, for the ghost
static bool CgShowFrom(double t0);  // false = no ghost can be made now
static bool CgFit(double t);         // false = it is not there
static void CgOff();
static double CgEnd();
static bool CdOn();                  // ct_double.h: the ghost is a body of its own (a switch for tests, off)
static int CdReady(const Nioh3CoreApi* core, ULONGLONG waited);  // CDR_*
static bool CdShowFrom(double t0);
static bool CdShows();
static bool CdFit();
static void CdLeave(const char* why);
#define CT_VT_N 160
#define CT_RING_ENTRY 0x60
#define CT_RING_BYTES (16 * CT_RING_ENTRY + 4)  // 16 states and the number of the newest

// The game's own: what 814CDC copies. 4F0ECC (the push into the history) reads +0 .. +4F of it 16 bytes at a time with instructions that fault on any other address,
// so the type itself is aligned; with that it is as long as an entry of the history, too.
typedef struct alignas(16) { uint64_t held[4], pressed[4]; uint32_t rx, ry, lx, ly; uint64_t more; } CtGameIn;
static_assert(alignof(CtGameIn) == 16 && sizeof(CtGameIn) == CT_RING_ENTRY && offsetof(CtGameIn, rx) == 0x40 && offsetof(CtGameIn, more) == 0x50, "the game's input record");
static struct {
    // found once, by pattern
    int found;                                   // 0 not looked for, 1 yes, -1 no
    uintptr_t update, push, bitsAt; float (*camera)(void);
    uint32_t ring, late, fade; int sBits, sStick, sHist, sSet;
    // the copy of the method table; it stays valid for ever, a call may still be in it
    uint64_t vt[CT_VT_N + 1], from;
    volatile LONG64 obj;                         // the input object that has it now
    // the performance: made by the worker before stage leaves OFF, used by the game's thread
    CtPlan plan;
    volatile LONG stage, stop, told, wait;       // CSH_*, CSE_* asked for, CSE_* to say, CSW_*
    volatile LONG64 overAt;
    double t0, waitT, calmT, last; int step, strict, on; const Nioh3CoreApi* core; ULONGLONG bodyT;
    uint64_t ctrl, pl, hp, root; float was; bool faded;
    // one update of the input object
    CtGameIn st; int in, stick; double angle, fix; uint64_t base[4];
    uint8_t saved[CT_RING_BYTES];
    bool can;                                    // ghost: his own character could show it, too
    volatile LONG ghost, made;                   // 1 = the ghost shows it / the performance was kept from t0 on: a ghost can be made of it
    int turned;                                  // the stick was checked against the game's own answer
} g_csh;
static_assert(offsetof(decltype(g_csh), st) % 16 == 0 && alignof(decltype(g_csh)) >= 16, "handed to the game: CshHist, CshSet, CshStick");
static bool CtShowOn() { return g_csh.stage != CSH_OFF; }
static bool CtShowRuns() { return g_csh.stage == CSH_RUN; }

// ---- the four answers
static uint64_t CshOrig(int slot) { return ((const uint64_t*)g_csh.from)[slot]; }
static bool CshLive(uint64_t o) { return (uint64_t)g_csh.obj == o && g_csh.stage == CSH_RUN && !g_csh.stop && GetTickCount64() - g_fedAt < CSH_FEED_MS; }
static __attribute__((noinline)) bool CshFront(double* front) {
    __try {
        const uint64_t c = g_csh.ctrl; uint64_t to = *(const volatile uint64_t*)(c + g_io.to1);
        if (!to) to = *(const volatile uint64_t*)(c + g_io.to2);
        if (!to || !g_io.yaw) return false;
        *front = *(const volatile float*)(to + g_io.yaw) + *(const volatile float*)(c + g_io.more);
        return *front > -100 && *front < 100;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static void CshBits(uint64_t o) {  // "what is down": asks the pad, notes it in the history (CshHist), may take an older press out of that, and keeps the answer (CshSet)
    if (!CshLive(o)) {
        g_csh.in = OneLive(o) ? 3 : 0;
        if (g_csh.in) memcpy(g_csh.saved, (const void*)(o + g_csh.ring), CT_RING_BYTES);
        ((void (*)(uint64_t))CshOrig(g_csh.sBits))(o);
        g_csh.in = 0;
        return;
    }
    CtGameIn& s = g_csh.st;
    const double t = *g_ctGms - g_csh.t0;
    uint64_t now[4];
    const int d = CtShowAt(&g_csh.plan, g_csh.last, t, now);
    for (int i = 0; i < 4; ++i) { s.pressed[i] = now[i] & ~s.held[i]; s.held[i] = now[i]; }
    s.rx = s.ry = s.lx = s.ly = 127;
    g_csh.last = t;
    if (d) {
        double front;
        if (d != g_csh.stick) { if (CshFront(&front)) g_csh.angle = CtShowAngle(g_csh.plan.d[d - 1].dir, front, g_ctTurn); g_csh.stick = d; }
        CtShowRaw(g_csh.angle, g_csh.camera() + g_csh.fix, &s.lx, &s.ly);
    } else g_csh.stick = 0;
    memcpy(g_csh.saved, (const void*)(o + g_csh.ring), CT_RING_BYTES);
    g_csh.in = 1;
    ((void (*)(uint64_t))CshOrig(g_csh.sBits))(o);
    if (g_csh.in == 1) g_csh.in = 0;
}
static void CshHist(uint64_t o) {  // right after the game has noted the real buttons
    if (g_csh.in == 1 && CshLive(o)) {
        uint8_t* ring = (uint8_t*)(o + g_csh.ring);
        const uint32_t was = *(const uint32_t*)(g_csh.saved + 0x600) & 15, is = *(const uint32_t*)(ring + 0x600) & 15;
        bool real = false;
        if (is != was) {  // something else than in the frame before: untouched after a press of the trial, or the player's hand
            const CtGameIn* r = (const CtGameIn*)(ring + is * CT_RING_ENTRY);
            for (int id = 0; id < 256 && !real; ++id) real = CtBit(r->held, id) && !CtBit(g_csh.base, id) && !CtWalks(id);
            g_csh.st.more = r->more;
        }
        if (real) InterlockedCompareExchange(&g_csh.stop, CSE_BUTTON, 0);  // his press counts, in this very frame
        else { memcpy(ring, g_csh.saved, CT_RING_BYTES); ((void (*)(void*, const CtGameIn*))g_csh.push)(ring, &g_csh.st); g_csh.in = 2; }
    }
    if (g_csh.in == 3) {  // the real buttons, without those that are kept back; the rest of the entry (the sticks) as it is
        uint8_t* ring = (uint8_t*)(o + g_csh.ring);
        const CtGameIn* r = (const CtGameIn*)(ring + (*(const uint32_t*)(ring + 0x600) & 15) * CT_RING_ENTRY);
        uint64_t held[4], pressed[4];
        if (OneAsk(r->held, r->pressed, held, pressed)) {
            memcpy(&g_csh.st, r, sizeof g_csh.st); memcpy(g_csh.st.held, held, 32); memcpy(g_csh.st.pressed, pressed, 32);
            memcpy(ring, g_csh.saved, CT_RING_BYTES); ((void (*)(void*, const CtGameIn*))g_csh.push)(ring, &g_csh.st); g_csh.in = 4;
        }
    }
    ((void (*)(uint64_t))CshOrig(g_csh.sHist))(o);
}
static void CshSet(uint64_t o, const void* s) {
    if ((g_csh.in == 2 || g_csh.in == 4) && (uint64_t)g_csh.obj == o && !*(const uint64_t*)(o + g_csh.late)) s = &g_csh.st;  // else it is a press of the trial the game had kept
    ((void (*)(uint64_t, const void*))CshOrig(g_csh.sSet))(o, s);
}
static void CshStick(uint64_t o, float dt) {
    void (*const f)(uint64_t, float) = (void (*)(uint64_t, float))CshOrig(g_csh.sStick);
    if (g_csh.in != 2 || (uint64_t)g_csh.obj != o) { f(o, dt); return; }
    g_csh.in = 0;
    uint64_t* const late = (uint64_t*)(o + g_csh.late);  // the game takes the stick from there when it is set
    if (*late) { f(o, dt); return; }
    *late = (uint64_t)&g_csh.st;
    f(o, dt);
    *late = 0;
    if (!g_csh.stick || !g_io.stick) return;
    const double got = *(const float*)(o + g_io.stick), off = got > -6.3 && got < 6.2 ? CtWrap(g_csh.angle - got) : 0;
    if (off > .3 || off < -.3) g_csh.fix = CtWrap(g_csh.fix - off);  // the game's own answer is right
    if (g_csh.turned++ < 3) Log("shown: the stick points to %.2f, wanted %.2f", got, g_csh.angle);
}

// ---- finding it and putting it in
static uintptr_t CshCall(const uint8_t* e8) { int32_t d; memcpy(&d, e8 + 1, 4); return (uintptr_t)e8 + 5 + (intptr_t)d; }
static uint32_t CshU32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static bool CshFind() {  // the worker's thread
    if (g_csh.found) return g_csh.found > 0;
    static const char* const pat[6] = {kCtUpdatePat, kCtRingPat, kCtPushPat, kCtLatePat, kCtPutPat, kCtCameraPat};
    const uint8_t* m[6]; int c[6]; bool ok = true;
    GrPat p;
    for (int i = 0; i < 6; ++i) { m[i] = nullptr; c[i] = GrParse(pat[i], &p) ? GrScan(&p, &m[i]) : -1; ok &= c[i] == 1; }
    if (ok) {
        g_csh.update = (uintptr_t)m[0]; g_csh.sBits = (int)CshU32(m[0] + 22) / 8; g_csh.sStick = (int)CshU32(m[0] + 37) / 8;
        g_csh.ring = CshU32(m[1] + 3); g_csh.push = CshCall(m[2]); g_csh.sHist = (int)CshU32(m[2] + 13) / 8; g_csh.bitsAt = (uintptr_t)m[2];
        g_csh.late = CshU32(m[3] + 6); g_csh.sSet = m[4][2] / 8; g_csh.camera = (float (*)(void))CshCall(m[5] + 13);
        const int s[4] = {g_csh.sBits, g_csh.sStick, g_csh.sHist, g_csh.sSet};
        for (int i = 0; i < 4; ++i) { ok &= s[i] > 0 && s[i] < CT_VT_N; for (int k = 0; k < i; ++k) ok &= s[i] != s[k]; }
        ok &= g_csh.ring < 0x4000 && g_csh.late < 0x4000 && !(g_csh.ring & 7) && !(g_csh.late & 7);
        ok &= (uintptr_t)m[1] < g_csh.bitsAt && g_csh.bitsAt - (uintptr_t)m[1] < 0x100;
    }
    g_csh.found = ok ? 1 : -1;
    if (!ok) { Log("\"Show me\" is not possible on this game version (%d / %d / %d / %d / %d / %d matches); everything else works", c[0], c[1], c[2], c[3], c[4], c[5]); PSkip_Off("ComboTrials", "show me", nullptr); return false; }
    const uint8_t* f = nullptr;
    if (GrParse(kCtFadePat, &p) && GrScan(&p, &f) == 1) g_csh.fade = CshU32(f + 4);
    Log("shown: the input object's history is at +0x%X, its answers are methods %d, %d, %d and %d; see-through %s", g_csh.ring, g_csh.sBits, g_csh.sHist, g_csh.sSet, g_csh.sStick, g_csh.fade ? "possible" : "not found");
    return true;
}
static __attribute__((noinline)) uint64_t CshInputOf(uint64_t ctrl) {
    __try { uint64_t in = *(const volatile uint64_t*)(ctrl + g_io.in1); return in ? in : *(const volatile uint64_t*)(ctrl + g_io.in2); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static bool CshCode(uint64_t a) {
    MEMORY_BASIC_INFORMATION i;
    return a && VirtualQuery((const void*)a, &i, sizeof i) && i.State == MEM_COMMIT && (i.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}
static __attribute__((noinline)) bool CshIn(uint64_t o) {  // false = it is not the object this was made for
    __try {
        const uint64_t vt = *(const volatile uint64_t*)o;
        if (vt != g_csh.from) {
            uint64_t t[CT_VT_N + 1]; int n = 0, update = 0;
            t[0] = ((const uint64_t*)vt)[-1];
            while (n < CT_VT_N && CshCode(((const uint64_t*)vt)[n])) { t[n + 1] = ((const uint64_t*)vt)[n]; update |= t[n + 1] == g_csh.update; ++n; }
            if (!update || n <= g_csh.sBits || n <= g_csh.sStick || n <= g_csh.sHist || n <= g_csh.sSet) return false;
            if (g_csh.bitsAt < t[g_csh.sBits + 1] || g_csh.bitsAt - t[g_csh.sBits + 1] > 0x800) return false;  // another kind of input
            for (int i = n; i < CT_VT_N; ++i) t[i + 1] = 0;
            t[g_csh.sBits + 1] = (uint64_t)CshBits; t[g_csh.sHist + 1] = (uint64_t)CshHist; t[g_csh.sSet + 1] = (uint64_t)CshSet; t[g_csh.sStick + 1] = (uint64_t)CshStick;
            memcpy(g_csh.vt, t, sizeof t); g_csh.from = vt;
        }
        InterlockedExchange64(&g_csh.obj, (LONG64)o);
        return InterlockedCompareExchange64((volatile LONG64*)o, (LONG64)&g_csh.vt[1], (LONG64)vt) == (LONG64)vt;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static __attribute__((noinline)) void CshOut() {  // any thread. Only if it is still ours: the object may be gone and its memory something else
    const uint64_t o = (uint64_t)InterlockedExchange64(&g_csh.obj, 0);
    if (!o) return;
    __try { InterlockedCompareExchange64((volatile LONG64*)o, (LONG64)g_csh.from, (LONG64)&g_csh.vt[1]); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static __attribute__((noinline)) void CshFade(bool on) {  // see-through while he performs: the model's own opacity
    if (!g_csh.fade || (!on && !g_csh.faded)) return;
    __try {
        uint64_t root = 0;
        if (!Rd64(g_csh.pl + 0x20, &root) || !root) return;
        volatile float* f = (volatile float*)(root + g_csh.fade);
        const float v = *f;
        if (on) {
            if (g_csh.faded && root != g_csh.root) return;  // another model since: left alone
            if (!g_csh.faded) { if (!(v > .5f && v <= 1.f)) return; g_csh.was = v; g_csh.root = root; g_csh.faded = true; }
            *f = .5f;
        } else if (root == g_csh.root && v == .5f) *f = g_csh.was;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (!on) g_csh.faded = false;
}

// ---- the course of it: the feed, once per frame
static void CshStage(int s) { InterlockedExchange(&g_csh.stage, s); InterlockedIncrement(&g_ver); }
static void CshAway() { CshOut(); CgOff(); if (g_csh.faded && N3PlayerNow() == g_csh.pl) CshFade(false); g_csh.faded = false; }
static void CshOver(int why) {  // the player's turn
    AcquireSRWLockExclusive(&g_lock);
    CtPlayStart(&g_play, &g_trial, g_csh.strict, g_ctGms ? *g_ctGms : 0);
    ReleaseSRWLockExclusive(&g_lock);
    if (g_csh.on) InterlockedExchange(&g_bk.on, g_csh.on); else CtBkClose();
    g_csh.overAt = (LONG64)GetTickCount64();
    InterlockedExchange(&g_csh.told, why);
    CshStage(CSH_OFF);
}
static void CshEnd(int why) {
    const bool began = g_csh.stage != CSH_WAIT;
    CshAway();
    Log("shown: over (%s) at step %d of %d", k_ct_show_end[why], g_play.step + (g_play.phase != CTP_DONE), g_trial.n);
    InterlockedExchange(&g_csh.told, 0); g_csh.stop = why;
    if (!began || g_csh.ghost) { CshOver(why); return; }  // he has not moved
    if (why == CSE_DONE) g_csh.made = 1;
    if (why != CSE_MENU && why != CSE_DEAD && why != CSE_LOAD && why != CSE_ONLINE && why != CSE_OTHER && !g_menu && !g_bk.menuUp) InterlockedOr(&g_bk.want, CTBK_MOVE | CTBK_FILL);
    CshStage(CSH_BACK);
}
static void CshInstead() {  // there is no ghost after all: his own character shows it, once he may begin
    CgOff();
    if (!g_csh.can) { CshEnd(CSE_GHOST); return; }
    Log("shown: by his own character instead of the ghost");
    g_csh.ghost = 0; g_csh.waitT = g_csh.calmT = -1;
    CshStage(CSH_WAIT);
}
static int CshWait(const Input& in, bool hand, CtPose* at) {  // CSW_*. For the ghost he need not be able to do the trial now
    const int is = StanceOf(ReadStance(g_csh.ctrl)), want = g_trial.s[0].stance;
    if (g_menu || g_bk.menuUp) return CSW_MENU;
    if (g_weapon >= 0 && g_weapon != g_trial.s[0].weapon) return CSW_WEAPON;
    if (!g_csh.ghost && is != CT_ST_NONE && want != CT_ST_NONE && (is == CT_ST_NINJA) != (want == CT_ST_NINJA)) return CSW_STYLE;
    if (hand) return CSW_BUTTON;
    for (int id = 0; id < 256; ++id) if (CtBit(in.held, id) && CtActs(id)) return CSW_BUTTON;
    if (!g_bk.nowOk) return CSW_BUSY;
    if (g_csh.ghost) return CSW_NO;
    if (N3PlayerRides(g_bk.pl)) return CSW_RIDES;
    return CtFloorHome(&g_bk.floor, &g_bk.now, g_bk.nowT, at) ? CSW_NO : CSW_PLACE;
}
static void CtShowStep(uint64_t ctrl, bool hand, double now) {
    const LONG stage = g_csh.stage;
    if (!stage) return;
    uint64_t st = 0, hp = 0;
    if (stage == CSH_BACK) { if (!g_bk.want) CshOver((int)g_csh.stop); return; }
    if (g_csh.stop) { CshEnd((int)g_csh.stop); return; }
    if (N3OnlineRead() != 0) { CshEnd(CSE_ONLINE); return; }
    if (g_csh.waitT < 0) g_csh.waitT = now;
    if (stage != CSH_WAIT) {
        if (g_bk.pl != g_csh.pl || ctrl != g_csh.ctrl) { CshEnd(CSE_OTHER); return; }
        if (!CtBkAlive(g_csh.pl, &st, &hp)) { CshEnd(CSE_DEAD); return; }
        if (N3EventScene()) { CshEnd(CSE_LOAD); return; }
        if (hand) { CshEnd(CSE_BUTTON); return; }
        if (hp < g_csh.hp) { CshEnd(CSE_HIT); return; }
        g_csh.hp = hp;
    }
    Input in;
    ReadInput(ctrl, &in);
    if (stage == CSH_WAIT) {
        CtPose at;
        g_csh.ctrl = ctrl;
        const int why = !in.ok ? CSW_BUSY : g_bk.begin ? CSW_PLACE : CshWait(in, hand, &at);
        if (why != g_csh.wait) { g_csh.wait = why; InterlockedIncrement(&g_ver); }
        if (why) { g_csh.calmT = -1; g_csh.bodyT = 0; CdLeave("he may not be shown it now"); if (now - g_csh.waitT > CSH_WAIT_MS) CshEnd(CSE_LATE); return; }
        if (g_csh.calmT < 0) g_csh.calmT = now;
        if (now - g_csh.calmT < CSH_CALM_MS) return;
        if (g_csh.ghost) {
            uint64_t s, h;
            if (!CtBkAlive(g_bk.pl, &s, &h)) { CshEnd(CSE_DEAD); return; }
            if (CdOn()) {
                if (!g_csh.bodyT) g_csh.bodyT = GetTickCount64();
                const int r = CdReady(g_csh.core, GetTickCount64() - g_csh.bodyT);  // 0 = not yet; 1 = it is there; 2 = it does not come: the drawn ghost does it (CdOn is false then)
                if (r == 0) { g_csh.waitT = now; return; }
            }
            g_csh.pl = g_bk.pl; g_csh.hp = h; g_csh.t0 = now + 700; g_csh.step = 0;
            AcquireSRWLockExclusive(&g_lock); CtPlayStart(&g_play, &g_trial, CT_EASY, now); ReleaseSRWLockExclusive(&g_lock);
            if ((CdOn() && CdShowFrom(g_csh.t0)) || CgShowFrom(g_csh.t0)) CshStage(CSH_GHOST); else CshInstead();
            return;
        }
        CtBkPress(now);
        g_bk.home = g_bk.cand; g_bk.putT = 0;
        if (!g_bk.home.have || !g_bk.home.floor) { g_csh.calmT = -1; return; }
        for (int i = 0; i < 3; ++i) if (g_stOk && g_stMap[i] == g_trial.s[0].stance && g_bk.home.stance >= 0 && g_bk.home.stance < 3) g_bk.home.stance = i;
        g_csh.pl = g_bk.pl; g_csh.hp = g_bk.home.hp; g_csh.calmT = now;
        InterlockedOr(&g_bk.want, CTBK_MOVE | CTBK_FILL);  // idle, in the trial's stance, with full Ki, the camera behind him: as before every try
        CshStage(CSH_SET);
        return;
    }
    if (stage == CSH_GHOST) {  // the strip follows the ghost by the clock
        if (CdShows()) { if (!CdFit()) { CshEnd(CSE_GHOST); return; } }  // it was there and is not any more: he does not begin all over
        else if (!CgFit(now - g_csh.t0)) { CshInstead(); return; }
        const int n = CtShowStepAt(&g_trial, now - g_csh.t0);
        if (n != g_csh.step) {
            g_csh.step = n;
            AcquireSRWLockExclusive(&g_lock); g_play.step = n; g_play.phase = n >= g_trial.n ? CTP_DONE : CTP_RUN; g_play.since = now; ReleaseSRWLockExclusive(&g_lock);
            g_sound = CTT_STEP | n << 8; if (g_wake) SetEvent(g_wake);
            InterlockedIncrement(&g_ver);
        }
        if (now - g_csh.t0 > CgEnd() + 400) CshEnd(CSE_DONE);
        return;
    }
    if (stage == CSH_SET) {
        if (g_bk.want || now - g_csh.calmT < CSH_SET_MS) return;
        memset(&g_csh.st, 0, sizeof g_csh.st); g_csh.in = g_csh.stick = g_csh.turned = 0; g_csh.fix = 0;
        memcpy(g_csh.base, in.held, sizeof g_csh.base);
        AcquireSRWLockExclusive(&g_lock); CtPlayStart(&g_play, &g_trial, CT_EASY, now); ReleaseSRWLockExclusive(&g_lock);
        g_csh.t0 = now - CtShowStart(&g_csh.plan) + 20; g_csh.last = now - g_csh.t0;
        CshStage(CSH_RUN);
        if (!CshIn(CshInputOf(ctrl))) { Log("shown: the player's input is of another kind"); CshOut(); CshEnd(CSE_OTHER); return; }
        CshFade(true);
        CgKeepFrom(g_csh.t0);
        Log("shown: begins, %d presses in %.1f s", g_csh.plan.presses, g_csh.plan.end / 1000.0);
        return;
    }
    AcquireSRWLockShared(&g_lock); const int phase = g_play.phase; const double since = g_play.since; ReleaseSRWLockShared(&g_lock);
    if (CshInputOf(ctrl) != (uint64_t)g_csh.obj) CshEnd(CSE_OTHER);
    else if (phase == CTP_FAIL) CshEnd(CSE_MISSED);
    else if (phase == CTP_DONE && now - since > CSH_SEEN_MS) CshEnd(CSE_DONE);
    else if (now - g_csh.t0 >= g_csh.plan.end) CshEnd(phase == CTP_DONE ? CSE_DONE : CSE_MISSED);
    else CshFade(true);
}
// ---- the worker's part
static const char* CtShowBegin(const Nioh3CoreApi* core, int strict, int on, bool ghost) {  // the trial is played already; ghost = there is one for it. nullptr = he gets ready, else why not
    g_csh.ghost = ghost; g_csh.made = 0; g_csh.can = false;
    if (ghost) g_csh.can = CshFind() && CtShowMake(&g_csh.plan, &g_trial);
    if (!ghost && !CshFind()) return "Combo Trials: \"Show me\" is not possible on this game version";
    if (!ghost && !CtShowMake(&g_csh.plan, &g_trial)) return "Combo Trials: this trial has no buttons to show";
    if (N3OnlineRead() != 0) return "Combo Trials: not online and not in co-op";
    if (g_bk.on) InterlockedExchange(&g_bk.on, CTBK_MOVE | CTBK_FILL);
    else if (!CtBkOpen(core, CTBK_MOVE | CTBK_FILL)) return "Combo Trials: \"Show me\" does not work without the way back to the start";
    if (!ghost && !g_bk.canMove) { if (!on) CtBkClose(); return "Combo Trials: \"Show me\" does not work without the way back to the start"; }
    g_csh.can = g_csh.can && g_bk.canMove;
    g_csh.strict = strict; g_csh.on = on; g_csh.waitT = g_csh.calmT = -1; g_csh.bodyT = 0; g_csh.core = core; g_csh.wait = CSW_NO; g_csh.ctrl = g_csh.pl = 0;
    InterlockedExchange(&g_csh.stop, 0); InterlockedExchange(&g_csh.told, 0);
    CshStage(CSH_WAIT);
    return nullptr;
}
static void CtShowStop(int why) { if (CtShowOn()) InterlockedCompareExchange(&g_csh.stop, why, 0); }  // the inputs end now, the rest with the next frame
static void CtShowOff() {  // the trial is left: everything off here and now, with no frame of the game
    if (!CtShowOn()) return;
    InterlockedCompareExchange(&g_csh.stop, CSE_LEFT, 0);
    CshAway();
    CshStage(CSH_OFF);
}
static bool CtShowJust() { return CtShowOn() || (g_csh.overAt && GetTickCount64() - (ULONGLONG)g_csh.overAt < 1000); }  // the key that ended it does not end the trial, too
static int CtShowSay(char* out, size_t n) {  // 1 = a short message for the player
    const LONG why = InterlockedExchange(&g_csh.told, 0);
    if (!why) return 0;
    if (why == CSE_DONE) snprintf(out, n, "Combo Trials: now you");
    else if (why == CSE_BUTTON || why == CSE_KEY) snprintf(out, n, "Combo Trials: stopped, now you");
    else if (why == CSE_LATE) snprintf(out, n, "Combo Trials: to be shown the trial, %s", k_ct_show_wait[g_csh.wait ? g_csh.wait : CSW_BUSY]);
    else snprintf(out, n, "Combo Trials: not shown to the end: %s", k_ct_show_end[why]);
    return 1;
}
static void CtShowView(CtView* v) {  // what the strip says meanwhile
    const LONG s = g_csh.stage;
    v->big[0] = v->ms[0] = 0; v->bad = v->gold = 0;
    snprintf(v->head, sizeof v->head, "Show me: %s", g_trial.title);
    if (s == CSH_GHOST) snprintf(v->sub, sizeof v->sub, "Watch the ghost. Any button stops it");
    else if (s == CSH_RUN) snprintf(v->sub, sizeof v->sub, "Watch. Any button stops it");
    else if (s == CSH_BACK) snprintf(v->sub, sizeof v->sub, "Back to the start");
    else snprintf(v->sub, sizeof v->sub, "Get ready: %s", k_ct_show_wait[s == CSH_WAIT && g_csh.wait ? g_csh.wait : CSW_BUSY]);
}
