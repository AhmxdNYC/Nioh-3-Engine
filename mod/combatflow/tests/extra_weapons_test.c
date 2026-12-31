// Extra weapon slots: pure logic (extraweapons/extra_weapons_calc.h). No game. Run by extraweapons/build.bat.
#include <stdio.h>
#include "../extra_weapons_calc.h"
#include "../ew_flash_calc.h"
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
    s.nat[0] = n0; s.nat[1] = n1; s.active = active; s.loaded[0] = s.loaded[1] = -1; s.spare = EW_NONE;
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

    // ---- restore (OFF): every way the two slots can hold weapons 1 - 3, a spare one (900) or nothing, either slot in hand, with and without weapon 3: at
    // most 3 equips, never a weapon that is in the other slot, and weapon 1 is in slot 1 and weapon 2 in slot 2
    {
        const uint32_t v[5] = {100, 101, 102, 900, N};
        for (int i = 0; i < 5; ++i) for (int j = 0; j < 5; ++j) for (int act = 0; act < 2; ++act) for (int third = 0; third < 2; ++third) for (int flip = 0; flip < 8; ++flip) {
            if (i == j && i != 4) continue;
            int steps = 0;
            s = St(100, 101, third ? 102 : N, v[i], v[j], act);
            for (;; ++steps) {
                s.spare = EwSpareOk(&s, s.ring[2]) ? s.ring[2] : 901;
                p = EwPlanTick(&s, 0, 1);
                if (p.op != EW_OP_EQUIP || steps > 5) break;
                expect(s.nat[1 - p.slot] != p.idx && p.idx != N, "restore: never a weapon that is in the other slot");
                s.nat[p.slot] = p.idx; s.loaded[p.slot] = p.pos < 0 ? EW_LOADED_SPARE : p.pos; EwSync(&s);
                if (flip >> steps & 1) s.active ^= 1;  // the player switches weapons in between
            }
            expect(p.op == EW_OP_RESTORED && s.nat[0] == 100 && s.nat[1] == 101 && steps <= 3, "restore: each weapon in its own slot");
        }
    }
    s = St(100, 101, 102, 102, 101, 0);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 100 && p.pos == 0, "restore: A into your hands (B already in its slot)");
    s = St(100, 101, 102, 102, 103, 0);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.slot == 1 && p.idx == 101, "restore: put-away slot first");
    s = St(100, 101, 102, 101, 100, 1); s.spare = N;
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_NOSPARE, "each in the other's slot and nothing else owned: said, not tried");
    s = St(100, 101, 102, 101, 100, 1); s.spare = 102;
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.slot == 0 && p.idx == 102 && p.pos == 2, "each in the other's slot: weapon 3 into the put-away one first");
    s = St(100, N, 102, 102, 300, 0);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_EQUIP && p.idx == 100 && p.slot == 0, "restore with one home weapon: into its own slot");
    s = St(N, N, 102, 102, 300, 0);
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_RESTORED, "nothing to restore");
    s = St(100, 101, 102, 100, 101, 0); s.nat[0] = 300;
    p = EwPlanTick(&s, 0, 1); expect(p.op == EW_OP_CAPTURE && p.slot == 0 && p.pos == 0 && p.idx == 300, "the player's own change while it is pending: that slot's weapon now");

    // ---- picker (the extra position 3)
    uint32_t own[5] = {100, 101, 102, 103, 104}, ring[EW_MAXPOS] = {100, 101, N};
    uint32_t q = EwPickStep(EW_NONE, 1, own, 5, ring, 2);
    expect(q == 102, "picker skips weapons already in the ring");
    q = EwPickStep(q, 1, own, 5, ring, 2); expect(q == 103, "next");
    q = EwPickStep(104, 1, own, 5, ring, 2); expect(q == EW_NONE, "wraps to (empty)");
    q = EwPickStep(EW_NONE, -1, own, 5, ring, 2); expect(q == 104, "left from (empty) = last");
    uint32_t ring2[EW_MAXPOS] = {100, 101, 102};
    q = EwPickStep(EW_NONE, 1, own, 5, ring2, 2); expect(q == 102, "the edited position's own weapon is a choice");
    uint32_t own2[3] = {100, 101, 102};
    q = EwPickStep(102, 1, own2, 3, ring2, 2); expect(q == EW_NONE, "nothing else left to pick");

    // ---- arena trips: as at home; his things put away or compared: wait; a run with his own weapons
    for (int v = N3TRIP_KEEPGEAR_NONE; v <= N3TRIP_KEEPGEAR_GEAR_ONLY; ++v) expect(EwTripPart(v) == EW_TRIP_NONE, "a trip, or none: as at home");
    expect(EwTripPart(N3TRIP_KEEPGEAR_HANDS_OFF) == EW_TRIP_WAIT && EwTripPart(N3TRIP_KEEPGEAR_OWN_RUN) == EW_TRIP_RUN, "hands off, his own run");

    // ---- Flash Attack with weapon 3
    {
        EwFlash f, g, h; char buf[256];
        EwFlashSeed(&f, 0);
        expect(f.act == 1105 && !f.seen && EwFlashHas(&f, 25132), "Samurai start list, not seen");
        expect(EwFlashPick(1, &f, 25132, 0) == 0, "no flash before the game showed one");
        EwFlashFormat(&f, buf, sizeof buf); expect(buf[0] == 0, "unseen: nothing saved");
        expect(EwFlashLearn(&f, 1105, 25132, 0) == EWF_NEW && f.seen, "first game flash = proof (start move already known)");
        expect(EwFlashPick(1, &f, 25132, 0) == 1105 && EwFlashPick(1, &f, 25133, 0) == 0 && EwFlashPick(1, &f, 0, 0) == 0, "only from a known start move");
        expect(EwFlashPick(0, &f, 25132, 0) == 0, "switched off: always the plain swap");
        expect(EwFlashPick(1, &f, 25132, EW_FLASH_LATE_MS) == 1105 && EwFlashPick(1, &f, 25132, EW_FLASH_LATE_MS + 1) == 0, "too late after the press: plain swap");
        expect(EwFlashLearn(&f, 1105, 25999, 0) == EWF_FROM && EwFlashPick(1, &f, 25999, 0) == 1105, "new start move learned");
        expect(EwFlashLearn(&f, 1105, 25001, 1) == EWF_REFUSED && !EwFlashHas(&f, 25001), "a plain swap move is never a start move");
        expect(EwFlashLearn(&f, 1105, 25999, 0) == 0 && EwFlashLearn(&f, 1105, 0, 0) == 0 && EwFlashLearn(&f, 0, 1, 0) == 0, "nothing new");
        EwFlashFormat(&f, buf, sizeof buf);
        EwFlashSeed(&g, 1);
        expect(g.n == 0 && !g.act && !EwFlashPick(1, &g, 25132, 0), "Ninja starts empty");
        expect(EwFlashParse(buf, &g) && g.seen && g.act == 1105 && g.n == f.n && EwFlashHas(&g, 25999), "ini round trip");
        expect(!EwFlashParse("", &g) && !EwFlashParse("x:1", &g) && !EwFlashParse("0:1", &g) && !EwFlashParse("1105", &g) && g.act == 1105, "wrong text keeps the old value");
        memset(&h, 0, sizeof h);
        for (uint32_t i = 1; i <= EW_FLASH_MAX + 3; ++i) EwFlashLearn(&h, 777, 30000 + i, 0);
        expect(h.n == EW_FLASH_MAX && EwFlashHas(&h, 30000 + EW_FLASH_MAX + 3) && !EwFlashHas(&h, 30001), "list full: the oldest goes");
        expect(EwFlashSkill(0x000044AC) && EwFlashSkill(0x12347087) && !EwFlashSkill(0x67D2) && !EwFlashSkill(0x800044AC) && !EwFlashSkill(0xFFFFFFFFu), "flash skill words");
        uint8_t code[EW_SKILL_CODE] = {0x48, 0x8B, 0x86, 0xE8, 0, 0, 0, 0x48, 0x8B, 0x48, 0x20, 0x48, 0x85, 0xC9, 0x74, 0x48, 0x8B, 0x81, 0xDC, 0, 0, 0, 0x0F, 0xB7, 0x99, 0xDC, 0, 0, 0};
        EwSkillAt at;
        expect(EwSkillAtOf(code, &at) && at.move == 0xE8 && at.row == 0x20 && at.word == 0xDC, "places read from the game's code");
        code[25] = 0xE0; expect(!EwSkillAtOf(code, &at), "two different places: refused");
        code[25] = 0xDC; code[2] = 0x80; expect(!EwSkillAtOf(code, &at), "other code: refused");
    }

    if (!g_fail) printf("extra_weapons_test: %d checks OK\n", g_n);
    return g_fail;
}
