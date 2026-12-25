// hud_count.h - the base objective label "Enemy Base / Defeat enemies. (killed/total)" also counts OUR base spawns (user 2026-12-21; parked since 12-08).
// How the game does it (6B223E95 image, FINDINGS 2026-12-21 23:30): PAIR(out, areaId) walks the placement registry and counts records whose area id (u16 at
// record+0x18) matches: out = {killed, total}. The label builder (menu entry type 4) calls PAIR and prints the text; the kill handler calls REFRESH(areaId) after
// every native kill. PAIR's third use is the conquest check (killed == total -> conquered) and it is left stock: BaseHold keeps owning that.
// So: PAIR is hooked, and ONLY for its two text callers our own killed / total are added. After our spawns are in, and when one dies, HcTick asks for REFRESH.
// All sites are found by byte pattern (unique, else the feature stays off); nothing here writes game memory. [Spawns] HudCount = 0 turns it off.
#ifndef HUD_COUNT_H
#define HUD_COUNT_H
#include <stdint.h>
#include <string.h>
#define HC_N 64
enum { HC_NEW = 0, HC_ALIVE = 1, HC_DEAD = 2, HC_GONE = 3 };   // NEW: not in the world yet, not counted. GONE: removed without dying, forgotten
typedef struct { uint32_t h, area; int camp; uint8_t st; uint64_t t0; } HcSpawn;   // h == 0: free slot
static HcSpawn g_hc[HC_N];
// one spawn's next state. exists: the actor is there; alive: it is a living enemy with HP
static int HcNext(int st, int exists, int alive, uint64_t age) {
    if (st == HC_DEAD || st == HC_GONE) return st;
    if (exists && alive) return HC_ALIVE;
    if (st == HC_ALIVE) return exists ? HC_DEAD : HC_GONE;
    return age > 15000 ? HC_GONE : HC_NEW;   // never came to life
}
// add ours to the game's pair. pending = ours still to come (spawn queue): only used so the label never reads "complete" while some are on the way
static void HcMerge(uint32_t* killed, uint32_t* total, int ourKilled, int ourTotal, int pending) {
    if (!*total) return;   // no live base behind this id
    *killed += (uint32_t)ourKilled; *total += (uint32_t)ourTotal;
    if (*killed >= *total) *total += (uint32_t)pending;
}
static void HcSum(uint32_t area, int* killed, int* total) { *killed = *total = 0; if (!area) return;
    for (int i = 0; i < HC_N; ++i) if (g_hc[i].h && g_hc[i].area == area && (g_hc[i].st == HC_ALIVE || g_hc[i].st == HC_DEAD)) { ++*total; *killed += g_hc[i].st == HC_DEAD; } }
