// enemies_cmd.h - test commands for the regular enemies, the groups and the waves, so a test needs no menu. OFF FOR PLAYERS: only when a file
// Nioh3Bosses.test lies next to the DLL when the game starts. Then Nioh3Bosses.cmd is looked for twice a second, read, deleted and carried out
// on the game's thread. The words: enemies_waves_calc.h (EcParse). Every answer is in the tool's log, "BOSSES TEST".
static volatile LONG g_ecOn, g_ecHave;
static char g_ecText[1024];
static struct { EcCmd c; int room; uint32_t group; uint64_t next; int run; } g_ecRooms;
static int g_ecInvuln, g_ecLines;
#define EC_TAG "BossesTest"

static DWORD WINAPI EcWorker(LPVOID p) {
    char f[MAX_PATH]; (void)p;
    snprintf(f, sizeof f, "%s\\Nioh3Bosses.cmd", g_dir);
    DeleteFileA(f);  // one left over from the last run is not this run's
    for (;; Sleep(500)) {
        if (g_ecHave || !g_ready) continue;
        HANDLE h = CreateFileA(f, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0); DWORD n = 0;
        if (h == INVALID_HANDLE_VALUE) continue;
        const BOOL ok = ReadFile(h, g_ecText, sizeof g_ecText - 1, &n, 0);
        CloseHandle(h);
        if (!ok || !n) continue;  // still being written
        DeleteFileA(f); g_ecText[n] = 0;
        InterlockedExchange(&g_ecHave, 1);
    }
}
static int BsEnsureTick(void);
static void EcStart(void) {  // worker, once the addresses are known
    char f[MAX_PATH]; snprintf(f, sizeof f, "%s\\Nioh3Bosses.test", g_dir);
    if (GetFileAttributesA(f) == INVALID_FILE_ATTRIBUTES) return;
    InterlockedExchange(&g_ecOn, 1);
    Log("BOSSES TEST mode (Nioh3Bosses.test is here): commands from Nioh3Bosses.cmd");
    HANDLE t = CreateThread(0, 0, EcWorker, 0, 0, 0); if (t) CloseHandle(t);
    BsEnsureTick();
}

