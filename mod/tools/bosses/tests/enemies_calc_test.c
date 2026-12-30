// enemies_calc_test.c - the summon service's regular enemies (enemies_calc.h): queue order, owners, floor check, resource refs;
// groups, places, the request without an owner (enemies_group_calc.h); the scroll's rounds and the test commands (enemies_waves_calc.h).
#include <stdio.h>
#include <math.h>
#include "../enemies_group_calc.h"
#include "../enemies_waves_calc.h"
#include "../enemies_ready_calc.h"
static int bad;
#define CHECK(c) do { if (!(c)) { ++bad; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static N3EnemyReq Req(uint32_t chr, uint32_t group) {
    N3EnemyReq r; memset(&r, 0, sizeof r); r.size = sizeof r; r.chr = chr; r.group = group; r.flags = N3_EF_FLOOR;
    r.pos[0] = 100; r.pos[1] = 1000; r.pos[2] = -50; r.yaw = 90; strcpy(r.owner, "Test"); return r;
}
static EnTable t;
static uint32_t rnd = 12345; static uint32_t Rnd(void) { rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5; return rnd; }
// the middle of the game's CreateDynamic: 3.00.02 (1E235CA) and 2.02 (1C0C68A)
static const uint8_t k300[] = {
    0x48, 0x85, 0xFF, 0x0F, 0x84, 0x87, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x4C, 0x24, 0x60, 0xE8, 0x9F, 0x64, 0x8E, 0xFE, 0x8B, 0xCE, 0x44, 0x89, 0x74,
    0x24, 0x60, 0xE8, 0x63, 0x17, 0x01, 0x00, 0x41, 0x0F, 0x28, 0x07, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xF3, 0x0F, 0x59, 0x35, 0xC2, 0x2B, 0x0D, 0x02,
    0x8B, 0xD8, 0x89, 0x44, 0x24, 0x64, 0x66, 0x0F, 0x7F, 0x44, 0x24, 0x70, 0x0F, 0x28, 0xCE, 0xE8, 0x9A, 0xA4, 0x7C, 0xFE, 0x48, 0x8B, 0x87, 0xB0,
    0x00, 0x00, 0x00, 0x0F, 0x28, 0x44, 0x24, 0x20, 0x0F, 0x28, 0x4C, 0x24, 0x30, 0x0F, 0x29, 0x45, 0x80, 0x8B, 0x48, 0x10, 0x0F, 0x28, 0x44, 0x24,
    0x40, 0x8B, 0x85, 0x38, 0x01, 0x00, 0x00, 0x0F, 0x29, 0x4D, 0x90, 0x0F, 0x28, 0x4C, 0x24, 0x50, 0x89, 0x4D, 0xC0, 0x48, 0x8D, 0x4C, 0x24, 0x60,
    0x0F, 0x29, 0x45, 0xA0, 0x0F, 0x29, 0x4D, 0xB0, 0x44, 0x89, 0x65, 0xD0, 0xC6, 0x45, 0xD6, 0x01, 0x89, 0x45, 0x48, 0xE8, 0xC2, 0x63, 0x8E, 0xFE,
    0x8B, 0xC3, 0x48, 0x8B, 0x8D, 0xB0, 0x00, 0x00, 0x00, 0x48, 0x33, 0xCC,
};
static const uint8_t k202[] = {
    0x48, 0x85, 0xFF, 0x0F, 0x84, 0x87, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x4C, 0x24, 0x60, 0xE8, 0x47, 0x79, 0xA7, 0xFE, 0x8B, 0xCE, 0x44, 0x89, 0x74,
    0x24, 0x60, 0xE8, 0x67, 0x05, 0x01, 0x00, 0x41, 0x0F, 0x28, 0x07, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xF3, 0x0F, 0x59, 0x35, 0x5E, 0x7E, 0xFC, 0x01,
    0x8B, 0xD8, 0x89, 0x44, 0x24, 0x64, 0x66, 0x0F, 0x7F, 0x44, 0x24, 0x70, 0x0F, 0x28, 0xCE, 0xE8, 0x82, 0x07, 0x9E, 0xFE, 0x48, 0x8B, 0x87, 0xB0,
    0x00, 0x00, 0x00, 0x0F, 0x28, 0x44, 0x24, 0x20, 0x0F, 0x28, 0x4C, 0x24, 0x30, 0x0F, 0x29, 0x45, 0x80, 0x8B, 0x48, 0x10, 0x0F, 0x28, 0x44, 0x24,
    0x40, 0x8B, 0x85, 0x28, 0x01, 0x00, 0x00, 0x0F, 0x29, 0x4D, 0x90, 0x0F, 0x28, 0x4C, 0x24, 0x50, 0x89, 0x4D, 0xC0, 0x48, 0x8D, 0x4C, 0x24, 0x60,
    0x0F, 0x29, 0x45, 0xA0, 0x0F, 0x29, 0x4D, 0xB0, 0x44, 0x89, 0x65, 0xD0, 0xC6, 0x45, 0xD6, 0x01, 0x89, 0x45, 0x3C, 0xE8, 0x5A, 0x78, 0xA7, 0xFE,
    0x8B, 0xC3, 0x48, 0x8B, 0x8D, 0xA0, 0x00, 0x00, 0x00, 0x48, 0x33, 0xCC,
};
static int Low(uint32_t n, void* c) { return n > *(uint32_t*)c; }
static int All(uint32_t n, void* c) { (void)n; (void)c; return 1; }
static EnGroups gs;
static N3EnemyGroup Grp(uint64_t now) { N3EnemyGroup o; memset(&o, 0, sizeof o); o.size = sizeof o; const EnGroup* q = EgFind(&gs, "Test", 7); if (q) EgInfoFill(q, &t, now, &o); return o; }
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
        const uint64_t late = 2000 + EN_OWNER_WAIT_MS;
        CHECK(EnOwnerDecide(&t, s, 900, 0, 0, 2000) == EN_WAY_OWNER && EnOwnerDecide(&t, s, 900, 1, 0, 2000) == EN_WAY_OWNER);  // a placement first
        CHECK(EnOwnerDecide(&t, s, 1, 1, 1, 2000) == EN_WAY_FREE);  // none: at once without an owner, never on the player
        CHECK(EnOwnerDecide(&t, s, 1, 0, 0, 2000) == 0 && EnOwnerDecide(&t, s, 1, 0, 0, late) == EN_WAY_PLAYER && EnOwnerDecide(&t, s, 1, 0, 1, late) == -1);
        EnFind(&t, 1)->owner = 1; CHECK(EnOwnerDecide(&t, s, 1, 0, 0, late) == -1); EnFind(&t, 1)->owner = 500;
        s->force = EN_WAY_OWNER; CHECK(EnOwnerDecide(&t, s, 1, 1, 0, 2000) == 0 && EnOwnerDecide(&t, s, 1, 1, 0, late) == -1 && EnOwnerDecide(&t, s, 900, 1, 0, 2000) == EN_WAY_OWNER);
        s->force = EN_WAY_PLAYER; CHECK(EnOwnerDecide(&t, s, 900, 1, 0, 2000) == EN_WAY_PLAYER && EnOwnerDecide(&t, s, 900, 1, 1, 2000) == 0 && EnOwnerDecide(&t, s, 900, 1, 1, late) == -1);
        s->force = EN_WAY_FREE; CHECK(EnOwnerDecide(&t, s, 900, 1, 0, 2000) == EN_WAY_FREE && EnOwnerDecide(&t, s, 900, 0, 0, 2000) == -1); s->force = 0;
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
    {   // a group: waiting, alive, dead, cleared one second after the last one died
        memset(&t, 0, sizeof t); memset(&gs, 0, sizeof gs);
        for (int i = 0; i < 4; ++i) { g[i] = Req(10, 7); g[i].flags = N3_EF_CLEAN; }
        CHECK(EnQueue(&t, g, 4, ids, 1000) == 4); for (int i = 0; i < 4; ++i) CHECK(EgAsked(&gs, &t, "Test", 7, 1, 1000));
        EgTally(&gs, &t, 1000); N3EnemyGroup o = Grp(1000); CHECK(o.asked == 4 && o.waiting == 4 && !o.alive && !o.cleared && !o.seen);
        for (int i = 0; i < 3; ++i) { t.s[i].state = N3_BS_ALIVE; t.s[i].actor = 5; }
        EnEnd(&t.s[3], N3_BS_FAILED, N3_EW_NOT_SEEN, 1100); EgTally(&gs, &t, 1100);
        o = Grp(1100); CHECK(o.alive == 3 && o.failed == 1 && o.seen == 3 && !o.waiting && !o.cleared);
        t.s[0].state = N3_BS_DEAD; t.s[0].tDead = 1200; EgTally(&gs, &t, 1200); CHECK(Grp(1200).dead == 1);
        t.s[0].state = N3_BS_ALIVE; EgTally(&gs, &t, 1250); CHECK(Grp(1250).dead == 0 && Grp(1250).alive == 3);  // it got up again
        t.s[0].state = t.s[1].state = N3_BS_DEAD; EgTally(&gs, &t, 1300); EnEnd(&t.s[0], N3_BS_GONE, 0, 1350); EgTally(&gs, &t, 1350);
        o = Grp(1350); CHECK(o.dead == 2 && o.gone == 0 && o.alive == 1);  // its body went: still one death
        t.s[2].state = N3_BS_DEAD; EgTally(&gs, &t, 2000); CHECK(!Grp(2000 + EG_SETTLE_MS - 1).cleared && Grp(2000 + EG_SETTLE_MS).cleared && Grp(3000).dead == 3);
        CHECK(!EgFind(&gs, "Test", 0) && !EgFind(&gs, "Else", 7) && !EgFind(&gs, 0, 7));
        // the same number again starts anew
        CHECK(EnQueue(&t, g, 2, ids, 4000) == 2 && EgAsked(&gs, &t, "Test", 7, 1, 4000) && EgAsked(&gs, &t, "Test", 7, 1, 4000)); EgTally(&gs, &t, 4000);
        o = Grp(9000); CHECK(o.asked == 2 && o.waiting == 2 && !o.dead && !o.cleared);
        // a load: never cleared, although one had died
        EnSlot* x = EnFind(&t, ids[0]); x->state = N3_BS_DEAD; x->actor = 5; EgTally(&gs, &t, 9000); CHECK(Grp(9000).seen == 1 && Grp(9000).dead == 1);
        x = EnFind(&t, ids[1]); x->state = N3_BS_ALIVE; x->actor = 5; EgTally(&gs, &t, 9050); EnEnd(x, N3_BS_GONE, N3_EW_LOAD, 9100); EgTally(&gs, &t, 9100);
        o = Grp(20000); CHECK(o.interrupted && o.gone == 1 && !o.cleared);
        // 16 groups: a busy one is never pushed out, the oldest idle one is
        for (uint32_t k = 100; k < 100 + EG_MAX - 1; ++k) CHECK(EgAsked(&gs, &t, "Test", k, 1, 10000 + k)); CHECK(EgFind(&gs, "Test", 7) && EgAsked(&gs, &t, "Test", 200, 1, 20000) && !EgFind(&gs, "Test", 7) && EgFind(&gs, "Test", 100));
        memset(&t, 0, sizeof t); for (uint32_t k = 0; k < EG_MAX; ++k) { g[0] = Req(10, gs.g[k].group); CHECK(EnQueue(&t, g, 1, ids, 1) == 1); } CHECK(!EgAsked(&gs, &t, "Test", 999, 1, 30000) && !EgFind(&gs, "Test", 999));
        // everybody taken out alive is no cleared room
        memset(&t, 0, sizeof t); memset(&gs, 0, sizeof gs); g[0] = Req(10, 7); EnQueue(&t, g, 1, ids, 1); EgAsked(&gs, &t, "Test", 7, 1, 1); t.s[0].state = N3_BS_ALIVE; t.s[0].actor = 5; EgTally(&gs, &t, 2);
        EnEnd(&t.s[0], N3_BS_GONE, 0, 3); EgTally(&gs, &t, 3); CHECK(!Grp(9999).cleared && Grp(9999).gone == 1);
    }
    {   // the body goes: faded after 3 s, deleted 6 s later; one look that missed the actor is not "gone"
        EnSlot k; memset(&k, 0, sizeof k); k.flags = N3_EF_CLEAN; k.state = N3_BS_ALIVE; CHECK(!EnClean(&k, 99999));
        k.state = N3_BS_DEAD; k.tDead = 1000; CHECK(!EnClean(&k, 999 + EN_FADE_MS) && EnClean(&k, 1000 + EN_FADE_MS) == 1);
        k.tFade = 4000; CHECK(!EnClean(&k, 3999 + EN_FADED_MS) && EnClean(&k, 4000 + EN_FADED_MS) == 2); k.flags = 0; CHECK(!EnClean(&k, 99999));
        CHECK(!EnMissing(&k, 5000) && !EnMissing(&k, 5299) && EnMissing(&k, 5300)); k.tMiss = 0; CHECK(!EnMissing(&k, 6000));
    }
    {   // the request without an owner, from the game's own code; anything else is refused
        ErSites e; uint8_t b[sizeof k300];
        CHECK(ErParse(k300, sizeof k300, &e) && e.init == 0xE && e.queue == 0x8B && k300[e.init] == 0xE8 && k300[e.queue] == 0xE8);
        CHECK(ErParse(k202, sizeof k202, &e) && e.init == 0xE && e.queue == 0x8B);
        static const int at[] = {9, 0xE, 0x15, 0x32, 0x36, 0x70, 0x79, 0x7D, 0x83, 0x87};
        for (int i = 0; i < (int)(sizeof at / sizeof *at); ++i) { memcpy(b, k300, sizeof b); b[at[i]] ^= 0x10; if (ErParse(b, sizeof b, &e)) { ++bad; printf("FAIL byte %X changed and still taken\n", at[i]); } }
        CHECK(!ErParse(k300, 0x40, &e) && !ErParse(k300, 0, &e));
        float m[16]; ErMatrix(1.57079633f, m); CHECK(fabsf(m[2] + 1) < 1e-5f && fabsf(m[8] - 1) < 1e-5f && fabsf(m[0]) < 1e-5f && m[5] == 1 && m[15] == 1 && m[1] == 0);
        uint32_t hi = 8990; CHECK(ErNumber(0, Low, &hi) == 8990 && ErNumber(8990, Low, &hi) == 8989 && ErNumber(8000, Low, &hi) == 8990 && ErNumber(8500, All, 0) == 0);
    }
    {   // places: in front, facing the player, nobody inside another
        const float me[4] = {1000, 50, -2000, 1}; float p[N3_EN_GROUP_MAX][4], y;
        for (int n = 1; n <= N3_EN_GROUP_MAX; ++n) for (int i = 0; i < n; ++i) {
            EgPlace(i, n, me, 90, 600, p[i], &y);
            CHECK(p[i][0] > me[0] + 250 && p[i][1] == 50 && p[i][3] == 1);
            const float dx = me[0] - p[i][0], dz = me[2] - p[i][2], d = sqrtf(dx * dx + dz * dz), r = y * 0.0174532925f; CHECK(sinf(r) * dx / d + cosf(r) * dz / d > 0.999f);
            for (int j = 0; j < i; ++j) CHECK(hypotf(p[i][0] - p[j][0], p[i][2] - p[j][2]) > 180);
        }
        EgPlace(0, 1, me, 0, 600, p[0], &y); CHECK(fabsf(p[0][2] + 1400) < 0.1f && fabsf(p[0][0] - 1000) < 0.1f && fabsf(y - 180) < 0.01f);
    }
    {   // the scroll's rounds
        WvState w; WvArm(&w, 0, 0); CHECK(!WvOn(&w) && WvAnswer(&w, 1, 5) == 1 && WvAnswer(&w, 0, 5) == 0 && !WvAsk(&w, 1u << 30));
        WvArm(&w, 2, 0); CHECK(!WvLoad(&w) && w.state == N3_WV_READY && !WvAsk(&w, 100) && !WvAnswer(&w, 0, 100));  // asked for before the scroll: the load into it keeps it
        CHECK(!WvAnswer(&w, 1, 1000) && w.state == N3_WV_GAP && w.rounds == 1 && !WvAsk(&w, 5999) && !WvAnswer(&w, 1, 5999) && WvAsk(&w, 6000) && !WvAsk(&w, 6001));
        CHECK(!WvAnswer(&w, 0, 6000) && w.state == N3_WV_READY && w.left == 1 && !WvLook(&w, 6000));
        {   // the bodies: looked at once the gap is over and for WV_BODY_MS, not again between the tries
            WvState b; WvArm(&b, 1, 5000); CHECK(!WvLook(&b, 9000)); WvAnswer(&b, 1, 1000);
            CHECK(!WvLook(&b, 5999) && WvLook(&b, 6000) && WvLook(&b, 5999 + WV_BODY_MS) && !WvLook(&b, 6000 + WV_BODY_MS) && WvAsk(&b, 6000 + WV_BODY_MS));
            WvAnswer(&b, 1, 6000 + WV_BODY_MS); CHECK(b.state == N3_WV_GAP && !WvLook(&b, 6500 + WV_BODY_MS));
        }
        CHECK(!WvAnswer(&w, 1, 9000) && WvAsk(&w, 14000) && !WvAnswer(&w, 0, 14000) && w.state == N3_WV_LAST && w.left == 0 && !WvAnswer(&w, 0, 15000));
        CHECK(WvAnswer(&w, 1, 20000) == 1 && w.rounds == 3 && w.state == N3_WV_OFF && WvAnswer(&w, 1, 20001) == 1);
        // the game does not start them: tried again, then the win is the script's (it never waits for ever)
        WvArm(&w, 5, 1000); WvAnswer(&w, 1, 0); int tries = 0, said = 0; uint64_t now = 0;
        for (; now < 60000 && !said; now += 16) { tries += WvAsk(&w, now); said = WvAnswer(&w, 1, now); }
        CHECK(said && tries == WV_TRIES && w.state == N3_WV_REFUSED && now < 5000 && WvAnswer(&w, 1, now) == 1);
        WvArm(&w, 5, 0); WvAnswer(&w, 1, 0); CHECK(WvLoad(&w) && !WvOn(&w));
    }
    {   // the test commands
        EcCmd c;
        CHECK(EcParse("enemy 448668x3 629808x2 dist=700 way=free rooms=3 left=1", &c) == EC_ENEMY && c.kinds == 2 && c.total == 5 && c.dist == 700 && c.way == 3 && c.rooms == 3 && c.left == 1);
        CHECK(EcKind(&c, 0) == 448668 && EcKind(&c, 1) == 629808 && EcKind(&c, 2) == 448668 && EcKind(&c, 3) == 629808 && EcKind(&c, 4) == 448668 && !EcKind(&c, 5));
        CHECK(EcParse("enemy 448668", &c) == EC_ENEMY && c.total == 1 && c.dist == 600 && c.rooms == 1 && !c.way);
        static const char* const no[] = {"enemy", "enemy x3", "enemy 5x0", "enemy 5x17", "enemy 5x9 6x9", "enemy 5 way=up", "enemy 5 dist=10", "enemy 5 rooms=0", "enemy 1 2 3 4 5", "wave", "wave 0", "wave x", "hp 0", "hp 1001", "boo"};
        for (int i = 0; i < (int)(sizeof no / sizeof *no); ++i) if (EcParse(no[i], &c) != EC_BAD) { ++bad; printf("FAIL taken: %s\n", no[i]); }
        CHECK(EcParse("wave 3 8000", &c) == EC_WAVE && c.n == 3 && c.gap == 8000 && EcParse("wave off", &c) == EC_WAVE && c.n == 0 && EcParse("hp 10", &c) == EC_HP && c.n == 10);
        CHECK(EcParse("", &c) == EC_NONE && EcParse("  # note", &c) == EC_NONE && EcParse("owners", &c) == EC_OWNERS && EcParse("status", &c) == EC_STATUS && EcParse("stop", &c) == EC_STOP && EcParse("kill", &c) == EC_KILL && EcParse("heal", &c) == EC_HEAL);
        CHECK(EcParse("boss 115625 dist=150", &c) == EC_BOSS && c.chr[0] == 115625 && c.dist == 150.0f && EcParse("boss 115625", &c) == EC_BOSS && c.dist == 600.0f);
        CHECK(EcParse("boss", &c) == EC_BAD && EcParse("boss 0", &c) == EC_BAD && EcParse("boss 115625 dist=50", &c) == EC_BAD);
        CHECK(EcParse("sethp 55", &c) == EC_SETHP && c.n == 55 && EcParse("sethp 0", &c) == EC_SETHP && c.n == 1 && EcParse("sethp 150", &c) == EC_SETHP && c.n == 100);
        CHECK(EcParse("sethp", &c) == EC_BAD && EcParse("sethp abc", &c) == EC_BAD);
        CHECK(EcParse("setki 0", &c) == EC_SETKI && c.n == 0 && EcParse("setki 40", &c) == EC_SETKI && c.n == 40 && EcParse("setki -5", &c) == EC_SETKI && c.n == 0 && EcParse("setki 200", &c) == EC_SETKI && c.n == 100);
        CHECK(EcParse("setki", &c) == EC_BAD && EcParse("setki xyz", &c) == EC_BAD);
        CHECK(EcParse("setmaxki 5", &c) == EC_SETMAXKI && c.n == 5 && EcParse("setmaxki 0", &c) == EC_SETMAXKI && c.n == 1 && EcParse("setmaxki 200", &c) == EC_SETMAXKI && c.n == 100);
        CHECK(EcParse("setmaxki", &c) == EC_BAD && EcParse("setmaxki xyz", &c) == EC_BAD);
        CHECK(EcParse("invuln 1", &c) == EC_INVULN && c.n == 1 && EcParse("invuln 0", &c) == EC_INVULN && c.n == 0);
        CHECK(EcParse("invuln", &c) == EC_BAD && EcParse("invuln 2", &c) == EC_BAD && EcParse("invuln -1", &c) == EC_BAD && EcParse("invuln on", &c) == EC_BAD);
    }
    {   // "it knows you": only with the flag, alive, near, not longer than 10 s
        EnSlot s; memset(&s, 0, sizeof s); s.state = N3_BS_ALIVE; s.tAlive = 1000;
        CHECK(!EnTellNow(&s, 0, 1000)); s.flags = N3_EF_KNOWS; CHECK(EnTellNow(&s, 0, 1000) && EnTellNow(&s, 3999.f * 3999.f, 5000) && !EnTellNow(&s, 4100.f * 4100.f, 5000));
        s.knows = EN_KNOW_YES; CHECK(!EnTellNow(&s, 0, 5000)); s.knows = EN_KNOW_ASK; s.state = N3_BS_DEAD; CHECK(!EnTellNow(&s, 0, 5000));
        s.state = N3_BS_ALIVE; CHECK(!EnTellNow(&s, 0, 11001) && s.knows == EN_KNOW_NO);
        CHECK(!EnAskAgain(&s, 0, 20000)); s.knows = EN_KNOW_YES; s.tAsk = 5000;  // one that knew: looked after once a second as long as it lives, within 40 m
        CHECK(!EnAskAgain(&s, 0, 5999) && EnAskAgain(&s, 0, 6000) && !EnAskAgain(&s, 0, 6500) && EnAskAgain(&s, 3999.f * 3999.f, 600000) && !EnAskAgain(&s, 4100.f * 4100.f, 700000));
        s.state = N3_BS_DEAD; CHECK(!EnAskAgain(&s, 0, 900000)); s.state = N3_BS_ALIVE; s.flags = 0; CHECK(!EnAskAgain(&s, 0, 900000)); s.flags = N3_EF_KNOWS; CHECK(EnAskAgain(&s, 0, 900000));
        CHECK(EnSayAgain(1) && EnSayAgain(3) && !EnSayAgain(4) && EnSayAgain(20));
    }
    {   // held ready: one ref per character however many lists name it, given back exactly once, what stays is not touched
        static EpTable p; memset(&p, 0, sizeof p); uint32_t c = 0; int refs[10] = {0};
        const uint32_t a[3] = {1, 2, 2}, b[2] = {2, 3}, none[1] = {0};
        #define RUN() do { int k; while ((k = EpNext(&p, &c)) != 0) refs[c] += k == 2 ? 1 : -1; for (int i = 0; i < 10; ++i) CHECK(refs[i] == 0 || refs[i] == 1); } while (0)
        CHECK(EpSet(&p, "A", a, 3) && EpSet(&p, "B", b, 2)); RUN(); CHECK(refs[1] && refs[2] && refs[3] && EpReady(&p, "A") == 0);
        for (int i = 0; i < EP_HELD; ++i) if (p.h[i].chr == 2) p.h[i].ready = 1;
        CHECK(EpReady(&p, "A") == 2 && EpReady(&p, "B") == 1 && EpReady(&p, "C") == 0);
        CHECK(EpSet(&p, "A", 0, 0)); RUN(); CHECK(!refs[1] && refs[2] && refs[3] && EpReady(&p, "B") == 1);
        CHECK(!EpSet(&p, "A", none, 1) && !EpSet(&p, "", a, 1) && !EpSet(&p, "A", a, N3_EN_PRELOAD + 1) && !EpSet(&p, "A", 0, 1));
        CHECK(EpSet(&p, "C", a, 1) && EpSet(&p, "D", a, 1) && EpSet(&p, "E", a, 1) && !EpSet(&p, "F", a, 1) && EpSet(&p, "E", b, 2));
        for (int i = 0; i < 20000; ++i) { char o[2] = {(char)('A' + Rnd() % 6), 0}; uint32_t w[N3_EN_PRELOAD]; const int n = (int)(Rnd() % (N3_EN_PRELOAD + 1)); for (int k = 0; k < n; ++k) w[k] = 1 + Rnd() % 9; EpSet(&p, o, w, n); RUN(); }
        for (int i = 0; i < 6; ++i) { char o[2] = {(char)('A' + i), 0}; EpSet(&p, o, 0, 0); } RUN(); for (int i = 0; i < 10; ++i) CHECK(!refs[i]);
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
    printf(bad ? "enemies_calc_test: %d FAILED\n" : "enemies_calc_test: ALL PASSED\n", bad);
    return bad != 0;
}
