// enemies_calc_test.c - the summon service's regular enemies (enemies_calc.h): queue order, owners, floor check, resource refs.
#include <stdio.h>
#include <math.h>
#include "../enemies_calc.h"
static int bad;
#define CHECK(c) do { if (!(c)) { ++bad; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static N3EnemyReq Req(uint32_t chr, uint32_t group) {
    N3EnemyReq r; memset(&r, 0, sizeof r); r.size = sizeof r; r.chr = chr; r.group = group; r.flags = N3_EF_FLOOR;
    r.pos[0] = 100; r.pos[1] = 1000; r.pos[2] = -50; r.yaw = 90; strcpy(r.owner, "Test"); return r;
}
static EnTable t;
static uint32_t rnd = 12345; static uint32_t Rnd(void) { rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5; return rnd; }
int main(void) {
    int ids[N3_EN_GROUP_MAX]; N3EnemyReq g[N3_EN_GROUP_MAX];
    {   // requests: all or none
        for (int i = 0; i < 3; ++i) g[i] = Req(10 + i, 7);
        CHECK(EnQueue(&t, g, 3, ids, 1000) == 3 && ids[0] == 1 && ids[1] == 2 && ids[2] == 3);
        g[1].chr = 0; CHECK(!EnQueue(&t, g, 3, ids, 1000)); g[1] = Req(11, 7);
        g[2].pos[1] = NAN; CHECK(!EnQueue(&t, g, 3, ids, 1000)); g[2] = Req(12, 7);
        g[0].size = 8; CHECK(!EnQueue(&t, g, 3, ids, 1000)); g[0] = Req(10, 7);
        g[0].owner[0] = 0; CHECK(!EnQueue(&t, g, 3, ids, 1000)); g[0] = Req(10, 7);
        CHECK(!EnQueue(&t, g, 0, ids, 1000) && !EnQueue(&t, g, N3_EN_GROUP_MAX + 1, ids, 1000) && !EnQueue(&t, 0, 1, ids, 1000));
        int n = 0; for (int i = 0; i < EN_MAX; ++i) n += t.s[i].id != 0;
        CHECK(n == 3);
    }
    {   // one after another, oldest first; the next only when the one before stands or failed
        EnSlot* s = EnNext(&t); CHECK(s && s->id == 1);
        s->tStart = 1100; s->tOwn = 1100; CHECK(EnNext(&t) == s);
        s->owner = 500; s->handle = 0x100001F4; s->tCreated = 1200; CHECK(EnNext(&t) == s);
        CHECK(EnOwnerTaken(&t, 500) && !EnOwnerTaken(&t, 501) && !EnOwnerTaken(&t, 0));  // before the actor exists
        s->state = N3_BS_ALIVE; s->tAlive = 1300; CHECK(EnNext(&t)->id == 2);
        CHECK(EnOwnerTaken(&t, 500));
    }
    {   // owners
        EnSlot* s = EnFind(&t, 2); s->tOwn = 2000;
        CHECK(EnOwnerDecide(&t, s, 900, 0, 0, 2000) == 1 && EnOwnerDecide(&t, s, 1, 0, 0, 2000) == 0 && EnOwnerDecide(&t, s, 1, 0, 1, 2000) == 0);
        CHECK(EnOwnerDecide(&t, s, 1, 0, 0, 2000 + EN_OWNER_WAIT_MS) == 1 && EnOwnerDecide(&t, s, 1, 1, 0, 2000 + EN_OWNER_WAIT_MS) == -1 && EnOwnerDecide(&t, s, 1, 1, 1, 2000 + EN_OWNER_WAIT_MS) == -1);
        EnFind(&t, 1)->owner = 1; CHECK(EnOwnerDecide(&t, s, 1, 0, 0, 2000 + EN_OWNER_WAIT_MS) == -1 && EnOwnerDecide(&t, s, 1, 0, 1, 2000) == 1);  // a free slot on him: no second wait
        EnFind(&t, 1)->owner = 500;
        CHECK(!EnOwnerFixed(0x39) && EnOwnerFixed(0x3A) && EnOwnerFixed(0x3D) && !EnOwnerFixed(0x3E));
    }
    {   // floor: 6 m under the asked height, deleted 0.6 s after it appeared, watched 3 s
        const EnSlot* s = EnFind(&t, 1);
        CHECK(EnFloor(s, 1000, 1300) == 0 && EnFloor(s, 401, 1300) == 0 && EnFloor(s, 400, 1300) == 1);
        CHECK(EnFloor(s, 400, 1300 + EN_SETTLE_MS - 1) == 1 && EnFloor(s, 400, 1300 + EN_SETTLE_MS) == 2);
        CHECK(EnFloor(s, 400, 1300 + EN_FLOOR_MS) == 2 && EnFloor(s, 400, 1301 + EN_FLOOR_MS) == 0 && EnFloor(s, NAN, 1300) == 0);
        EnSlot k = *s; k.flags = 0; CHECK(EnFloor(&k, -9999, 2500) == 0);
        const float no[3] = {0, 0, 0}, half[3] = {100, 0, -50}, ok[3] = {100, 990, -50}, fell[3] = {100, 200, -50};   // no place in the world yet: that is no fall
        CHECK(EnPlace(s, no, 1300) == 1 && EnPlace(s, half, 1300) == 1 && EnPlace(s, no, 1300 + EN_PLACE_MS - 1) == 1 && EnPlace(s, no, 1300 + EN_PLACE_MS) == 2 && EnPlace(s, no, 1301 + EN_FLOOR_MS) == 0);
        CHECK(!EnPlace(s, ok, 1300) && !EnPlace(s, fell, 1300 + EN_PLACE_MS) && !EnPlace(&k, no, 1300 + EN_PLACE_MS)); k = *s; k.pos[1] = 100; CHECK(!EnPlace(&k, no, 1300 + EN_PLACE_MS));   // asked for near height 0: cannot be told apart
    }
    {   // remove: a dead one only 6 s after its death
        EnSlot k = *EnFind(&t, 1); CHECK(!EnRemoveNow(&k, 5000)); k.remove = 1; CHECK(EnRemoveNow(&k, 5000));
        k.state = N3_BS_DEAD; k.tDead = 5000; CHECK(!EnRemoveNow(&k, 10999) && EnRemoveNow(&k, 11000));
    }
    {   // cancel: only what is not built, only this owner / group
        CHECK(!EnCancel(&t, "Other", 0, 3000) && !EnCancel(&t, "Test", 8, 3000) && !EnCancel(&t, 0, 0, 3000));
        CHECK(EnCancel(&t, "Test", 7, 3000) == 2 && EnFind(&t, 1)->state == N3_BS_ALIVE);
        CHECK(EnFind(&t, 2)->state == N3_BS_FAILED && EnFind(&t, 2)->why == N3_EW_CANCELLED && !EnNext(&t));
    }
    {   // refs: released 1.5 s after the end, never in a load, handed on while the character is still used
        EnSlot* a = EnFind(&t, 1); a->reqd = 1; EnEnd(a, N3_BS_GONE, 0, 4000);
        CHECK(!EnRefDue(a, 4000 + EN_RELEASE_MS - 1, 0) && EnRefDue(a, 4000 + EN_RELEASE_MS, 0) && !EnRefDue(a, 9000, 1));
        g[0] = Req(10, 0); CHECK(EnQueue(&t, g, 1, ids, 4000) == 1); EnSlot* b = EnFind(&t, ids[0]);
        CHECK(EnRefHeir(&t, (int)(a - t.s)) == -1);  // still waiting: it will ask for its own
        b->tStart = 4100; CHECK(EnRefHeir(&t, (int)(a - t.s)) == (int)(b - t.s));
        b->reqd = 1; CHECK(EnRefHeir(&t, (int)(a - t.s)) == -1);
        CHECK(!EnFree(a, 4000 + EN_KEEP_MS)); a->reqd = 0; CHECK(!EnFree(a, 3999 + EN_KEEP_MS) && EnFree(a, 4000 + EN_KEEP_MS));  // readable for 10 s
    }
    {   // info: never writes past the caller's size
        struct { N3EnemyInfo i; uint32_t guard; } x; memset(&x, 0xEE, sizeof x); x.i.size = 16;
        EnInfoFill(EnFind(&t, 1), &x.i); CHECK(x.i.size == 16 && x.i.id == 1 && x.i.state == N3_BS_GONE && x.i.chr == 0xEEEEEEEEu && x.guard == 0xEEEEEEEEu);
        x.i.size = 0; EnInfoFill(EnFind(&t, 1), &x.i); CHECK(x.i.size == sizeof(N3EnemyInfo) && x.i.chr == 10 && !strcmp(x.i.owner, "Test") && x.guard == 0xEEEEEEEEu);
    }
    {   // a long random session: every ref is given back once, two living enemies never share an owner, one is built at a time, full = refused
        memset(&t, 0, sizeof t); long req = 0, rel = 0, made = 0, full = 0; uint64_t now = 100000;
        for (int step = 0; step < 400000; ++step, now += 50) {
            const int loading = (step / 2000) % 10 == 9;
            if (Rnd() % 40 == 0) { const int n = 1 + (int)(Rnd() % N3_EN_GROUP_MAX); for (int i = 0; i < n; ++i) g[i] = Req(1 + Rnd() % 9, Rnd() % 4); if (EnQueue(&t, g, n, ids, now) != n) ++full; }
            if (Rnd() % 500 == 0) EnCancel(&t, "Test", Rnd() % 4, now);
            for (int i = 0; i < EN_MAX; ++i) { EnSlot* s = &t.s[i]; if (!s->id) continue;
                if (EnLive(s) && loading) { EnEnd(s, s->handle ? N3_BS_GONE : N3_BS_FAILED, 0, now); continue; }
                if ((s->state == N3_BS_ALIVE || s->state == N3_BS_DEAD) && Rnd() % 900 == 0) EnEnd(s, N3_BS_GONE, 0, now);
                if (EnRefDue(s, now, loading)) { const int h = EnRefHeir(&t, i); if (h >= 0) t.s[h].reqd = 1; else ++rel; s->reqd = 0; } }
            if (loading) continue;
            EnSlot* s = EnNext(&t); if (!s) continue;
            if (!s->tStart) s->tStart = now;
            if (s->handle) { if (Rnd() % 3 == 0) { s->state = N3_BS_ALIVE; s->tAlive = now; } continue; }
            if (!s->reqd) { s->reqd = 1; ++req; }
            if (Rnd() % 4) continue;
            uint32_t o = 1; for (uint32_t c = 2; c < 60; ++c) if (!EnOwnerTaken(&t, c)) { o = c; break; }
            if (!s->tOwn) s->tOwn = now;
            const int d = EnOwnerDecide(&t, s, o, 0, 0, now); if (!d) continue; if (d < 0) { EnEnd(s, N3_BS_FAILED, N3_EW_NO_OWNER, now); continue; }
            CHECK(!EnOwnerTaken(&t, o)); s->owner = o; s->handle = 0x10000000u | o; ++made;
            int building = 0; for (int i = 0; i < EN_MAX; ++i) building += t.s[i].id && t.s[i].state == N3_BS_LOADING && t.s[i].tStart; CHECK(building == 1);
        }
        for (int i = 0; i < EN_MAX; ++i) if (EnLive(&t.s[i])) EnEnd(&t.s[i], N3_BS_GONE, 0, now);
        now += 60000; for (int i = 0; i < EN_MAX; ++i) if (EnRefDue(&t.s[i], now, 0)) { CHECK(EnRefHeir(&t, i) == -1); ++rel; t.s[i].reqd = 0; }
        CHECK(req == rel && made > 3000 && full > 0);
        printf("random session: %ld built, %ld refs taken, %ld given back, %ld groups refused (full)\n", made, req, rel, full);
    }
    {   // the slot of a further enemy on one owner
        uint32_t seen = 0, busy = 1u << 1; for (uint32_t k = 0; k < 6; ++k) { const int d = EnSlotPick(0, busy, k); CHECK(d >= 2 && d <= 7); seen |= 1u << d; } CHECK(seen == 0xFC);  // 2..7 in turn
        for (int k = 0; k < 9; ++k) { const int d = EnSlotPick(0, busy, Rnd()); CHECK(d >= 2 && d <= 10 && !(busy >> d & 1) && (d <= 7 || (busy & 0xFC) == 0xFC)); busy |= 1u << d; }
        CHECK(EnSlotPick(0, busy, Rnd()) == 0);
        for (int nat = 0; nat < 16; ++nat) for (uint32_t k = 0; k < 40; ++k) { const int d = EnSlotPick(nat, 0, k); CHECK(nat <= 8 ? d >= nat + 2 && d <= 10 : !d); }  // never one the game may give out itself
        EnTable u; memset(&u, 0, sizeof u); for (int i = 0; i < 3; ++i) { u.s[i].id = i + 1; u.s[i].state = i < 2 ? N3_BS_ALIVE : N3_BS_GONE; u.s[i].owner = 500; u.s[i].handle = (uint32_t)(i + 1) << 28 | 500; }
        CHECK(EnOwnerLoad(&u, 500) == 2 && EnHandleTaken(&u, 0x200001F4) && !EnHandleTaken(&u, 0x300001F4) && !EnHandleTaken(&u, 0));
    }
    printf(bad ? "enemies_calc_test: %d FAILED\n" : "enemies_calc_test: ALL PASSED\n", bad);
    return bad != 0;
}