static void HcAddRaw(uint32_t h, int camp, uint32_t area, uint64_t now) {
    int f = -1; for (int i = 0; i < HC_N; ++i) { if (g_hc[i].h == h && g_hc[i].st <= HC_ALIVE) return; if (f < 0 && (!g_hc[i].h || g_hc[i].st == HC_GONE)) f = i; }
    if (f < 0) return; g_hc[f].h = h; g_hc[f].camp = camp; g_hc[f].area = area; g_hc[f].st = HC_NEW; g_hc[f].t0 = now;
}
static void HcDrop(uint32_t h) { for (int i = 0; i < HC_N; ++i) if (h && g_hc[i].h == h && g_hc[i].st != HC_DEAD) memset(&g_hc[i], 0, sizeof g_hc[i]); }   // deleted by us (under the floor): never a kill
static void HcDropLive(void) { for (int i = 0; i < HC_N; ++i) if (g_hc[i].st != HC_DEAD) memset(&g_hc[i], 0, sizeof g_hc[i]); }   // the conquest fail-safe gave up on them
#ifndef RX_PURE_ONLY
static int g_hc_on = 1, g_hc_ok; static volatile LONG g_hc_nlog;
static uint32_t* (*o_hc_pair)(uint32_t* out, uint32_t area); static void (*g_hc_refresh)(uint32_t); static uint8_t (*g_hc_busy)(uint32_t);
static uint64_t g_hc_ret[2];                       // return addresses of the two text callers
static uint32_t g_hc_sa, g_hc_tid; static int g_hc_sk, g_hc_st;   // last label build: area, thread, and how many of ours it had
#define HCLOG(...) do { if (InterlockedIncrement(&g_hc_nlog) <= 600) Log(__VA_ARGS__); } while (0)
static void HcClear(void) { memset(g_hc, 0, sizeof g_hc); g_hc_sa = 0; g_hc_sk = g_hc_st = 0; }
static int HcPending(uint32_t area);               // elite.h: queued spawns of this area's camps
static uint32_t* h_hc_pair(uint32_t* out, uint32_t area) {
    uint32_t* r = o_hc_pair(out, area); const uint64_t ra = (uint64_t)__builtin_return_address(0);
    if (!g_hc_on || !r || (ra != g_hc_ret[0] && ra != g_hc_ret[1])) return r;
    int k, t; HcSum(area, &k, &t); const uint32_t k0 = r[0], t0 = r[1]; HcMerge(&r[0], &r[1], k, t, HcPending(area));
    if (ra == g_hc_ret[0]) { g_hc_sa = area; g_hc_sk = k; g_hc_st = t; g_hc_tid = GetCurrentThreadId(); HCLOG("HUDCOUNT label area %u: game %u/%u + ours %d/%d -> %u/%u", area, k0, t0, k, t, r[0], r[1]); }
    return r;
}
// The game opens and closes the label in its own area update, which runs on a WORKER thread, while our tick runs on the main thread. The first version refreshed only on
// the thread that built the label last, so after a base was entered no refresh went through until a native died (user 2026-12-22: 10 enemies, label 0/5).
// Now the tick only asks, and the refresh runs right after the game's own area update: same place, same thread as the open.
static volatile LONG g_hc_want; static void (*o_hc_area)(uint64_t, float); static void HcRefresh(uint32_t area);
static void h_hc_area(uint64_t c, float dt) { o_hc_area(c, dt); if (g_hc_want) { const uint32_t a = (uint32_t)InterlockedExchange(&g_hc_want, 0); if (a) HcRefresh(a); } }
static void HcInstall(void) {
    static int tried; if (tried) return; tried = 1; if (!g_hc_on) { Log("HUDCOUNT off ([Spawns] HudCount 0)"); return; }
    static AiPat P[4] = {
        {"41 8B D6 C6 44 24 30 01 48 8D 4C 24 50 E8 ?? ?? ?? ?? 45 33 D2"},                                        // label builder, type 4: call PAIR
        {"0F B7 93 90 00 00 00 48 8D 4C 24 50 E8 ?? ?? ?? ?? 8B 6C 24 50"},                                        // quest text of a base: call PAIR
        {"3B 9A A4 00 00 00 75 ?? 8B CB E8 ?? ?? ?? ?? 84 C0 75 ?? 8B CB E8 ?? ?? ?? ??"},                        // kill handler: current area? -> BUSY(area) -> REFRESH(area)
        {"48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 57 48 83 EC 50 0F 29 70 E8 48 8B F9 0F 29 78 D8 0F 28 F9 E8 ?? ?? ?? ?? 84 C0 0F 85 ?? ?? ?? ?? 4C 8B 01 41 83 78 58 00"}};   // the area update (opens / closes the label)
    AiFind(P, 4);
    static const uint8_t pro[14] = {0x48,0x89,0x5C,0x24,0x08,0x89,0x54,0x24,0x10,0x55,0x56,0x57,0x41,0x56};
    if (P[0].hits != 1 || P[1].hits != 1 || P[2].hits != 1) { Log("HUDCOUNT off: code patterns found %d / %d / %d times (need 1 each) - the label stays stock", P[0].hits, P[1].hits, P[2].hits); return; }
    const uint64_t f = AiRel(P[0].at + 13), f2 = AiRel(P[1].at + 12);
    if (f != f2 || memcmp((const void*)f, pro, sizeof pro)) { Log("HUDCOUNT off: the count function does not look as expected - the label stays stock"); return; }
    g_hc_ret[0] = (uint64_t)P[0].at + 18; g_hc_ret[1] = (uint64_t)P[1].at + 17;
    g_hc_busy = (uint8_t (*)(uint32_t))AiRel(P[2].at + 10); g_hc_refresh = (void (*)(uint32_t))AiRel(P[2].at + 21);
    g_hc_ok = AI_HOOK(o_hc_pair, f, pro, 5, h_hc_pair, "HUDCOUNT base label numbers");
    static const uint8_t proA[15] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x08,0x48,0x89,0x68,0x10,0x48,0x89,0x70,0x18};
    if (g_hc_ok && P[3].hits == 1) AI_HOOK(o_hc_area, P[3].at, proA, 7, h_hc_area, "HUDCOUNT area update");
    Log("HUDCOUNT area update %s", o_hc_area ? "hooked: refreshes run there" : "not found: the label updates on kills only");
    Log("HUDCOUNT %s: count function exe+%llX, refresh exe+%llX", g_hc_ok ? "on" : "off (hook refused)", (unsigned long long)(f - B), (unsigned long long)((uint64_t)g_hc_refresh - B));
}
static uint64_t HcMgr(void) { uint64_t cm = 0, c0 = 0; if (!Rd64(B + Grva(0x45B9E40), &cm) || !cm || !Rd64(cm, &c0)) return 0; return c0; }
// the area id of the base around (cx, cz): the nearest native with one, within 40 m
static __attribute__((noinline)) uint32_t HcAreaAt(float cx, float cz) {
    const uint64_t c0 = HcMgr(); if (!c0) return 0; uint32_t best = 0; float bd = 4000.0f * 4000.0f;
    __try { const uint64_t* reg = *(uint64_t**)(c0 + 0x48); if (!reg) return 0; const uint64_t arr = reg[0], cnt = reg[1]; if (cnt > 20000) return 0;
        for (uint64_t i = 0; i < cnt; ++i) { const uint64_t w = *(uint64_t*)(arr + i * 16 + 8); uint64_t live = 0, rec = 0; if (!w || !Rd64(w, &live) || !live || !Rd64(w + 0x18, &rec) || !rec) continue;
            const uint32_t a = *(uint16_t*)(rec + 0x18); if (!a) continue; const float dx = *(float*)(live + 0x110) - cx, dz = *(float*)(live + 0x118) - cz, dd = dx * dx + dz * dz; if (dd < bd) { bd = dd; best = a; } }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return best;
}
// the enemy base the game's own enemies within r of (cx, cz) belong to: its area id if two or more of them carry one, else 0. For a base our list does not know (a new DLC or patch)
static __attribute__((noinline)) uint32_t HcBaseAt(float cx, float cz, float r) {
    const uint64_t c0 = HcMgr(); if (!c0) return 0; struct { uint32_t a; int n; } t[8]; int nt = 0; memset(t, 0, sizeof t);
    __try { const uint64_t* reg = *(uint64_t**)(c0 + 0x48); if (!reg) return 0; const uint64_t arr = reg[0], cnt = reg[1]; if (cnt > 20000) return 0;
        for (uint64_t i = 0; i < cnt; ++i) { const uint64_t w = *(uint64_t*)(arr + i * 16 + 8); uint64_t live = 0, rec = 0; if (!w || !Rd64(w, &live) || !live || !Rd64(w + 0x18, &rec) || !rec) continue;
            const uint32_t a = *(uint16_t*)(rec + 0x18); if (!a) continue; const float dx = *(float*)(live + 0x110) - cx, dz = *(float*)(live + 0x118) - cz; if (dx * dx + dz * dz > r * r) continue;
            int k = 0; while (k < nt && t[k].a != a) ++k; if (k == nt) { if (nt == 8) continue; t[nt++].a = a; } if (++t[k].n >= 2) return a; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 0;
}
static __attribute__((noinline)) void HcRefresh(uint32_t area) {
    if (!g_hc_ok) return;
    __try { const uint64_t c0 = HcMgr(); const uint32_t cur = c0 ? *(uint32_t*)(c0 + 0xA4) : 0; const int busy = c0 && cur == area ? g_hc_busy(area) : 0;
        if (cur != area || busy) { static uint64_t t; const uint64_t now = GetTickCount64(); if (now - t > 5000) { t = now; HCLOG("HUDCOUNT refresh of area %u waits: you are in area %u, busy %d", area, cur, busy); } return; }
        g_hc_refresh(area); }   // same two checks as the game's kill handler
    __except (EXCEPTION_EXECUTE_HANDLER) { g_hc_ok = 0; Log("HUDCOUNT refresh faulted: no more refreshes, the label updates on native kills only"); }
}
#endif
#endif
