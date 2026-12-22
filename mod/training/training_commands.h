static uint32_t RegCount(void) {
    uint64_t cm = 0, c0 = 0; if (!GrRd64(Grva(0x45B9E40), &cm) || !cm || !Rd64(cm, &c0) || !c0) return 0;
    uint64_t* reg = *(uint64_t**)(c0 + 0x48); return reg ? (uint32_t)reg[1] : 0;
}
static void PhaseTick(void) {
    DWORD now = GetTickCount();
    if (g_lastTickT && now - g_lastTickT > 1000 && g_ms.active) {
        Log("PHASE pump gap %lu ms: game thread stalled from +%lu ms to +%lu ms", now - g_lastTickT, g_lastTickT - g_ms.t0, now - g_ms.t0);
        g_ms.lastBeat = 0;
    }
    g_lastTickT = now;
    if (!g_ms.active) return;
    if (now - g_ms.last < g_phase_ms) return;
    DWORD dt = now - g_ms.last; g_ms.last = now;
    long dticks = (long)(g_ticks - g_ms.lastTicks); g_ms.lastTicks = g_ticks;
    float pos[4] = {0}; uint64_t ch = PlayerChar(); int ok = ch && PlayerPos(pos); uint32_t rc = RegCount();
    int has = ch != 0, changed = 0;
    if (has != g_ms.hadPlayer) { Log("PHASE player pointer %s at +%lu ms", has ? "APPEARED" : "GONE", now - g_ms.t0); g_ms.hadPlayer = has; changed = 1; }
    if (rc != g_ms.lastReg) { Log("PHASE registry count %u -> %u at +%lu ms", g_ms.lastReg, rc, now - g_ms.t0); g_ms.lastReg = rc; changed = 1; }
    if (ok && (fabsf(pos[0] - g_ms.lastPos[0]) > 50 || fabsf(pos[2] - g_ms.lastPos[2]) > 50)) { Log("PHASE player moved %.0f %.0f %.0f -> %.0f %.0f %.0f at +%lu ms (world switched)", g_ms.lastPos[0], g_ms.lastPos[1], g_ms.lastPos[2], pos[0], pos[1], pos[2], now - g_ms.t0); changed = 1; }
    if (ok) memcpy(g_ms.lastPos, pos, 12);
    if (changed || now - g_ms.lastBeat >= 2000) {
        g_ms.lastBeat = now;
        Log("PHASE mission 0x%X +%lu ms: ticks=%ld (+%ld in %lu ms) player=%p pos=%.0f %.0f %.0f reg=%u", g_ms.id, now - g_ms.t0, (long)(g_ticks - g_ms.ticks0), dticks, dt, (void*)ch, ok ? pos[0] : 0, ok ? pos[1] : 0, ok ? pos[2] : 0, rc);
    }
    if (now - g_ms.t0 > g_ms.window) { Log("PHASE window of %lu ms over", g_ms.window); g_ms.active = 0; }
}
// ---- spawn queue (2026-12-03, TEST.md / later goons): 'spawnq charId [dist] [angle]' lines are started one at a time, each after the
// previous one has loaded and appeared (Training spawns one character at a time: g_sp). Uses the plain 'spawn' path (no boss bar).
static void ElSee(int rm, int secs);   // elite.h
enum { SPQ_MAX = 32 };
static struct { uint32_t id; float dist, ang; int hp, row; } g_spq[SPQ_MAX]; static int g_spq_n; static DWORD g_spq_t;
// d114 (2026-12-18 12:42 "nothing spawning"): at 282974 / 239128 the game's ground snap found no floor under the spawn point and put every ninja 1900 cm BELOW the player (y 8325 against 10225); it then fell out of
// the world. A plain spawn that lands more than 600 cm under the player within 3 s is deleted and made again at another angle / closer (up to 5 tries).
static struct { int want, inRetry, tries, hp, row; uint32_t id; float dist, ang, rd, ra; DWORD t; uint64_t chk; DWORD chkT; } g_sprt;
// 2026-12-21 (crash 19:40:49): an under-floor actor was deleted one tick after it appeared, right after hazard recovery had moved it (native delete 2BF7E8 -> Nioh3.exe+0x262665).
// It now gets SP_SETTLE_MS before the delete; no other spawn starts meanwhile (g_sp_settle, also read by elite.h), or it would no longer be the newest and stay under the floor.
enum { SP_SETTLE_MS = 600 };
static int g_sp_settle;
static __attribute__((noinline)) int SpRdY(uint64_t a, float* y) { __try { *y = *(volatile float*)(a + 0x114); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static int ElRetry(uint32_t h, float y);   // elite.h
static void SpFallCheck(void) {
    g_sp_settle = 0;
    if (g_nsp <= 0 || g_sp.boss) return; const DWORD now = GetTickCount(); const uint64_t a = g_sp_actor[g_nsp - 1]; if (!a) return;
    if (a != g_sprt.chk) { g_sprt.chk = a; g_sprt.chkT = now; g_sp_settle = g_sprt.id != 0; return; }
    if (now - g_sprt.chkT > 3000 || g_sprt.want || g_sprt.id == 0) return;
    float pp[4]; float ay = 0; if (!PlayerPos(pp) || !SpRdY(a, &ay)) return;
    if (ay > pp[1] - 600.f) return;
    if (g_sprt.tries >= 5) { g_sprt.chkT = 0; Log("SPAWN placement: %p is %.0f cm below the player and 5 retries are used up - left as is", (void*)a, pp[1] - ay); return; }
    if (now - g_sprt.chkT < SP_SETTLE_MS) { g_sp_settle = 1; return; }
    const int er = ElRetry(g_sp_handle[g_nsp - 1], ay);
    if (er < 0) { g_sprt.chkT = 0; return; }
    if (er > 0) { Log("SPAWN placement: %p appeared %.0f cm below the player - deleting it, back into the camp queue", (void*)a, pp[1] - ay); Despawn(g_nsp - 1); g_sprt.chkT = 0; return; }
    Log("SPAWN placement: %p appeared %.0f cm below the player (no ground under the spawn point) - deleting it, retry %d", (void*)a, pp[1] - ay, g_sprt.tries + 1);
    Despawn(g_nsp - 1);
    const int k = ++g_sprt.tries; const float d0 = g_sprt.dist > 0.f ? g_sprt.dist : 750.f; g_sprt.rd = k >= 4 ? d0 * 0.5f : d0;  /* camp spawns come in with dist 0 (absolute spot): a retry at 0 would land on the player */ g_sprt.ra = g_sprt.ang + (k <= 3 ? 90.f * k : (k == 4 ? 0.f : 180.f));
    g_sprt.want = 1; g_sprt.t = now; g_sprt.chkT = 0;
}
static void SpStartPlain(uint32_t id, float dist, float ang, int hp, int row) {
    if (!g_sprt.inRetry) { g_sprt.tries = 0; g_sprt.dist = dist; g_sprt.ang = ang; } g_sprt.inRetry = 0; g_sprt.id = id; g_sprt.hp = hp; g_sprt.row = row;
    g_sp_hp = hp; g_sp_row = row;
    g_sp.boss = 0; g_sp.tOwn = 0; g_sp.id = id; g_sp.dist = dist; g_sp.owner = 0; g_sp.t0 = GetTickCount(); g_sp_ang = ang; g_sp_nogauge = 1; g_sp_freeowner = 1;
    uint64_t e = ResEntry(g_sp.id);
    if (!e || !*(uint8_t*)(e + 0x2c8)) { ResRequest(g_sp.id); PoolAdd(g_sp.id); }
    Log("SPAWNQ start %u dist %.0f angle %.0f: %s (%d more queued)", id, dist, ang, e && *(uint8_t*)(e + 0x2c8) ? "resources already loaded" : "Load::Character requested", g_spq_n);
    g_sp.active = 1; SpawnTick();
}
static void SpQueueTick(void) {
    SpFallCheck();
    if (g_sp_settle) return;
    if (g_sprt.want && !g_sp.active && !g_watch && GetTickCount() - g_sprt.t > 400) { g_sprt.want = 0; g_sprt.inRetry = 1; Log("SPAWN placement: retry %d for %u at dist %.0f angle %.0f", g_sprt.tries, g_sprt.id, g_sprt.rd, g_sprt.ra); SpStartPlain(g_sprt.id, g_sprt.rd, g_sprt.ra, g_sprt.hp, g_sprt.row); return; }
    if (!g_spq_n || g_sp.active || g_watch || GetTickCount() - g_spq_t < 300) return;
    const uint32_t id = g_spq[0].id; const float d = g_spq[0].dist, a = g_spq[0].ang; const int hp = g_spq[0].hp, row = g_spq[0].row;
    memmove(&g_spq[0], &g_spq[1], sizeof g_spq[0] * (size_t)(g_spq_n - 1)); --g_spq_n; g_spq_t = GetTickCount();
    SpStartPlain(id, d, a, hp, row);
}
N3T_API int Nioh3Training_GroupAiSet(int what, int value, int persist);
N3T_API int Nioh3Training_ReactSet(int what, int value, int persist);
N3T_API int Nioh3Training_SquadSet(int what, int value, int persist);
static uint32_t ElResolveCmd(long long v, int* row);   // elite.h glue below
static void ElSetLive(int on, int dry, int chance, int hp);   // elite.h
static void ElSetRules(int pockets, int bases, int bmin, int bmax, int p2, int p3, int p4, int second);   // elite.h
static void AqCmd(const char* key, int v);   // aggmeter.h
static void ElSetBase(int pct, int mx, int hold);   // elite.h
static void DfCmd(const char* key, uint32_t a, uint32_t b, int ms);   // deflect.h
static void PrCmd(const char* key, int v);   // pressure.h
static void GtSet(int ms, int range, int cd); static void GtuSet(int on);   // squad_rules.h grab test
static void FkCmd(const char* key, int v);   // flank.h
static void DaCmd(const char* key, int v);   // deflect_ai.h
static void DsCmd(const char* key); static void DpCmd(const char* line);   // deflect_snap.h
static __attribute__((noinline)) void Exec(char* line) {
    char op[32] = {0}; long long a[6] = {0};
    int n = sscanf(line, "%31s %lli %lli %lli %lli %lli %lli", op, &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]);
    if (n < 1) return;
    float pos[4] = {0};
    __try {
        if (!strcmp(op, "gate")) {  // (the 'ew' Extra Weapons probe is gone: that mod's own commands, never through Training)  // spawn the return gate now (test)
            Log("CMD gate -> %d", GateSpawn("command"));
        } else if (!strcmp(op, "pos")) {
            uint64_t ch = PlayerChar(); int ok = PlayerPos(pos);
            Log("CMD pos ch=%p ok=%d %.1f %.1f %.1f %.1f", (void*)ch, ok, pos[0], pos[1], pos[2], pos[3]);
        } else if (!strcmp(op, "reg")) {
            uint64_t cm = 0, c0 = 0; GrRd64(Grva(0x45B9E40), &cm); Rd64(cm, &c0);
            uint64_t* reg = *(uint64_t**)(c0 + 0x48); uint64_t arr = reg[0], cnt = reg[1];
            uint64_t me = PlayerChar();
            Log("CMD reg charMgr=%p reg=%p count=%llu player=%p", (void*)cm, (void*)reg, cnt, (void*)me);
            for (uint64_t i = 0; i < cnt && i < 400; ++i) {
                uint32_t id = *(uint32_t*)(arr + i * 16); uint64_t w = *(uint64_t*)(arr + i * 16 + 8);
                uint64_t live = 0, rec = 0; uint32_t pl = 0; float xyz[4] = {0};
                if (w) { Rd64(w, &live); Rd64(w + 0x18, &rec); pl = *(uint32_t*)(w + 0x20); }
                if (live) memcpy(xyz, (void*)(live + 0x110), 16);
                char rb[200] = {0}; int k = 0;
                if (rec) for (int j = 0; j < 12; ++j) k += snprintf(rb + k, sizeof rb - k, "%u ", ((uint32_t*)rec)[j]);
                Log("  id=%u w=%p live=%p%s pl=%u pos=%.0f %.0f %.0f rec=%p [%s]", id, (void*)w, (void*)live, live == me ? " PLAYER" : "", pl, xyz[0], xyz[1], xyz[2], (void*)rec, rb);
            }
        } else if (!strcmp(op, "dump")) {
            g_dump_full = 1; DumpOwnerState("cmd dump"); g_dump_full = 0;  // native-boss diff (bridge 4717): wrapper words of live registry rows and +0..0xFF of every non-player actor
        } else if (!strcmp(op, "loaded")) {
            uint64_t key = ((uint64_t (*)(uint64_t, uint32_t))GrFn(0x134314))(0, (uint32_t)a[0]);
            uint64_t rm = 0; GrRd64(Grva(0x45B9E60), &rm);
            uint64_t e = ((uint64_t (*)(uint64_t, uint64_t))GrFn(0x133440))(rm, key);
            Log("CMD loaded %llu key=%llX entry=%p flag2c8=%u", a[0], key, (void*)e, e ? *(uint8_t*)(e + 0x2c8) : 255);
        } else if (!strcmp(op, "lreq")) {
            ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x3F9E58))((uint32_t)a[0], (uint32_t)a[1], (uint32_t)a[2]);
            Log("CMD lreq 3F9E58(%llu,%llu,%llu) done", a[0], a[1], a[2]);
        } else if (!strcmp(op, "dyn")) {
            if (!PlayerPos(pos)) { Log("CMD dyn: no player"); return; }
            float fwd = n >= 6 ? (float)a[4] : 300.0f;
            __attribute__((aligned(16))) float p[4] = {pos[0] + fwd, pos[1], pos[2], 1.0f};
            uint32_t r = ((DynFn)GrFn(0x1C0C5E0))((uint32_t)a[0], p, 0.0f, (uint32_t)a[1], (uint32_t)a[2], (uint32_t)a[3]);
            Log("CMD dyn a0=%llu a4=%llu a5=%llu a6=%llu at %.1f %.1f %.1f -> %u (0x%X)", a[0], a[1], a[2], a[3], p[0], p[1], p[2], r, r);
        } else if (!strcmp(op, "spawnq")) {  // spawnq charId [dist cm] [angle deg]: queued plain spawn around the camera direction (TEST.md)
            unsigned id = 0; float d = 400.0f, ang = 0.0f; sscanf(line, "%*s %u %f %f", &id, &d, &ang);
            if (!id || g_spq_n >= SPQ_MAX) { Log("CMD spawnq %u: %s", id, id ? "queue full" : "no char id"); return; }
            g_spq[g_spq_n].id = id; g_spq[g_spq_n].dist = d; g_spq[g_spq_n].ang = ang; g_spq[g_spq_n].hp = 0; g_spq[g_spq_n].row = -1; ++g_spq_n; Log("CMD spawnq %u dist %.0f angle %.0f queued (%d)", id, d, ang, g_spq_n);
        } else if (!strcmp(op, "elite")) {   // elite <n|chr> [dist] [angle] [hp%]: a human boss as a plain barless spawn (elite.h)
            int row = -1; const uint32_t id = ElResolveCmd(a[0], &row); const float d = n >= 3 ? (float)a[1] : 700.0f, ang = n >= 4 ? (float)a[2] : 0.0f; const int hp = n >= 5 ? (int)a[3] : 0;
            if (!id || g_spq_n >= SPQ_MAX) { Log("CMD elite %lld: %s", a[0], id ? "queue full" : "no such roster row / character id"); return; }
            g_spq[g_spq_n].id = id; g_spq[g_spq_n].dist = d; g_spq[g_spq_n].ang = ang; g_spq[g_spq_n].hp = hp; g_spq[g_spq_n].row = row; ++g_spq_n;
            Log("CMD elite chr %u (%s) dist %.0f angle %.0f hp %d%% queued (%d)", id, row >= 0 ? "roster" : "not on the roster", d, ang, hp ? hp : 100, g_spq_n);
        } else if (!strcmp(op, "ep")) { ElSetRules((int)a[0], n >= 3 ? (int)a[1] : -1, n >= 4 ? (int)a[2] : 0, n >= 5 ? (int)a[3] : 0, n >= 6 ? (int)a[4] : -1, n >= 7 ? (int)a[5] : -1, n >= 8 ? (int)a[6] : -1, n >= 9 ? (int)a[7] : -1);
        } else if (!strcmp(op, "gtu")) { GtuSet(n >= 2 ? (int)a[0] : 1);
        } else if (!strcmp(op, "gt")) { GtSet(n >= 2 ? (int)a[0] : 0, n >= 3 ? (int)a[1] : -1, n >= 4 ? (int)a[2] : -1);   // gt <holdMs|0> [rangeCm] [cdMs]: grab test (squad_rules.h)
        } else if (!strcmp(op, "eb")) { ElSetBase((int)a[0], n >= 3 ? (int)a[1] : -1, n >= 4 ? (int)a[2] : -1);   // eb <pct> [max] [hold]: base reinforcements + conquest hold
        } else if (!strcmp(op, "hs")) { HpScan((uint64_t)a[0], n >= 3 ? (int)a[1] : 4);
        } else if (!strcmp(op, "hn")) { HpNext((uint64_t)a[0]);
        } else if (!strcmp(op, "hl")) { HpList(n >= 2 ? (int)a[0] : 40);
        } else if (!strcmp(op, "hw")) { if (strstr(line, "off")) HpOff(); else { char md = 'w'; int ix = 0, sl = 0; sscanf(line, "%*s %d %c %d", &ix, &md, &sl); HpWatch(ix, md == 'r', sl); }
        } else if (!strcmp(op, "hr")) { HpReport();
        } else if (!strcmp(op, "hx")) { HpDropStacks();
        } else if (!strcmp(op, "hss")) { const char* q = strchr(line, ' '); if (q) { while (*q == ' ') ++q; HpStrScan(q); }
        } else if (!strcmp(op, "hp")) { HpPreview(n >= 2 ? (int)a[0] : 40);
        } else if (!strcmp(op, "hsp")) { HpPairScan((int)a[0], n >= 3 ? (int)a[1] : 7);
        } else if (!strcmp(op, "hsx")) { HpTextScan((int)a[0], n >= 3 ? (int)a[1] : 7);
        } else if (!strcmp(op, "hnx")) { HpTextNext((int)a[0], n >= 3 ? (int)a[1] : g_hp_den);
        } else if (!strcmp(op, "esee")) { ElSee(n >= 2 ? (int)a[0] : 40, n >= 3 ? (int)a[1] : 90);   // esee [radius m] [seconds]: log every live enemy near the player (team, move file) once, for mage / ninja file discovery
        } else if (!strcmp(op, "ec")) { ElSetLive((int)a[0], n >= 3 ? (int)a[1] : 1, n >= 4 ? (int)a[2] : -1, n >= 5 ? (int)a[3] : 0);   // ec <on> [dry] [chance] [hp]: camp elites live
        } else if (!strcmp(op, "df")) {   // df run <guardAct> <deflectAct> <delayMs> | df hold <guardAct> | df off: enemy deflect probe (deflect.h)
            char dk[16] = "off"; unsigned da = 0, db = 0; int dm = 300; sscanf(line, "%*s %15s %i %i %i", dk, (int*)&da, (int*)&db, &dm); DfCmd(dk, da, db, dm);
        } else if (!strcmp(op, "ds")) {   // ds on|off: native-deflect memory snapshots (deflect_snap.h)
            char dsk[16] = "on"; sscanf(line, "%*s %15s", dsk); DsCmd(dsk);
        } else if (!strcmp(op, "dp")) {   // dp <region> <off> <size> <value> [holdMs] | dp off: poke on forced-raise enemies
            DpCmd(line);
        } else if (!strcmp(op, "da")) {   // da <key> <value>: enemy deflect hook (keys on chance lead range cd raise log reset)
            char dak[24] = "on"; int dav = 0; sscanf(line, "%*s %23s %i", dak, &dav); DaCmd(dak, dav);
        } else if (!strcmp(op, "am")) {   // am <key> [value]: aggression meter (keys on range win reset report)
            char amk[24] = "on"; int amv = 0; sscanf(line, "%*s %23s %i", amk, &amv); AqCmd(amk, amv);
        } else if (!strcmp(op, "fk")) {   // fk <key> <value>: flanking (keys on log move step err min max ring try reset)
            char fkk[24] = "on"; int fkv = 0; sscanf(line, "%*s %23s %i", fkk, &fkv); FkCmd(fkk, fkv);
        } else if (!strcmp(op, "pr")) {   // pr <key> <value>: combo pressure live (keys: on boss log hitlog gap start step max decay agg aggmax esc0 esc share cd bpt bcap reach reset)
            char pk[24] = "on"; int pv = 0; sscanf(line, "%*s %23s %i", pk, &pv); PrCmd(pk, pv);
        } else if (!strcmp(op, "spawnclear")) { Log("CMD spawnclear: %d queued spawns dropped", g_spq_n); g_spq_n = 0;
        } else if (!strcmp(op, "ga") || !strcmp(op, "rx") || !strcmp(op, "sq")) {  // ga|rx|sq what value: live setting for a test, NOT saved to the ini
            const int w = (int)a[0], v = (int)a[1];
            const int r = op[0] == 'g' ? Nioh3Training_GroupAiSet(w, v, 0) : op[0] == 'r' ? Nioh3Training_ReactSet(w, v, 0) : Nioh3Training_SquadSet(w, v, 0);
            Log("CMD %s %d %d -> %d", op, w, v, r);
        } else if (!strcmp(op, "campscan")) {   // campscan [radiusM]: snapshot of registered live enemies around you (log only)
            if (n >= 2 && a[0] >= 5) g_cp_radius = (float)a[0] * 100.0f; CampScan("command");
        } else if (!strcmp(op, "mark")) {  // mark <id>: writes a MARK line so the test kit (Nioh3_Test_v1.ct) can cut the log per scenario
            Log("MARK %s", line + 4 + (line[4] == ' '));
        } else if (!strcmp(op, "campwatch")) {  // campwatch <0|1> [radiusM]: log placements appearing / disappearing near you every 500 ms
            g_cp_watch = (int)a[0]; if (n >= 3 && a[1] >= 5) g_cp_radius = (float)a[1] * 100.0f; g_cp_nseen = 0;
            Log("CMD campwatch %d radius %.0f m", g_cp_watch, g_cp_radius / 100.0f);
        } else if (!strcmp(op, "spawn")) {
            if (g_sp.active) { Log("CMD spawn: previous spawn %u still loading", g_sp.id); return; }
            g_sp_hp = 0; g_sp_row = -1; g_sp.boss = 0; g_sp.tOwn = 0; g_sp.id = (uint32_t)a[0]; g_sp.dist = n >= 3 ? (float)a[1] : 400.0f; g_sp.owner = n >= 4 ? (uint32_t)a[2] : 0; g_sp.t0 = GetTickCount(); g_sp_ang = 0; g_sp_nogauge = 0; g_sp_freeowner = 0; g_sp_abs = 0;
            uint64_t e = ResEntry(g_sp.id);
            if (!e || !*(uint8_t*)(e + 0x2c8)) { ResRequest(g_sp.id); PoolAdd(g_sp.id); }
            Log("CMD spawn %u dist %.0f: %s", g_sp.id, g_sp.dist, e && *(uint8_t*)(e + 0x2c8) ? "resources already loaded" : "Load::Character requested");
            g_sp.active = 1; SpawnTick();
        } else if (!strcmp(op, "summon")) {  // summon <R-id|charId> [dist]: boss next to the player in the current world, no arena swap / load; HUD gauge, boss mode, boss BGM
            char tok[32] = {0}; float d = 400.0f; sscanf(line, "%*s %31s %f", tok, &d); SummonStart(tok, d);
        } else if (!strcmp(op, "slot")) {  // slot <0|1> <R-id>: the Training menu's summon A/B path (bridge 12666)
            char tok[32] = {0}; int sl = 0; sscanf(line, "%*s %d %31s", &sl, tok); uint32_t ms = (uint32_t)strtoul(tok[0] == 'R' || tok[0] == 'r' ? tok + 1 : tok, 0, 16);
            Log("CMD slot %d %s -> %d", sl, tok, Nioh3Training_SummonSlot(sl, ms));
        } else if (!strcmp(op, "slotdel")) { int sl = (int)a[0]; Log("CMD slotdel %d -> %d", sl, Nioh3Training_DespawnSlot(sl));
        } else if (!strcmp(op, "slotinfo")) { Log("CMD slotinfo: A chr %u, B chr %u, spawned %d", Nioh3Training_SlotChr(0), Nioh3Training_SlotChr(1), g_nsp);
        } else if (!strcmp(op, "repeat")) {  // repeat <chr|A|B> <id hex> [0|1]: Training menu 'Repeat move' path (bridge 12953)
            char w[16] = {0}, x[16] = {0}; int on = 1; sscanf(line, "%*s %15s %15s %d", w, x, &on);
            uint32_t chr = (w[0] >= 'A' && w[0] < 'A' + N3T_SLOTS) ? Nioh3Training_SlotChr(w[0] - 'A') : (uint32_t)strtoul(w, 0, 10);
            Log("CMD repeat chr %u 0x%lX %d -> %d", chr, strtoul(x, 0, 16), on, Nioh3Training_SetMoveRepeat(chr, (uint32_t)strtoul(x, 0, 16), on));
        } else if (!strcmp(op, "repgap")) { Log("CMD repgap %d -> %d", (int)a[0], Nioh3Training_SetRepeatGap((int)a[0], 0));  // bridge 12958
        } else if (!strcmp(op, "replast")) {  // replast <chr> <0|1|2|3>: menu 'Repeat last move' (SetRepeatLast). 0 stops.
            Log("CMD replast chr %llu n %lld -> %d", a[0], n >= 2 ? (long long)a[1] : 1LL, Nioh3Training_SetRepeatLast((uint32_t)a[0], n >= 2 ? (int)a[1] : 1));
        } else if (!strcmp(op, "moveallow")) { Log("CMD moveallow chr %llu id 0x%llX %llu -> %d", a[0], a[1], a[2], Nioh3Training_SetMoveAllowed((uint32_t)a[0], (uint32_t)a[1], (int)a[2], 0));
        } else if (!strcmp(op, "train")) {  // bridge 4942: train <R-id|charId> [dist]: no-load session (player NoDeath, auto reset when beaten, 'retry', 'trainstop')
            char tok[32] = {0}; float d = (float)g_cfg_tr_dist; sscanf(line, "%*s %31s %f", tok, &d); TrainStart(tok, d);
        } else if (!strcmp(op, "aware")) { uint64_t act = n >= 2 ? ActorByHandle((uint32_t)a[0]) : (g_nsp ? g_sp_actor[g_nsp - 1] : 0); SetAware(act, "command");
        } else if (!strcmp(op, "perc")) {  // bridge 5201: perc [handle id]: perception list of the spawned boss or of any actor by id (+4)
            uint64_t act = n >= 2 ? ActorByHandle((uint32_t)a[0]) : (g_nsp ? g_sp_actor[g_nsp - 1] : 0); PercDiag(act, "cmd");
        } else if (!strcmp(op, "percnear")) {  // percnear [m]: perception list of every non-player actor with an AI within m metres (default 30)
            uint64_t cur[1024]; int k = Actors(cur, 1024); uint64_t me = PlayerChar(); float pp[4] = {0}, r = n >= 2 ? (float)a[0] * 100.0f : 3000.0f; PlayerPos(pp);
            for (int i = 0; i < k; ++i) { if (cur[i] == me) continue; float* q = (float*)(cur[i] + 0x110); float dx = q[0] - pp[0], dz = q[2] - pp[2];
                if (dx * dx + dz * dz <= r * r) { char tg[48]; snprintf(tg, sizeof tg, "near %.1fm%s", sqrtf(dx * dx + dz * dz) / 100.0f, InSp(cur[i]) ? " SPAWNED" : ""); PercDiag(cur[i], tg); } }
        } else if (!strcmp(op, "percfix")) { g_cfg_percfix = (int)a[0]; Log("CMD percfix %d", g_cfg_percfix);
        } else if (!strcmp(op, "percdiag")) { g_cfg_percdiag = (int)a[0]; Log("CMD percdiag %d", g_cfg_percdiag);
        } else if (!strcmp(op, "inject")) { uint64_t act = n >= 2 ? ActorByHandle((uint32_t)a[0]) : (g_nsp ? g_sp_actor[g_nsp - 1] : 0); int sv = g_cfg_percfix; if (!g_cfg_percfix) g_cfg_percfix = 1;
            PercDiag(act, "inject-before"); PercInject(act, "command"); PercDiag(act, "inject-after"); g_cfg_percfix = sv;
        } else if (!strcmp(op, "bpoke")) {  // bpoke off size val: write 1/2/4 bytes at spawned-boss+off (RE)
            uint64_t act = g_nsp ? g_sp_actor[g_nsp - 1] : 0; if (!act) { Log("CMD bpoke: no boss"); return; }
            uint8_t* q = (uint8_t*)(act + a[0]); int64_t old = a[1] == 1 ? *q : a[1] == 2 ? *(uint16_t*)q : *(int32_t*)q;
            if (a[1] == 1) *q = (uint8_t)a[2]; else if (a[1] == 2) *(uint16_t*)q = (uint16_t)a[2]; else *(int32_t*)q = (int32_t)a[2];
            Log("CMD bpoke boss %p +0x%llX (%lld bytes): %lld -> %lld", (void*)act, a[0], a[1], old, a[2]);
        } else if (!strcmp(op, "mon")) { uint64_t act = n >= 2 ? ActorByHandle((uint32_t)a[0]) : (g_nsp ? g_sp_actor[g_nsp - 1] : 0);  // mon [id]: restart the 20 s BOSSMON on an actor
            if (act) { g_mon.a = act; g_mon.t0 = g_mon.last = GetTickCount(); g_mon.minD = 1e9f; Log("CMD mon %p", (void*)act); }
        } else if (!strcmp(op, "awarecfg")) { g_cfg_aware = (int)a[0]; if (n >= 3) g_cfg_aware_ms = (int)a[1]; Log("CMD awarecfg %d delay %d", g_cfg_aware, g_cfg_aware_ms);
        } else if (!strcmp(op, "retry")) { TrainRetry("command");
        } else if (!strcmp(op, "trainstop")) { TrainStop("command");
        } else if (!strcmp(op, "hp")) { uint64_t c = 0, m = 0; int ok = PlayerHp(&c, &m); Log("CMD hp: %s %llu / %llu, NoDeath %d, wrapper %p", ok ? "player" : "no player", c, m, g_tr.nodeath, (void*)PlayerWrapper());
        } else if (!strcmp(op, "dumpimg")) {  // #9928 RE aid: dumpimg <file>: writes the live (decrypted) image [B, B+SizeOfImage) to <file> for offline disassembly
            char fn[MAX_PATH] = ""; sscanf(line, "%*s %259s", fn);
            if (!fn[0]) { Log("CMD dumpimg: no file"); return; }
            FILE* f = fopen(fn, "wb"); if (!f) { Log("CMD dumpimg: cannot open %s", fn); return; }
            uint32_t sz = g_imgSize ? g_imgSize : *(uint32_t*)(B + *(uint32_t*)(B + 0x3C) + 0x18 + 0x38); size_t wr = 0;
            for (uint32_t o = 0; o < sz; o += 0x10000) { uint32_t c = sz - o < 0x10000 ? sz - o : 0x10000; static uint8_t buf[0x10000];
                __try { memcpy(buf, (void*)(B + o), c); } __except (EXCEPTION_EXECUTE_HANDLER) { memset(buf, 0, c); }
                wr += fwrite(buf, 1, c, f); }
            fclose(f); Log("CMD dumpimg: %zu of %u bytes -> %s (base %p)", wr, sz, fn, (void*)B);
        } else if (!strcmp(op, "moveblock")) {  // #9928: moveblock [id ...] (0x4E4E style, up to 6; no ids = clear)
            uint32_t ids[6]; int k = 0; for (int i = 0; i < n - 1 && i < 6; ++i) ids[k++] = (uint32_t)a[i]; MvSet(ids, k);
        } else if (!strcmp(op, "moveforce")) { if (n >= 2) MvForce((uint32_t)a[0]);
        } else if (!strcmp(op, "idlehold")) {
            if (n >= 2) Log("CMD idlehold %llu -> %d", a[0], Nioh3Training_SetIdleHold(a[0] != 0));
            Log("CMD idlehold status %d (0 OFF, 1 pending, 2 held, -1 failed)", Nioh3Training_GetIdleHold());
        } else if (!strcmp(op, "idlestat")) {
            Log("CMD idlehold status %d (0 OFF, 1 pending, 2 held, -1 failed)", Nioh3Training_GetIdleHold());
        } else if (!strcmp(op, "movestat")) { Log("CMD movestat: hooked %d, %d blocked, %ld select vetoes, %ld rerolls", g_mv_hooked, g_mv_nblock, (long)g_mv_vetoes, (long)g_mv_rerolls);
        } else if (!strcmp(op, "nodeath")) { PlayerSetNoDeath((int)a[0]);
        } else if (!strcmp(op, "recover")) { PlayerRecoverFull();
        } else if (!strcmp(op, "actors")) {
            uint64_t cur[1024]; int n = Actors(cur, 1024); uint64_t me = PlayerChar();
            Log("CMD actors: %d in table, player=%p", n, (void*)me);
            for (int i = 0; i < n; ++i) { float xyz[4]; memcpy(xyz, (void*)(cur[i] + 0x110), 16);
                Log("  actor %p%s%s handle %08X %08X pos %.0f %.0f %.0f", (void*)cur[i], cur[i] == me ? " PLAYER" : "", InSp(cur[i]) ? " SPAWNED" : "", *(uint32_t*)cur[i], *(uint32_t*)(cur[i] + 4), xyz[0], xyz[1], xyz[2]); }
        } else if (!strcmp(op, "despawn")) {
            char w[16] = "all"; sscanf(line, "%*s %15s", w);
            if (!strcmp(w, "all")) { DespawnAll("command"); SumNoDeathRelease("despawn all command"); TrainStopIfNoBoss("despawn all command"); }
            else if (!strcmp(w, "last")) { for (int i = g_nsp - 1; i >= 0; --i) if (g_sp_actor[i]) { Despawn2(i, 1); break; } }
            else Despawn2(atoi(w), 1);
        } else if (!strcmp(op, "kill")) {
            char w[16] = "last"; int drop = 0; sscanf(line, "%*s %15s %d", w, &drop);
            int idx = -1;
            uint64_t live = 0;  // 2.0.28: 'kill ins' is gone (that boss is another mod's; Training kills only its own spawns)
            {
            if (!strcmp(w, "last")) { for (int i = g_nsp - 1; i >= 0; --i) if (g_sp_actor[i]) { idx = i; break; } } else idx = atoi(w);
            if (idx < 0 || idx >= g_nsp || !g_sp_actor[idx]) { Log("CMD kill: no spawned actor %s", w); return; }
            live = g_sp_actor[idx]; } uint32_t flag = *(uint32_t*)(live + (TrIsDlc2() ? 0xAB94u : 0xAB84u)); uint64_t comp = *(uint64_t*)(live + 0x3B0);
            Log("CMD kill #%d %p: +ab84=%08X comp=%p drop=%d", idx, (void*)live, flag, (void*)comp, drop);
            if (flag != 0xFFFFFFFFu || !comp) { Log("CMD kill: guard refused (needs +ab84==-1 and comp)"); return; }
            g_kill_act = live; ((void (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))GrFn(0x786C84))(comp, 0, 0, 0xFFFFFFFFull, drop ? 1 : 0, 1, 0, 0, 1); g_kill_act = 0;
            Log("CMD kill #%d: 786C84 called", idx);
        } else if (!strcmp(op, "nofin")) {  // #7465: nofin <0|1> [windowMs]: KiBreakNoFinisher at run time (hooks installed on first use)
            g_cfg_nofin = (int)a[0]; if (n >= 3 && a[1] >= 200) g_cfg_nofin_ms = (int)a[1];
            if (g_cfg_nofin && !g_gold_hooked) GoldKiHooks("nofin command"); if (g_cfg_nofin) NfInstallHooks();
            Log("CMD nofin: KiBreakNoFinisher %d window %d ms", g_cfg_nofin, g_cfg_nofin_ms);
        } else if (!strcmp(op, "kibreaknow")) {  // test aid: Ki break the watched boss now (KiSetCur to the floor), as a natural Ki break
            // the Ki regenerates within frames, so the prime is HELD (NfTick, up to 10 s or until the break) until a hit's Ki damage crosses 0 (live 01:42: a single prime was gone before the hit)
            uint64_t a0 = NfFirstBoss(), st = 0;
            if (a0 && Rd64(a0 + 0x3A0, &st) && st && NfPrimeHold(a0, 10000)) NfBreakNow(st, "command, held 10 s", a0); else Log("CMD kibreaknow: no boss");
        } else if (!strcmp(op, "nofinstrips")) {  // test aid: nofinstrips <v*1000> ...: Ki-row atlas strips painted gold (default 375 438 625 688)
            float v[6]; int k = 0; if (n >= 2) for (int i = 0; i < n - 1 && i < 6; ++i) v[k++] = (float)a[i] / 1000.0f;  // the strip list is the Combat tool's
            const N3CombatApi* t = Tcb(); Log("CMD nofinstrips: %d strips (Combat tool%s)", t && t->ki_strips_set ? t->ki_strips_set(n >= 2 ? v : NULL, n >= 2 ? k : -1, -1) : 0, t ? "" : " not loaded");
        } else if (!strcmp(op, "nofintest")) { g_nf_test = (int)a[0]; if (g_nf_test && !g_gold_hooked) GoldKiHooks("nofintest command"); Log("CMD nofintest %d", g_nf_test);
        } else if (!strcmp(op, "nofinuv")) { const N3CombatApi* t = Tcb(); if (t && t->ki_strips_set) t->ki_strips_set(NULL, -1, (int)a[0] != 0); Log("CMD nofinuv %d%s", (int)a[0], t ? "" : " (Combat tool not loaded)");
        } else if (!strcmp(op, "nofinhide")) { g_nf_hide = (float)a[0] / 1000.0f; Log("CMD nofinhide %.3f (0 = off)", g_nf_hide);
        } else if (!strcmp(op, "nofintrace")) { NfTraceStart(n >= 2 ? (DWORD)a[0] : 4000);
        } else if (!strcmp(op, "nofinstagger")) { g_nf_stagger = (int)a[0]; Log("CMD nofinstagger %d (stub path %s)", g_nf_stagger, g_db_stub3 ? "available" : "OFF");
        } else if (!strcmp(op, "nofinfade")) { g_cfg_nf_fade = (int)a[0] < 0 ? 0 : (int)a[0]; Log("CMD nofinfade %d ms", g_cfg_nf_fade);
        } else if (!strcmp(op, "bossgrace")) { g_cfg_bossgrace = (int)a[0]; Log("CMD bossgrace %d ms", g_cfg_bossgrace);
        } else if (!strcmp(op, "nofinprime")) { g_nf_prime = (int)a[0]; Log("CMD nofinprime %d", g_nf_prime);
        } else if (!strcmp(op, "nofinnl")) { g_nf_nonlethal = (int)a[0]; Log("CMD nofinnl %d", g_nf_nonlethal);
        } else if (!strcmp(op, "nofinkneelall")) { g_nf_kneelall = (int)a[0]; Log("CMD nofinkneelall %d", g_nf_kneelall);
        } else if (!strcmp(op, "nofinbare")) { g_nf_barefix = (int)a[0]; Log("CMD nofinbare %d (bare Ki break -> cancelled + Ki primed, #9579)", g_nf_barefix);
        } else if (!strcmp(op, "nofinauto")) { g_nf_autostag = (int)a[0]; Log("CMD nofinauto %d (AUTO fallback stagger = learned hit reaction when no real stagger is learned, #23432)", g_nf_autostag);
        } else if (!strcmp(op, "nofinact")) { g_nf_actfix = (int)a[0]; Log("CMD nofinact %d (bad Ki-break action -> good action requested, #9895/#9937)", g_nf_actfix);
        } else if (!strcmp(op, "nofinaihold")) { g_nf_hp0aihold = (int)a[0]; Log("CMD nofinaihold %d", g_nf_hp0aihold);
        } else if (!strcmp(op, "nofinkneel")) { g_nf_kneel = (int)a[0]; Log("CMD nofinkneel %d", g_nf_kneel);
        } else if (!strcmp(op, "nofin101")) { g_nf_clear101 = (int)a[0]; Log("CMD nofin101 %d", g_nf_clear101);
        } else if (!strcmp(op, "nofinunbreak")) { g_nf_kirow_unbreak = (int)a[0]; Log("CMD nofinunbreak %d", g_nf_kirow_unbreak);
        } else if (!strcmp(op, "nofinsnap")) { NfSnap(0);
        } else if (!strcmp(op, "nofindiff")) { NfSnap(1);
        } else if (!strcmp(op, "nofindump")) { g_nf_dumpN = n >= 2 ? (LONG)a[0] : 24; Log("CMD nofindump %ld", g_nf_dumpN);
        } else if (!strcmp(op, "bossai")) {  // test aid: bossai <0|1>: watched boss AI off (668D74, AlgoActiveFlag false) / on (66982C) so a scripted pad can land hits
            uint64_t a0 = NfFirstBoss(); if (!a0) Log("CMD bossai: no boss");
            else { if (a[0]) ((void (*)(uint64_t))GrFn(0x66982C))(a0); else ((void (*)(uint64_t))GrFn(0x668D74))(a0); Log("CMD bossai %p -> %lld", (void*)a0, a[0]); }
        } else if (!strcmp(op, "nearboss")) {  // test aid: nearboss [cm]: warp the player cm (default 150) from the watched boss on the player's side, facing it
            uint64_t a0 = NfFirstBoss(); float bp[4] = {0}, pp[4] = {0}; float dcm = n >= 2 && a[0] ? (float)a[0] : 150.0f;
            if (a0 && PlayerPos(pp)) { __try { memcpy(bp, (void*)(a0 + 0x110), 16); } __except (EXCEPTION_EXECUTE_HANDLER) { a0 = 0; } }
            if (a0) { float dx = pp[0] - bp[0], dz = pp[2] - bp[2], l = sqrtf(dx * dx + dz * dz); if (l < 1) { dx = 1; dz = 0; l = 1; } dx /= l; dz /= l;
                float yaw = atan2f(-dx, -dz); int r = Warp(bp[0] + dx * dcm, bp[1], bp[2] + dz * dcm, yaw, 1); Log("CMD nearboss %p: warp %.0f cm -> %d", (void*)a0, dcm, r); } else Log("CMD nearboss: no boss");
        } else if (!strcmp(op, "bosshp")) {  // test aid: bosshp <hp>: set the watched boss HP (native HP set 66C188 on hp+0x38)
            uint64_t a0 = NfFirstBoss(), st = 0; if (a0 && Rd64(a0 + 0x3A0, &st) && st) { ((void (*)(uint64_t, uint64_t))GrFn(0x66C188))(st + 0x38, a[0]); uint64_t c = 0, m = 0; ActorHp(a0, &c, &m); Log("CMD bosshp %p: HP now %llu / %llu", (void*)a0, c, m); } else Log("CMD bosshp: no boss");
        } else if (!strcmp(op, "deathcfg")) {  // #6185: deathcfg BossLoot DeathBlowRequired CutsceneOnKill (run-time INI override)
            if (n >= 4) { g_cfg_loot = (int)a[0]; g_cfg_deathblow = (int)a[1]; g_cfg_cutscene = (int)a[2]; }
            Log("CMD deathcfg: BossLoot %d DeathBlowRequired %d CutsceneOnKill %d", g_cfg_loot, g_cfg_deathblow, g_cfg_cutscene);
        } else if (!strcmp(op, "bbm")) { BossModeBegin((uint32_t)a[0], n >= 3 ? (int)a[1] : g_cfg_notify);
        } else if (!strcmp(op, "bgm")) { if (n >= 2 && a[0]) BgmStart((uint32_t)a[0]); else { g_bgm_on = 1; BgmStop("cmd"); }
        } else if (!strcmp(op, "bbmend")) { BossModeEnd("cmd"); g_bm.active = 0;
        } else if (!strcmp(op, "leave")) { Nioh3Training_LeaveArena();
        } else if (!strcmp(op, "bossmode")) { g_cfg_bossmode = (int)a[0]; if (n >= 3) g_cfg_notify = (int)a[1]; Log("CMD bossmode %d notify %d", g_cfg_bossmode, g_cfg_notify);
        } else if (!strcmp(op, "posttrace")) { g_post_trace = (LONG)a[0]; Log("CMD posttrace %ld", (long)g_post_trace);
        } else if (!strcmp(op, "door")) { DoorCtl((uint32_t)a[0], n >= 3 ? (uint32_t)a[1] : 3);
        } else if (!strcmp(op, "flag")) { SetFlag((uint32_t)a[0], n >= 3 ? (uint8_t)a[1] : 1);
        } else if (!strcmp(op, "rdump")) {  // rdump rva len: raw code/data bytes to <game>\\code_<rva>.bin (offline disassembly, the exe on disk is encrypted)
            char fp[MAX_PATH]; snprintf(fp, sizeof fp, "%s\\code_%llX.bin", g_dir, a[0]);
            HANDLE h = CreateFileA(fp, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); DWORD w = 0;
            if (h != INVALID_HANDLE_VALUE) { __try { WriteFile(h, (void*)(B + a[0]), (DWORD)a[1], &w, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { } CloseHandle(h); }
            Log("CMD rdump rva %llX len %llu -> %lu bytes written", a[0], a[1], w);
        } else if (!strcmp(op, "fgauge")) { FakeGaugeRequest((uint32_t)a[0], n >= 3 ? (uint32_t)a[1] : 0);
        } else if (!strcmp(op, "unfgauge")) { FakeGaugeHide("cmd");
        } else if (!strcmp(op, "hidegauge")) { GaugeForceHide("cmd");
        } else if (!strcmp(op, "gshow")) { GaugeElemVis(n >= 2 ? (int)a[0] : 1, n >= 3 ? (int)a[1] : 0, 1);
        } else if (!strcmp(op, "gauge")) {
            ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x1D115D4))((uint32_t)a[0], 0, 0); Log("CMD gauge 0x%llX shown", a[0]);
        } else if (!strcmp(op, "ungauge")) {
            ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x1C208BC))((uint32_t)a[0], 0, 0); Log("CMD ungauge 0x%llX", a[0]);
        } else if (!strcmp(op, "yaw")) {
            float y = CamYawDeg(), dx, dz; FwdVec(y, &dx, &dz); PlayerPos(pos);
            Log("CMD yaw camyaw=%.2f deg mode=%d fwd=(%.3f,%.3f) player %.1f %.1f %.1f", y, g_fwdmode, dx, dz, pos[0], pos[1], pos[2]);
        } else if (!strcmp(op, "fwdmode")) { g_fwdmode = (int)a[0]; Log("CMD fwdmode %d", g_fwdmode);
        } else if (!strcmp(op, "autogauge")) { g_autogauge = (int)a[0]; Log("CMD autogauge %d", g_autogauge);
        } else if (!strcmp(op, "phase")) { g_phase_ms = (DWORD)a[0]; Log("CMD phase interval %lu ms", g_phase_ms);
        } else if (!strcmp(op, "stage")) { StageLog("CMD stage");
        } else if (!strcmp(op, "warp")) {
            float v[4] = {0}; sscanf(line, "%*s %f %f %f %f", &v[0], &v[1], &v[2], &v[3]);
            DWORD t = GetTickCount(); int r = Warp(v[0], v[1], v[2], v[3], 1);
            Log("CMD warp %.0f %.0f %.0f yaw %.1f -> %d (%lu ms)", v[0], v[1], v[2], v[3], r, GetTickCount() - t); StageLog("CMD warp stage");
        } else if (!strcmp(op, "arena")) {
            float v[9] = {0}; unsigned chr = 0;
            int k = sscanf(line, "%*s %u %f %f %f %f %f %f %f %f", &chr, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]);
            if (k < 8) { Log("CMD arena: need charId x y z yaw bx by bz [bossYaw]"); return; }
            StartArena(chr, v, v + 4, k < 9 ? v[3] + 180.0f : v[7], 0);
        } else if (!strcmp(op, "nativelist")) { Log("CMD nativelist ignored: all mission rows use native entry");
        } else if (!strcmp(op, "nativeenter")) { Log("CMD nativeenter ignored: all mission rows use native entry");
        } else if (!strcmp(op, "enter")) {  // enter <mission>: warp into the table arena of a mission that is already loaded (the script starts the fight)
            ArenaRow* r = FindRow((uint32_t)a[0]); if (!r) { Log("CMD enter: mission 0x%llX not in the table", a[0]); return; }
            int w = Warp(r->p[0], r->p[1], r->p[2], r->p[3], 1); Log("CMD enter %s -> warp %d", r->id, w);
        } else if (!strcmp(op, "killid")) {  // killid <handle id or placement id> [drop]: native EnemyForceKill on the live actor whose id (+4) matches (a native-script boss)
            uint64_t act = ActorByHandle((uint32_t)a[0]); if (!act) { Log("CMD killid: no actor with id %llu (0x%llX)", a[0], a[0]); return; }
            uint32_t flag = *(uint32_t*)(act + (TrIsDlc2() ? 0xAB94u : 0xAB84u)); uint64_t comp = *(uint64_t*)(act + 0x3B0); int drop = n >= 3 ? (int)a[1] : 1;
            Log("CMD killid %p: +ab84=%08X comp=%p drop=%d", (void*)act, flag, (void*)comp, drop);
            if (flag != 0xFFFFFFFFu || !comp) { Log("CMD killid: guard refused (needs +ab84==-1 and comp)"); return; }
            g_kill_act = act; ((void (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))GrFn(0x786C84))(comp, 0, 0, 0xFFFFFFFFull, drop ? 1 : 0, 1, 0, 0, 1); g_kill_act = 0;
            Log("CMD killid: EnemyForceKill called");
        } else if (!strcmp(op, "fnowchr")) {  // #23451 fnowchr <charId>: Fight now for a boss character (its R/D row, else its S<chr> arena / field row); never a native request
            Log("CMD fnowchr %llu -> %d", a[0], Nioh3Training_FightNowChr((uint32_t)a[0]));
        } else if (!strcmp(op, "fnow")) {  // Fight now through the hooked MissionRequestById (as an add-on caller): swaps in place when the row is eligible, else the native load
            Log("CMD fnow mission 0x%llX", a[0]);
            int r = Nioh3Training_FightNow((uint32_t)a[0]);
            if (!r) { Nioh3Training_NativeEntryResult((uint32_t)a[0], 0); Log("CMD fnow: native mission entry requires BossRematch Fight now (progress guard), no raw request sent"); }
        } else if (!strcmp(op, "rm")) {  // bridge 6473 test aid: send the rest of the line to the Boss Rematch pipe (from inside the game process: no second wine process) and log the reply
            const char* t = line + 2; while (*t == ' ') ++t; char* dup = _strdup(t); if (dup) { char* e = dup + strlen(dup); while (e > dup && (e[-1] == '\n' || e[-1] == '\r')) *--e = 0; CloseHandle(CreateThread(0, 0, RmPipeThread, dup, 0, 0)); }
        } else if (!strcmp(op, "fade")) { FadeWant((int)a[0], "CMD fade");
        } else if (!strcmp(op, "lstart")) { LoadScreen(1);
        } else if (!strcmp(op, "lend")) { LoadScreen(0);
        } else if (!strcmp(op, "preload")) { PreloadNearby("CMD preload");
        } else if (!strcmp(op, "swap")) { g_cfg_enable = (int)a[0]; Log("CMD swap %d", g_cfg_enable);
        } else if (!strcmp(op, "cellcap")) {  // cellcap N: set the stage cell load cap now (4 = native); cellcap alone: print the cell stats
            if (n >= 2) { g_cfg_xcells = (int)a[0]; Log("CMD cellcap %d -> %d", g_cfg_xcells, CellCapSet(g_cfg_xcells < 4 ? 4 : g_cfg_xcells)); }
            uint64_t cn, cr, cf, cq, cm; CellStats(&cn, &cr, &cf, &cq, &cm);
            Log("CMD cellcap: state %d cells %llu loaded %llu loading areas %llu release queue %llu map 1B48 %llu, imm %u/%u", StageState(), cn, cr, cf, cq, cm, *(uint8_t*)(B + Grva(0x31E0B4)), *(uint8_t*)(B + Grva(0x31E0C2)));
        } else if (!strcmp(op, "mworld")) {
            uint64_t db = 0; if (!GrRd64(Grva(0x45B9E30), &db) || !db || !Rd64(db, &db)) db = 0;  // #anybuild: 0 = global not on this build
            for (int i = 0; i < n - 1; ++i) {
                uint64_t r = db ? ((uint64_t (*)(uint64_t, uint32_t))GrFn(0x377B38))(db, (uint32_t)a[i]) : 0;
                Log("CMD mworld mission 0x%llX rec %p world 0x%02X", a[i], (void*)r, r ? *(uint8_t*)(r + 0x15C) : 0xFF);
            }
        } else if (!strcmp(op, "oworld")) {
            uint64_t mm = 0, st = 0;
            if (!Grva(0x1BF7D68) || !Grva(0x3B28FC) || !Grva(0x22399B8) || !GrRd64(Grva(0x47514D0), &mm) || !mm || !Rd64(mm + 8, &st) || !st) {  // #anybuild
                Log("CMD oworld: game address not found on this build / no mission manager, not requested"); return;
            }
            __attribute__((aligned(16))) uint8_t prm[32] = {0};
            ((void (*)(void*))GrFn(0x1BF7D68))(prm);
            prm[7] = 0; prm[0xA] = 0; prm[0xE] = 1;               // WarpOtherWorld
            if (n >= 4 && a[2]) { prm[4] = 1; prm[0xF] = 1; }     // WarpOtherWorldWhiteOut
            ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x3B28FC))(2, 0, 0);  // same pre-call as the VM wrapper (GameMain+588 stop bytes)
            uint8_t journey = *(uint8_t*)(st + 0x10); uint32_t mode = *(uint32_t*)(st + 0x24);
            DrStreamStart("oworld", (int)(uint8_t)a[0]);
            ((void (*)(uint8_t, uint8_t, uint32_t, uint32_t, void*))GrFn(0x22399B8))((uint8_t)a[0], journey, (uint32_t)a[1], mode, prm);
            Log("CMD oworld world 0x%llX start %llu white %d journey %u mode %u requested", a[0], a[1], n >= 4 && a[2] ? 1 : 0, journey, mode);
            g_ms.t0 = GetTickCount(); g_ms.last = g_ms.t0; g_ms.ticks0 = g_ticks; g_ms.hadPlayer = PlayerChar() != 0; g_ms.active = 1; g_ms.lastTick = g_ms.t0; g_ms.lastBeat = 0; g_ms.window = 60000; PlayerPos(g_ms.lastPos); g_ms.lastTicks = g_ticks; g_ms.lastReg = RegCount();
            g_ms.id = 0;
        } else if (!strcmp(op, "team")) {  // bridge 4878: team id [[actor+0xB0]+0x10] of every live actor
            uint64_t cur[1024]; int k = Actors(cur, 1024); uint64_t me = PlayerChar();
            Log("CMD team: %d actors, TeamFix %d, EnemyTeam %d, ForceOwner %u", k, g_cfg_teamfix, g_cfg_enemyteam, g_force_owner);
            for (int i = 0; i < k; ++i) { float xyz[4]; memcpy(xyz, (void*)(cur[i] + 0x110), 16);
                Log("  actor %p%s%s id %08X team %d pos %.0f %.0f %.0f", (void*)cur[i], cur[i] == me ? " PLAYER" : "", InSp(cur[i]) ? " SPAWNED" : "", *(uint32_t*)(cur[i] + 4), ActorTeam(cur[i]), xyz[0], xyz[1], xyz[2]); }
        } else if (!strcmp(op, "setteam")) {  // setteam <handle id> <team>: write the team of a live actor (RE)
            uint64_t act = ActorByHandle((uint32_t)a[0]); int32_t* tp = TeamPtr(act);
            if (!tp) { Log("CMD setteam: no actor/team for id 0x%llX", a[0]); return; }
            int old = *tp; *tp = (int32_t)a[1]; Log("CMD setteam %p id 0x%llX: team %d -> %d", (void*)act, a[0], old, *tp);
        } else if (!strcmp(op, "teamfix")) { g_cfg_teamfix = (int)a[0]; if (n >= 3) g_cfg_enemyteam = (int)a[1]; Log("CMD teamfix %d enemyteam %d", g_cfg_teamfix, g_cfg_enemyteam);
        } else if (!strcmp(op, "forceowner")) { g_force_owner = (uint32_t)a[0]; Log("CMD forceowner %u", g_force_owner);
        } else if (!strcmp(op, "ownerwait")) { g_cfg_ownwait = (int)a[0]; Log("CMD ownerwait %d ms", g_cfg_ownwait);
        } else if (!strcmp(op, "owneract")) { g_cfg_ownact = (int)a[0]; Log("CMD owneract %d", g_cfg_ownact);
        } else if (!strcmp(op, "act")) {
            uint8_t r = ((uint8_t (*)(uint32_t, uint32_t, uint8_t, uint32_t))GrFn(0x1180740))((uint32_t)a[0], 0, 0, 0);
            Log("CMD act %llu -> %u", a[0], r);
        } else if (!strcmp(op, "lchr")) {
            if (!g_loader) { Log("CMD lchr: loader unknown (no Load::Character seen yet)"); return; }
            ((LoadChrFn)GrFn(0xA42A7C))(g_loader, (uint32_t)a[0]);
            Log("CMD lchr %llu done (loader %p)", a[0], (void*)g_loader);
        } else if (!strcmp(op, "mission")) {
            __attribute__((aligned(16))) uint32_t p[8] = {0x101, 0x1000000, 0x10100, 0, 0, 0, 0, 0};
            ((ReqFn)(o_req ? (void*)o_req : (void*)GrFn(0x2239600)))((uint32_t)a[0], (uint8_t)a[1], (uint32_t)a[2], p);  // always the native load (bypasses the arena-swap hook)
            Log("CMD mission 0x%llX slot %llu start %llu requested", a[0], a[1], a[2]);
            g_ms.t0 = GetTickCount(); g_ms.last = g_ms.t0; g_ms.ticks0 = g_ticks; g_ms.hadPlayer = PlayerChar() != 0; g_ms.active = 1; g_ms.lastTick = g_ms.t0; g_ms.lastBeat = 0; g_ms.window = 60000; PlayerPos(g_ms.lastPos); g_ms.lastTicks = g_ticks; g_ms.lastReg = RegCount();
            g_ms.id = (uint32_t)a[0];
        } else if (!strcmp(op, "dumpmem")) {  // dump rva len -> <dir>\\dump_<rva>.bin (RE: disassemble with objdump -D -b binary -mi386:x86-64 --adjust-vma)
            char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\dump_%llX.bin", g_dir, a[0]);
            FILE* f = fopen(p, "wb"); if (f) { fwrite((void*)(B + a[0]), 1, (size_t)a[1], f); fclose(f); }
            Log("CMD dump rva 0x%llX len %lld -> %s (%s)", a[0], a[1], p, f ? "ok" : "open failed");
        } else if (!strcmp(op, "call")) {
            uint64_t r = ((uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t))(B + a[0]))(a[1], a[2], a[3], a[4]);
            Log("CMD call 0x%llX(%llu,%llu,%llu,%llu) -> 0x%llX", a[0], a[1], a[2], a[3], a[4], r);
        } else if (DrCmd(op, a, n)) {  // DarkRealm debug commands (step 4b)
        } else if (!strcmp(op, "plug")) {
            char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\trplug\\p%llu.dll", g_dir, a[0]);
            HMODULE m = LoadLibraryA(p);
            g_plug = m ? (PlugFn)GetProcAddress(m, "Cmd") : 0;
            Log("CMD plug %s -> %p cmd=%p", p, m, g_plug);
        } else if (g_plug) { g_plug(B, line, Log); }
        else Log("CMD unknown: %s", line);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("CMD EXCEPTION 0x%08lX in: %s", GetExceptionCode(), line);
    }
}

