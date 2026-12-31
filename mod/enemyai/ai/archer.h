// archer.h - [Spawns] ArcherRate (user 2026-12-31: "for human archers, increase their firing rate for their ranged attacks by 50%"): how many arrows a human archer looses in the same time, in % of the game (100 = the game).
// The game's bow behaviour (17F07C, once per AI step): begin (0) -> raise the bow (1) -> count the pause down and aim (2) -> loose -> rest (3). Pause = brain +1D0, 180 units of 1/60 s for soldiers; the attack countdown and the
// turns of group_ai.h have no part in it. Only this pause gets shorter. Raising, loosing and reloading are the game's own, so the pause gives up their share as well: the TIME FROM ARROW TO ARROW becomes 100/ArcherRate.
// What went by since the last arrow is counted in the units the game itself takes off the pause (whole numbers), so nothing depends on the frame rate and no fraction is lost.
// Untouched: damage, arrow speed, aim, animations, HP, Ki, melee. Out: guns (same behaviour, other weapon), skeletons, yokai, bosses, named humans, companions. Live with the overhaul's switch, off in co-op.
#pragma once
#include <stdint.h>
enum { AR_LO = 50, AR_HI = 300, AR_SHOOT = 0x6F, AR_SHOOT2 = 0x70, AR_REST = 5, AR_REST2 = 0x3C, AR_BOW = 0x49, AR_N = 32 };   // REST: the arrow goes when the pause is down to this
static int ArClamp(int v) { return v < AR_LO ? AR_LO : v > AR_HI ? AR_HI : v; }
// timer: the pause as the game set it; rest: what of it is left when the arrow goes; since: units since the last arrow (-1 = none, or long ago); step: units of one AI step. Returns the timer that makes the whole time 100/pct.
// Never less than 50/pct of the pause (150 %: a third, one second for a soldier): the aiming stays to be seen, also after he had to look for a line of fire
static int ArTimer(int timer, int rest, int since, int step, int pct) {
    const int pause = timer - rest; if (pct == 100 || pause <= 0 || pause > 36000 || step < 0 || step > 600) return timer;
    if (since < 0 || since > 2 * pause) since = 0;
    const int whole = since + pause + step, least = pause * 50 / pct; int p = (whole * 100 + pct / 2) / pct - since - step;
    if (p < least) p = least; return rest + p; }
static const uint32_t kArFile[] = {0xF18404FBu, 0x656A530Bu, 0x46B51A4Cu};   // the move files of every human regular enemy with a bow (character table +130 = Longbow: 32 soldiers, 1 ninja); 37C26896 / A3E0064E are the skeletons
static int ArFile(uint32_t key) { for (unsigned i = 0; i < sizeof kArFile / sizeof kArFile[0]; ++i) if (kArFile[i] == key) return 1; return 0; }
typedef struct { volatile int64_t brain; uint64_t t, tShot; int since, seen, was, now, bow; } ArOne;   // tShot: ms of the last arrow; was / now: this pause before and after, for the log
#ifndef RX_PURE_ONLY   // g_ar_pct: ai_master.h
static uint64_t (*o_ar)(uint64_t); static uint64_t (*g_ar_has)(uint64_t, int, int); static ArOne g_ar[AR_N];
static volatile LONG g_ar_fault, g_ar_w, g_ar_r; static struct { uint64_t c; int key, was, now, since, ms, pct; } g_ar_log[64];
static ArOne* ArSlot(uint64_t brain, uint64_t now) {
    for (int i = 0; i < AR_N; ++i) if ((uint64_t)g_ar[i].brain == brain) { ArOne* s = &g_ar[i]; if (now - s->t > 5000) { s->since = -1; s->tShot = 0; s->bow = 0; } s->t = now; return s; }
    for (int i = 0; i < AR_N; ++i) { const int64_t b = g_ar[i].brain; if ((!b || now - g_ar[i].t > 5000) && InterlockedCompareExchange64(&g_ar[i].brain, (LONG64)brain, b) == b) { ArOne* s = &g_ar[i]; s->t = now; s->tShot = 0; s->since = -1; s->was = s->now = s->bow = 0; return s; } }
    return 0; }
static int ArKey(uint64_t c) { uint32_t w = 0; return RxRd32(c, &w) ? (int)(w >> 4) : 0; }
static int ArWho(uint64_t brain, uint64_t* who) {   // a regular human enemy with a bow in his hands?
    const uint64_t c = GaSelf(brain); *who = c; uint32_t flag = 0; if (!c || !RxRd32(c + OFF_ENEMYFLAG, &flag) || flag != 0xFFFFFFFFu) return 0;
    const int team = ActorTeam(c); if (team == 0 || team == 2 || RxHasBossBar(c)) return 0;
    const int f = CfFileOf((uint32_t)ArKey(c)); return f >= 0 && f < RX_NFILES && ArFile(kRxFileKey[f]) && (g_ar_has(brain, 1, AR_BOW) & 0xFF); }
