// ct_double.h - NOT ON FOR PLAYERS YET. The ghost of "Show me" as a body of its own: the game's own double of the player (character 0x2F4D5) is summoned in front of him, made
// harmless, and does the ACTIONS of the recording himself, each at its time (70D0F0, the way Training starts one). So the game moves his head, clothes and swords; none of
// his models is touched here. The game draws its own animation over any pose written into him (game test of 23 December). More: docs/engineer/ghost-body.md.
// Only with SummonedGhost = 1 under [Test] in Nioh3ComboTrials.ini. Without that nothing here is called, and the ghost is the one of ct_ghost.h.
// It is asked for, watched and removed in a Core tick of its own (the game's thread, once per frame). That tick does not need the trial, the feed or the mod to be
// on: it runs for as long as a double is here or may still come. The show says in every frame that it wants it (CdWant); one second without that and it goes.
// The double is told apart by its player number (-1, the player has 0) and by the number the game gives to what is summoned (5000 and up).
// The character is only ever removed by the game's own queue (common/boss_spawn.h ActorDelete), after a look in the game's list of characters.
// Needs ct_ghost.h, ct_show.h, ct_back.h, and common/game_readers.h + boss_spawn.h.
#pragma once
#define CD_CHAR 0x2F4D5u
#define CD_FIRST 5000u       // the numbers the game gives to summoned characters begin here
#define CD_COME_MS 6000      // no double by then: his own character shows the trial
#define CD_WEAR_MS 1500      // its clothes and weapons may come this much later than its body
#define CD_LATE_MS 30000     // a double that comes this late is still removed
#define CD_QUIET_MS 1000
#define CD_ENEMY 3000.f      // cm. His blows are real ones: with an enemy this near he is not summoned, and goes
#define CD_FAR 60.f          // cm: further off than this when an action begins, he is put back on the recorded way first (the game's own call, it makes him idle)
#define CD_TURNED .35f       // and the same for the way he faces, in radians
#ifndef CD_STILL
#define CD_STILL(a) ((void (*)(uint64_t))GrFn(0x668D74))(a)
#define CD_START(ctrl, act) ((void (*)(uint64_t, uint64_t, uint64_t, float))GrFn(0x66C4A8))((ctrl), (act), 0, 0.f)
#endif
enum { CDS_OFF, CDS_LOAD, CDS_ASKED, CDS_HERE, CDS_LEAVING };
enum { CDR_WAIT, CDR_READY, CDR_NO };

typedef struct alignas(16) { uint8_t b[0x160]; } CdRequest;  // the game's is 0x150 long and copied with instructions that need 16
static struct {
    int found;                                                    // 0 not looked for, 1 yes, -1 no
    void* (*init)(void*); uint32_t (*ask)(const void*);
    uint32_t noHit, noDamage, noPush, noLock;
    volatile LONG sw, gate, state, no;                            // sw = the switch; no = not possible this time
    volatile LONG64 want;                                         // GetTickCount64 of the last frame that wanted it, 0 = it shall go
    int handle; volatile LONG id;                                 // the character asked for
    // the game's thread only
    uint64_t a; uint32_t key, num; bool ref, gone;
    ULONGLONG since, askedAt, hereAt, aiAt; uint32_t aiOn; int aiAgain; const char* why;
    // the actions of this show: how many of the recorded ones are over or begun; the one started in the last tick
    int done, started, taken, own, passed, put, nlast, lines, looked; uint32_t last; float far_; ULONGLONG enemyAt; bool enemy; uint32_t items; float ki;
} g_cd;
static bool CdOn() { return g_cd.sw && g_cd.found > 0 && g_cg.play.acts > 0 && !g_cd.no; }  // a trial recorded before there were actions: the drawn ghost