// ---- the game's thread, under g_bsLock
static void EcOwners(void) {
    uint64_t cm = 0, c0 = 0, reg = 0, arr = 0, cnt = 0, me = PlayerChar(); int live = 0, enemies = 0, usable = 0, acts = 0; char ids[200] = "";
    EnSnap();
    if (GrRd64(Grva(0x45B9E40), &cm) && cm && Rd64(cm, &c0) && c0 && Rd64(c0 + 0x48, &reg) && reg && Rd64(reg, &arr)) Rd64(reg + 8, &cnt);
    for (uint64_t i = 0; arr && i < cnt && i < 65536; ++i) {
        uint64_t idw = 0, w = 0, a = 0, rec = 0;
        if (!Rd64(arr + i * 16, &idw) || !Rd64(arr + i * 16 + 8, &w) || !w || !Rd64(w, &a) || !a || a == me) continue;
        const uint32_t id = (uint32_t)idw; Rd64(w + 0x18, &rec);
        ++live; enemies += rec != 0;
        if (id <= 1 || id >= 0x10000000 || EnOwnerSkip(id, 0)) continue;
        ++usable; { const size_t l = strlen(ids); if (l < sizeof ids - 24) snprintf(ids + l, sizeof ids - l, " %u%s", id, rec ? "e" : ""); }
    }
    for (int i = 0; i < g_enSnap.n; ++i) acts += EnActs(g_enSnap.a[i]) == 1;
    Log("BOSSES TEST owners: %llu placements, %d with a living character (%d enemies), %d free to use:%s", (unsigned long long)cnt, live, enemies, usable, ids);
    Log("BOSSES TEST owners: %d characters in the world, %d with an acting AI; without an owner: %s", g_enSnap.n, acts, g_erOk ? "possible" : "NOT possible on this game version");
}
static __attribute__((noinline)) uint32_t EcAction(uint64_t a) {  // the number of the move it does now
    uint64_t c = 0, k = 0, p = 0;
    if (!Rd64(a + 0x3B0, &c) || !c || !Rd64(c + 8, &k) || !k || !Rd64(k + 0xE8, &p) || !p) return 0;
    __try { return *(volatile uint32_t*)p; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static int EcRoom(uint64_t now) {  // the next group
    N3EnemyReq r[N3_EN_GROUP_MAX]; float me[4]; const EcCmd* c = &g_ecRooms.c; int ids[N3_EN_GROUP_MAX];
    if (!PlayerPos(me)) return 0;
    const float head = N3CamYawDeg();
    memset(r, 0, sizeof r); ++g_ecRooms.group;
    for (int i = 0; i < c->total; ++i) {
        r[i].size = sizeof r[i]; r[i].chr = EcKind(c, i); r[i].flags = N3_EF_FLOOR | N3_EF_CLEAN; r[i].group = g_ecRooms.group;
        EgPlace(i, c->total, me, head, c->dist, r[i].pos, &r[i].yaw); strcpy(r[i].owner, EC_TAG);
    }
    const int n = EnAsk(r, c->total, ids, now);
    for (int i = 0; i < n; ++i) { EnSlot* s = EnFind(&g_en, ids[i]); if (s) s->force = c->way; }
    ++g_ecRooms.room;
    Log("BOSSES TEST room %d of %d: group %u, %d enemies asked for%s", g_ecRooms.room, c->rooms, g_ecRooms.group, c->total, n ? "" : ": REFUSED");
    return n;
}
static __attribute__((noinline)) int EcKill(uint64_t a) {  // the game's own death (786C84), as Training's test command; never the player
    __try {
        const uint64_t comp = *(uint64_t*)(a + 0x3B0);
        if (a == PlayerChar() || !comp || !Grva(0x786C84) || *(uint32_t*)(a + (TrIsDlc2() ? 0xAB94u : 0xAB84u)) != 0xFFFFFFFFu) return 0;
        ((void (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))GrFn(0x786C84))(comp, 0, 0, 0xFFFFFFFFull, 0, 1, 0, 0, 1);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) int EcHp(uint64_t a, int thou) {
    uint64_t st = 0, max = 0, back = 0;
    if (!g_hpSetOk || !Rd64(a + 0x3A0, &st) || !st || !Rd64(st + 0x50, &max) || !max) return 0;
    const uint64_t target = BsHpFromThou(max, thou);
    if (!target) return 0;
    __try { ((void (*)(uint64_t, uint64_t))GrFn(0x66C188))(st + 0x38, target); back = *(volatile uint64_t*)(st + 0x58); }
    __except (EXCEPTION_EXECUTE_HANDLER) { back = ~0ull; }
    if (back != target) {
        __try { *(volatile uint64_t*)(st + 0x58) = target; back = *(volatile uint64_t*)(st + 0x58); }
        __except (EXCEPTION_EXECUTE_HANDLER) { back = ~0ull; }
    }
    return back == target;
}
static __attribute__((noinline)) int EcKiRead(uint64_t a, float* cur, float* max, float* redDmg) {
    uint64_t st = 0;
    *cur = *max = *redDmg = 0.0f;
    if (!Rd64(a + 0x3A0, &st) || !st) return 0;
    __try { *cur = *(volatile float*)(st + 0xAC); *max = *(volatile float*)(st + 0xB0); *redDmg = *(volatile float*)(st + 0x120); return 1; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) int EcYawDeg(uint64_t a, float* yawDeg) {
    float sx = 0.0f, cz = 0.0f;
    *yawDeg = 0.0f;
    __try { sx = *(volatile float*)(a + 0x140); cz = *(volatile float*)(a + 0x148); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (sx * sx + cz * cz < 1e-6f) return 0;
    *yawDeg = atan2f(sx, cz) * 57.2957795f;
    return 1;
}
static float EcAngToPlayer(float bossYawDeg, const float bp[3], const float me[4]) {
    const float dx = me[0] - bp[0], dz = me[2] - bp[2];
    if (dx * dx + dz * dz < 1.0f) return 0.0f;
    float a = atan2f(dx, dz) * 57.2957795f - bossYawDeg;
    while (a > 180.0f) a -= 360.0f;
    while (a <= -180.0f) a += 360.0f;
    return a;
}
static __attribute__((noinline)) int EcState23(uint64_t a) {
    uint64_t ai = 0;
    if (!Grva(0x4893B8) || !Rd64(a + 0x3B0, &ai) || !ai) return 0;
    __try { return ((uint8_t (*)(uint64_t, uint32_t))GrFn(0x4893B8))(ai, 0x23) ? 1 : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) int EcDarkRealm(uint64_t a) {
    if (Grva(0x9BB014)) { __try { if (((uint8_t (*)(uint64_t))GrFn(0x9BB014))(a)) return 1; } __except (EXCEPTION_EXECUTE_HANDLER) {} }
    uint64_t mgr = 0;
    if (GrRd64(Grva(0x45BC1A8), &mgr) && mgr) { __try { return *(volatile uint8_t*)mgr != 0; } __except (EXCEPTION_EXECUTE_HANDLER) {} }
    return 0;
}
static __attribute__((noinline)) int EcSetKi(uint64_t a, int pct) {
    uint64_t st = 0; float max = 0.0f, loss = 0.0f; int dead = 0, broken = 0;
    if (!Grva(0x2F88D0) || !Rd64(a + 0x3A0, &st) || !st) return 0;
    __try {
        dead = *(volatile int32_t*)(st + 0x48) == 1;
        max = *(volatile float*)(st + 0xB0); loss = *(volatile float*)(st + 0x120);
        if (Grva(0x844FE4)) broken = ((uint8_t (*)(uint64_t))GrFn(0x844FE4))(st + 0x98) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (dead || !(max > 0.0f) || broken || EcState23(a)) return 0;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    float target = max * (float)pct / 100.0f;
    if (target < 0.5f) target = 0.5f;  // 0% -> 0.5 Ki (1 hit from clean native Ki break, per boss_vitals.h)
    __try {
        if (loss > 0.0f && loss <= max && target > max - loss + 0.25f) *(volatile float*)(st + 0x120) = 0.0f;
        ((void (*)(uint64_t, float))GrFn(0x2F88D0))(st + 0x98, target);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) int EcSetMaxKi(uint64_t a, int pct) {
    uint64_t st = 0; float max = 0.0f; int dead = 0, broken = 0;
    if (!Grva(0x2F88D0) || !Rd64(a + 0x3A0, &st) || !st) return 0;
    __try {
        dead = *(volatile int32_t*)(st + 0x48) == 1;
        max = *(volatile float*)(st + 0xB0);
        if (Grva(0x844FE4)) broken = ((uint8_t (*)(uint64_t))GrFn(0x844FE4))(st + 0x98) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (dead || !(max > 0.0f) || broken || EcState23(a)) return 0;
    if (pct < 1) pct = 1;
    if (pct > 100) pct = 100;
    const float loss = max * (float)(100 - pct) / 100.0f;
    __try {
        *(volatile float*)(st + 0x120) = loss;
        ((void (*)(uint64_t, float))GrFn(0x2F88D0))(st + 0x98, 0.5f);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void EcStatus(void) {
    N3WaveInfo w; w.size = sizeof w; WvInfo(&w);
    for (int i = 0; i < EG_MAX; ++i) {
        const EnGroup* g = &g_eg.g[i]; int wait, alive;
        if (!g->group || strcmp(g->tag, EC_TAG)) continue;
        EgCount(&g_en, g, &wait, &alive);
        Log("BOSSES TEST group %u: asked %d, waiting %d, alive %d, dead %d, gone %d, failed %d%s", g->group, g->asked, wait, alive, g->dead, g->gone, g->failed, EgCleared(g, GetTickCount64()) ? ", CLEARED" : g->cut ? ", cut off by a load" : "");
    }
    Log("BOSSES TEST waves: state %d, %d rounds won, %d to come; running %d (%d enemies, %d woken, %d dead)", w.state, w.rounds, w.left, w.running, w.members, w.woken, w.dead);
}
static void EcDo(const char* line, uint64_t now) {
    EcCmd c; int n = 0; const int op = EcParse(line, &c);
    if (op == EC_NONE) return;
    Log("BOSSES TEST command: %s%s", line, op == EC_BAD ? " (NOT UNDERSTOOD)" : "");
    if (op == EC_OWNERS) EcOwners();
    else if (op == EC_STATUS) EcStatus();
    else if (op == EC_WAVE) WvRepeat(c.n, c.gap);
    else if (op == EC_ENEMY) { g_ecRooms.c = c; g_ecRooms.room = 0; g_ecRooms.run = 1; g_ecRooms.next = now; }
    else if (op == EC_HEAL) {
        const uint64_t pc = PlayerChar();
        const int ok = pc ? EcHp(pc, 1000) : 0;
        Log("BOSSES TEST heal: player HP %s", ok ? "refilled" : "FAILED");
    } else if (op == EC_INVULN) {
        g_ecInvuln = c.n;
        Log("BOSSES TEST invuln: %s", g_ecInvuln ? "ON (player HP refilled every tick)" : "OFF");
    } else if (op == EC_BOSS) {
        g_ecLines = 0;
        BsSlot* s = BsAlloc(&g_bs, N3_BK_SPAWNED, EC_TAG);
        if (s) {
            s->chr = c.chr[0]; s->mission = 0; s->flags = N3_SP_BY_CHR | N3_SP_BAR;
            s->dist = c.dist; s->t0 = now;
            BsFwInstall();
            Log("BOSSES TEST boss queued: slot %d, chr %u dist=%.0f (with Boss HP bar)", s->id, s->chr, s->dist);
        } else Log("BOSSES TEST boss REFUSED: no free boss slots");
    } else if (op == EC_STOP) {
        g_ecRooms.run = 0; g_ecLines = 0;
        int nb = 0;
        for (int i = 0; i < BS_MAX; ++i) {
            BsSlot* s = &g_bs.s[i];
            if (s->id && s->kind == N3_BK_SPAWNED && !strcmp(s->tag, EC_TAG) && BsLive(s)) { s->despawn = 1; s->fade = 0; ++nb; }
        }
        Log("BOSSES TEST stop: %d enemies, %d bosses taken out", EnGroupOut(EC_TAG, 0, now), nb);
    } else if (op == EC_KILL || op == EC_HP || op == EC_SETHP || op == EC_SETKI || op == EC_SETMAXKI) {
        for (int i = 0; i < EN_MAX; ++i) {
            const EnSlot* s = &g_en.s[i];
            if (!s->id || s->state != N3_BS_ALIVE || strcmp(s->tag, EC_TAG) || ActorByHandle(s->handle) != s->actor) continue;
            n += op == EC_KILL ? EcKill(s->actor) : op == EC_SETKI ? EcSetKi(s->actor, c.n) : op == EC_SETMAXKI ? EcSetMaxKi(s->actor, c.n) : EcHp(s->actor, op == EC_SETHP ? c.n * 10 : c.n);
        }
        for (int i = 0; i < BS_MAX; ++i) {
            const BsSlot* s = &g_bs.s[i];
            if (!s->id || s->kind != N3_BK_SPAWNED || s->state != N3_BS_ALIVE || strcmp(s->tag, EC_TAG) || ActorByHandle(s->handle) != s->actor) continue;
            n += op == EC_KILL ? EcKill(s->actor) : op == EC_SETKI ? EcSetKi(s->actor, c.n) : op == EC_SETMAXKI ? EcSetMaxKi(s->actor, c.n) : EcHp(s->actor, op == EC_SETHP ? c.n * 10 : c.n);
        }
        if (op == EC_SETHP || op == EC_SETKI || op == EC_SETMAXKI) Log("BOSSES TEST %s %d%%: %d enemies/bosses", op == EC_SETHP ? "sethp" : op == EC_SETKI ? "setki" : "setmaxki", c.n, n);
        else Log("BOSSES TEST %s: %d enemies/bosses", op == EC_KILL ? "kill" : "hp", n);
    }
}
static void EcWatch(uint64_t now) {  // while enemies/bosses of the test live: each one's moves and, every 500 ms, combat telemetry
    static struct { int id; uint32_t act; } k[EN_MAX], kb[BS_MAX]; static uint64_t beat, php;
    uint64_t c = 0, m = 0; int dead = 0, n = 0; float me[4]; const int due = now - beat >= 500;
    if (!PlayerPos(me)) return;
    for (int i = 0; i < EN_MAX; ++i) {
        const EnSlot* s = &g_en.s[i];
        if (!s->id || s->state != N3_BS_ALIVE || strcmp(s->tag, EC_TAG)) continue;
        ++n;
        const uint32_t act = EcAction(s->actor); const float x = s->at[0] - me[0], z = s->at[2] - me[2]; const int d = (int)sqrtf(x * x + z * z);
        if (k[i].id != s->id || k[i].act != act) { k[i].id = s->id; k[i].act = act; if (g_ecLines < 60000) { ++g_ecLines; Log("BOSSES TEST move: enemy %d -> 0x%X at %d cm", s->id, act, d); } }
        if (due && g_ecLines < 60000) { ++g_ecLines; Log("BOSSES TEST enemy %d (chr %u): HP %llu / %llu, %d cm from you, went %d cm, AI %d", s->id, s->chr, (unsigned long long)s->hp, (unsigned long long)s->hpMax, d, s->moved, EnActs(s->actor)); }
    }
    for (int i = 0; i < BS_MAX; ++i) {
        const BsSlot* s = &g_bs.s[i];
        if (!s->id || s->kind != N3_BK_SPAWNED || s->state != N3_BS_ALIVE || !s->actor || strcmp(s->tag, EC_TAG)) continue;
        ++n;
        float bp[3] = {me[0], me[1], me[2]}; EnAt(s->actor, bp);
        const uint32_t act = EcAction(s->actor); const float x = bp[0] - me[0], z = bp[2] - me[2]; const int d = (int)sqrtf(x * x + z * z);
        if (kb[i].id != s->id || kb[i].act != act) { kb[i].id = s->id; kb[i].act = act; if (g_ecLines < 60000) { ++g_ecLines; Log("BOSSES TEST move: boss %d -> 0x%X at %d cm", s->id, act, d); } }
        if (due && g_ecLines < 60000) {
            float kc = 0.0f, km = 0.0f, kloss = 0.0f, yaw = 0.0f;
            EcKiRead(s->actor, &kc, &km, &kloss);
            float kmax = km - kloss;
            if (kmax < 0.0f || !(kmax == kmax)) kmax = 0.0f;
            EcYawDeg(s->actor, &yaw);
            const float ang = EcAngToPlayer(yaw, bp, me);
            ++g_ecLines;
            Log("BOSSES TEST boss %d (chr %u): HP %llu / %llu, %d cm from you, AI %d, bar %d, ki %.1f/%.1f maxki %.1f reddmg %.1f, yaw %.1f ang %.1f, row 0x%X, state23 %d, dr %d",
                s->id, s->chr, (unsigned long long)s->hp, (unsigned long long)s->hpMax, d,
                EnActs(s->actor), g_bar.shown && g_bar.slot == s->id ? 1 : 0,
                kc, km, kmax, kloss, yaw, ang, act, EcState23(s->actor), EcDarkRealm(s->actor));
        }
    }
    if (due) beat = now;
    const uint64_t pc = PlayerChar();
    if (!pc) { php = 0; return; }
    ActorDeadNow(pc, &dead, &c, &m);
    if (n && php && c < php) Log("BOSSES TEST you were hit: HP %llu -> %llu of %llu", (unsigned long long)php, (unsigned long long)c, (unsigned long long)m);
    if (g_ecInvuln && !dead && m && c < m && EcHp(pc, 1000)) c = m;
    php = n ? c : 0;
}
static void EcTick(uint64_t now, int loading) {
    if (!g_ecOn) return;
    if (loading) { g_ecRooms.run = 0; return; }
    if (!PlayerChar()) return;
    if (g_ecHave) {
        char* q = g_ecText;
        while (*q) { char* e = q + strcspn(q, "\r\n"); const char was = *e; *e = 0; EcDo(q, now); q = e + (was != 0); }
        InterlockedExchange(&g_ecHave, 0);
    }
    if (g_ecRooms.run && now >= g_ecRooms.next) {
        const EnGroup* g = g_ecRooms.room ? EgFind(&g_eg, EC_TAG, g_ecRooms.group) : 0; int w = 0, a = 0;
        if (g) EgCount(&g_en, g, &w, &a);
        const int over = !g_ecRooms.room || (g && (g_ecRooms.c.left && g_ecRooms.room < g_ecRooms.c.rooms ? !w && a <= g_ecRooms.c.left : EgCleared(g, now)));
        if (g && !w && !a && !g->dead && g->tIdle && now - g->tIdle > EG_SETTLE_MS) { g_ecRooms.run = 0; Log("BOSSES TEST room %d: nobody died (%d failed, %d gone): stopped", g_ecRooms.room, g->failed, g->gone); }
        else if (over && g_ecRooms.room >= g_ecRooms.c.rooms) { g_ecRooms.run = 0; Log("BOSSES TEST every room cleared (%d)", g_ecRooms.room); }
        else if (over && !EcRoom(now)) g_ecRooms.run = 0;
        g_ecRooms.next = now + 1000;
    }
    EcWatch(now);
}
