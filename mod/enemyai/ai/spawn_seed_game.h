// spawn_seed_game.h - spawn codes (spawn_seed.h), the game side. Part of elite.h.
// A group that a code decides gets its record in the memory of persist.h before PsPlay looks there, so placing, the base label, base hold, retries and "still standing"
// are the same code as for Persist Spawns. Order: a saved encounter, then the world code, then (no code for this group) the normal roll.
// ini [Spawns], shown as rows of the Enemy AI tab: RandomSpawns, KeepFixed, WorldCode (empty = the master world), MasterWorld (1 = back to it), EnterCode (what the player typed; emptied when read), NewWorldCode, SavedEncounters,
// and for reading only CodeResult and Recent1..5 (the last groups that got something). The mod writes them on its own thread.
#pragma once
#define SD_NPIN 16
#define SD_NREC 5
#define SD_SRC_WORLD 1
static int g_sd_on = 1; static uint64_t g_sd_seed = SD_MASTER;          // 1 = everything comes from the world code g_sd_seed, 0 = random spawns ([Spawns] RandomSpawns). The master world is the default (2026-12-28)
static int g_sd_keep = 1;   // [Spawns] KeepFixed: battle scrolls and missions, lesser crucibles and enemy bases stay as in the master world, whatever the rest does
static SdEnc g_sd_pin[SD_NPIN]; static int g_sd_npin;                  // saved encounters
static SdAns g_sd_ans[SD_NGROUP], g_sd_mas[SD_NGROUP]; static SdWave g_cw_mas[CW_N], g_cw_ans[CW_N];   /* the waves of the crucibles in the master world and in the one that is set */ static volatile LONG g_sd_ready, g_sd_run, g_sd_mok; static volatile uint64_t g_sd_want; static uint64_t g_sd_have;   // g_sd_mas: the master world, always there
static char g_sd_rec[SD_NREC][SD_BOX + 72]; static int g_sd_recok;
static struct { uint64_t place; int owner; } g_sd_new[8]; static int g_sd_nnew;   // groups that got something since the last pass
// ---- the ini, written on a worker thread ----
#define SD_NW 24
static struct { char key[40], val[SD_NPIN * (SD_BOX + 1)]; } g_sd_w[SD_NW]; static int g_sd_nw, g_sd_todo; static SRWLOCK g_sd_wl = SRWLOCK_INIT; static volatile LONG g_sd_wrun;
static DWORD WINAPI SdWriteThread(LPVOID p) { (void)p; char ini[MAX_PATH]; AiPath(ini, sizeof ini, "Nioh3EnemyAI.ini"); static __typeof__(g_sd_w[0]) one;
    for (;;) { AcquireSRWLockExclusive(&g_sd_wl); if (!g_sd_nw) { InterlockedExchange(&g_sd_wrun, 0); ReleaseSRWLockExclusive(&g_sd_wl); return 0; } one = g_sd_w[0]; memmove(&g_sd_w[0], &g_sd_w[1], sizeof g_sd_w[0] * (size_t)(--g_sd_nw)); ReleaseSRWLockExclusive(&g_sd_wl);
        int ok = 0; for (int t = 0; t < 20 && !ok; ++t) { char* dot = strchr(one.key, '.'); char s[40]; snprintf(s, sizeof s, "%s", one.key); if (dot) s[dot - one.key] = 0; ok = WritePrivateProfileStringA(dot ? s : "Spawns", dot ? dot + 1 : one.key, one.val, ini); if (!ok) Sleep(50); }   // the menu or Mod Forge may be writing right now
        if (!ok) Log("SEED ini: %s not saved (error %lu)", one.key, GetLastError()); } }