static bool CdFind() {  // the worker's thread; once
    if (g_cd.found) return g_cd.found > 0;
    static const char* const pat[5] = {kCtSummonPat, kCtQueuePat, kCtHarmPat, kCtPushOffPat, kCtLockOffPat};
    const uint8_t* m[5]; int c[5]; bool ok = true; GrPat p;
    for (int i = 0; i < 5; ++i) { m[i] = nullptr; c[i] = GrParse(pat[i], &p) ? GrScan(&p, &m[i]) : -1; ok &= c[i] == 1; }
    bool places = true;
#ifndef CT_TEST_BODY
    places = Grva(0x668D74) && Grva(0x3F9E58) && Grva(0x134314) && Grva(0x133440) && Grva(0x45B9E60) && Grva(0x1C1DF80) && Grva(0x4745348) && Grva(0x681E9C) && Grva(0x66C4A8) && Grva(0x1C27010);
#endif
    if (ok) {
        g_cd.init = (void* (*)(void*))m[0]; g_cd.ask = (uint32_t (*)(const void*))m[1];
        const uint32_t h[6] = {CshU32(m[2] + 6), CshU32(m[2] + 14), CshU32(m[2] + 26), CshU32(m[2] + 34), CshU32(m[2] + 46), CshU32(m[2] + 54)};  // each switch has two setters: +B3, +B4, +B5
        ok = h[0] == h[1] && h[2] == h[3] && h[4] == h[5] && h[2] == h[0] + 1 && h[4] == h[2] + 1 && h[4] < 0x4000;
        g_cd.noDamage = h[2]; g_cd.noHit = h[4]; g_cd.noPush = CshU32(m[3] + 18); g_cd.noLock = CshU32(m[4] + 70);
        ok = ok && g_cd.noPush < 0x1000 && g_cd.noLock < 0x10000;
    }
    ok = ok && places;
#ifndef CT_TEST_BODY
    if (ok) { const uint8_t* const f = (const uint8_t*)GrFn(0x668D74); for (int i = 0x14; i < 0x30 && !g_cd.aiOn; ++i) if (f[i] == 0x89 && f[i + 1] == 0x81) g_cd.aiOn = CshU32(f + i + 2); }  // mov [rcx+15A4],eax
#else
    g_cd.aiOn = 0x15A4;
#endif
    ok = ok && g_cd.aiOn && g_cd.aiOn < 0x4000;
    g_cd.found = ok ? 1 : -1;
    if (ok) Log("double: possible; no hit +0x%X, no damage +0x%X, no push +0x%X, no lock-on +0x%X", g_cd.noHit, g_cd.noDamage, g_cd.noPush, g_cd.noLock);
    else Log("double: not possible on this game version (%d / %d / %d / %d / %d matches, the rest %s)", c[0], c[1], c[2], c[3], c[4], places ? "found" : "not found");
    return ok;
}

