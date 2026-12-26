// enemies_cmd.h - test commands for the regular enemies, the groups and the waves, so a test needs no menu. OFF FOR PLAYERS: only when a file
// Nioh3Bosses.test lies next to the DLL when the game starts. Then Nioh3Bosses.cmd is looked for twice a second, read, deleted and carried out
// on the game's thread. The words: enemies_waves_calc.h (EcParse). Every answer is in the tool's log, "BOSSES TEST".
static volatile LONG g_ecOn, g_ecHave;
static char g_ecText[1024];
static struct { EcCmd c; int room; uint32_t group; uint64_t next; int run; } g_ecRooms;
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
    uint64_t st = 0, max = 0;
    if (!g_hpSetOk || !Rd64(a + 0x3A0, &st) || !st || !Rd64(st + 0x50, &max) || !max) return 0;
    __try { ((void (*)(uint64_t, uint64_t))GrFn(0x66C188))(st + 0x38, BsHpFromThou(max, thou)); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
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
    else if (op == EC_STOP) { g_ecRooms.run = 0; Log("BOSSES TEST stop: %d enemies taken out", EnGroupOut(EC_TAG, 0, now)); }
    else if (op == EC_KILL || op == EC_HP) {
        for (int i = 0; i < EN_MAX; ++i) { const EnSlot* s = &g_en.s[i]; if (s->id && s->state == N3_BS_ALIVE && !strcmp(s->tag, EC_TAG) && ActorByHandle(s->handle) == s->actor) n += op == EC_KILL ? EcKill(s->actor) : EcHp(s->actor, c.n); }
        Log("BOSSES TEST %s: %d enemies", op == EC_KILL ? "kill" : "hp", n);
    }
}
static void EcWatch(uint64_t now) {  // while enemies of the test live: each one's moves and, once a second, how it stands
    static struct { int id; uint32_t act; } k[EN_MAX]; static uint64_t beat, php; static int lines;
    uint64_t c = 0, m = 0; int dead = 0, n = 0; float me[4]; const int due = now - beat >= 1000;
    if (!PlayerPos(me)) return;
    for (int i = 0; i < EN_MAX; ++i) {
        const EnSlot* s = &g_en.s[i];
        if (!s->id || s->state != N3_BS_ALIVE || strcmp(s->tag, EC_TAG)) continue;
        ++n;
        const uint32_t act = EcAction(s->actor); const float x = s->at[0] - me[0], z = s->at[2] - me[2]; const int d = (int)sqrtf(x * x + z * z);
        if (k[i].id != s->id || k[i].act != act) { k[i].id = s->id; k[i].act = act; if (lines < 6000) { ++lines; Log("BOSSES TEST move: enemy %d -> 0x%X at %d cm", s->id, act, d); } }
        if (due && lines < 6000) { ++lines; Log("BOSSES TEST enemy %d (chr %u): HP %llu / %llu, %d cm from you, went %d cm, AI %d", s->id, s->chr, (unsigned long long)s->hp, (unsigned long long)s->hpMax, d, s->moved, EnActs(s->actor)); }
    }
    if (due) beat = now;
    if (!n) { php = 0; return; }
    ActorDeadNow(PlayerChar(), &dead, &c, &m);
    if (php && c < php) Log("BOSSES TEST you were hit: HP %llu -> %llu of %llu", (unsigned long long)php, (unsigned long long)c, (unsigned long long)m);
    php = c;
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