static void SdStore(const char* key, const char* val) { AcquireSRWLockExclusive(&g_sd_wl); int i = 0; while (i < g_sd_nw && strcmp(g_sd_w[i].key, key)) ++i;
    if (i < SD_NW) { if (i == g_sd_nw) ++g_sd_nw; snprintf(g_sd_w[i].key, sizeof g_sd_w[i].key, "%s", key); snprintf(g_sd_w[i].val, sizeof g_sd_w[i].val, "%s", val); }
    const int start = !InterlockedExchange(&g_sd_wrun, 1); ReleaseSRWLockExclusive(&g_sd_wl); if (start) { HANDLE t = CreateThread(0, 0, SdWriteThread, 0, 0, 0); if (t) CloseHandle(t); else InterlockedExchange(&g_sd_wrun, 0); } }
// ---- the world, made on a worker thread (0.2 s, the master world about 1 s: spawn_seed.h SD_TRIES) ----
static DWORD WINAPI SdGenThread(LPVOID p) { (void)p;
    for (;;) { if (!g_sd_mok) InterlockedExchange(&g_sd_mok, SdWorld(SD_MASTER, g_sd_mas) && SdWaves(SD_MASTER, g_cw_mas)); const uint64_t s = g_sd_want; const ULONGLONG t0 = GetTickCount64(); const int ok = s == SD_MASTER && g_sd_mok ? (memcpy(g_sd_ans, g_sd_mas, sizeof g_sd_ans), memcpy(g_cw_ans, g_cw_mas, sizeof g_cw_ans), 1) : SdWorld(s, g_sd_ans) && SdWaves(s, g_cw_ans);
        if (s != g_sd_want) continue;
        int na = 0, nb = 0, ng = 0; for (int i = 0; i < SD_NGROUP; ++i) { const SdAns* a = &g_sd_ans[i]; const int m = a->na[0] > a->na[1] ? a->na[0] : a->na[1]; na += m; nb += a->nb; ng += m + a->nb > 0; }
        char c[SD_BOX]; SdWorldText(s, c); Log("SEED world %s ready in %llu ms: %d of %d groups get something, %d adds, %d bosses", c, GetTickCount64() - t0, ng, SD_NGROUP, na, nb);
        g_sd_have = s; InterlockedExchange(&g_sd_ready, ok); InterlockedExchange(&g_sd_run, 0); if (s == g_sd_want || InterlockedExchange(&g_sd_run, 1)) return 0; InterlockedExchange(&g_sd_ready, 0); } }
