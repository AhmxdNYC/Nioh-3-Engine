// dojo_game.h - 'Dojo practice', game side: enemy health, start health and 'enemies don't die' for EVERY enemy (with or without a health
// bar) in the game's own Dojo missions and in a Training Practice session, never online or in co-op. Rules: dojo_calc.h. Included once from training.c after
// training_field.h; DojoTick runs on the game thread (h_pump, after BvTick).
// Off (the default) = DojoTick returns on one flag: no hit user, no actor scan, no read, no log line.
// No game address of its own: Actors / ActorTeam / MsRead / CurWorld, the HP write BvWriteHp uses, and the Combat tool's HP damage hook.
// Damage over time and script damage do not pass that hook: they are not scaled, and can still kill with 'enemies don't die' on.
#include "dojo_calc.h"
static struct { volatile LONG v[DJ_N]; volatile LONG refill, place; int user, live, nMissions, tries; DWORD t, tTry; } g_dj = {{0, 100, 100, 0}};
static DjEnt g_dj_e[DJ_ENTS];
static DjMission g_dj_m[32];
static volatile LONG g_dj_logs, g_dj_hits;
static void DjLoadIni(const char* ini) {
    for (int i = 0; i < DJ_N; ++i) g_dj.v[i] = DjClamp(i, (int)GetPrivateProfileIntA("Dojo", kDjKey[i], DjDefault(i), ini));
    if (g_dj.v[DJ_ON]) Log("DOJO practice on ([Dojo]): enemy health %ld %%, start health %ld %%, enemies don't die %ld", g_dj.v[DJ_HP], g_dj.v[DJ_START], g_dj.v[DJ_NODIE]);
}
static void DjLog(const char* fmt, ...) { if (InterlockedIncrement(&g_dj_logs) > 200) return; char m[400]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("%s", m); }
// The boss catalogue's Dojo and lesson rows, once per game start (retried: the Bosses tool may still be loading).
static void DjMissions(DWORD now) {
    if (g_dj.nMissions || g_dj.tries >= 5 || (g_dj.tries && now - g_dj.tTry < 3000)) return;
    g_dj.tTry = now; ++g_dj.tries;
    const N3BossesApi* b = (const N3BossesApi*)N3ToolGet(N3_BOSSES_SVC, 1, N3_BOSSES_DLL);
    const int need = N3_SVC_HAS(b, N3BossesApi, catalogue) && b->catalogue ? b->catalogue(NULL, 0) : 0;
    char* text = need > 0 ? (char*)HeapAlloc(GetProcessHeap(), 0, (size_t)need + 1) : 0;
    const int n = text && b->catalogue(text, need + 1) == need ? DjParse(text, g_dj_m, (int)(sizeof g_dj_m / sizeof g_dj_m[0])) : 0;
    if (text) HeapFree(GetProcessHeap(), 0, text);
    if (n > 0) { int d = 0, l = 0; for (int i = 0; i < n; ++i) { d += g_dj_m[i].dojo; l += g_dj_m[i].lesson; } g_dj.nMissions = n; Log("DOJO: %d Dojo missions known, %d lessons", d, l); }
    else if (g_dj.tries == 5) Log("DOJO: no boss catalogue from the Bosses tool, Dojo missions unknown: Dojo practice works in Training Practice only");
}
static DjOwn DjOwnOf(uint64_t a) {
    DjOwn o = {0, 0, 100};
    for (int s = 0; s < N3T_SLOTS; ++s) if (g_slot_act[s] == a && SlotAlive(s)) { o.slot = 1; o.infHp = g_bv[s].infHp; o.hpPct = g_bv[s].hpPct; break; }
    return o;
}
static __attribute__((noinline)) int DjWriteHp(const DjEnt* e, uint64_t cur, uint64_t target, uint64_t max, const char* why) {
    const uint64_t st = e->st; const int nf = BvNfSlot(e->a); const int64_t off = nf >= 0 ? g_nf_off[nf] : 0; int keep = 0;
    const uint64_t raw = BvHpRaw(target, max, off, &keep);  // as BvWriteHp: KiBreakNoFinisher's hidden reserve stays when it fits
    uint64_t back = ~0ull;
    __try { ((void (*)(uint64_t, uint64_t))GrFn(0x66C188))(st + 0x38, raw); back = *(volatile uint64_t*)(st + 0x58); } __except (EXCEPTION_EXECUTE_HANDLER) { back = ~0ull; }
    if (back != raw) __try { *(volatile uint64_t*)(st + 0x58) = raw; back = *(volatile uint64_t*)(st + 0x58); } __except (EXCEPTION_EXECUTE_HANDLER) { back = ~0ull; }
    if (nf >= 0 && off > 0 && !keep) g_nf_off[nf] = 0;
    DjLog("DOJO enemy %p (handle %08X): HP %llu -> %llu / %llu (%s)%s", (void*)e->a, e->handle, cur, target, max, why, back == raw ? "" : " - WRITE DID NOT STICK");
    return back == raw;
}
// Combat ADJUST user, before Training's own (order 100: its floors and the HP-0 window see the final damage). On h->dmg, so Practice's
// damage %, soul core % and the Boss Rush % multiply with it.
static void DjHit(void* ctx, N3CbHpHit* h) {
    (void)ctx;
    if (!g_dj.v[DJ_ON] || !g_dj.place || h->dmg <= 0 || (h->flags & N3CB_HIT_VIC_PLAYER)) return;
    const DjEnt* e = DjByHp(g_dj_e, h->hp);
    if (!e || e->a == g_kill_act) return;
    const int was = h->dmg; int dmg = DjScale(was, g_dj.v[DJ_HP]), cut = 0;
    const DjOwn o = DjOwnOf(e->a); const int nf = BvNfSlot(e->a);
    if (DjNoDie(g_dj.v[DJ_NODIE], g_dj.place, &o, nf >= 0 && g_nf[nf].win == 1)) {
        uint64_t cur = 0; int dead = 1;
        __try { cur = *(volatile uint64_t*)(e->st + 0x58); dead = *(volatile int32_t*)(e->st + 0x48) == 1; } __except (EXCEPTION_EXECUTE_HANDLER) { dead = 1; }
        if (!dead) { const int d = BvHpFloorDmg(1, cur, DjFloor(nf >= 0, nf >= 0 ? g_nf_off[nf] : 0), dmg); cut = d != dmg; dmg = d; }
    }
    h->dmg = dmg;
    if (dmg != was && InterlockedIncrement(&g_dj_hits) <= 40) Log("DOJO hit on %p: %d -> %d (enemy health %ld %%%s)", (void*)e->a, was, dmg, g_dj.v[DJ_HP], cut ? ", kept alive" : "");
}
static void DjUser(int want) {
    const N3CombatApi* t = want || g_dj.user > 0 ? Tcb() : 0;
    if (!want) { if (t && g_dj.user > 0) t->remove(g_dj.user); g_dj.user = 0; return; }
    if (!g_hpdmg_hooked) HpDmgHookInstall("Dojo practice");
    if (g_dj.user || !t) return;
    g_dj.user = t->hp_add(N3CB_ADJUST, 90, DjHit, 0, TcbGate(), "Training Dojo");
    if (g_dj.user <= 0) { g_dj.user = -1; Log("DOJO: the Combat tool took no hit user, enemy health and 'enemies don't die' stay off"); }
}
static void DjStop(const char* why) {
    InterlockedExchange(&g_dj.place, 0); InterlockedExchange(&g_dj.refill, 0);
    DjUser(0);
    memset(g_dj_e, 0, sizeof g_dj_e);
    if (g_dj.live) Log("DOJO practice stopped (%s), enemies stay as they are", why);
    g_dj.live = 0;
}
static __attribute__((noinline)) void DjScan(DWORD now) {
    static uint64_t cur[1024];
    const uint64_t me = PlayerChar(); const int pt = ActorTeam(me), n = me ? Actors(cur, 1024) : 0, refill = InterlockedExchange(&g_dj.refill, 0);
    int filled = 0;
    for (int i = 0; i < n; ++i) {
        const uint64_t a = cur[i]; uint64_t st = 0, hc = 0, hm = 0, to = 0; int dead = 1; uint32_t handle = 0;
        const int team = ActorTeam(a);
        if (!DjHostile(a == me, 0, team, pt) || !Rd64(a + 0x3A0, &st) || !st) continue;
        __try { hm = *(volatile uint64_t*)(st + 0x50); hc = *(volatile uint64_t*)(st + 0x58); dead = *(volatile int32_t*)(st + 0x48) == 1; handle = *(volatile uint32_t*)(a + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        if (dead || !hm || PstSoulActor(a)) continue;  // not marked: a dead enemy leaves the table, so its respawn counts as new
        DjEnt* e = DjSee(g_dj_e, a, handle, st);
        if (!e) continue;
        const DjOwn o = DjOwnOf(a); const int nf = BvNfSlot(a), window = nf >= 0 && g_nf[nf].win == 1; const int64_t off = nf >= 0 ? g_nf_off[nf] : 0;
        const uint64_t shown = off > 0 ? (hc > (uint64_t)off ? hc - (uint64_t)off : 0) : hc;
        const int start = g_dj.v[DJ_START];
        if (DjStart(e, &o, start, window, shown, hm, &to)) DjWriteHp(e, shown, to, hm, "start health");
        else if (DjRefill(e, DjNoDie(g_dj.v[DJ_NODIE], g_dj.place, &o, window), &o, start, g_cfg_bv_delay, now, shown, hm, &to)) DjWriteHp(e, shown, to, hm, "refill, enemies don't die");
        if (refill && !window && shown && shown < BvHpTarget(hm, DjLevel(&o, 100))) filled += DjWriteHp(e, shown, BvHpTarget(hm, DjLevel(&o, 100)), hm, "refill all");
    }
    DjSweep(g_dj_e);
    if (refill) Log("DOJO refill all: %d enemies", filled);
}
static void DojoTick(void) {
    if (!g_dj.v[DJ_ON]) { if (g_dj.live) DjStop("switched off"); return; }
    const DWORD now = GetTickCount();
    if (now - g_dj.t < 50) return;
    g_dj.t = now;
    // Training switched off on the Mods page: the hit user stands down by itself, the scan must too. Online or co-op: other players' fights too.
    const char* const off = !TrModOn() ? "Training is switched off" : N3OnlineRead() ? "online play or co-op" : 0;
    if (off) { if (g_dj.live) DjStop(off); return; }
    if (GameState() && GameState()[2]) { memset(g_dj_e, 0, sizeof g_dj_e); return; }  // loading: every enemy after it is new
    DjMissions(now);
    uint32_t mission = 0, mode = 0; uint8_t journey = 0;
    if (!MsRead(&mission, &journey, &mode)) mission = 0;
    const int place = DjPlace(g_dj_m, g_dj.nMissions, mission, CurWorld(), g_tr.active && g_tr.practice, LessonNote());
    if (!place) { if (g_dj.live) DjStop("left the Dojo / Practice"); InterlockedExchange(&g_dj.refill, 0); return; }
    if (!g_dj.live || place != g_dj.place) {
        g_dj.live = 1; InterlockedExchange(&g_dj_logs, 0); InterlockedExchange(&g_dj_hits, 0);
        Log("DOJO practice runs: %s, mission 0x%X world 0x%02X%s; enemy health %ld %%, start health %ld %%, enemies don't die %ld", place & DJ_DOJO ? "Dojo mission" : "Training Practice", mission, CurWorld(),
            place & DJ_LESSON ? " (lesson: enemies can die)" : "", g_dj.v[DJ_HP], g_dj.v[DJ_START], g_dj.v[DJ_NODIE]);
    }
    InterlockedExchange(&g_dj.place, place);
    DjUser(g_dj.v[DJ_HP] != 100 || g_dj.v[DJ_NODIE]);
    DjScan(now);
}
static void DojoFault(void) { InterlockedExchange(&g_dj.v[DJ_ON], 0); DjStop("fault, off until the next start"); }
// The menu page (menu/dojo_page_menu.h), menu thread. Get: a setting, DJ_N = where it runs now (DJ_DOJO | DJ_PRACTICE | DJ_LESSON, 0 = not here).
// DJ_ONLINE / DJ_UNSURE with it = it is held back.
int TrPagesDojoGet(int what) { return what == DJ_N ? (int)g_dj.place | DjHeld(N3OnlineRead()) : what >= 0 && what < DJ_N ? (int)g_dj.v[what] : -1; }
// Set and save one key; DJ_N = refill every enemy now. Returns the new value (refill: 1 asked, 0 = not running here), -1 = bad what.
int TrPagesDojoSet(int what, int value) {
    if (what == DJ_N) { if (!g_dj.v[DJ_ON] || !g_dj.place || N3OnlineRead()) return 0; InterlockedExchange(&g_dj.refill, 1); return 1; }
    if (what < 0 || what >= DJ_N) return -1;
    const int v = DjClamp(what, value);
    InterlockedExchange(&g_dj.v[what], v);
    char ini[MAX_PATH], s[16]; TrIniPath(ini); snprintf(s, sizeof s, "%d", v);
    WritePrivateProfileStringA("Dojo", kDjKey[what], s, ini);
    Log("DOJO setting %s = %d (menu, saved)", kDjKey[what], v);
    return v;
}
