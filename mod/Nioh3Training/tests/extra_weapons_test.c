// Extra weapon slots: pure logic (src/extra_weapons.h). No game.
#include <stdio.h>
#include "../src/extra_weapons.h"
static int g_fail, g_n;
static void expect(int cond, const char* msg) {
    ++g_n;
    if (cond) return;
    fprintf(stderr, "FAIL %s\n", msg);
    g_fail = 1;
}
static EwState St(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t n0, uint32_t n1, int active) {
    EwState s;
    s.ring[0] = r0; s.ring[1] = r1; s.ring[2] = r2;
    s.nat[0] = n0; s.nat[1] = n1; s.active = active; s.loaded[0] = s.loaded[1] = -1;
    EwSync(&s);
    return s;
}
#define N EW_NONE
int main(void) {
    // ---- key text
    EwKey k = {0x1A2B, 0x0123456789ABCDEFull, 57}, k2; char t[64];
    EwKeyFormat(&k, t, sizeof t);
    expect(!strcmp(t, "1A2B,123456789ABCDEF,57"), "key format");
    expect(EwKeyParse(t, &k2) && k2.id == k.id && k2.serial == k.serial && k2.idx == k.idx, "key round trip");
    expect(!EwKeyParse("", &k2) && EwKeyEmpty(&k2), "empty text = empty key");
    expect(!EwKeyParse("zz", &k2) && !EwKeyParse("0,1,2", &k2) && !EwKeyParse("FFFF,1,2", &k2), "malformed / id 0 / id FFFF refused");
    EwKey e = {0, 0, 0}; EwKeyFormat(&e, t, sizeof t); expect(t[0] == 0, "empty key formats to nothing");

    // ---- resolve
    uint16_t ids[6] = {10, 20, 20, 30, 40, 20};
    uint64_t ser[6] = {1, 2, 3, 4, 5, 0};
    int weak = 0;
    EwKey a = {20, 3, 2};
    expect(EwResolve(&a, ids, ser, 6, &weak) == 2 && !weak, "exact index");
    a.idx = 4; expect(EwResolve(&a, ids, ser, 6, &weak) == 2 && !weak, "moved record found by (id, serial)");
    a.serial = 99; a.idx = 1; expect(EwResolve(&a, ids, ser, 6, &weak) == 1 && weak, "serial changed: same index and id still match (weak)");
    a.idx = 0; expect(EwResolve(&a, ids, ser, 6, &weak) == EW_NONE, "3 records with id 20, none at the index: ambiguous = not resolved");
    EwKey b = {30, 77, 0}; expect(EwResolve(&b, ids, ser, 6, &weak) == 3 && weak, "unique id fallback");
    EwKey c = {50, 1, 0}; expect(EwResolve(&c, ids, ser, 6, &weak) == EW_NONE, "not owned");
    expect(EwResolve(&e, ids, ser, 6, &weak) == EW_NONE, "empty key");
    EwKey d = {40, 5, 9999}; expect(EwResolve(&d, ids, ser, 6, &weak) == 4, "index past the bag end");

    // ---- the game's own switch (RB + LT) cycles A=100 B=101 C=102: the put-away slot gets the weapon after the one in your hands
    EwState s = St(100, 101, 102, 100, 101, 0);  // A in hand, B put away: B is next, already there
    EwPlan p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_NONE, "A in hand, B put away: nothing to do");
    s = St(100, 101, 102, 100, 101, 1);          // the game switched to B (slot 1): C goes into slot 0 (A put away)
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 102 && p.pos == 2, "B in hand: C into the put-away slot");
    s = St(100, 101, 102, 102, 101, 0);          // the game switched to C (slot 0): A into slot 1 (B put away)
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 100 && p.pos == 0, "C in hand: A next (wraps)");
    s = St(100, 101, 102, 102, 100, 1);          // the game switched to A (slot 1): B into slot 0 (C put away)
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 101 && p.pos == 1, "A in hand again: B next");
    s = St(100, 101, N, 101, 100, 0);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_NONE, "no extra weapon: the game's two slots as always");
    s = St(100, N, N, 100, 101, 0); s.ring[1] = N;
    p = EwFollow(&s); expect(p.op == EW_OP_NONE, "one weapon only: nothing");
    s = St(100, 101, 102, 100, 101, 7); p = EwFollow(&s); expect(p.op == EW_OP_NONE, "unknown hands slot: nothing");

    // ---- Control Direct: the game's swap stays 1 <-> 2, R1 + up goes to weapon 3 and back
    s = St(100, 101, 102, 100, 101, 0);
    p = EwPlanTickMode(&s, 1, 0, 1); expect(p.op == EW_OP_NONE, "direct: A in hand, B put away: nothing");
    s = St(100, 101, 102, 100, 102, 0);          // came back from C to A: B goes back into the put-away slot
    p = EwPlanTickMode(&s, 1, 0, 1); expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 101, "direct: back on A, B returns to the put-away slot");
    s = St(100, 101, 102, 102, 101, 0);          // C in hand (came from B): put-away B stays
    p = EwPlanTickMode(&s, 1, 0, 1); expect(p.op == EW_OP_NONE, "direct: C in hand, the weapon you came from stays put away");
    s = St(100, 101, 102, 101, 100, 0);
    p = EwPlanTickMode(&s, 1, 0, 1); expect(p.op == EW_OP_NONE, "direct: B in hand, A put away: nothing (never C)");
    s = St(100, 101, 102, 100, 101, 0);
    p = EwDirectPress(&s); expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 102, "press on A: C into the put-away slot first");
    s = St(100, 101, 102, 100, 102, 0);
    p = EwDirectPress(&s); expect(p.op == EW_OP_SWAP && p.slot == 1, "press with C put away: swap now");
    s = St(100, 101, 102, 102, 100, 0);
    p = EwDirectPress(&s); expect(p.op == EW_OP_SWAP && p.slot == 1, "press on C: swap back to the weapon you came from");
    s = St(100, 101, N, 100, 101, 0);
    p = EwDirectPress(&s); expect(p.op == EW_OP_NONE, "press with no weapon 3: nothing");
    s = St(100, 101, 102, 100, 101, 1);
    p = EwPlanTickMode(&s, 1, 0, 0); expect(p.op == EW_OP_EQUIP && p.idx == 102, "mode 0 is still the 1 -> 2 -> 3 cycle");

    // ---- capture: new ring
    s = St(N, N, N, 100, 101, 0);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_CAPTURE && p.slot == 0 && p.pos == 0 && p.idx == 100, "new ring: slot 0 -> position 1");
    s.ring[0] = 100; EwSync(&s);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_CAPTURE && p.slot == 1 && p.pos == 1 && p.idx == 101, "then slot 1 -> position 2");
    s.ring[1] = 101; EwSync(&s);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_NONE, "then nothing (no extra yet)");
    // game menu changes the weapon of the slot that holds extra C (position 3): X replaces C, not A or B
    s = St(100, 101, 102, 100, 102, 0);
    s.nat[1] = 200; EwSync(&s);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_CAPTURE && p.slot == 1 && p.pos == 2 && p.idx == 200, "game menu edit replaces the position loaded there");
    // unknown history, position j holds the weapon of the other slot: the empty extra position
    s = St(101, 100, N, 300, 101, 0);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_CAPTURE && p.pos == 2 && p.idx == 300, "busy position: the extra position");
    s = St(101, 100, 102, 300, 101, 0);
    p = EwCapture(&s); expect(p.op == EW_OP_NONE, "ring full and position busy: no capture");
    // weapons 1 / 2 out of date (neither in the game's slots, ring full): the game's slots become weapons 1 / 2, weapon 3 kept
    s = St(400, 401, 102, 300, 301, 1);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_CAPTURE && p.slot == 0 && p.pos == 0 && p.idx == 300, "stale list: slot 0 -> weapon 1");
    s.ring[0] = 300; EwSync(&s);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_CAPTURE && p.slot == 1 && p.pos == 1 && p.idx == 301, "stale list: slot 1 -> weapon 2");
    s.ring[1] = 301; EwSync(&s);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 102, "stale list fixed: weapon 3 joins the cycle");
    s = St(N, N, N, 100, 101, 0);
    p = EwPlanTick(&s, 0, 0); expect(p.op == EW_OP_NONE, "feature OFF and no restore: nothing at all");
    s = St(500, N, N, 100, 101, 0);
    p = EwPlanTick(&s, 1, 0); expect(p.op == EW_OP_CAPTURE && p.slot == 0 && p.pos == 0 && p.idx == 100, "weapon 1 not in the game's slots: the game slot wins");
    s = St(N, N, 500, 100, 101, 0);
    p = EwCapture(&s); expect(p.op == EW_OP_CAPTURE && p.pos == 0, "weapon 3 (mod menu pick) is never overwritten");

    // ---- mod menu re-pick of the held weapon's position (detached slot): no capture back; the cycle goes on from that position
    s = St(100, 101, 102, 102, 101, 0);       // holding C (position 3) in slot 0
    s.ring[2] = 103; s.loaded[0] = -2 - 2;    // the menu set position 3 = D while C is in hand
    p = EwCapture(&s); expect(p.op == EW_OP_NONE, "re-picked held position: no capture of C");
    p = EwFollow(&s); expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 100, "after a re-pick: next after position 3 is A");
    s.nat[0] = 103; EwSync(&s);
    expect(s.loaded[0] == 2, "detached slot attaches again once it holds a ring weapon");

    // ---- restore (OFF): straight back, the put-away slot first, then the slot in your hands
    s = St(100, 101, 102, 102, 101, 0);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 100 && p.pos == 0, "restore: A into your hands (B already in the other slot)");
    s = St(100, 101, 102, 102, 103, 0);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 100, "restore: put-away slot first");
    s = St(100, 101, 102, 102, 100, 0);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 101, "restore: then the slot in your hands");
    s = St(100, 101, 102, 101, 100, 1);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_RESTORED, "restore complete (either order)");
    s = St(100, N, 102, 102, 300, 0);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.idx == 100 && p.slot == 1, "restore with one home weapon");
    s = St(N, N, 102, 102, 300, 0);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_RESTORED, "nothing to restore");

    // ---- picker (the extra position 3): every owned weapon is a choice, also one already in the ring (2026-12-16: duplicates)
    uint32_t own[5] = {100, 101, 102, 103, 104}, ring[EW_MAXPOS] = {100, 101, N};
    uint32_t q = EwPickStep(EW_NONE, 1, own, 5);
    expect(q == 100, "picker offers weapon 1's weapon too (dup)");
    expect(EwPickStep(q, 1, own, 5) == 101, "then weapon 2's weapon");
    expect(EwPickStep(101, 1, own, 5) == 102, "then the others");
    q = EwPickStep(104, 1, own, 5); expect(q == EW_NONE, "wraps to (empty)");
    q = EwPickStep(EW_NONE, -1, own, 5); expect(q == 104, "left from (empty) = last");
    q = EwPickStep(100, -1, own, 5); expect(q == EW_NONE, "left from the first = (empty)");
    q = EwPickStep(999, 1, own, 5); expect(q == 100, "unknown current: from the start");
    expect(EwPickStep(EW_NONE, 1, own, 0) == EW_NONE && EwPickStep(EW_NONE, -1, own, 0) == EW_NONE, "nothing owned: only (empty)");
    ring[2] = 100;
    expect(EwDupOf(ring, 2) == 0 && EwDupOf(ring, 0) == 2 && EwDupOf(ring, 1) == -1, "dup marker: weapon 3 = weapon 1");
    ring[2] = N; expect(EwDupOf(ring, 2) == -1 && EwDupOf(ring, 0) == -1, "no dup with an empty position");

    // ---- (B/C) two copies of the same weapon (same item id, different bag records) are different ring entries
    {
        uint16_t cid[5] = {10, 20, 30, 20, 40};        // bag 1 and bag 3: two copies of item 20
        uint64_t cse[5] = {1, 7, 3, 8, 5};
        EwKey ck[EW_MAXPOS] = {{10, 1, 0}, {20, 7, 1}, {20, 8, 3}};
        uint32_t o[EW_MAXPOS]; int w[EW_MAXPOS];
        EwResolveRing(ck, cid, cse, 5, o, w);
        expect(o[0] == 0 && o[1] == 1 && o[2] == 3 && !w[1] && !w[2], "copies: each key resolves to its own record");
        EwState cs = St(0, 1, 3, 0, 1, 1);           // copy #1 in hand (slot 1), cycle: copy #3 next into slot 0
        p = EwPlanTick(&cs, 1, 0); expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 3 && p.pos == 2, "copies: the other copy is loaded (same id, other record)");
        cs = St(0, 1, 3, 3, 1, 0);                   // copy #3 in hand: weapon 1 next into slot 1
        p = EwPlanTick(&cs, 1, 0); expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 0, "copies: cycle goes on past copy #3");
        cs = St(0, 1, 3, 3, 0, 1);                   // weapon 1 in hand: copy #1 next into slot 0
        p = EwPlanTick(&cs, 1, 0); expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 1 && p.pos == 1, "copies: then copy #1");
        // the bag shifts by one: both copies found again by (id, serial), still two different records
        uint16_t cid2[6] = {50, 10, 20, 30, 20, 40}; uint64_t cse2[6] = {9, 1, 7, 3, 8, 5};
        EwResolveRing(ck, cid2, cse2, 6, o, w);
        expect(o[0] == 1 && o[1] == 2 && o[2] == 4 && !w[1] && !w[2], "copies after a bag shift: still two records");
        // serials all 0 (unverified +0x28): the index tells the copies apart
        uint64_t z[5] = {0, 0, 0, 0, 0};
        EwKey zk[EW_MAXPOS] = {{10, 0, 0}, {20, 0, 1}, {20, 0, 3}};
        EwResolveRing(zk, cid, z, 5, o, w);
        expect(o[1] == 1 && o[2] == 3, "copies with serial 0: told apart by the bag index");
        // one copy sold (serial 0): the other copy's key must not take over its record
        uint16_t cid3[4] = {10, 20, 30, 40}; uint64_t z3[4] = {0, 0, 0, 0};
        EwResolveRing(zk, cid3, z3, 4, o, w);
        expect(o[1] == 1 && o[2] == EW_NONE, "copy sold: the other key is 'not owned', not a second entry for the kept copy");
        // copy at the exact index sold, the other moved: the weak match is kept out when an exact one holds the record
        EwKey xk[EW_MAXPOS] = {{10, 1, 0}, {20, 7, 1}, {20, 99, 2}};
        uint16_t cid4[3] = {10, 20, 20}; uint64_t cse4[3] = {1, 7, 98};
        EwResolveRing(xk, cid4, cse4, 3, o, w);
        expect(o[1] == 1 && o[2] == 2 && w[2], "weak match on its own index, other copy exact: both kept (different records)");
        uint16_t cid5[2] = {10, 20}; uint64_t cse5[2] = {1, 7};
        EwResolveRing(xk, cid5, cse5, 2, o, w);
        expect(o[1] == 1 && o[2] == EW_NONE, "weak unique-id match onto a record another position holds exactly: not owned");
        // two different weapon types (different ids) are plain different entries
        EwKey tk[EW_MAXPOS] = {{10, 1, 0}, {30, 3, 2}, {40, 5, 4}};
        EwResolveRing(tk, cid, cse, 5, o, w);
        expect(o[0] == 0 && o[1] == 2 && o[2] == 4, "different weapons resolve as before");
    }

    // ---- (A) the SAME bag record at two ring positions (weapon 3 = weapon 1): a ring entry, never a second item
    {
        uint16_t did[4] = {10, 20, 30, 40}; uint64_t dse[4] = {1, 2, 3, 4};
        EwKey dk[EW_MAXPOS] = {{10, 1, 0}, {20, 2, 1}, {10, 1, 0}};
        uint32_t o[EW_MAXPOS]; int w[EW_MAXPOS];
        EwResolveRing(dk, did, dse, 4, o, w);
        expect(o[0] == 0 && o[2] == 0, "same record twice: both positions resolve to it");
        EwKey dk2[EW_MAXPOS] = {{10, 1, 0}, {20, 2, 1}, {10, 1, 3}};  // stale index in one of them, real serial: still the same item
        EwResolveRing(dk2, did, dse, 4, o, w);
        expect(o[0] == 0 && o[2] == 0, "same record twice, one key with a stale index: still both");
        // cycle with ring A B A (A = 100 at positions 1 and 3)
        EwState ds = St(100, 101, 100, 100, 101, 0);
        expect(ds.loaded[0] == 0 && ds.loaded[1] == 1, "sync: A in slot 0 is weapon 1 (first free position)");
        p = EwPlanTick(&ds, 1, 0); expect(p.op == EW_OP_NONE, "A B A, A in hand, B put away: nothing");
        ds.active = 1; EwSync(&ds);                  // the game switched to B: next is position 3 = A, already in slot 0
        p = EwPlanTick(&ds, 1, 0); expect(p.op == EW_OP_LOADED && p.slot == 0 && p.pos == 2 && p.idx == 100, "A B A, B in hand: A (pos 3) is in slot 0 already: loaded, no equip");
        ds.loaded[0] = p.pos; EwSync(&ds);
        expect(ds.loaded[0] == 2, "sync keeps slot 0 as position 3 (same record at positions 1 and 3)");
        p = EwPlanTick(&ds, 1, 0); expect(p.op == EW_OP_NONE, "then nothing (no flip-flop)");
        ds.active = 0; EwSync(&ds);                  // the game switched to A (as position 3): next is 1 = A in hand: passed over -> B, already put away
        p = EwPlanTick(&ds, 1, 0); expect(p.op == EW_OP_NONE, "A (pos 3) in hand: position 1 (same A) skipped, B already put away");
        // ring A B A with C put away after a game-menu edit elsewhere: A in hand never gets equipped into the other slot
        ds = St(100, 101, 100, 102, 100, 1); ds.loaded[0] = 1; // slot 0 shows C (not in ring), position 2 was loaded there
        p = EwFollow(&ds); expect(!(p.op == EW_OP_EQUIP && p.idx == 100), "A in hand: A is never planned into the other slot");
        // ring A A B (positions 1 and 2 the same record, only possible if the game allows it; never planned twice)
        ds = St(100, 100, 101, 100, 101, 0);
        p = EwPlanTick(&ds, 1, 0); expect(p.op == EW_OP_NONE || p.op == EW_OP_LOADED, "A A B, A in hand, B put away: no equip");
        ds = St(100, 100, 101, 101, 100, 0);
        p = EwPlanTick(&ds, 1, 0); expect(p.op != EW_OP_EQUIP, "A A B, B in hand: next A is put away already: no equip");
        // the guard: an equip plan naming a record in a game slot is never passed on
        EwState gs = St(100, 101, 102, 100, 101, 0);
        EwPlan e1 = {EW_OP_EQUIP, 1, 100, 2}; e1 = EwGuard(&gs, e1); expect(e1.op == EW_OP_NONE, "guard: record in your hands is not equipped into the other slot");
        EwPlan e2 = {EW_OP_EQUIP, 1, 101, 2}; e2 = EwGuard(&gs, e2); expect(e2.op == EW_OP_LOADED && e2.pos == 2, "guard: record already in the target slot = loaded");
        EwPlan e3 = {EW_OP_EQUIP, 1, 102, 2}; e3 = EwGuard(&gs, e3); expect(e3.op == EW_OP_EQUIP, "guard: other records pass");
        // Control Direct with weapon 3 = weapon 1
        ds = St(100, 101, 100, 100, 101, 0);
        p = EwDirectPress(&ds); expect(p.op == EW_OP_HELD, "direct: R1 + up while weapon 3's record is weapon 1 in your hands: held, no swap");
        p = EwPlanTickMode(&ds, 1, 0, 1); expect(p.op == EW_OP_NONE, "direct: A in hand, B put away: nothing");
        ds = St(100, 101, 100, 101, 100, 0);         // B in hand, A put away: R1 + up swaps to A (weapon 3 = A)
        p = EwDirectPress(&ds); expect(p.op == EW_OP_SWAP && p.slot == 1 && p.pos == 2, "direct: weapon 3 (= A) put away: swap");
        ds.loaded[1] = 2; ds.active = 1; EwSync(&ds);  // the tick marks the target slot as weapon 3; the game swapped
        p = EwPlanTickMode(&ds, 1, 0, 1); expect(p.op == EW_OP_NONE, "direct: A as weapon 3 in hand: the slot you came from stays");
        p = EwDirectPress(&ds); expect(p.op == EW_OP_SWAP && p.slot == 0, "direct: R1 + up again: back to B");
        ds = St(100, 101, 101, 100, 101, 0);         // weapon 3 = weapon 2 = B
        p = EwPlanTickMode(&ds, 1, 0, 1); expect(p.op == EW_OP_NONE, "direct: A in hand, B (weapon 2 and 3) put away: nothing");
        ds = St(100, 100, 102, 100, 102, 0);         // weapons 1 and 2 the same record: the 1 <-> 2 swap has nothing to load
        ds.loaded[0] = 0; p = EwPlanTickMode(&ds, 1, 0, 1); expect(p.op != EW_OP_EQUIP, "direct: weapon 2 = weapon 1 in hand: never equipped");
        // restore after OFF with ring A B A
        ds = St(100, 101, 100, 100, 101, 1);
        p = EwPlanTick(&ds, 0, 1); expect(p.op == EW_OP_RESTORED, "restore with A B A: A and B home already");
        ds = St(100, 101, 100, 102, 101, 1);         // C in slot 0 (put away), B in hand
        p = EwPlanTick(&ds, 0, 1); expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 100 && p.pos == 0, "restore with A B A: A back as weapon 1");
        ds = St(100, 101, 100, 101, 100, 0);
        p = EwPlanTick(&ds, 0, 1); expect(p.op == EW_OP_RESTORED, "restore with A B A, swapped order: restored");
        // capture: a weapon of the ring picked twice is not a 'new' weapon
        ds = St(100, 101, 100, 101, 100, 0);
        expect(EwCapture(&ds).op == EW_OP_NONE, "no capture for a record that is in the ring (twice)");
        // a whole A B A cycle in Cycle mode, simulating the game's switch and the planned actions: never two slots with one record
        ds = St(100, 101, 100, 100, 101, 0);
        int bad = 0, equips = 0;
        for (int step = 0; step < 12; ++step) {
            ds.active ^= 1; EwSync(&ds);             // the game's own switch
            for (int k2 = 0; k2 < 3; ++k2) {
                EwPlan a2 = EwPlanTick(&ds, 1, 0);
                if (a2.op == EW_OP_EQUIP) { if (a2.slot == ds.active || a2.idx == ds.nat[1 - a2.slot]) bad = 1; ds.nat[a2.slot] = a2.idx; ds.loaded[a2.slot] = a2.pos; ++equips; }
                else if (a2.op == EW_OP_LOADED) ds.loaded[a2.slot] = a2.pos;
                else break;
                EwSync(&ds);
            }
            if (ds.nat[0] == ds.nat[1]) bad = 1;
        }
        expect(!bad, "A B A cycle: the in-hand slot is never touched, one record never in both slots");
        expect(equips == 0, "A B A cycle: only A and B exist, so no equip call is ever needed");
    }

    // ---- Duplicate weapon (a real second copy through the game's add routine): pure parts
    {
        uint16_t bid[6] = {10, 20, 0, 30, 0, 40};
        expect(EwBagUsed(bid, 6) == 4, "dup: used records = ids != 0 (as F5454)");
        expect(EwBagFree(bid, 6) == 2, "dup: the first id-0 record is where 54D324 adds");
        uint16_t full[3] = {1, 2, 3};
        expect(EwBagFree(full, 3) == EW_NONE, "dup: no id-0 record = bag full");
        expect(EwDupWhy(0, 4, 2, 1, 6, 20, 1) == 0, "dup: a weapon, room left: go");
        expect(EwDupWhy(1, 4, 2, 1, 6, 20, 1) != 0, "dup: refused online / co-op");
        expect(EwDupWhy(0, 2000, 2, 1, 6, 20, 1) != 0 && EwDupWhy(0, 1999, 2, 1, 6, 20, 1) == 0, "dup: refused at the game's 2000-item cap, not before");
        expect(EwDupWhy(0, 4, EW_NONE, 1, 6, 20, 1) != 0, "dup: refused with no free record");
        expect(EwDupWhy(0, 4, 2, 2, 6, 0, 1) != 0, "dup: refused for an empty record");
        expect(EwDupWhy(0, 4, 2, 1, 6, 20, 0) != 0, "dup: refused for a non-weapon");
        expect(EwDupWhy(0, 4, 2, 6, 6, 20, 1) != 0 && EwDupWhy(0, 4, 2, EW_NONE, 6, 20, 1) != 0, "dup: refused for a bag index past the bag");
        uint8_t src[EW_REC], desc[EW_DUP_DESC + 16], rec[EW_REC];
        for (unsigned i = 0; i < EW_REC; ++i) src[i] = (uint8_t)(i * 7 + 1);
        uint16_t sid = 20; memcpy(src, &sid, 2);
        uint64_t oldSer; memcpy(&oldSer, src + 0x28, 8);
        memset(desc, 0xCC, sizeof desc);
        EwDupDesc(desc, src, 0x1122334455667788ull);
        uint64_t ds; memcpy(&ds, desc + 0x28, 8);
        int same = !memcmp(desc, src, 0x28) && !memcmp(desc + 0x30, src + 0x30, EW_DUP_COPY - 0x30);
        int zero = 1; for (unsigned i = EW_DUP_COPY; i < EW_DUP_DESC; ++i) zero &= desc[i] == 0;
        expect(same && ds == 0x1122334455667788ull && ds != oldSer, "dup desc: the source's first 0xE8 bytes, new serial at +0x28");
        expect(zero && desc[EW_DUP_DESC] == 0xCC, "dup desc: 0xE8..0xFF zeroed, nothing written past the buffer");
        // result check
        memcpy(rec, src, EW_REC); uint64_t ns = 0x1122334455667788ull; uint32_t m = EW_DUP_FREE_MARK;
        memcpy(rec + 0x28, &ns, 8); memcpy(rec + 0xE8, &m, 4); memcpy(rec + 0xEC, &m, 4);
        expect(EwDupResultWhy(2, 1, rec, src, 20, ns) == 0, "dup result: same id, new serial, not equipped = OK");
        expect(EwDupResultWhy(-1, 1, rec, src, 20, ns) != 0, "dup result: bag index -1 = refused");
        expect(EwDupResultWhy(1, 1, rec, src, 20, ns) != 0, "dup result: written over the source = bad");
        expect(EwDupResultWhy(2500, 1, rec, src, 20, ns) != 0, "dup result: index out of range");
        expect(EwDupResultWhy(2, 1, 0, src, 20, ns) != 0, "dup result: unreadable record");
        expect(EwDupResultWhy(2, 1, rec, src, 21, ns) != 0, "dup result: another id");
        expect(EwDupResultWhy(2, 1, rec, src, 20, ns + 1) != 0, "dup result: another serial");
        uint32_t eq = 0; memcpy(rec + 0xEC, &eq, 4);
        expect(EwDupResultWhy(2, 1, rec, src, 20, ns) != 0, "dup result: marked equipped");
        memcpy(rec + 0xEC, &m, 4); uint16_t z = 0; memcpy(src, &z, 2);
        expect(EwDupResultWhy(2, 1, rec, src, 20, ns) != 0, "dup result: source record changed");
        // the two copies then are two ring entries (same id, different serials): exact keys resolve apart
        uint16_t cid[3] = {20, 30, 20}; uint64_t cse[3] = {oldSer, 5, ns};
        EwKey ck[EW_MAXPOS] = {{20, oldSer, 0}, {30, 5, 1}, {20, ns, 2}};
        uint32_t o[EW_MAXPOS]; int w[EW_MAXPOS];
        EwResolveRing(ck, cid, cse, 3, o, w);
        expect(o[0] == 0 && o[2] == 2 && !w[0] && !w[2], "dup: original and copy are two exact ring entries");
    }

    if (!g_fail) printf("extra_weapons_test: %d checks OK\n", g_n);
    return g_fail;
}