static void SdMake(uint64_t seed) { SdIndex(); /* before the worker needs it: built on one thread only */ if (g_sd_ready && g_sd_have == seed) return; InterlockedExchange(&g_sd_ready, 0); g_sd_want = seed; if (InterlockedExchange(&g_sd_run, 1)) return; HANDLE t = CreateThread(0, 0, SdGenThread, 0, 0, 0); if (t) CloseHandle(t); else InterlockedExchange(&g_sd_run, 0); }
// what codes decided so far is forgotten when a code changes; who already stands stays until the next load
// which seed decides here: fixed = a battle scroll, a mission, a crucible or a base. 0 = nobody, it is rolled
static int SdFixedPlace(void) { return (uint32_t)g_ps_place != 0; }
static uint64_t SdSeedAt(int fixed) { return fixed && g_sd_keep ? SD_MASTER : g_sd_on ? g_sd_seed : 0; }
static void SdForget(void) { for (int i = 0; i < g_ps_n; ++i) if (g_ps[i].src) { g_ps[i].place = 0; g_ps[i].owner = -1; g_ps[i].done = g_ps[i].src = 0; } }
// ---- which placement table a group has right now, and which of its own enemies live (wherever they walked to) ----
static int SdPidAt(uint32_t pid) { int a = 0, b = SD_NPID - 1; while (a <= b) { const int m = (a + b) / 2; if (kSdPid[m].pid == pid) return m; if (kSdPid[m].pid < pid) a = m + 1; else b = m - 1; } return -1; }
static int g_sd_map = -1, g_sd_mlast = -1; static uint64_t g_sd_mplace;   // the table most of the loaded enemies are from, wherever they stand (set by SdLook); nobody of a table is loaded = the last one of this place (2026-12-28 20:18)
static int SdLook(int owner, int* hum, int* yok) {
    int all[SD_NTABLE] = {0}; g_sd_map = -1;
    int n[SD_NTABLE] = {0}, h[SD_NTABLE] = {0}, y[SD_NTABLE] = {0}, best = -1; *hum = *yok = 0; const uint64_t pl = PlayerChar(); if (!pl) return -1; float x, z; SdPos(owner, &x, &z); const float r = owner < EL_NCAMP ? 3000.0f : 2500.0f;
    uint64_t list[RX_LIST_GUARD]; const int cnt = RxList(list, RX_LIST_GUARD);
    for (int i = 0; i < cnt; ++i) { uint32_t id = 0; if (!RxAliveEnemy(list[i], pl) || !RxRd32(list[i] + 4, &id)) continue; const int k = SdPidAt(id); if (k < 0) continue; const SdPid* p = &kSdPid[k]; ++all[p->tab];
        const float dx = (float)p->x - x, dz = (float)p->z - z; if (dx * dx + dz * dz > r * r) continue; ++n[p->tab]; h[p->tab] += p->kind == 1; y[p->tab] += p->kind == 0; }
    for (int t = 0; t < SD_NTABLE; ++t) if (all[t]) g_sd_all[t] = 1;
    for (int t = 0; t < SD_NTABLE; ++t) if (all[t] && (g_sd_map < 0 || all[t] > all[g_sd_map])) g_sd_map = t;
    for (int t = 0; t < SD_NTABLE; ++t) if (n[t] && (best < 0 || n[t] > n[best])) best = t;
    if (g_sd_map >= 0) { g_sd_mlast = g_sd_map; g_sd_mplace = g_ps_place; } else if (g_sd_mplace == g_ps_place) g_sd_map = g_sd_mlast;
    if (best >= 0) { *hum = h[best]; *yok = y[best]; } return best;
}
// are we in a greater Crucible? The table most of the enemies round about are from, looked up twice a second at most
static int SdCruHere(void) { static ULONGLONG t; static uint64_t pl; static int is; if ((uint32_t)g_ps_place) return 0; const ULONGLONG now = GetTickCount64(); if (now - t < 500 && pl == g_ps_place) return is; t = now; pl = g_ps_place; int h, y; SdLook(0, &h, &y); return is = SdCruTab(g_sd_map); }
static int SdLookOf(uint32_t chr) { const int t = PlFind(chr); return t < 0 ? -1 - (int)chr : PlLook(kPlType[t].name); }
static void SdKeys(const uint16_t* t, int n, uint32_t* out) { for (int i = 0; i < n; ++i) out[i] = kSdType[t[i]].key; }
// give the group its record. Returns 1 = a code answers for it, 0 = no code, -1 = not yet
static ULONGLONG g_sd_wait[EL_NCAMP + EL_NPOCKET];   // since when a group waits for its own enemies
static int GhAtBoss(int owner, float x, float z);   // greater.h
static SdEnc* g_sd_sc; static int g_sd_scg;   // SdScout asks: the answer goes here, nothing is written down
static int SdPrime0(int owner, int hum, int yok, int dist, int waited, ULONGLONG now) {
    if (!g_ps_place) return 0; int hN, yN; const int tab = g_sd_sc ? (hN = kSdGroup[g_sd_scg].h, yN = kSdGroup[g_sd_scg].y, (int)kSdGroup[g_sd_scg].tab) : SdLook(owner, &hN, &yN), cru = SdCruTab(tab >= 0 ? tab : g_sd_map);   // a greater Crucible: always the master world, as the lesser ones (user 2026-12-29: "while we're inside a story crucible spawns need to be consistent")
    const int boss = NbOwner(owner), fix = cru || SdFixedPlace() || SdBase(owner, CurWorld()); const uint64_t sd = boss >= 0 ? SD_MASTER : SdSeedAt(fix);   /* near a boss always the master world (boss_limit.h) */ if (!sd && !g_sd_npin) return 0;
    PsRec* e = g_sd_sc ? 0 : PsExact(g_ps_place, owner); if (e && !e->src && e->used) return 0;   // decided and placed before the code came: from the next load on
    const int base = SdBase(owner, CurWorld()); float x, z; SdPos(owner, &x, &z);
    const char* wIdea = ""; SdEnc w; memset(&w, 0, sizeof w); int src = 0, plan = 0, sig = 0, fits = 0, stray = 0, cut = 0;   // stray: its own enemies are in no table, two others stand there; fits: yokai join, although a human is there as well
    for (int i = 0; i < g_sd_npin && src != SD_SRC_PIN; ++i) { const SdEnc* p = &g_sd_pin[i]; if (p->tab != SD_NOTAB && tab >= 0 && p->tab != tab) continue;
        if (tab < 0 && g_sd_map >= 0 && p->tab != SD_NOTAB && p->tab != g_sd_map) continue;
        if (p->owner == owner && tab < 0 && g_sd_map >= 0 && !waited) return -1;   // only strangers walk there: its own enemies are not loaded yet
        if (p->owner == owner) { w = *p; src = SD_SRC_PIN; continue; }
        if (base || SdBase(p->owner, CurWorld())) continue; float x2, z2; SdPos(p->owner, &x2, &z2); if ((x2 - x) * (x2 - x) + (z2 - z) * (z2 - z) < 1500.0f * 1500.0f) { w.kind = p->kind; src = SD_SRC_PIN; } }   // the same group under its other name: the saved one holds the enemies
    if (!src && sd) { const int mas = boss >= 0 || (fix && g_sd_keep); if (mas ? !g_sd_mok : !g_sd_ready) return -1; if (tab < 0 && g_sd_map >= 0 && SdFind(g_sd_map, owner) >= 0 && (!waited || hum + yok < 2)) return -1;   // the same: never answered from whoever passes by. Rolled after 6 s until 2026-12-28: that is not the same after every rest
        if (tab < 0 && g_sd_map < 0 && SdKnown(owner) && !waited) return -1;
        const int g = tab >= 0 ? SdFind(tab, owner) : g_sd_map >= 0 ? SdFind(g_sd_map, owner) : -1; if (tab < 0 && g >= 0) stray = 1; SdAns one; const SdAns* a = g >= 0 ? mas ? &g_sd_mas[g] : &g_sd_ans[g] : &one; int k;
        if (g >= 0) { const SdGroup* t = &kSdGroup[g]; k = SdHum(t) && (hN || !t->y || stray); fits = !SdHum(t); if (SdHum(t) && t->y && !hN && dist > g_el_min + 1500 && !waited) return -1; }   // a mixed group: its humans may still be loading in
        else if (g_sd_map >= 0 && SdKnown(owner)) { k = 0; memset(&one, 0, sizeof one); }   // the game puts nobody there in this mission: nothing, for everybody
        else { k = ElAddsKind(1, hum, yok, 1) == 1; const int n = owner < EL_NCAMP ? kElCamp[owner].records : kElPocket[owner - EL_NCAMP].size; if (!SdPools()) return -1; uint16_t ow[PL_NNAME]; uint64_t gl[2]; SdOwn(CurWorld(), x, z, ow); SdGlut(ow, 0, gl); SdGroupAns(sd, 0, SdFixedPlace() ? 0 : CurWorld(), owner, n, k ? n : 0, k ? 0 : n, 2, 1, EL_CL_ADDS, 0, 0, &g_sd_pool[owner * 2], 0, 0, SdSig(sd), 0, gl, &one); }   // not in the tables: from the group alone
        src = SD_SRC_WORLD; w.kind = k ? 1 : 2; w.na = a->na[k]; w.nl = a->nl[k]; w.nb = k ? a->nb : 0; plan = a->plan[k]; sig = a->sig[k]; SdKeys(a->a[k], w.na, w.a); SdKeys(a->b, w.nb, w.b);
        if (plan == PL_HAND) { wIdea = WhIdea(tab < 0 ? g_sd_map : tab, owner); WhOwn(tab < 0 ? g_sd_map : tab, owner, w.a, w.na, &wIdea); }   // without a DLC: somebody else in the place of each missing one
        if (boss >= 0) { const int all = w.na + w.nb; NbTrim(NbShare(owner, tab < 0 ? g_sd_map : tab), &w.na, &w.nb); w.nl = 0; cut = all - w.na - w.nb; } }   // his number, shared by the groups around him; nobody comes late
    if (!src) return 0;
    if (src == SD_SRC_WORLD && cru && g_gh_tab >= 0 && (boss < 0 || !GhAtBoss(owner, x, z))) { w.na = w.nb = w.nl = 0; cut = 0; }   // whoever stands there is written by hand (greater.h); the groups beside a boss stay as boss_limit.h has them
    else if (src == SD_SRC_WORLD && cru && boss < 0) { w.na = SdCruTrim(w.a, w.na, SdLookOf); w.nl = 0; if (w.nb > 1) w.nb = 1; }
    if (src == SD_SRC_WORLD && !base && boss < 0 && !cru && AbThin(x, z)) { const int gi = tab >= 0 ? SdFind(tab, owner) : g_sd_map >= 0 ? SdFind(g_sd_map, owner) : -1, keep = SdThinN(SdSize(gi >= 0 ? kSdGroup[gi].n : owner < EL_NCAMP ? kElCamp[owner].records : kElPocket[owner - EL_NCAMP].size)); if (w.na > keep) { w.na = SdThinCut(w.a, w.na, keep); w.nl = 0; } if (w.nb && (SdMix(sd ^ (uint64_t)owner * 0x9E37ull) & 1)) w.nb = 0; else if (w.nb > 1) w.nb = 1; }   // an ambush waits beside it (ambush.h); the zones come from the same code
    if (src == SD_SRC_WORLD && !base && boss < 0 && !cru && AbSolo(x, z)) { w.na = w.nb = w.nl = 0; }   // solo_tick.h: a lone enemy here is a trap
    if (base) w.nl = 0;   // never late in a base: they stand there from the start
    for (int i = 0; i < w.na; ++i) if (!ElDlcOn() || DlcShut(w.a[i])) { const uint32_t s = SdStandIn(w.a[i], owner, i); if (s) w.a[i] = s; }
    if (g_sd_sc) { *g_sd_sc = w; return 1; }
    if (e && e->src && e->done == (PS_ADDS | PS_BOSS) && e->kind == w.kind && e->na == w.na && e->nb == w.nb && e->nl == w.nl && !memcmp(e->a, w.a, sizeof w.a[0] * (size_t)w.na) && !memcmp(e->b, w.b, sizeof w.b[0] * (size_t)w.nb)) { e->ok = w.kind == 1 ? hN > 0 || stray : (!hN || fits) && (yN > 0 || stray); return 1; }
    if (e && e->src && e->used) return 1;
    PsRec* r = PsPut(g_ps_place, owner, x, z, base, PS_ADDS, w.kind, w.a, w.na, now); if (!r) return 0; r->nl = (uint8_t)w.nl; PsPut(g_ps_place, owner, x, z, base, PS_BOSS, w.kind, w.b, w.nb, now);
    r->used = r->fresh = 0; r->src = (uint8_t)src; r->ok = w.kind == 1 ? hN > 0 || stray : (!hN || fits) && (yN > 0 || stray); r->tab = (uint8_t)(tab < 0 ? SD_NOTAB : tab);
    if (cut > 0) NbSay(boss, cut, w.na + w.nb ? "the rest of a group's plan" : "another group has the place");
    { SdEnc q = w; char s[96]; SdSay(&q, s, sizeof s); ElLog("SEED %s %d (table %d, %d of its human(s) and %d yokai alive): %s says %s%s%s", owner < EL_NCAMP ? "camp" : "pocket", owner < EL_NCAMP ? owner : owner - EL_NCAMP, tab, hN, yN, src == SD_SRC_PIN ? "a saved encounter" : sd == SD_MASTER ? "the master world" : "the world code", s[0] ? s : "nothing", plan ? ", PLAN " : "", !plan ? "" : plan == PL_HAND ? wIdea : sig ? PlSigName(sig) : kPlPlan[plan]); }
    return 1;
}
// who will come to group g of the tables once you are there? 1 = w is filled, 0 = nobody, -1 = the world is not ready
static int SdScout(int g, FxWho* w) { SdEnc e; memset(&e, 0, sizeof e); const int owner = kSdGroup[g].owner; if (NbOwner(owner) >= 0) return 0; /* beside a boss: boss_limit.h has its own places */ { float nx, nz; SdPos(owner, &nx, &nz); if (NwAt(nx, nz, 3500.0f /* NW_R */, 0) || HlOwner(owner, nx, nz)) return 0; } g_sd_sc = &e; g_sd_scg = g; const int r = SdPrime0(owner, 0, 0, 0, 1, 0); g_sd_sc = 0; if (r < 1) return r; w->tab = kSdGroup[g].tab; w->owner = owner; FxList(w, e.a, e.na - e.nl, e.b, e.nb); return w->n > 0; }
static int GhPrime(int owner, ULONGLONG now);   // greater.h
static int SdPrime(int owner, int hum, int yok, int dist, ULONGLONG now) {   if (GhOf(owner)) return GhPrime(owner, now); if (owner >= EL_NCAMP + EL_NPOCKET) return 0;   /* found_groups.h: no code knows it */ // -1 for 6 s at the most (its humans never come, only strangers stand there): then the answer, or the normal roll
    const int r = SdPrime0(owner, hum, yok, dist, g_sd_wait[owner] && now - g_sd_wait[owner] > 6000, now); if (r >= 0) g_sd_wait[owner] = 0; else if (!g_sd_wait[owner]) g_sd_wait[owner] = now; return r; }
