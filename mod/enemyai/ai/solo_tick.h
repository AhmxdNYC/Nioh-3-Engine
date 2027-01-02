// solo_tick.h - the game side of solo.h. Included by ambush.h.
// Gone = the game's own switch for it: the actor's "active" byte (+860), what mission scripts write with Character::SetActiveFlag. Whoever is not active is treated like somebody out of range: not updated, out of
// the physics, not visible (326C80 -> +AE24 = 0 -> 21472C, 305B18). He is still in every list of the game, nothing is deleted, and the byte on again brings him back. It is asked after 0.3 s whether it took.
#pragma once
static int g_so_pct = 70, g_so_empty = 50; static uint8_t g_so_st[SO_NS]; static int g_so_world = -1;
typedef struct { uint64_t c; int seen, none, good, dir, half, gone, asked, back, sprung, dead; AsSite s; float o[3], a[3], p[3]; ULONGLONG t, look, miss, came; } SoRt;   // good: 0 = not tested, 1 = yes. none: the map has nobody there now. p: where he is (or was, or should be). came: since when he is there
static SoRt g_so[SO_NS]; static int g_so_ngone; static uint8_t g_so_owe[SO_NS];   // owe: he has to be switched on again as soon as he is in the list (a load had him out of it)
static uint8_t (*g_so_active)(uint64_t c); static uint32_t g_so_byte, g_so_lod;   // the game's "is he active", its byte, and how far he is switched off (2 = not shown)
static void SoInstall(void) {
    AiPat P[2] = {{"48 83 EC 28 4C 8B C9 45 33 C0 48 8B 0D ?? ?? ?? ?? 48 85 C9 74 34 E8"}, {"83 BB ?? ?? 00 00 02 75 0D 83 BB ?? ?? 00 00 01"}}; AiFind(P, 2);
    if (P[0].hits == 1 && P[0].at[0x4A] == 0x41 && P[0].at[0x4B] == 0x8A && P[0].at[0x4C] == 0x81) { memcpy(&g_so_byte, P[0].at + 0x4D, 4); if (g_so_byte > 0x100 && g_so_byte < 0x10000) g_so_active = (void*)P[0].at; }
    if (P[1].hits == 1) memcpy(&g_so_lod, P[1].at + 2, 4); if (!g_so_active) g_so_byte = 0;
    Log("AMBUSH lone enemies: %d places, %d %% of them after every rest%s", SO_NS, g_so_pct, g_so_active ? "" : " (the game's switch for \"not there\" was not found: only as bait)"); }
