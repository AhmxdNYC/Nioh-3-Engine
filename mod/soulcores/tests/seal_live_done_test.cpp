// TASK #146322: offline check of SdhLiveDone (seal_data_hits.h): the soul core form ends from the seal's live next-move state.
// cl /EHsc /std:c++17 /Od tests\seal_live_done_test.cpp (asserts stay on: no /DNDEBUG).
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstring>
#include "../seal_data_hits.h"
static void Act(SdhLiveTab& t, uint16_t id, bool hit, uint16_t srcEnd, uint16_t next, bool untimed = false) {
    const int i = t.n++; t.id[i] = id; t.hit[i] = hit; t.srcEnd[i] = srcEnd; t.next[i] = next; t.untimed[i] = untimed;
}
static SdhTrans Tr(uint16_t tgt, int start, int end, uint8_t kind, uint8_t w = 0) {
    SdhTrans r; r.tgt[0] = tgt; r.w[0] = w; r.start = start; r.end = end; r.kind = kind; r.enabled = true; return r;
}
static SdhQueue Q(uint32_t act, float f, uint16_t link) { SdhQueue q; q.ok = true; q.act = act; q.frame = f; q.link = link; return q; }
int main() {
    char w[200];
    // Yasha-like file: C53 hits (last source f139), finish link out of the file (cut), C54 hits, C55 is a hit-free recovery -> idle
    SdhLiveTab t; Act(t, 0xC53, true, 139, 0x9999); Act(t, 0xC54, true, 60, 0xC55); Act(t, 0xC55, false, 0, 0x1); Act(t, 0x1, false, 0, 0x1);
    SdhQueue q = Q(0xC53, 120.f, 0x9999);
    assert(SdhLiveDone(t, 0xC53, 120.f, q, w, sizeof w) == SDH_LD_BEFORE_SRC);
    q.frame = 140.f;
    assert(SdhLiveDone(t, 0xC53, 140.f, q, w, sizeof w) == SDH_LD_DONE);  // cut link: the id is not in the file, it cannot be played
    q.t[q.nt++] = Tr(0xC54, 100, 150, 2);  // a reserve window still open into a hitting action
    assert(SdhLiveDone(t, 0xC53, 140.f, q, w, sizeof w) == SDH_LD_WINDOW);
    q.frame = 151.f;
    assert(SdhLiveDone(t, 0xC53, 151.f, q, w, sizeof w) == SDH_LD_DONE);  // window behind the frame
    q.t[q.nt++] = Tr(0xC54, 0, SDH_TR_END_OF_MOVE, 1);  // end-of-move pick into C54
    assert(SdhLiveDone(t, 0xC53, 151.f, q, w, sizeof w) == SDH_LD_ENDPICK);
    q.t[1].tgt[0] = 0xC55;  // end-of-move pick into the hit-free recovery (-> idle)
    assert(SdhLiveDone(t, 0xC53, 151.f, q, w, sizeof w) == SDH_LD_DONE);
    // a reserved next move into a hitting action holds the form; into the recovery it does not
    q.held = true; q.resv = 0x1234; q.resvT = Tr(0xC54, 0, 150, 2);
    assert(SdhLiveDone(t, 0xC53, 151.f, q, w, sizeof w) == SDH_LD_RESERVED);
    q.resvT.tgt[0] = 0xC55;
    assert(SdhLiveDone(t, 0xC53, 151.f, q, w, sizeof w) == SDH_LD_DONE);
    q.held = false; q.resv = 0;
    q.fireNow = true; assert(SdhLiveDone(t, 0xC53, 151.f, q, w, sizeof w) == SDH_LD_BUSY); q.fireNow = false;
    q.overlay = 1; assert(SdhLiveDone(t, 0xC53, 151.f, q, w, sizeof w) == SDH_LD_BUSY); q.overlay = 0;
    // weighted targets: only weighted ones roll; a remapped target is not proven hit-free
    SdhTrans m = Tr(0xC54, 0, 300, 0, 0); m.tgt[1] = 0xC55; m.w[1] = 5;
    q.t[q.nt++] = m;
    assert(SdhLiveDone(t, 0xC53, 151.f, q, w, sizeof w) == SDH_LD_DONE);
    q.t[q.nt - 1].remap = true;
    assert(SdhLiveDone(t, 0xC53, 151.f, q, w, sizeof w) == SDH_LD_WINDOW);
    q.t[q.nt - 1].enabled = false;
    assert(SdhLiveDone(t, 0xC53, 151.f, q, w, sizeof w) == SDH_LD_DONE);
    // invalid bounds: never window-checked; mid-move kind 1 only replaces a reservation
    q.t[q.nt++] = Tr(0xC54, -1, -1, 0);
    q.t[q.nt++] = Tr(0xC54, 0, 400, 1);
    assert(SdhLiveDone(t, 0xC53, 151.f, q, w, sizeof w) == SDH_LD_DONE);
    q.listCut = true; assert(SdhLiveDone(t, 0xC53, 151.f, q, w, sizeof w) == SDH_LD_LISTCUT); q.listCut = false;
    // finish link into a windup that chains into a hit
    SdhLiveTab k; Act(k, 0xD10, true, 80, 0xD11); Act(k, 0xD11, false, 0, 0xD12); Act(k, 0xD12, true, 30, 0x1);
    SdhQueue kq = Q(0xD10, 90.f, 0xD11);
    assert(SdhLiveDone(k, 0xD10, 90.f, kq, w, sizeof w) == SDH_LD_LINK);
    // Kasha-like: the throw action's last source is the cart spawn frame; past it with nothing queued the form ends (no helper count)
    SdhLiveTab c; Act(c, 0xC53, true, 78, 0x1); Act(c, 0x1, false, 0, 0x1);
    SdhQueue cq = Q(0xC53, 79.f, 0x1);
    assert(SdhLiveDone(c, 0xC53, 79.f, cq, w, sizeof w) == SDH_LD_DONE);
    printf("%s\n", w);
    {   // out = true: no further hitbox can open. Yasha 5B402: C53 hits f20/f60, then C54 whose hitbox stays open to the end of the move.
        SdhLiveTab y; Act(y, 0xC53, true, 70, 0xC54); Act(y, 0xC54, true, 65534, 0x1); y.srcFrom[0] = 60; y.srcFrom[1] = 30; y.rowEnd[1] = 65534;
        SdhQueue yq = Q(0xC54, 31.f, 0x1); yq.t[yq.nt++] = Tr(0xC53, 0, SDH_TR_END_OF_MOVE, 1);
        assert(SdhLiveDone(y, 0xC54, 31.f, yq, w, sizeof w) == SDH_LD_BEFORE_SRC);                 // the turn back waits
        assert(SdhLiveDone(y, 0xC54, 31.f, yq, w, sizeof w, true) == SDH_LD_ENDPICK);              // C53 not seen this use: it could still come
        SdhPlayed pl; pl.Add(0); pl.Add(1);
        assert(SdhLiveDone(y, 0xC54, 31.f, yq, w, sizeof w, true, &pl) == SDH_LD_DONE);            // it played already: the last hit is out
        assert(SdhLiveDone(y, 0xC54, 29.f, yq, w, sizeof w, true, &pl) == SDH_LD_BEFORE_SRC);
        SdhQueue a = Q(0xC53, 65.f, 0xC54); SdhPlayed one; one.Add(0);
        assert(SdhLiveDone(y, 0xC53, 65.f, a, w, sizeof w, true, &one) == SDH_LD_LINK);            // C54 still comes
        y.srcFrom[1] = 0xFFFF; assert(SdhLiveDone(y, 0xC54, 99.f, yq, w, sizeof w, true, &pl) == SDH_LD_UNTIMED);  // no frame of its own: never guessed
    }
    {   // more than 64 actions in the file (80D5F has 98, C91B 186): all of them are in the table
        static SdhAction many[186]; for (int i = 0; i < 186; ++i) { many[i].id = (uint16_t)(0x1000 + i); many[i].next = 1; many[i].hb = nullptr; many[i].nhb = 0; for (int e = 0; e < SDH_EVENTS; ++e) many[i].ev[e] = 0xFFFF; }
        SdhLiveTab big; SdhLiveFill(big, many, 186); assert(big.n == 186 && SdhLtFind(big, 0x1000 + 150) == 150 && big.srcFrom[150] == 0xFFFF);
        SdhPlayed pl; pl.Add(150); assert(pl.Has(150) && !pl.Has(22) && !pl.Has(86));
    }
    assert(SdhLiveDone(c, 0xC53, 77.f, cq, w, sizeof w) == SDH_LD_BEFORE_SRC);
    // untimed hit row: only leaving the action is proof; idle is over; unreadable is no proof; an action outside the file is no proof
    SdhLiveTab u; Act(u, 0xC60, true, 0, 0x1, true);
    SdhQueue uq = Q(0xC60, 500.f, 0x1);
    assert(SdhLiveDone(u, 0xC60, 500.f, uq, w, sizeof w) == SDH_LD_UNTIMED);
    assert(SdhLiveDone(u, 0x1, 0.f, uq, w, sizeof w) == SDH_LD_DONE);
    assert(SdhLiveDone(u, 0xFFFFFFFF, 0.f, uq, w, sizeof w) == SDH_LD_UNREAD);
    assert(SdhLiveDone(u, 0xABC, 0.f, uq, w, sizeof w) == SDH_LD_NOTFILE);
    SdhQueue bad; assert(SdhLiveDone(u, 0xC60, 0.f, bad, w, sizeof w) == SDH_LD_UNREAD);
    // a self-looping hit-free action and a long hit-free chain
    SdhLiveTab l; Act(l, 0xE1, false, 0, 0xE1);
    assert(!SdhLtMayHit(l, 0xE1));
    // regression #146415 FIX 2: passing through idle with the next attack queued is not the end
    {
        SdhQueue iq = Q(0x1, 0.f, 0x1);
        iq.held = true; iq.resv = 0x5678; iq.resvT = Tr(0xC60, 0, 10, 2);
        assert(SdhLiveDone(u, 0x1, 0.f, iq, w, sizeof w) == SDH_LD_RESERVED);
        SdhQueue cq = Q(0x1, 0.f, 0x1); cq.cache = 0x99;
        assert(SdhLiveDone(u, 0x1, 0.f, cq, w, sizeof w) == SDH_LD_BUSY);
        SdhQueue fq = Q(0x1, 0.f, 0x1); fq.fireNow = true;
        assert(SdhLiveDone(u, 0x1, 0.f, fq, w, sizeof w) == SDH_LD_BUSY);
        SdhQueue nq = Q(0x1, 0.f, 0x1);
        assert(SdhLiveDone(u, 0x1, 0.f, nq, w, sizeof w) == SDH_LD_DONE);
    }
    // TASK #147060: open hit object diagnostic (log only): the hint names which proven contact-handler reject would apply, no rule reads it
    {
        SdhHitObjDiag d; d.obj = 0x2DAA604CD70; d.raw8 = 0x2DAD6BE4610; d.own = 0x2DAD6BF82A0; d.slot = 7; d.chain = true; d.age = 1.07f;
        d.shapeOk = true; d.mask = 0x3FFFC0; assert(!strcmp(SdhHitObjHint(d), "not an attack shape"));
        d.mask = 0x4000001; assert(!strcmp(SdhHitObjHint(d), "no hit record"));
        d.h = 0x1000; assert(!strcmp(SdhHitObjHint(d), "row unreadable"));
        d.row = 0x2000; d.rowOk = true; d.start = 20; d.end = 40; assert(!strcmp(SdhHitObjHint(d), "row deals no damage"));
        d.elem = 3; assert(!strcmp(SdhHitObjHint(d), "can still hit"));
        d.cap = 1; d.hOk = true; d.hits = 0; assert(!strcmp(SdhHitObjHint(d), "can still hit"));
        d.hits = 1; assert(!strcmp(SdhHitObjHint(d), "hit cap reached"));
        d.cap = 0; d.hits = 9; assert(!strcmp(SdhHitObjHint(d), "can still hit"));  // cap 0 = no cap
        d.shapeOk = false; d.hits = 1; d.cap = 1;
        char ol[400]; const int len = SdhHitObjLine(d, ol, sizeof ol);
        assert(len > 0 && len < (int)sizeof ol);
        assert(strstr(ol, "obj 2DAA604CD70 slot 7 owner 2DAD6BE4610 (projectile/effect chain) -> 2DAD6BF82A0, age 1.070 s, mask ?"));
        assert(strstr(ol, "row 2000 f20..f40 len 0 power 0 elem 3 type FFFF cap 1") && strstr(ol, "hits 1") && strstr(ol, "[hit cap reached]"));
        char tiny[16]; SdhHitObjLine(d, tiny, sizeof tiny); assert(strlen(tiny) == 15);  // truncates, never overruns
        printf("%s\n", ol);
    }
    puts("seal_live_done_test: PASS");
    return 0;
}