// ---- the last encounters, each with its code ----
static void SdSeen(const PsRec* r) { if (r->na + r->nb < 1 || r->owner >= EL_NCAMP + EL_NPOCKET) return; for (int i = 0; i < g_sd_nnew; ++i) if (g_sd_new[i].owner == r->owner && g_sd_new[i].place == r->place) return; if (g_sd_nnew < 8) { g_sd_new[g_sd_nnew].owner = r->owner; g_sd_new[g_sd_nnew++].place = r->place; } }
static void SdRecents(void) {   // after the pass that decided them, when adds and bosses are both known
    int put = 0; for (int i = 0; i < g_sd_nnew && g_sd_recok; ++i) { PsRec* r = PsExact(g_sd_new[i].place, g_sd_new[i].owner); if (!r) continue; SdEnc e; memset(&e, 0, sizeof e); int h, y;
        if (!r->src) { const int t = SdLook(r->owner, &h, &y); r->tab = (uint8_t)(t < 0 ? SD_NOTAB : t); }
        e.owner = r->owner; e.tab = r->tab; e.kind = r->kind == 2 ? 2 : 1; for (int k = 0; k < r->na && e.na < SD_MAXA; ++k) { e.a[e.na++] = r->a[k]; e.nl += k >= r->na - r->nl; } for (int k = 0; k < r->nb && e.nb < SD_MAXB; ++k) e.b[e.nb++] = r->b[k];
        char c[SD_BOX], s[60], t[sizeof g_sd_rec[0]]; if (!SdEncText(&e, c)) continue; SdSay(&e, s, sizeof s); snprintf(t, sizeof t, "%s  %s", c, s);
        int j = 0; while (j < SD_NREC - 1 && strcmp(g_sd_rec[j], t)) ++j; if (!j && !strcmp(g_sd_rec[0], t)) continue;
        memmove(g_sd_rec[1], g_sd_rec[0], sizeof g_sd_rec[0] * (size_t)j); memcpy(g_sd_rec[0], t, sizeof t); put = 1; ElLog("SEED encounter code %s", t); }
    if (g_sd_recok) g_sd_nnew = 0;
    if (put) for (int i = 0; i < SD_NREC; ++i) { char k[12]; snprintf(k, sizeof k, "Recent%d", i + 1); SdStore(k, g_sd_rec[i]); }
}
// ---- what the player sets ----
static uint64_t SdNewSeed(void) { LARGE_INTEGER q; QueryPerformanceCounter(&q); FILETIME f; GetSystemTimeAsFileTime(&f); return SdMix((uint64_t)q.QuadPart ^ (uint64_t)f.dwLowDateTime << 32 ^ (uint64_t)GetCurrentProcessId() << 16 ^ (uint64_t)(uintptr_t)&q) & 0xFFFFFFFFFFull; }
static const char* SdWhy(int e) { return e == SD_E_TYPO ? "that code has a typo" : e == SD_E_VERSION ? "that code is from another mod version" : "that is not a spawn code"; }
static int SdAddPin(const SdEnc* e, SdEnc* pin, int* n) {   // the newer one for the same group replaces the older one. 0 = full
    for (int i = 0; i < *n; ++i) if (pin[i].owner == e->owner && pin[i].tab == e->tab) { pin[i] = *e; return 1; }
    if (*n >= SD_NPIN) return 0; pin[(*n)++] = *e; return 1; }
