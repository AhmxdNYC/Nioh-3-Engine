// TASK #153750: boss insert fires once per (mission, start point, load epoch), waits for the ready gate + settle,
// re-arms on reload / mission change / title, never doubles a kept actor. Offline.
#include <stdio.h>
#undef NDEBUG
#include <assert.h>
#include <string.h>
#include "../boss_insert.h"
// TASK #154096: fake MSVC std::map nodes (+0 left, +8 parent, +0x10 right, +0x19 isnil, +0x20 key, +0x28 value)
typedef struct { uint64_t l, p, r; uint8_t color, nil, pad[6]; uint32_t key, pad2; uint64_t val; } FakeNode;
static uint64_t g_bad;  // reads touching this node fault
static int FakeRd(uint64_t a, void* out, unsigned n) {
    if (!a || (g_bad && a >= g_bad && a < g_bad + sizeof(FakeNode))) return 0;
    memcpy(out, (const void*)(uintptr_t)a, n); return 1;
}
#define A(x) ((uint64_t)(uintptr_t)&(x))
#define M 0x1CBCu
static BiIn Ready(unsigned now) {
    BiIn in = {0};
    in.gameMain = 1; in.seq = 0; in.stage = 5; in.player = 1; in.msOk = 1; in.ms28 = M; in.ms14 = 3;
    in.cellOk = 1; in.resReady = 1; in.now = now;
    return in;
}
static float nanv0(void) { volatile float z = 0.0f; return z / z; }
int main(void) {
    BiState s = {0}; BiIn in;
    // other mission: nothing, no load request
    in = Ready(1000); in.ms28 = 0x497; assert(BiStep(&s, &in, M, 2000) == BI_NONE && s.why == BI_W_MISSION);
    // mission 0 in config = off
    { BiState z = {0}; in = Ready(1000); assert(BiStep(&z, &in, 0, 2000) == BI_NONE && !z.loadReq); }
    // mission change 0x497 -> M is a new epoch (no actor, so no CLEAR)
    in = Ready(1100); uint32_t e0 = s.epoch; assert(BiStep(&s, &in, M, 2000) == BI_NONE && s.epoch == e0 + 1);
    // resources missing: one load request, then wait
    in = Ready(1200); in.resReady = 0; assert(BiStep(&s, &in, M, 2000) == BI_LOAD);
    in = Ready(1300); in.resReady = 0; assert(BiStep(&s, &in, M, 2000) == BI_NONE && s.why == BI_W_RES);
    // each gate holds and restarts the settle
    in = Ready(1400); in.seq = 9; assert(BiStep(&s, &in, M, 2000) == BI_NONE && s.why == BI_W_SEQ);
    in = Ready(1500); in.stage = 4; assert(BiStep(&s, &in, M, 2000) == BI_NONE && s.why == BI_W_STAGE);
    in = Ready(1600); in.player = 0; assert(BiStep(&s, &in, M, 2000) == BI_NONE && s.why == BI_W_PLAYER);
    in = Ready(1700); in.cellOk = 0; assert(BiStep(&s, &in, M, 2000) == BI_NONE && s.why == BI_W_CELL);
    in = Ready(1800); in.gs3 = 1; assert(BiStep(&s, &in, M, 2000) == BI_NONE && s.why == BI_W_COVER);
    // ready from 2000: settle 2000 ms
    in = Ready(2000); assert(BiStep(&s, &in, M, 2000) == BI_NONE && s.why == BI_W_SETTLE);
    in = Ready(3999); assert(BiStep(&s, &in, M, 2000) == BI_NONE);
    in = Ready(3000); in.cellOk = 0; assert(BiStep(&s, &in, M, 2000) == BI_NONE);  // a gate drop restarts the settle
    in = Ready(3100); assert(BiStep(&s, &in, M, 2000) == BI_NONE);
    in = Ready(5099); assert(BiStep(&s, &in, M, 2000) == BI_NONE);
    in = Ready(5100); assert(BiStep(&s, &in, M, 2000) == BI_SPAWN); BiSpawned(&s, 0x10000042u);
    // once per epoch
    in = Ready(9000); assert(BiStep(&s, &in, M, 2000) == BI_NONE && s.why == BI_W_DONE);
    // death reload: GameState[2] rising edge clears (no despawn call) and re-arms
    in = Ready(9100); in.gs2 = 1; assert(BiStep(&s, &in, M, 2000) == BI_CLEAR && !s.hasActor && !s.fired);
    in = Ready(9200); in.gs2 = 1; assert(BiStep(&s, &in, M, 2000) == BI_NONE);  // still covered: no second edge
    in = Ready(9300); assert(BiStep(&s, &in, M, 2000) == BI_NONE && s.why == BI_W_SETTLE);
    // the reload kept the old actor: keep it, no second boss
    in = Ready(11300); in.prevAlive = 1; assert(BiStep(&s, &in, M, 2000) == BI_KEEP && s.hasActor && s.fired);
    // new start point (ms14 change) without a cover edge: new epoch, CLEAR because an actor was held
    in = Ready(12000); in.ms14 = 4; assert(BiStep(&s, &in, M, 2000) == BI_CLEAR && !s.fired);
    in = Ready(12100); in.ms14 = 4; assert(BiStep(&s, &in, M, 2000) == BI_NONE);
    in = Ready(14100); in.ms14 = 4; assert(BiStep(&s, &in, M, 2000) == BI_SPAWN); BiSpawned(&s, 0x10000043u);
    // refused CreateDynamic: no actor held, still fired this epoch (no retry loop)
    { BiState r = {0}; in = Ready(100); assert(BiStep(&r, &in, M, 0) == BI_SPAWN); BiSpawned(&r, 0); assert(!r.hasActor && r.fired);
      in = Ready(200); assert(BiStep(&r, &in, M, 0) == BI_NONE); }
    // quit to title: GameMain 0 clears; back in game the same mission fires again
    in = Ready(15000); in.gameMain = 0; assert(BiStep(&s, &in, M, 2000) == BI_CLEAR && !s.seen && !s.hasActor);
    in = Ready(15100); in.gameMain = 0; assert(BiStep(&s, &in, M, 2000) == BI_NONE);
    in = Ready(16000); assert(BiStep(&s, &in, M, 2000) == BI_NONE);
    in = Ready(18000); assert(BiStep(&s, &in, M, 2000) == BI_SPAWN);
    // resources never arrive: give up after 30 s, once
    { BiState g = {0}; in = Ready(0); in.resReady = 0; assert(BiStep(&g, &in, M, 0) == BI_LOAD);
      in = Ready(29999); in.resReady = 0; assert(BiStep(&g, &in, M, 0) == BI_NONE);
      in = Ready(30000); in.resReady = 0; assert(BiStep(&g, &in, M, 0) == BI_GIVEUP);
      in = Ready(30100); assert(BiStep(&g, &in, M, 0) == BI_NONE && g.why == BI_W_DONE);
      in = Ready(31000); in.gs2 = 1; assert(BiStep(&g, &in, M, 0) == BI_NONE && !g.fired);  // a reload retries
      in = Ready(31100); in.resReady = 0; assert(BiStep(&g, &in, M, 0) == BI_LOAD); }
    // GetTickCount wrap inside the settle
    { BiState w = {0}; in = Ready(0xFFFFFF00u); assert(BiStep(&w, &in, M, 1000) == BI_NONE);
      in = Ready(0x000002E7u); assert(BiStep(&w, &in, M, 1000) == BI_NONE);
      in = Ready(0x000002E8u); assert(BiStep(&w, &in, M, 1000) == BI_SPAWN); }
    assert(BiWhy(BI_W_CELL)[0] == 'c' && BiWhy(99)[0] == '?');
    // #153784 HP bar: -1 follows the insert, 0 never, 1 on; never shown when nothing is armed
    assert(BiBarOn(-1, 1) && !BiBarOn(-1, 0) && !BiBarOn(0, 1) && BiBarOn(1, 1) && !BiBarOn(1, 0));
    // spawn / keep show it (not for a refused spawn, not when off)
    assert(BiBarStep(BI_SPAWN, 1, 0x10000123u, 0, 0) == BG_SHOW);
    assert(BiBarStep(BI_KEEP, 1, 0x10000123u, 0, 0) == BG_SHOW);
    assert(BiBarStep(BI_SPAWN, 1, 0, 0, 0) == BG_NONE);
    assert(BiBarStep(BI_SPAWN, 0, 0x10000123u, 0, 0) == BG_NONE);
    // reload / title / give-up hide only our bar
    assert(BiBarStep(BI_CLEAR, 1, 0x10000123u, 1, 0) == BG_HIDE);
    assert(BiBarStep(BI_CLEAR, 1, 0x10000123u, 0, 0) == BG_NONE);
    assert(BiBarStep(BI_GIVEUP, 1, 0x10000123u, 1, 0) == BG_HIDE);
    // a dead boss hides our bar; a living one or someone else's bar is left alone
    assert(BiBarStep(BI_NONE, 1, 0x10000123u, 1, 1) == BG_HIDE);
    assert(BiBarStep(BI_NONE, 1, 0x10000123u, 1, 0) == BG_NONE);
    assert(BiBarStep(BI_NONE, 1, 0x10000123u, 0, 1) == BG_NONE);
    // HpBar 0 still hides a bar of ours left from before the switch
    assert(BiBarStep(BI_CLEAR, 0, 0x10000123u, 1, 0) == BG_HIDE);
    // #153920 owner rule: handle = 0x10000000 | owner; the insert needs a free owner, others skip the insert's live owner
    assert(BI_DYN_HANDLE(60223) == 0x1000EB3Fu && BI_DYN_HANDLE(4010131) == 0x103D3093u);
    assert(BiOwnerBusy(60223, 0, 1, 1));       // insert: owner already holds a live dynamic actor -> skip
    assert(!BiOwnerBusy(60223, 0, 1, 0));      // insert: free owner -> take it
    assert(BiOwnerBusy(60223, 60223, 0, 1));   // arena fallback / summon: the inserted boss's owner while it lives -> skip
    assert(!BiOwnerBusy(60223, 60223, 0, 0));  // inserted boss gone -> owner usable again
    assert(!BiOwnerBusy(60224, 60223, 0, 1));  // other owners keep the old behaviour (a Training retry may reuse its own)
    // TASK #154096 gate probe: byte patterns fail closed
    { const uint8_t b[] = {0x48, 0x83, 0xEC, 0x28, 0x8B, 0xD1, 0x48, 0x8B, 0x0D, 1, 2, 3, 4, 0xE8};
      assert(BiPatMatch(b, "48 83 EC 28 8B D1 48 8B 0D ?? ?? ?? ?? E8"));
      assert(BiPatMatch(b, "48 83 ec 28"));
      assert(!BiPatMatch(b, "48 83 EC 29"));
      assert(!BiPatMatch(b, "48 8G"));   // bad text = no match
      assert(!BiPatMatch(b, ""));       // empty = no match
      assert(!BiPatMatch(0, "48")); }
    // map walk: keys 1..7 in order, then a read fault and a cycle stop the walk (fail closed)
    { FakeNode h, nd[8]; memset(&h, 0, sizeof h); memset(nd, 0, sizeof nd); h.nil = 1;
      static const int par[8] = {0, 2, 4, 2, 0, 6, 4, 6};  // node k's parent (0 = head); root 4
      for (int k = 1; k <= 7; ++k) { nd[k].key = (uint32_t)k; nd[k].val = 0x1000u + (unsigned)k; nd[k].l = nd[k].r = A(h); nd[k].p = par[k] ? A(nd[par[k]]) : A(h); }
      nd[4].l = A(nd[2]); nd[4].r = A(nd[6]); nd[2].l = A(nd[1]); nd[2].r = A(nd[3]); nd[6].l = A(nd[5]); nd[6].r = A(nd[7]);
      h.p = A(nd[4]); h.l = A(nd[1]); h.r = A(nd[7]);
      uint64_t n = 0; unsigned st = 0, cnt = 0; uint32_t last = 0;
      assert(BiMapFirst(FakeRd, A(h), &n, &st) && n == A(nd[1]));
      while (n) { uint32_t k; assert(FakeRd(n + 0x20, &k, 4) && k == last + 1); last = k; ++cnt; assert(BiMapNext(FakeRd, n, &n, &st)); }
      assert(cnt == 7 && last == 7);
      // empty map: root = head
      { FakeNode e; memset(&e, 0, sizeof e); e.nil = 1; e.p = A(e); e.l = e.r = A(e); assert(BiMapFirst(FakeRd, A(e), &n, &st) && n == 0); }
      // read fault mid-walk
      g_bad = A(nd[6]); st = 0; assert(BiMapFirst(FakeRd, A(h), &n, &st)); int ok = 1;
      while (n && ok) ok = BiMapNext(FakeRd, n, &n, &st);
      assert(!ok); g_bad = 0;
      // cycle (corrupt right link to itself's subtree root): step cap ends it
      nd[7].r = A(nd[4]); st = 0; assert(BiMapFirst(FakeRd, A(h), &n, &st)); ok = 1; unsigned guard = 0;
      while (n && ok && guard < 100000) { ok = BiMapNext(FakeRd, n, &n, &st); ++guard; }
      assert(!ok && guard < 100000 && st > BI_GP_MAXNODES); }
    // near filter (3D, radius in m, positions in cm (#155125); radius 0 or NaN position = nothing)
    { float c[3] = {1000, 0, -500}, p1[3] = {4000, 0, -500}, p2[3] = {7100, 0, -500}, p3[3] = {1050, 0, -500}, d = 0, nanv = 0.0f / 0.0f, pn[3] = {nanv, 0, 0};
      assert(BiGateNear(p1, c, 60, &d) && d > 2999.0f && d < 3001.0f);
      assert(!BiGateNear(p2, c, 60, &d));
      assert(BiGateNear(p3, c, 1, &d) && !BiGateNear(p2, c, 1, 0));  // 50 cm is within 1 m; old raw compare took 60 as 60 cm
      assert(!BiGateNear(p1, c, 0, 0));
      assert(!BiGateNear(pn, c, 60, 0)); }
    // snapshot schedule: off = nothing; spawn/keep = snap 1, +15 s = snap 2 once; clear stops it
    { BiGp g = {0};
      assert(BiGpStep(&g, 0, BI_SPAWN, 100) == 0);
      assert(BiGpStep(&g, 1, BI_NONE, 100) == 0);
      assert(BiGpStep(&g, 1, BI_SPAWN, 1000) == 1);
      assert(BiGpStep(&g, 1, BI_NONE, 1000 + BI_GP_SNAP2_MS - 1) == 0);
      assert(BiGpStep(&g, 1, BI_NONE, 1000 + BI_GP_SNAP2_MS) == 2);
      assert(BiGpStep(&g, 1, BI_NONE, 1000 + 3 * BI_GP_SNAP2_MS) == 0);
      assert(BiGpStep(&g, 1, BI_KEEP, 50000) == 1);
      assert(BiGpStep(&g, 1, BI_CLEAR, 51000) == 0);
      assert(BiGpStep(&g, 1, BI_NONE, 50000 + BI_GP_SNAP2_MS) == 0); }
    // #154598: the gadget's own key {(type << 4) | class, id}; only class 6 with type and id is a placement gadget
    { uint32_t t = 9, c = 9, id = 9;
      assert(!BiGadgetKey(0x0000006A00003C12ull, &t, &c, &id) && t == 0x3C1 && c == 2 && id == 0x6A);   // run 7 raw 1: class 2
      assert(!BiGadgetKey(0x000000AF00002622ull, &t, &c, &id) && t == 0x262 && c == 2 && id == 0xAF);
      assert(BiGadgetKey(((uint64_t)123456u << 32) | ((851u << 4) | 6u), &t, &c, &id) && t == 851 && c == 6 && id == 123456u);
      assert(!BiGadgetKey(((uint64_t)123456u << 32) | 6u, &t, &c, &id));            // type 0
      assert(!BiGadgetKey((851u << 4) | 6u, &t, &c, &id));                          // placement id 0
      assert(!BiGadgetKey(((uint64_t)5u << 32) | ((851u << 4) | 5u), 0, 0, 0));    // class 5, null outs ok
      assert(BiRowMatches(851, 851) && !BiRowMatches(851, 852) && !BiRowMatches(851, 0) && !BiRowMatches(851, -1) && !BiRowMatches(0, 0)); }
    // #154815: nearest-K list of registry gadgets, sorted by distance, capped, NaN ignored
    { BiNear l[3]; int n = 0; float nan = 0.0f / 0.0f;
      BiNearAdd(l, &n, 3, 50.0f, 5, 0x50); BiNearAdd(l, &n, 3, 10.0f, 1, 0x10); BiNearAdd(l, &n, 3, 30.0f, 3, 0x30);
      assert(n == 3 && l[0].key == 1 && l[1].key == 3 && l[2].key == 5);
      BiNearAdd(l, &n, 3, 60.0f, 6, 0x60); assert(n == 3 && l[2].key == 5);            // farther than all: dropped
      BiNearAdd(l, &n, 3, 20.0f, 2, 0x20); assert(n == 3 && l[0].key == 1 && l[1].key == 2 && l[2].key == 3);
      BiNearAdd(l, &n, 3, 0.0f, 9, 0x90); assert(l[0].key == 9 && l[0].g == 0x90 && l[2].key == 2);
      BiNearAdd(l, &n, 3, nan, 7, 0x70); BiNearAdd(l, &n, 3, -1.0f, 8, 0x80); assert(n == 3 && l[0].key == 9);
      int m = 0; BiNearAdd(l, &m, 0, 1.0f, 1, 1); assert(m == 0); }
    // TASK #154173: reward probe pure parts
    {   uint32_t tiers[7] = {100, 101, 102, 0, 104, 105, 106};
        assert(BiRpTier(100, tiers) == 0 && BiRpTier(102, tiers) == 2 && BiRpTier(106, tiers) == 6);
        assert(BiRpTier(0, tiers) == -1);         // an empty tier slot never matches table 0
        assert(BiRpTier(0x8E832, tiers) == -1);   // override / special table
        uint64_t last = 0; int left = 2;
        assert(BiRpWatch(0, 0x1000, 1, &last, &left, 1) == 0);
        assert(BiRpWatch(0x1000, 0x1000, 0, &last, &left, 1) == 1 && left == 2 && last == 0);  // inserted: no budget spent
        assert(BiRpWatch(0x2000, 0x1000, 0, &last, &left, 1) == 0 && left == 2);                // not a boss
        assert(BiRpWatch(0x3000, 0x1000, 1, &last, &left, 0) == 0 && left == 2);                // roll hook never spends
        assert(BiRpWatch(0x3000, 0x1000, 1, &last, &left, 1) == 2 && left == 1 && last == 0x3000);
        assert(BiRpWatch(0x3000, 0x1000, 1, &last, &left, 0) == 2 && left == 1);                // same kill: roll / amrita lines
        assert(BiRpWatch(0x3000, 0x1000, 1, &last, &left, 1) == 2 && left == 1);
        assert(BiRpWatch(0x4000, 0x1000, 1, &last, &left, 1) == 2 && left == 0);
        assert(BiRpWatch(0x5000, 0x1000, 1, &last, &left, 1) == 0 && left == 0);                // budget spent
        assert(BiRpWatch(0x1000, 0x1000, 1, &last, &left, 1) == 1);                             // ours is always logged
        assert(BiRpWatch(0x1000, 0, 1, &last, &left, 1) == 0);                                  // handle gone: address not ours
        static uint8_t items[3 * BI_RP_ITEM_STRIDE]; uint16_t ids[2]; unsigned n = 9;
        for (int i = 0; i < 3; ++i) { items[i * BI_RP_ITEM_STRIDE] = (uint8_t)(0x51 + i); items[i * BI_RP_ITEM_STRIDE + 1] = 0x2B; }
        uint64_t b = A(items[0]);
        assert(BiRpItems(FakeRd, 0, 0, ids, 2, &n) && n == 0);                          // empty list
        assert(BiRpItems(FakeRd, b, b, ids, 2, &n) && n == 0);
        assert(BiRpItems(FakeRd, b, b + 3 * BI_RP_ITEM_STRIDE, ids, 2, &n) && n == 3 && ids[0] == 0x2B51 && ids[1] == 0x2B52);  // max 2 copied, 3 counted
        assert(!BiRpItems(FakeRd, b, b + 3 * BI_RP_ITEM_STRIDE - 1, ids, 2, &n) && n == 0);  // misaligned
        assert(!BiRpItems(FakeRd, b + BI_RP_ITEM_STRIDE, b, ids, 2, &n));                // end before begin
        assert(!BiRpItems(FakeRd, 0, b, ids, 2, &n));
        assert(!BiRpItems(FakeRd, b, b + (uint64_t)(BI_RP_MAX_ITEMS + 1) * BI_RP_ITEM_STRIDE, ids, 2, &n));  // too long
        g_bad = b + BI_RP_ITEM_STRIDE; assert(!BiRpItems(FakeRd, b, b + 3 * BI_RP_ITEM_STRIDE, ids, 2, &n)); g_bad = 0;  // read fault
    }
    // #154174 two bars: separate fake id ranges, fight bar on top, a lone bar in slot 0, hide rebuilds while the other lives
    for (uint32_t n = 0; n < 0x3000; ++n) { uint32_t i2 = BiBar2Id(n), i1 = 0x7FFF0001u + (n & 0xFFFu); assert(i2 != i1 && (i2 & 0xFFFF0000u) == 0x7FFF0000u && i2 >= BI_BAR2_ID0 && i2 <= 0x7FFF2FFFu); }
    { uint32_t o[3];
      BiGaugeIds(1, 0x7FFF0003u, 1, 0x7FFF2001u, o); assert(o[0] == 0x7FFF0003u && o[1] == 0x7FFF2001u && !o[2]);
      BiGaugeIds(0, 0x7FFF0003u, 1, 0x7FFF2001u, o); assert(o[0] == 0x7FFF2001u && !o[1] && !o[2]);
      BiGaugeIds(1, 0x7FFF0003u, 0, 0x7FFF2001u, o); assert(o[0] == 0x7FFF0003u && !o[1] && !o[2]);
      BiGaugeIds(0, 0x7FFF0003u, 0, 0x7FFF2001u, o); assert(!o[0] && !o[1] && !o[2]); }
    assert(BiBarHideKind(0, 1) == BH_NONE && BiBarHideKind(0, 0) == BH_NONE);
    assert(BiBarHideKind(1, 1) == BH_REBUILD && BiBarHideKind(1, 0) == BH_FULL);
    // #155136 collision probe: stage piece table lower_bound (D8D90), hash arg, name hash, position scan, seen list, box record
    { struct { uint32_t h, pad; uint64_t inst; } t[5] = {{0x10, 0, 0xA0}, {0x20, 0, 0xB0}, {0x20, 0, 0xB1}, {0x35, 0, 0xC0}, {0xFFFFFFF0u, 0, 0xD0}};
      uint64_t b = A(t[0]);
      assert(BiCpFind(FakeRd, b, 5, 0x10) == 0xA0 && BiCpFind(FakeRd, b, 5, 0x20) == 0xB0 && BiCpFind(FakeRd, b, 5, 0x35) == 0xC0);
      assert(BiCpFind(FakeRd, b, 5, 0xFFFFFFF0u) == 0xD0);
      assert(!BiCpFind(FakeRd, b, 5, 0x5) && !BiCpFind(FakeRd, b, 5, 0x21) && !BiCpFind(FakeRd, b, 5, 0xFFFFFFFFu));
      assert(!BiCpFind(FakeRd, b, 0, 0x10) && !BiCpFind(FakeRd, 0, 5, 0x10) && !BiCpFind(FakeRd, b, BI_CP_MAXROWS + 1, 0x10));
      assert(BiCpFind(FakeRd, b, 1, 0x10) == 0xA0 && !BiCpFind(FakeRd, b, 1, 0x20));
      uint32_t hv = 0x1234ABCDu, h = 7;
      assert(BiCpHashArg(FakeRd, A(hv), &h) && h == 0x1234ABCDu);
      assert(!BiCpHashArg(FakeRd, 0, &h) && h == 0);
      assert(BiCpNameHash("") == 0 && BiCpNameHash(0) == 0);
      assert(BiCpNameHash("A") == 65u * 31u && BiCpNameHash("AB") == 65u * 31u + 66u * 961u);
      { uint32_t w = 0, m = 1; const char* s8 = "éx"; for (const char* q = s8; *q; ++q) { m *= 31u; w += (uint32_t)(int32_t)(signed char)*q * m; }
        assert(BiCpNameHash(s8) == w && (int32_t)(signed char)s8[0] < 0); }  // signed chars like movsx in 60C348
      float buf[16] = {0}; float c[3] = {334650, 10100, 206713}; unsigned offs[3];
      buf[3] = 334700; buf[4] = 10150; buf[5] = 206000;   // +0xC: within 200 m
      buf[9] = 900000; buf[10] = 10100; buf[11] = 206713; // far on x
      buf[12] = 334650; buf[13] = nanv0(); buf[14] = 206713;
      int n = BiCpPosScan((const uint8_t*)buf, sizeof buf, c, 20000.0f, offs, 3);
      assert(n == 1 && offs[0] == 12);
      assert(BiCpPosScan((const uint8_t*)buf, 8, c, 20000.0f, offs, 3) == 0);
      buf[6] = 334651; buf[7] = 10101; buf[8] = 206714;   // adjacent triple right after the first: scan skips past the hit
      n = BiCpPosScan((const uint8_t*)buf, sizeof buf, c, 20000.0f, offs, 3); assert(n == 2 && offs[0] == 12 && offs[1] == 24);
      assert(BiCpPosScan((const uint8_t*)buf, sizeof buf, c, 20000.0f, offs, 1) == 1);
      BiCpSeenE l[BI_CP_SEEN]; int ns = 0;
      assert(BiCpSeenAdd(l, &ns, 0xAA, 1) && ns == 1 && !BiCpSeenAdd(l, &ns, 0xAA, 2) && ns == 1 && l[0].kind == 2);
      for (uint32_t i = 1; i < BI_CP_SEEN; ++i) assert(BiCpSeenAdd(l, &ns, 0x1000 + i, 1));
      assert(ns == BI_CP_SEEN && !BiCpSeenAdd(l, &ns, 0x9999, 1) && ns == BI_CP_SEEN);
      // TASK #155338: full wall list keeps the newest switch (oldest dropped), a known hash only changes kind
      BiWallFull(l, &ns, 0x9999, 1); assert(ns == BI_CP_SEEN && l[BI_CP_SEEN - 1].hash == 0x9999 && l[0].hash == 0x1001);
      BiWallFull(l, &ns, 0x9999, 2); assert(ns == BI_CP_SEEN && l[BI_CP_SEEN - 1].kind == 2 && l[0].hash == 0x1001);
      float rec[16] = {0}, f[9]; for (int i = 4; i < 13; ++i) rec[i] = (float)i;
      assert(BiCpBoxRec(FakeRd, A(rec), f) && f[0] == 4 && f[3] == 7 && f[6] == 10 && f[8] == 12);
      rec[8] = nanv0(); assert(!BiCpBoxRec(FakeRd, A(rec), f));
      assert(!BiCpBoxRec(FakeRd, 0, f)); }
    {   // switched off live: ready and settled, but nothing spawns; back on = the insert; our standing boss is kept, never doubled
        BiState z = {0}; BiIn r = Ready(1000);
        assert(BiLiveMission(1, 0, M) == M && BiLiveMission(0, 0, M) == 0 && BiLiveMission(0, 1, M) == M);
        BiStep(&z, &r, BiLiveMission(0, 0, M), 2000); r.now = 9000;
        assert(BiStep(&z, &r, BiLiveMission(0, 0, M), 2000) == BI_NONE && !z.fired);
        BiStep(&z, &r, BiLiveMission(1, 0, M), 2000); r.now = 12000;
        assert(BiStep(&z, &r, BiLiveMission(1, 0, M), 2000) == BI_SPAWN);
        BiState k = {0}; r = Ready(1000); r.prevAlive = 1; BiStep(&k, &r, BiLiveMission(0, 1, M), 2000); r.now = 9000;
        assert(BiStep(&k, &r, BiLiveMission(0, 1, M), 2000) == BI_KEEP); }
    puts("PASS: boss insert fires once per mission load after the ready gate + settle, re-arms on reload/mission/title, keeps a surviving actor; HP bar shown on spawn/keep, hidden on clear/death (ours only); gate probe: patterns fail closed, map walk in order with fault/cycle stop, near filter, 2 snapshots, own key = class-6 placement id + row type check, class-2 nearest-16 by +0x120; reward probe: tier match, watch budget per kill, rolled item list bounds/fault; two bars: id ranges, row order, hide rebuild; collision probe: piece table lower_bound, hash arg, name hash, position scan, seen list cap, box record");
    return 0;
}