// #7290 Ki-break finisher detection (PASSIVE, log only; notes/ki-break-finisher.md). Never writes boss Ki/HP/state.
// When a boss's Ki (stamina) runs out it is "Ki broken" (StateTest 0x23: ctrl+0xA8 bit 41 or ctrl+0x1060 bit 0x3A, set by the hit-apply 327DEC at 3EFE0
// when the attack flags have bit 63; Ki exhausted = K+0x5C/+0x74/+0x7C > 0 or K+0x83, K = [actor+0x3A0]+0x98). The player can then Grapple it (the game's
// "Final Blow/Grapple" damage class). While the grapple/final-blow animation holds the boss, the death sensor 4892A8 states are on:
// StateTest 0x35 (current action data dword +0x18 bit 8), 0xB0 (same bit on the linked action ctrl+0x118) or 0x2C (ctrl+0x1068 bit 8 = runtime bit 0x48).
// The death blow at the HP floor uses the same states (log 12:30: sensor 1 for ~2.3 s at HP 1); a Ki-break grapple is the same hit at HP > 1.
// Every pump frame, for each actor that has a boss HP/Ki bar (gauge rows hud+0x3C0, 0x60 B, +4 id -> FindWrapper, as BossGaugeRowsUpdate 1D21EF8 does) plus the
// boss-mode actor, log: Ki-break start/end, finisher (grapple) state on/off and every HP hit during a break or a finisher state, with the raw bits for in-game RE.
static int g_cfg_kibreak_log = 1; static volatile LONG g_kb_lines;
static volatile LONG g_sm_grappleEv;  // human 2026-11-26: Ki-break grapple finishers seen by KiBreakTick (style meter +GrapplePts)
#define KB_MAX 4
#include "../common/kb_slot.h"
static struct { uint64_t a; uint32_t who; int broken, fin, valid; uint64_t hp, hm; DWORD tBreak, tFin, tLastWin, seen; uint64_t dmgBreak; int hitsBreak, finInBreak, nBreaks; } g_kb[KB_MAX];
static struct { uint64_t a; DWORD t0; int step, n; uint32_t act0, last; } g_kbx[KB_MAX];
static int KbState(uint64_t ai, uint32_t id) { return ((uint8_t (*)(uint64_t, uint32_t))GrFn(0x4893B8))(ai, id) ? 1 : 0; }