static int ArOn(void) { return g_am_ready && g_am_state && !g_on.on; }
static uint64_t h_ar(uint64_t brain) {
    if (!ArOn()) return o_ar(brain);
    volatile int32_t* beh = (volatile int32_t*)(brain + OFF_BEHAV); volatile int32_t* st = (volatile int32_t*)(brain + OFF_BSTEP); volatile int32_t* tm = (volatile int32_t*)(brain + OFF_AIM);
    const int b0 = *beh, s0 = *st, step = (int)*(volatile float*)(brain + 0x7C); const uint64_t r = o_ar(brain);   // the game has just read all four itself
    __try {
        const uint64_t now = GetTickCount64(); ArOne* s = 0; if (b0 != AR_SHOOT && b0 != AR_SHOOT2) { for (int i = 0; i < AR_N && !s; ++i) if ((uint64_t)g_ar[i].brain == brain) s = &g_ar[i]; if (!s) return r; }   // nobody who never shot takes a place
        if (!s && !(s = ArSlot(brain, now))) return r; if (now - s->t > 5000) { s->since = -1; s->tShot = 0; } s->t = now;
        if (s->since >= 0 && step > 0 && s->since < 100000) s->since += step;
        if (*beh != b0 || (b0 != AR_SHOOT && b0 != AR_SHOOT2)) return r; const int s1 = *st, rest = b0 == AR_SHOOT ? AR_REST : AR_REST2;
        if (s0 == 1 && s1 == 2) { uint64_t c = 0; s->bow = ArWho(brain, &c); s->was = s->now = *tm; if (s->bow) *tm = s->now = ArTimer(s->was, rest, s->since, step, g_ar_pct); }   // the bow is up: his pause begins with the next step
        else if (s0 == 2 && s1 == 3) {
            if (s->bow) { const LONG k = InterlockedIncrement(&g_ar_w) - 1; const uint64_t c = GaSelf(brain); g_ar_log[k & 63].c = c; g_ar_log[k & 63].key = ArKey(c); g_ar_log[k & 63].was = s->was; g_ar_log[k & 63].now = s->now;
                g_ar_log[k & 63].since = s->since; g_ar_log[k & 63].ms = s->tShot ? (int)(now - s->tShot) : 0; g_ar_log[k & 63].pct = g_ar_pct; }
            s->since = 0; s->tShot = now; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_ar_fault); }
    return r; }
static void ArInstall(void) {
    static const uint8_t kHead[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x30, 0xF3, 0x0F, 0x2C, 0x69, 0x7C};   // the last one: the step is brain +7C
    if (!AI_NEED("ARCHERS", AO_ENEMYFLAG, AO_BEHAV, AO_BSTEP, AO_AIM)) return; AiPat P[2]; memset(P, 0, sizeof P);
    P[0].p = "F3 0F 2C 69 7C 48 8B D9 41 BF 01 00 00 00 8B 89 ?? ?? ?? ?? 83 E9 6F";
    P[1].p = "48 89 5C 24 08 57 48 83 EC 20 41 8B F8 33 DB E8 ?? ?? ?? ?? 48 85 C0 74 26 48 8B 88 ?? ?? ?? ?? 48 85 C9 74 1A 48 8B 49 08 41 B1 FF 45 33 C0 8B D7 48 8B 01 FF 90"; AiFind(P, 2);
    if (P[0].hits != 1 || P[1].hits != 1 || !Grva(0x2081D8)) { Log("ARCHERS: the bow behaviour was not found on this game version (%d, %d), stays stock", P[0].hits, P[1].hits); return; }
    g_ar_has = (uint64_t (*)(uint64_t, int, int))P[1].at; AI_HOOK(o_ar, P[0].at - 24, kHead, 5, h_ar, "ARCHERS"); }
static void ArTick(void) {   // the log only
    if (g_ar_w - g_ar_r > 64) g_ar_r = g_ar_w - 64; static int n;
    for (; g_ar_r < g_ar_w; ++g_ar_r) { if (n++ >= 3000) continue; const int k = g_ar_r & 63;
        Log("ARCHERS %p (character %d): an arrow, %d ms after the one before, %d %%: pause %d -> %d units, %d units since the last arrow when the bow was up", (void*)g_ar_log[k].c, g_ar_log[k].key, g_ar_log[k].ms, g_ar_log[k].pct, g_ar_log[k].was, g_ar_log[k].now, g_ar_log[k].since); }
    static LONG f; if (g_ar_fault != f) { f = g_ar_fault; Log("ARCHERS: %ld faults", f); } }
#endif