static __attribute__((noinline)) int SoSet(uint64_t c, int on) { __try { *(volatile uint8_t*)(c + g_so_byte) = (uint8_t)on; return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static __attribute__((noinline)) int SoActive(uint64_t c) { __try { return g_so_active(c) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { g_so_active = 0; return 1; } }
static const char* SoName(int i) { const int t = PlFind(kSoSpot[i].key); return t < 0 ? "enemy" : kPlName[kPlType[t].name]; }
static int SoGone(uint64_t c) { if (g_so_ngone <= 0) return 0; for (int i = 0; i < SO_NS; ++i) if (g_so[i].gone && g_so[i].c == c) return 1; return 0; }   // reactions.h: nobody of the mod sees him
static uint64_t SoFind(int i) {   // he, by his own handle and type
    uint64_t l[RX_LIST_GUARD]; const int n = RxList(l, RX_LIST_GUARD); for (int k = 0; k < n; ++k) { uint32_t h = 0, t = 0; if (RxRd32(l[k] + 4, &h) && h == kSoSpot[i].pid && RxRd32(l[k], &t) && t >> 4 == kSoSpot[i].key) return l[k]; } return 0; }
static void SoBack(int i, const char* why) {   // he stands there again
    SoRt* r = &g_so[i]; if (!r->gone) return; const uint64_t c = SoFind(i); r->gone = 0; --g_so_ngone; if (c) SoSet(c, 1); else g_so_owe[i] = 1; if (why) ElLog("AMBUSH lone %s %u is there again: %s", SoName(i), kSoSpot[i].pid, why); }
static void SoRelease(const char* why) { for (int i = 0; i < SO_NS; ++i) SoBack(i, why); memset(g_so, 0, sizeof g_so); memset(g_so_st, 0, sizeof g_so_st); g_so_world = -1; g_so_ngone = 0; }
static void SoOwe(ULONGLONG now) { static ULONGLONG t; if (now - t < 500) return; t = now; for (int i = 0; i < SO_NS; ++i) if (g_so_owe[i]) { const uint64_t c = SoFind(i); if (c) { SoSet(c, 1); g_so_owe[i] = 0; } } }
static int AbSolo(float x, float z) { if (!g_ab_on || !g_so_pct || (uint32_t)g_ps_place || SdCruHere()) return 0; AbChoose(); return SoNear(g_so_world, g_so_st, x, z, SO_NOADD, 1) >= 0; }
static int SoSeen(const float* p, const float* pp, uint64_t me) {   // could you see him: in the picture, nothing in between
    const float off = fabsf(remainderf(atan2f(p[0] - pp[0], p[2] - pp[2]) * 57.2957795f - ElCamYaw(me), 360.0f)); if (off > 65.0f) return 0;
    return !g_sc_fn || ScClear(ScGameRay, pp[0], pp[1] + 170.0f, pp[2], p[0], p[1] + 110.0f, p[2]); }
// the ground of the place, half a direction a call: stricter than for any other ambush (user 2026-12-24 12:55: "double check the environment for elevation"): 6 of 8 ways free, their ends within 2 m of each other and 1.5 m of him
// a place that is no trap after all: the ordinary zones that had made room for it are armed again
static void SoRoom(int i) { const int w = kSoSpot[i].map, m = AbMap(w); if (m < 0) return; for (int z = kAbMap[m].first, e = z + kAbMap[m].n; z < e; ++z) { const float x = kAbZone[z][0] * 10.0f, zz = kAbZone[z][1] * 10.0f; if (g_ab.st[z] == AB_ROOM && SoD2(i, x, zz) < SO_APART * SO_APART && SoNear(w, g_so_st, x, zz, SO_APART, 1) < 0) g_ab.st[z] = AB_ARMED; } }
static void SoDrop(int i, const char* why) { ElLog("AMBUSH lone %s %u: %s -> he is left as he is", SoName(i), kSoSpot[i].pid, why); SoBack(i, 0); g_so_st[i] = SO_NONE; SoRoom(i); }
// The ground round him (o = the place), while you are still far away. 1 = good, 0 = not known yet, -1 = no trap here
static int SoLook(int i, SoRt* r, float d, uint64_t me) {
    if (r->good) return 1; if (d > 16000.0f) return 0; const int bait = g_so_st[i] == SO_BAIT; if (bait) { float bd = 0; const int f = AbForbid(me, r->p), b = f || SoHard(i) ? 0 : AbBusy(me, r->p, &bd, SO_CLEAR, r->c);   // the ambush finds its ground round YOU when he is sprung: where he stands does not matter (his session of 2026-12-24 22:48: 47 refusals at 6 places, not one trap was left)
            if (f >= 10 || b == 1) { static char w[80]; if (f >= 10) snprintf(w, sizeof w, "%s", AbWhy(f)); else snprintf(w, sizeof w, "somebody else lives %.0f m from him", bd); SoDrop(i, w); return -1; }
            if (f) return 0; r->good = 1; ElLog("AMBUSH lone %s %u, %.0f m away: bait", SoName(i), kSoSpot[i].pid, d / 100.0f); return 1; }
    if (d < 2000.0f) { SoDrop(i, "you were there before the ground could be looked at"); return -1; }
    if (!r->dir) { float g; if (!g_sc_fn || !ScGround(ScGameRay, r->p[0], r->p[1], r->p[2], &g) || fabsf(g - r->p[1]) > 60.0f) return 0; memcpy(r->o, r->p, 12); r->o[1] = g; memset(&r->s, 0, sizeof r->s); r->s.lo = 1e30f; r->s.hi = -1e30f; r->dir = 1; r->half = 0; }
    for (int q = 0; q < 2 && r->dir; ++q) { if (!r->half) memcpy(r->a, r->o, 12); if (AsHalf(ScGameRay, r->o, r->dir - 1, r->half, r->a, &r->s) && !r->half) { r->half = 1; continue; } r->half = 0; if (++r->dir > AS_DIRS) r->dir = 0; }
    if (r->dir) return 0; const int ok = AsGood(&r->s); float bd = 0; if (!ok) { ElLog("AMBUSH lone %s %u: no ground for an empty spot (%d of 8 ways reach 8 m, %d reach 12 m) -> bait", SoName(i), kSoSpot[i].pid, r->s.near_, r->s.far_); g_so_st[i] = SO_BAIT; return 0; } const int f = AbForbid(me, r->o), b = ok && !f ? AbBusy(me, r->o, &bd, SO_CLEAR, r->c) : 0;
    if (f >= 10 || !ok || b == 1) { static char w[160]; if (!ok) snprintf(w, sizeof w, "the ground there will not do (%d of 8 ways reach 8 m, %d reach 12 m, %.1f m up and down, water %d)", r->s.near_, r->s.far_, r->s.near_ ? (r->s.hi - r->s.lo) / 100.0f : 0.0f, r->s.wet); else if (f >= 10) snprintf(w, sizeof w, "%s", AbWhy(f)); else snprintf(w, sizeof w, "somebody else lives %.0f m from him", bd);
        SoDrop(i, w); return -1; }
    if (f) return 0;   // a mission or a scroll: later
    r->good = 1; ElLog("AMBUSH lone %s %u, %.0f m away: the ground is good (%d / %d ways, %.1f m up and down) -> %s", SoName(i), kSoSpot[i].pid, d / 100.0f, r->s.near_, r->s.far_, (r->s.hi - r->s.lo) / 100.0f, g_so_st[i] == SO_EMPTY ? "he will be gone" : "bait"); return 1; }
// ten times a second. Returns the place whose ambush wants to start now, -1 = none
// The game builds an enemy when you are 48-87 m away, not before (its kind decides). Until 2026-12-24 21:50 whoever was not in its list within 3 s at 120 m counted as "not here in this state of the map": all 22 traps of his
// session of 20:33 were given up that way, 74-124 m before the place, and not one ever sprang. Now the ground is looked at first, at the place of the table, and he is given time until you are 45 m from it. Is he
// not there even then (the state of the map has nobody there), it is an empty spot all the same.
#define SO_HERE 4500.0f
static int SoTick(const float* pp, uint64_t me, ULONGLONG now) {
    int call = -1; float cd = 1e30f; if (g_so_world != CurWorld()) return -1;
    for (int i = 0; i < SO_NS; ++i) { int st = g_so_st[i]; if (!st || kSoSpot[i].map != g_so_world) continue; SoRt* r = &g_so[i]; const float d0 = sqrtf(SoD2(i, pp[0], pp[2])); if (d0 > 25000.0f && !r->gone) { r->c = 0; r->none = 0; continue; }
        if (now - r->look >= (d0 < 10000.0f ? 100u : 500u)) { r->look = now; const uint64_t c = SoFind(i); if (c != r->c) { if (r->gone && c) { r->gone = 0; --g_so_ngone; ElLog("AMBUSH lone %s %u: the game built him anew", SoName(i), kSoSpot[i].pid); } r->c = c; r->came = now; } }
        const uint64_t c = r->c; if (st == SO_SPENT) { if (r->gone && c && SoActive(c)) SoSet(c, 0); continue; }
        if (!c && !r->gone && r->seen && d0 > 8000.0f) r->seen = 0;   // you went away, the game put him away
        if (r->none && (c || d0 > 12000.0f)) { r->none = 0; r->miss = 0; if (c) ElLog("AMBUSH lone %s %u: he came after all -> %s", SoName(i), kSoSpot[i].pid, "bait"), g_so_st[i] = st = SO_BAIT; }
        if (!c && !r->gone && !r->seen && !r->none) { r->p[0] = (float)kSoSpot[i].x; r->p[1] = (float)kSoSpot[i].y; r->p[2] = (float)kSoSpot[i].z; if (d0 > 10000.0f) { r->miss = 0; continue; } if (SoLook(i, r, d0, me) <= 0) continue; if (d0 >= SO_HERE) { r->miss = 0; continue; } if (!r->miss) r->miss = now; if (now - r->miss < 1500) continue;
            r->none = 1; g_so_st[i] = st = SO_EMPTY; ElLog("AMBUSH lone %s %u: he is not here in this state of the map -> an empty spot", SoName(i), kSoSpot[i].pid); }
        r->miss = 0; const int alive = r->gone || r->none || (c && BxExtraAlive(c, me)); if (alive && !r->gone && !r->none) { r->seen = 1; for (int k = 0; k < 3; ++k) RxRdF(c + 0x110 + 4 * k, &r->p[k]); }
        if (!alive && !r->dead) { if (!r->good || st == SO_EMPTY) { SoDrop(i, "he died before anything was ready"); continue; } r->dead = 1; }
        uint64_t hc = 0, hm = 0; int hurt = !alive; if (c && alive && ActorHp(c, &hc, &hm)) hurt = hm && hc < hm; const int aware = c && alive && !r->gone && RxAwareRead(c) == 1; const float d = hypotf(r->p[0] - pp[0], r->p[2] - pp[2]);
        if (SoLook(i, r, d, me) <= 0) continue;
        if (st == SO_EMPTY && !r->gone && !r->none) {
            if (!g_so_active || aware || hurt || d < 3500.0f || r->back >= 3) { g_so_st[i] = SO_BAIT; ElLog("AMBUSH lone %s %u: %s -> bait", SoName(i), kSoSpot[i].pid, !g_so_active ? "he cannot be taken away here" : aware || hurt ? "he knows about you" : r->back >= 3 ? "the game brings him back" : "you are too near for him to vanish"); }
            else if ((SoMayGo(d, SoSeen(r->p, pp, me)) || SoFresh(now - r->came, d)) && SoSet(c, 0)) { r->gone = 1; ++g_so_ngone; g_so_owe[i] = 0; r->t = now; r->asked = 0; ElLog("AMBUSH lone %s %u is gone, %.0f m from you", SoName(i), kSoSpot[i].pid, d / 100.0f); } }
        else if (r->gone && c) { if (SoActive(c)) { ++r->back; r->gone = 0; --g_so_ngone; SoSet(c, 1); continue; }
            if (!r->asked && now - r->t >= 300) { uint32_t l = 0; r->asked = 1; RxRd32(c + g_so_lod, &l); ElLog("AMBUSH lone %s %u: the game says he is not active, display state %u (2 = not shown)", SoName(i), kSoSpot[i].pid, g_so_lod ? l : 9u); } }
        if (!r->sprung && (SoSprung(g_so_st[i], alive, aware, hurt, d, pp[1] - r->p[1]) || SoHardSprung(i, g_so_st[i], d, pp[1] - r->p[1]))) { r->sprung = 1; ElLog("AMBUSH lone %s %u: the trap is sprung, %.1f m (%s)", SoName(i), kSoSpot[i].pid, d / 100.0f, g_so_st[i] == SO_EMPTY ? "nobody there" : !alive ? "he is dead" : aware ? "he knows you" : hurt ? "he is hurt" : "you walked up to him"); }
        if (r->sprung && d > 3500.0f) r->sprung = 0;   // you got away before it found a good place
        if (r->sprung && d < cd) { cd = d; call = i; } }
    return call; }
