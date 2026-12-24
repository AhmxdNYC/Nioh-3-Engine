// user 2026-12-23 Pick a move to repeat - move states (mod/shared/move_states.h), offline. Counts / state rule / file round trip /
// names, with the Demon of Pride numbers from the 12-22/23 logs (tools/re/boss_move_states.py).
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "../../shared/move_states.h"
static MsTable T, U;
static MsRow row(uint32_t a, uint32_t b, uint32_t c) { MsRow r; memset(&r, 0, sizeof r); r.chr = 810814; r.n[0] = a; r.n[1] = b; r.n[2] = c; return r; }
int main(void) {
    // state of a move (MsOnly): regular when used regular 1 time in 4, else low HP if seen there at least as often as in the Dark Realm
    MsRow r;
    r = row(212, 34, 2); assert(MsOnly(&r) == MS_REG);    // 0x4E84 heavy strike
    r = row(1, 26, 0); assert(MsOnly(&r) == MS_DARK);     // 0x4EAC (seen almost only while he was in Dark Realm)
    r = row(0, 0, 6); assert(MsOnly(&r) == MS_LOW);       // 0x4E87 blue-fire twin
    r = row(1, 15, 2); assert(MsOnly(&r) == MS_DARK);     // 0x4EDE red unblockable
    r = row(0, 2, 4); assert(MsOnly(&r) == MS_LOW);
    r = row(0, 0, 0); assert(MsOnly(&r) == MS_UNSEEN);
    r = row(3, 9, 0); assert(MsOnly(&r) == MS_REG);       // 3 of 12 = 1 in 4: regular
    // filter: a move is on every state page it was seen in
    r = row(5, 1, 0); assert(MsInFilter(&r, MS_REG) && MsInFilter(&r, MS_DARK) && !MsInFilter(&r, MS_LOW) && MsInFilter(&r, MS_ANY));
    assert(!MsInFilter(0, MS_REG) && MsInFilter(0, MS_ANY));
    // state at a move start: low HP wins over Dark Realm
    assert(MsState(0, 0) == MS_REG && MsState(1, 0) == MS_DARK && MsState(1, 1) == MS_LOW && MsState(0, 1) == MS_LOW);
    // recording: counts, run time, lowest HP %; bad input ignored
    MsRecord(&T, 810814, 0x4E84, MS_REG, 3140, 80);
    MsRecord(&T, 810814, 0x4E84, MS_DARK, 3000, 55);
    MsRecord(&T, 810814, 0x4E84, MS_REG, 3100, 0);
    MsRecord(&T, 0, 0x4E84, MS_REG, 1, 50);
    MsRecord(&T, 810814, 0xFFFFFFFFu, MS_REG, 1, 50);
    MsRecord(&T, 810814, 0x4E84, 7, 1, 50);
    assert(T.n == 1);
    const MsRow* a = &T.r[MsFind(&T, 810814, 0x4E84)];
    assert(a->n[0] == 2 && a->n[1] == 1 && a->n[2] == 0 && a->ms == 9240 && a->hpMin == 55);
    // file: header skipped, phase flag (1 phase change, 2 never offered), name kept, bad lines ignored
    const char* text =
        "chr\taction_id\tregular\tdark_realm\tlow_hp\tms_total\thp_min_pct\tphase\tname\r\n"
        "810814\t0x4E42\t1\t12\t0\t67188\t0\t1\tTRANSFORM roar into the blue-fire phase (~5.6 s)\r\n"
        "810814\t0x4E44\t1\t0\t0\t6219\t0\t1\tTRANSFORM roar, after a Ki-break get-up\r\n"
        "810814\t0x7530\t0\t0\t0\t0\t0\t2\tEXTRA blue projectile\r\n"
        "810814\t0x4E87\t0\t0\t6\t18875\t0\t0\tHeavy strike, 1 hit, blue-fire version of 0x4E84\r\n"
        "810814\t0x4E84\t212\t34\t2\t725480\t0\t0\t\r\n"
        "garbage line\r\n"
        "810814\t0x4E88\t1\t2\r\n";
    MsRow keep; memset(&keep, 0, sizeof keep);
    MsRow* k = MsGet(&U, 810814, 0x4E84); snprintf(k->name, sizeof k->name, "my own name");
    assert(MsLoadText(&U, text) == 5);
    assert(MsIsPhase(&U, 810814, 0x4E42) && MsIsPhase(&U, 810814, 0x4E44) && !MsIsPhase(&U, 810814, 0x4E87) && !MsIsPhase(&U, 810814, 0x7530));
    assert(MsHasPhase(&U, 810814) && !MsHasPhase(&U, 42450));
    const MsRow* b = &U.r[MsFind(&U, 810814, 0x4E84)];
    assert(b->n[0] == 212 && b->n[1] == 34 && !strcmp(b->name, "my own name"));  // empty name in the file: the table's name stays
    const MsRow* c = &U.r[MsFind(&U, 810814, 0x4E87)];
    assert(c->n[2] == 6 && !strcmp(c->name, "Heavy strike, 1 hit, blue-fire version of 0x4E84") && MsOnly(c) == MS_LOW);
    assert(U.r[MsFind(&U, 810814, 0x7530)].phase == 2);
    assert(MsFind(&U, 810814, 0x4E88) < 0);  // short line refused
    // round trip through the file format
    char path[] = "move_states_test.tmp";
    FILE* f = fopen(path, "wb"); assert(f); assert(MsWrite(&U, f) == U.n); fclose(f);
    f = fopen(path, "rb"); assert(f); static char buf[1 << 16]; size_t L = fread(buf, 1, sizeof buf - 1, f); buf[L] = 0; fclose(f); remove(path);
    static MsTable V; assert(MsLoadText(&V, buf) == U.n);
    for (int i = 0; i < U.n; ++i) { const MsRow* x = &U.r[i]; const MsRow* y = &V.r[MsFind(&V, x->chr, x->id)];
        assert(!memcmp(x->n, y->n, sizeof x->n) && x->ms == y->ms && x->phase == y->phase && !strcmp(x->name, y->name)); }
    // info record for Boss Rematch
    MsInfo o; MsInfoOf(c, &o); assert(o.only == MS_LOW && o.n[2] == 6 && !strcmp(o.name, c->name));
    MsInfoOf(0, &o); assert(o.only == MS_UNSEEN && !o.name[0]);
    // names from game data
    char nm[80];
    MsAutoName(nm, sizeof nm, 1, 3, 1, 0, 1, 0, 0); assert(!strcmp(nm, "3-hit attack, unblockable, projectile"));
    MsAutoName(nm, sizeof nm, 1, 0, 0, 0, 0, 0, 0); assert(!strcmp(nm, "Attack"));
    MsAutoName(nm, sizeof nm, 1, 0, 1, 1, 0, 0, 0); assert(!strcmp(nm, "Unblockable grab"));
    MsAutoName(nm, sizeof nm, 1, 1, 0, 0, 0, 0, 0x4E84); assert(!strcmp(nm, "Blue-element version of 0x4E84"));
    MsAutoName(nm, sizeof nm, 0, 0, 0, 0, 0, 0, 0); assert(!nm[0]);
    MsAutoName(nm, sizeof nm, 1, 0, 0, 0, 0, 1, 0); assert(!strcmp(nm, "Feint / wind-up (no hit)"));
    assert(!strcmp(MsStateTag(MS_DARK), "DR") && !strcmp(MsStateTag(MS_LOW), "LowHP") && !MsStateTag(MS_REG)[0]);
    // user 2026-12-23: script column (tools/re/boss_ai_scripts.py). An old file (no column) loads script 0; a new one keeps 1 / 2 / 9.
    for (int i = 0; i < U.n; ++i) assert(U.r[i].script == MS_SCRIPT_NONE);
    assert(!MsHasScript(&U, 810814));
    static MsTable S;
    const char* t2 =
        "chr\taction_id\tregular\tdark_realm\tlow_hp\tms_total\thp_min_pct\tphase\tscript\tname\r\n"
        "810814\t0x4E54\t348\t0\t0\t0\t0\t0\t1\t5-hit combo\r\n"
        "810814\t0x4EE8\t0\t0\t0\t0\t0\t0\t2\t5-hit combo, blue fire\r\n"
        "810814\t0x4E38\t99\t0\t0\t0\t0\t0\t9\tHit reaction\r\n"
        "810814\t0x4E42\t5\t0\t0\t0\t0\t1\t0\t3-hit name starting with a digit\r\n"
        "810814\t0x4E44\t9\t0\t0\t0\t0\t1\t7\tbad script value -> 0\r\n";
    assert(MsLoadText(&S, t2) == 5);
    assert(S.r[MsFind(&S, 810814, 0x4E54)].script == MS_SCRIPT_REG && S.r[MsFind(&S, 810814, 0x4EE8)].script == MS_SCRIPT_LOW);
    assert(S.r[MsFind(&S, 810814, 0x4E38)].script == MS_SCRIPT_UNUSED && S.r[MsFind(&S, 810814, 0x4E44)].script == MS_SCRIPT_NONE);
    assert(!strcmp(S.r[MsFind(&S, 810814, 0x4E42)].name, "3-hit name starting with a digit"));
    assert(MsHasScript(&S, 810814) && !MsHasScript(&S, 42450));
    assert(MsScriptState(MS_SCRIPT_REG) == MS_REG && MsScriptState(MS_SCRIPT_LOW) == MS_LOW && MsScriptState(MS_SCRIPT_UNUSED) == MS_UNSEEN);
    assert(MsPhaseAction(&S, 810814) == 0x4E44 && MsPhaseAction(&S, 42450) == 0);  // most used phase-change row (9 > 5)
    { MsInfo oi; MsInfoOf(&S.r[MsFind(&S, 810814, 0x4EE8)], &oi); assert(oi.script == MS_SCRIPT_LOW && oi.only == MS_UNSEEN); }
    f = fopen(path, "wb"); assert(f); assert(MsWrite(&S, f) == S.n); fclose(f);
    f = fopen(path, "rb"); assert(f); L = fread(buf, 1, sizeof buf - 1, f); buf[L] = 0; fclose(f); remove(path);
    static MsTable W; assert(MsLoadText(&W, buf) == S.n);
    for (int i = 0; i < S.n; ++i) assert(W.r[MsFind(&W, S.r[i].chr, S.r[i].id)].script == S.r[i].script);
    puts("move_states_test OK");
    return 0;
}