// ---- the game's thread
static bool CdIs(uint64_t a) {  // never the player: neither the one of now nor one the game is just making
    __try {
        return g_cd.id && *(const volatile uint32_t*)a >> 4 == (uint32_t)g_cd.id && *(const volatile uint32_t*)(a + 4) >= CD_FIRST && *(const volatile int32_t*)(a + 0xAB94) == -1 && a != g_bk.pl && a != N3PlayerNow();
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static uint64_t CdInList(uint64_t a) {  // a = 0: any double; else this one, and it is still the same
    uint64_t cur[1024]; const int n = Actors(cur, 1024);
    for (int i = 0; i < n; ++i) {
        if (!CdIs(cur[i]) || (a && cur[i] != a)) continue;
        if (!a) return cur[i];
        __try { return *(const volatile uint32_t*)a == g_cd.key && *(const volatile uint32_t*)(a + 4) == g_cd.num ? a : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    }
    return 0;
}
static uint64_t CdActor() { return g_cd.state == CDS_HERE ? CdInList(g_cd.a) : 0; }
static void CdState(int s) { g_cd.since = GetTickCount64(); InterlockedExchange(&g_cd.state, s); }
static __attribute__((noinline)) void CdFree() {  // the reference to its files
    if (!g_cd.ref) return;
    g_cd.ref = false;
    __try { ResRelease((uint32_t)g_cd.id); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("double: its files could not be given back"); }
}
static void CdEnd() { CdFree(); g_cd.a = 0; CdState(CDS_OFF); InterlockedExchange(&g_cd.gate, 0); if (g_cd.want) InterlockedExchange(&g_cd.gate, 1); }
static void CdFail(const char* why) { Log("double: %s", why); InterlockedExchange(&g_cd.no, 1); InterlockedExchange64(&g_cd.want, 0); }
static __attribute__((noinline)) bool CdAsk() {  // the request to the game: it makes the character itself, early in the next frame
    static CdRequest r;
    __try {
        const uint64_t pl = N3PlayerNow();
        if (!pl || pl != g_bk.pl || !g_bk.nowOk) return false;
        const uint64_t key = *(const volatile uint64_t*)pl;
        if (!key || (key & 15)) return false;  // not the kind of character the game takes for an owner
        memset(&r, 0, sizeof r);
        g_cd.init(r.b);
        const float yaw = N3PlayerYaw(pl) * 0.0174532925f, s = sinf(yaw), c = cosf(yaw);
        float at[4]; memcpy(at, (const void*)(pl + 0x110), 16);
        at[0] += s * CG_AHEAD + c * CG_ASIDE; at[2] += c * CG_AHEAD - s * CG_ASIDE;
        const uint32_t who = (uint32_t)g_cd.id; const int32_t side = ActorTeam(pl);
        memcpy(r.b, &who, 4); memcpy(r.b + 0x10, at, 16); memcpy(r.b + 0x20, (const void*)(pl + 0x120), 64); memcpy(r.b + 0x60, &side, 4); memcpy(r.b + 0x80, &key, 8);
        const int32_t mine = *(const int32_t*)(r.b + 0x64), kind = *(const int32_t*)(r.b + 0x114); const uint8_t helper = r.b[0x149];
        if (mine != -1 || kind == 0 || kind == 1 || helper != 0xFF) { Log("double: the game's request is not as known (%d, %d, %u)", mine, kind, helper); return false; }  // it would be a player, look wrong, or be entered as a helper
        const int32_t id = (int32_t)g_cd.ask(r.b);
        Log("double: character %u (0x%X) asked for at %.0f %.0f %.0f, side %d, owner %llX, request %d", who, who, at[0], at[1], at[2], side, (unsigned long long)key, id);
        return id != -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// It does nothing on its own: the game's own "this one does not act" (668D74), and again when the game has turned it on since. Its first write is the switch itself.
static int CdActs(uint64_t a) {  // may fault. -1 = it has nothing that could act
    const uint64_t c = *(const volatile uint64_t*)(a + 0x3B0), ai = c ? *(const volatile uint64_t*)(c + 0x50) : 0;
    return ai && g_cd.aiOn ? *(const volatile uint32_t*)(ai + g_cd.aiOn) != 0 : -1;
}
static void CdStill(uint64_t a) {
    const ULONGLONG now = GetTickCount64();
    if (now - g_cd.aiAt < 100 || CdActs(a) != 1) return;
    g_cd.aiAt = now; ++g_cd.aiAgain;
    CD_STILL(a);
}
static __attribute__((noinline)) bool CdHarmless(uint64_t a) {
    __try {
        const uint64_t c = *(const volatile uint64_t*)(a + 0x3B0), c8 = c ? *(const volatile uint64_t*)(c + 8) : 0, push = *(const volatile uint64_t*)(a + 0x3C0);
        if (c8) { *(volatile uint8_t*)(c8 + g_cd.noHit) = 1; *(volatile uint8_t*)(c8 + g_cd.noDamage) = 1; }
        if (push) *(volatile uint8_t*)(push + g_cd.noPush) = 1;
        *(volatile uint8_t*)(a + g_cd.noLock) = 1;
        CdStill(a);
        return c8 != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static __attribute__((noinline)) void CdTell(uint64_t a) {  // what the test in the game needs to judge it
    __try {
        const uint64_t c = *(const volatile uint64_t*)(a + 0x3B0), c8 = c ? *(const volatile uint64_t*)(c + 8) : 0, push = *(const volatile uint64_t*)(a + 0x3C0); const float* p = (const float*)(a + 0x110);
        uint64_t hp = 0, top = 0; ActorHp(a, &hp, &top);
        Log("double: here after %llu ms: charId 0x%X, number %u, side %d (his %d), owner key %llX, player number %d, health %llu / %llu, at %.0f %.0f %.0f", GetTickCount64() - g_cd.askedAt, *(const uint32_t*)a >> 4, *(const uint32_t*)(a + 4), ActorTeam(a), ActorTeam(g_bk.pl),
            g_bk.pl ? *(const unsigned long long*)g_bk.pl : 0ull, *(const int32_t*)(a + 0xAB94), (unsigned long long)hp, (unsigned long long)top, p[0], p[1], p[2]);
        Log("double: targetable %d, can be hit %d, takes damage %d, pushes %d, acts on its own %d (-1 = cannot)", !*(const uint8_t*)(a + g_cd.noLock), c8 ? !*(const uint8_t*)(c8 + g_cd.noHit) : -1, c8 ? !*(const uint8_t*)(c8 + g_cd.noDamage) : -1, push ? !*(const uint8_t*)(push + g_cd.noPush) : -1,
            CdActs(a));
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("double: it cannot be read"); }
}
// ---- what he does
static uint64_t CdCtrl(uint64_t a) { const uint64_t c = *(const volatile uint64_t*)(a + 0x3B0); return c ? *(const volatile uint64_t*)(c + 8) : 0; }  // may fault
static uint32_t CdActOf(uint64_t ctrl) { const uint64_t p = *(const volatile uint64_t*)(ctrl + g_offs.act); return p ? *(const volatile uint32_t*)p : AO_ACT_NONE; }  // may fault
static bool CdPlace(uint64_t a, CgXf* at) {  // where his body is; may fault
    CgSkel s; const uint64_t m = *(const volatile uint64_t*)(a + 0x20);
    if (!m || !CgSkelOf(*(const uint64_t*)(m + 0x1B0), &s)) return false;
    CgGet(s.inst, at);
    return CgXfOk(at);
}
static uint32_t CdItems() {  // a sum over everything he owns, only compared before and after
    int n = 0; uint32_t size = 0, h = 2166136261u;
    __try { const uint8_t* const p = N3Items(&n, &size); for (int i = 0; p && i < n; ++i) { h = (h ^ N3ItemId(p + (size_t)i * size)) * 16777619u; h = (h ^ *(const volatile uint32_t*)(p + (size_t)i * size + 4)) * 16777619u; } } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return h;
}
static float CdKi() { uint64_t st = 0; __try { if (g_bk.pl) st = *(const volatile uint64_t*)(g_bk.pl + 0x3A0); return st ? *(const volatile float*)(st + 0xAC) : -1; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }  // the player's, for the log
static __attribute__((noinline)) void CdPlay(uint64_t a) {  // once per frame while he is shown: the action whose time has come
    __try {
        const uint64_t ctrl = CdCtrl(a); const double t = *g_ctGms - g_cg.t0;
        CgXf at, want; bool have = false; CgAct act = {}, prev = {0, AO_ACT_NONE}; int due;
        if (!ctrl) return;
        const uint32_t is = CdActOf(ctrl);
        const bool here = CdPlace(a, &at);
        AcquireSRWLockExclusive(&g_cg.lock);
        __try {
            due = CgActsDue(&g_cg.play, t);
            if (due > 0) act = g_cg.play.a[due - 1];
            if (due > 1) prev = g_cg.play.a[due - 2];
            if (here && CgAt(&g_cg.play, 0, t, &g_cg.p)) { want = g_cg.p.at; CgMoved(&g_cg.move, &want); have = true; }
        } __finally { ReleaseSRWLockExclusive(&g_cg.lock); }
        const float dx = have ? at.p[0] - want.p[0] : 0, dz = have ? at.p[2] - want.p[2] : 0, off = sqrtf(dx * dx + dz * dz);
        if (off > g_cd.far_) g_cd.far_ = off;
        if (g_cd.nlast) {
            g_cd.nlast = 0;
            if (is == g_cd.last) ++g_cd.taken; else if (g_cd.lines++ < 40) Log("double: action 0x%X was not taken, he is in 0x%X", g_cd.last, is);
        }
        if (due <= g_cd.done) return;
        if (due - g_cd.done > 1) { g_cd.passed += due - g_cd.done - 1; }  // several in one frame: the last one counts
        g_cd.done = due;
        if (is == act.act && prev.act != act.act) { ++g_cd.own; if (g_cd.lines++ < 40) Log("double: action 0x%X at %d ms: he is in it already", act.act, act.ms); return; }  // it follows by itself
        const float turned = have ? remainderf(CgYaw(at.q) - CgYaw(want.q), 6.2831853f) : 0;
        const bool put = have && (off > CD_FAR || fabsf(turned) > CD_TURNED);
        if (put) { ++g_cd.put; N3PlayerPut(a, want.p[0], *(const volatile float*)(a + 0x114), want.p[2], CgYaw(want.q) * 57.2957795f); }
        CD_START(ctrl, act.act);
        ++g_cd.started; g_cd.last = act.act; g_cd.nlast = 1;
        if (g_cd.lines++ < 40) Log("double: action 0x%X at %d ms (now %.0f), he was in 0x%X; %.0f cm off the recorded way, turned by %.2f%s", act.act, act.ms, t, is, off, turned, put ? ": put right" : "");
    } __except (EXCEPTION_EXECUTE_HANDLER) { CdFail("an action could not be started"); }
}
// How he looks next to the player, for the test in the game: every place for a model of both, once in a show. Nothing is decided by these numbers.
static __attribute__((noinline)) void CdModel(const char* whose, int slot, const uint8_t* e, uint64_t x, const CgXf* body) {
    __try {
        CgSkel s; CgXf at = {}; const uint64_t h = *(const volatile uint64_t*)(x + 0x1B0), inst = h ? *(const volatile uint64_t*)(h + 0x28) : 0;
        const bool sk = CgSkelOf(h, &s);
        if (inst) CgGet(inst, &at);
        Log("double: %s model %d: %s%d bones, %.0f %.0f %.0f from the body, size %.2f, fade %.2f, opacity %.2f, seen %d %d %d", whose, slot, e && e[g_cg.unused] ? "out of use, " : "", sk ? s.n : 0, at.p[0] - body->p[0], at.p[1] - body->p[1], at.p[2] - body->p[2], at.s[0],
            g_csh.fade ? *(const volatile float*)(x + g_csh.fade) : -1.f, inst ? *(const volatile float*)(inst + 0xB8) : -1.f, *(const volatile uint8_t*)(x + 0x3AF), *(const volatile uint8_t*)(x + 0x3B0), *(const volatile uint8_t*)(x + 0x3B1));
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("double: %s model %d: cannot be read", whose, slot); }
}
static __attribute__((noinline)) void CdLooks(uint64_t c, const char* whose) {
    __try {
        CgXf body = {}; CdPlace(c, &body);
        const uint64_t ctrl = CdCtrl(c), st = *(const volatile uint64_t*)(c + 0x3A0); int32_t slot = -1;
        if (st) __try { slot = *(const volatile int32_t*)(st + 0x2470); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        Log("double: %s action 0x%X, stance %d, weapon place %d", whose, ctrl ? CdActOf(ctrl) : 0, ctrl && g_stanceOff ? ReadStance(ctrl) : -1, slot);
        CdModel(whose, -1, nullptr, *(const volatile uint64_t*)(c + 0x20), &body);
        uint64_t s = *(const volatile uint64_t*)(c + g_cg.alt), x;
        if (!s || !*(const volatile int32_t*)(c + g_cg.count)) s = c + g_cg.own;
        for (uint32_t o = 0; o < g_cg.bytes; o += 0x340) if ((x = *(const volatile uint64_t*)(s + o + 0x10)) != 0 && (x = *(const volatile uint64_t*)(x + 0x20)) != 0) CdModel(whose, (int)(o / 0x340), (const uint8_t*)(s + o), x, &body);
        uint64_t m[CG_PARTS]; int8_t role[CG_PARTS]; const int n = CgModels(c, m, role, true);
        for (int i = 0; i < n; ++i) if (role[i] > 0) CdModel(whose, 100 + role[i], nullptr, m[i], &body);  // a weapon of his list
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("double: %s looks cannot be read", whose); }
}
static __attribute__((noinline)) bool CdEnemy() {  // one that is alive and near, asked 4 times a second
    const ULONGLONG now = GetTickCount64();
    if (g_cd.enemyAt && now - g_cd.enemyAt < 250) return g_cd.enemy;
    g_cd.enemyAt = now; g_cd.enemy = false;
    uint64_t cur[1024]; const uint64_t pl = g_bk.pl; const int n = pl ? Actors(cur, 1024) : 0, side = pl ? ActorTeam(pl) : 0;
    for (int i = 0; i < n && !g_cd.enemy; ++i) __try {
        uint64_t hp = 0, top = 0;
        if (cur[i] == pl || ActorTeam(cur[i]) == side || !ActorHp(cur[i], &hp, &top) || !hp) continue;
        const float *p = (const float*)(pl + 0x110), *e = (const float*)(cur[i] + 0x110); const float x = p[0] - e[0], y = p[1] - e[1], z = p[2] - e[2], d = sqrtf(x * x + y * y + z * z);
        if (d < CD_ENEMY) { g_cd.enemy = true; Log("double: an enemy is near (0x%X, %.0f cm)", *(const uint32_t*)cur[i] >> 4, d); }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return g_cd.enemy;
}
static bool CdWanted() { const ULONGLONG w = (ULONGLONG)g_cd.want; return w && GetTickCount64() - w < CD_QUIET_MS; }
static void CdRemove(uint64_t a) {
    Log("double: removed (%s) after %llu ms; its own acting was turned off %d times", g_cd.why ? g_cd.why : "nobody wants it any more", GetTickCount64() - g_cd.hereAt, g_cd.aiAgain);
    g_cd.gone = true;
    __try { ActorDelete(a); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("double: the game's removal failed"); }
}
static void CdTick(void*) {  // Core's tick
    const ULONGLONG now = GetTickCount64(), in = now - g_cd.since;
    const bool want = CdWanted() && lg_on() && N3OnlineRead() == 0;
    uint64_t a;
    switch (g_cd.state) {
    case CDS_OFF:
        if (!want) { InterlockedExchange64(&g_cd.want, 0); CdEnd(); return; }
        if (!g_bk.nowOk || !g_bk.pl || g_bk.pl != N3PlayerNow()) return;
        InterlockedExchange(&g_cd.id, (LONG)CD_CHAR);
        if (CdInList(0)) { CdFail("the game has one of its own here"); return; }
        g_cd.gone = false; g_cd.aiAt = 0; g_cd.aiAgain = 0; g_cd.a = 0; g_cd.why = nullptr; g_cd.askedAt = now;
        __try { ResRequest((uint32_t)g_cd.id); g_cd.ref = true; } __except (EXCEPTION_EXECUTE_HANDLER) { CdFail("its files cannot be asked for"); return; }
        CdState(CDS_LOAD);
        return;
    case CDS_LOAD: {
        if (!want) { Log("double: not needed any more, it was not asked for"); CdEnd(); return; }
        uint64_t st, hp;
        if (!ResReady((uint32_t)g_cd.id) || !g_bk.nowOk || N3EventScene() || !CtBkAlive(g_bk.pl, &st, &hp)) return;
        Log("double: its files are there after %llu ms", in);
        if (CdInList(0)) { CdFail("the game has one of its own here"); return; }
        if (!CdAsk()) { CdFail("the game does not take the request"); return; }
        CdState(CDS_ASKED);
        return;
    }
    case CDS_ASKED:
        if ((a = CdInList(0)) != 0) {
            g_cd.a = a; g_cd.key = *(volatile uint32_t*)a; g_cd.num = *(volatile uint32_t*)(a + 4); g_cd.hereAt = now;
            CdHarmless(a); CdTell(a);
            CdState(CDS_HERE);
        } else if (!want) CdState(CDS_LEAVING);
        return;
    case CDS_HERE:
        if (!CdInList(g_cd.a)) { Log("double: gone by itself after %llu ms", now - g_cd.hereAt); CdFail("it is not there any more"); CdEnd(); return; }
        if (!want) {
            CdRemove(g_cd.a); CdState(CDS_LEAVING);
            if (g_cd.done) Log("double: %d of %d actions had their time: %d started, %d of them taken, %d he was in already, %d passed over; put right %d times, %.0f cm off the recorded way at most; the player's Ki %.0f -> %.0f, his items %s", g_cd.done, g_cg.play.acts, g_cd.started, g_cd.taken, g_cd.own, g_cd.passed, g_cd.put, g_cd.far_, g_cd.ki, CdKi(), CdItems() == g_cd.items ? "as before" : "NOT as before");
            g_cd.done = 0;
            return;
        }
        CdHarmless(g_cd.a);
        if (g_cg.mode == CGM_BODY) {
            CdPlay(g_cd.a);
            if (!g_cd.looked && *g_ctGms - g_cg.t0 > 300) { g_cd.looked = 1; static int shows; if (shows++ < 3) { CdLooks(g_bk.pl, "his"); CdLooks(g_cd.a, "its"); } }
        }
        return;
    case CDS_LEAVING:
        if (g_cd.gone) {
            if (!CdInList(g_cd.a)) { Log("double: it is gone"); CdEnd(); return; }
            CdHarmless(g_cd.a);
            if (in > 1000) { CdRemove(g_cd.a); CdState(CDS_LEAVING); }  // once more
        } else if ((a = CdInList(0)) != 0) {  // it comes after all
            g_cd.a = a; g_cd.key = *(volatile uint32_t*)a; g_cd.num = *(volatile uint32_t*)(a + 4); g_cd.hereAt = now; g_cd.why = "it came too late";
            CdHarmless(a); CdRemove(a); CdState(CDS_LEAVING);
        } else if (in > CD_LATE_MS) { Log("double: it never came"); CdEnd(); }
        return;
    }
}

// ---- the show's part (the feed)
static void CdLeave(const char* why) {  // any thread
    if (!InterlockedExchange64(&g_cd.want, 0)) return;
    g_cd.why = why;
}
static bool CdWorn(uint64_t pl, uint64_t a) {  // it wears and carries as many things as he does
    uint64_t m[CG_PARTS]; int8_t role[CG_PARTS]; int n[2][2] = {};
    for (int k = 0; k < 2; ++k) for (int i = CgModels(k ? a : pl, m, role, true) - 1; i >= 0; --i) ++n[k][role[i] > 0];
    static int told; const bool same = n[1][0] >= n[0][0] && n[1][1] >= n[0][1], late = GetTickCount64() - g_cd.hereAt > CD_WEAR_MS;
    if (!same && !late) return false;
    if (n[1][0] && told++ < 20) Log("double: %d models of body and clothes (his %d), %d weapons (his %d), after %llu ms", n[1][0], n[0][0], n[1][1], n[0][1], GetTickCount64() - g_cd.hereAt);
    return n[1][0] > 0;
}
static __attribute__((noinline)) bool CdStands(uint64_t a) {  // its body has been put where the character is: in its first frame it may still be nowhere
    __try {
        CgXf at; const float* p = (const float*)(a + 0x110);
        if (!CdPlace(a, &at)) return false;
        return fabsf(at.p[0] - p[0]) < 150 && fabsf(at.p[1] - p[1]) < 150 && fabsf(at.p[2] - p[2]) < 150;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static int CdAsked(const Nioh3CoreApi* core, ULONGLONG waited) {  // once per frame while he waits for it
    if (g_cd.no) return CDR_NO;
    if (waited > CD_COME_MS) { Log("double: it did not come in time (state %d)", (int)g_cd.state); CdLeave("too late"); return CDR_NO; }
    if (!g_cd.handle && (!NIOH3_CORE_HAS_V4(core) || !core->tick_add || (g_cd.handle = core->tick_add(62, CdTick, nullptr, &g_cd.gate, "ComboTrials")) == 0)) { Log("double: Core gave no tick"); return CDR_NO; }
    if (CdEnemy()) { CdLeave("an enemy is near"); return CDR_NO; }
    if (g_cd.state == CDS_LEAVING) return CDR_WAIT;  // the last one first
    InterlockedExchange64(&g_cd.want, (LONG64)GetTickCount64());
    InterlockedExchange(&g_cd.gate, 1);
    const uint64_t a = CdActor();
    return a && CdStands(a) && CdWorn(g_bk.pl, a) ? CDR_READY : CDR_WAIT;
}
static int CdReady(const Nioh3CoreApi* core, ULONGLONG waited) { const int r = CdAsked(core, waited); if (r == CDR_NO) InterlockedExchange(&g_cd.no, 1); return r; }
static __attribute__((noinline)) bool CdShowFrom(double t0) {  // he does the kept actions from now on, from where he stands
    const uint64_t a = CdActor(); bool ok = false;
    AcquireSRWLockExclusive(&g_cg.lock);
    g_cg.t0 = t0; g_cd.done = g_cd.started = g_cd.taken = g_cd.own = g_cd.passed = g_cd.put = g_cd.nlast = g_cd.lines = g_cd.looked = 0; g_cd.far_ = 0;
    if (a) __try {
        CgXf at;
        ok = CdPlace(a, &at) && CgAt(&g_cg.play, 0, 0, &g_cg.p);
        if (ok) CgPlace(&at, 0, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
    ReleaseSRWLockExclusive(&g_cg.lock);
    if (!ok) { Log("double: not shown, it has no body with bones, or there is no first pose"); InterlockedExchange(&g_cd.no, 1); return false; }
    g_cd.items = CdItems(); g_cd.ki = CdKi();
    InterlockedExchange(&g_cg.dead, 0); InterlockedExchange(&g_cg.mode, CGM_BODY);
    Log("double: begins, it does %d recorded actions over %.1f s", g_cg.play.acts, CgEnd() / 1000);
    return true;
}
static bool CdShows() { return g_cg.mode == CGM_BODY; }
static bool CdFit() {  // the feed, while it is shown
    if (g_cg.dead || g_cd.no || !CdActor()) return false;
    if (CdEnemy()) { CdLeave("an enemy came near"); return false; }
    InterlockedExchange64(&g_cd.want, (LONG64)GetTickCount64());
    return true;
}