static void SdPinsText(const SdEnc* p, int n, char* out, int cap) { int o = 0; out[0] = 0; for (int i = 0; i < n; ++i) { char c[SD_BOX]; if (SdEncText(&p[i], c)) o += snprintf(out + o, (size_t)(cap - o), "%s%s", o ? " " : "", c); } }
static const char* SdTok(const char* s, int* len) { while (*s == ' ' || *s == ',' || *s == '\t') ++s; int n = 0; while (s[n] && s[n] != ' ' && s[n] != ',' && s[n] != '\t') ++n; *len = n; return s; }
static void SdReadIni(const char* sec) {   // from AiMasterWatch, when the ini changed on disk; sec = its [Spawns] section (ini_sec.h)
    static char in[2048], b[2048]; char res[160] = "", old[SD_BOX] = ""; uint64_t seed = 0; SdEnc e; int len;
#define SD_INI(key, buf) IsGet(sec, key, buf, sizeof buf)
    if (!g_sd_recok) { for (int i = 0; i < SD_NREC; ++i) { char k[12]; snprintf(k, sizeof k, "Recent%d", i + 1); SD_INI(k, g_sd_rec[i]); } g_sd_recok = 1; }
    // RandomSpawns 0 (default) = WorldCode decides, and an empty or unusable WorldCode is the master world. "SeededSpawns" (until 2026-12-28, random by default) is not read any more
    static int first = 1; int on = IsInt(sec, "RandomSpawns", 0) == 0; const int fresh = IsInt(sec, "NewWorldCode", 0) != 0, back = IsInt(sec, "MasterWorld", 0) != 0, keep = IsInt(sec, "KeepFixed", 1) != 0; int change = 0, wNew = 0;
    SD_INI("WorldCode", b); const char* t = SdTok(b, &len); int wOk = len && SdRead(t, len, &seed, &e) == SD_E_WORLD; const int wBad = len && !wOk; if (wOk) SdWorldText(seed, old);
    static SdEnc pin[SD_NPIN]; int np = 0, bad = 0; SD_INI("SavedEncounters", b); for (t = SdTok(b, &len); len; t = SdTok(t + len, &len)) { uint64_t s2; if (SdRead(t, len, &s2, &e) != SD_E_ENC || !SdAddPin(&e, pin, &np)) ++bad; }
    if (bad) snprintf(res, sizeof res, "%d saved encounter code(s) not usable, left out", bad);
    int pinNew = 0; SD_INI("EnterCode", in); if (in[0] && TeTyped(in)) { SdStore("EnterCode", ""); in[0] = 0; }
    if (in[0]) { for (t = SdTok(in, &len); len; t = SdTok(t + len, &len)) { uint64_t s2; const int r = SdRead(t, len, &s2, &e);
            if (r == SD_E_WORLD) { seed = s2; wOk = wNew = on = 1; snprintf(res, sizeof res, "World code set  counts from the next rest, death or warp"); }
            else if (r == SD_E_ENC) { char s[60]; SdSay(&e, s, sizeof s); if (SdAddPin(&e, pin, &np)) { pinNew = 1; snprintf(res, sizeof res, "Encounter saved: %s", s); } else snprintf(res, sizeof res, "Not saved: %d encounters are the most, clear some first", SD_NPIN); }
            else { snprintf(res, sizeof res, "Not saved: %s", SdWhy(r)); break; } }
        SdStore("EnterCode", ""); }
    if (fresh) { seed = SdNewSeed(); wOk = wNew = on = 1; SdStore("NewWorldCode", "0"); snprintf(res, sizeof res, "A different world  counts from the next rest, death or warp"); }
    if (back) { seed = SD_MASTER; wOk = 0; on = 1; SdStore("MasterWorld", "0"); SdStore("RandomSpawns", "0"); SdStore("KeepFixed", "1"); SdStore("PersistSpawns", "0"); SdStore("WorldCode", ""); if (old[0]) SdStore("PrevWorldCode", old); snprintf(res, sizeof res, "The master world is back  counts from the next rest, death or warp"); }
    if (!wOk) { seed = SD_MASTER; if (wBad && !back) { snprintf(res, sizeof res, "The world code is from another version: the master world is used"); SdStore("WorldCode", ""); SdStore("PrevWorldCode", old[0] ? old : ""); } }
    if (wNew) { char c[SD_BOX]; SdWorldText(seed, c); if (seed == SD_MASTER) c[0] = 0; SdStore("WorldCode", c); if (old[0] && strcmp(old, c)) SdStore("PrevWorldCode", old); if (IsInt(sec, "RandomSpawns", 0) != 0) SdStore("RandomSpawns", "0"); }
    if (pinNew) { SdPinsText(pin, np, b, sizeof b); SdStore("SavedEncounters", b); }
    if (res[0]) { SdStore("CodeResult", res); Log("SEED %s", res); }
    if (first || on != g_sd_on || keep != g_sd_keep || seed != g_sd_seed) { char c[SD_BOX]; SdWorldText(seed, c); Log("SEED spawns: %s%s%s", on ? seed == SD_MASTER ? "the master world " : "world code " : "random", on ? c : "", keep ? "; battle scrolls, missions, all crucibles and bases always as in the master world" : on ? "" : "; battle scrolls, crucibles and bases too");
        first = 0; g_sd_on = on; g_sd_seed = seed; g_sd_keep = keep; change = 1; SdMake(seed); }
    if (np != g_sd_npin || memcmp(pin, g_sd_pin, sizeof pin[0] * (size_t)np)) { memcpy(g_sd_pin, pin, sizeof pin); g_sd_npin = np; change = 1; Log("SEED %d saved encounter(s)", np); }
    if (change) SdForget();
#undef SD_INI
}
// a DLC enemy of a code did not load (no DLC): its stand-in takes the place
static uint32_t SdInstead(uint32_t chr, int owner, int ps) { if (ps < 1 || owner < 0 || owner >= EL_NCAMP + EL_NPOCKET) return 0; const int i = (ps - 1) / 32, k = (ps - 1) % 32; if (i >= g_ps_n || !g_ps[i].src || k >= 16) return 0; const uint32_t s = SdStandIn(chr, owner, k); if (s && k < PS_MAXA && g_ps[i].a[k] == chr) g_ps[i].a[k] = s; return s; }
