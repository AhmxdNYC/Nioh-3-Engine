// dojo_calc_test.c - Dojo practice's pure rules (training/dojo/dojo_calc.h). argv[1] (by hand) = a boss catalogue file: its Dojo rows are checked too.
#include <stdio.h>
#include "../../training/dojo/dojo_calc.h"
static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static void Settings(void) {
    CHECK(DjClamp(DJ_HP, 0) == 10 && DjClamp(DJ_HP, 5000) == 1000 && DjClamp(DJ_START, 0) == 1 && DjClamp(DJ_START, 101) == 100 && DjClamp(DJ_ON, 7) == 1);
    CHECK(!DjDefault(DJ_ON) && !DjDefault(DJ_NODIE) && DjDefault(DJ_HP) == 100 && DjDefault(DJ_START) == 100);
    CHECK(DjStep(DJ_HP, 100, 1) == 125 && DjStep(DJ_HP, 110, -1) == 100 && DjStep(DJ_HP, 1000, 1) == 1000 && DjStep(DJ_HP, 1000, 0) == 10 && DjStep(DJ_HP, 10, -1) == 10);
    CHECK(DjStep(DJ_START, 100, 0) == 1 && DjStep(DJ_START, 100, -1) == 90 && DjStep(DJ_NODIE, 0, 0) == 1 && DjStep(DJ_NODIE, 1, 1) == 1 && DjStep(DJ_ON, 1, -1) == 0);
}
static void Damage(void) {
    CHECK(DjScale(100, 100) == 100 && DjScale(100, 200) == 50 && DjScale(100, 50) == 200 && DjScale(100, 1000) == 10 && DjScale(100, 10) == 1000 && DjScale(700, 700) == 100);
    CHECK(DjScale(1, 1000) == 1 && DjScale(4, 1000) == 1 && DjScale(16, 1000) == 2);  // small hits stay hits
    CHECK(DjScale(0, 1000) == 0 && DjScale(-50, 200) == -50 && DjScale(0x7FFFFFFF, 10) == 0x7FFFFFFF);
}
static void Who(void) {
    CHECK(DjHostile(0, 0, 1, 0) && DjHostile(0, 0, 0, 1));
    CHECK(!DjHostile(1, 0, 1, 0) && !DjHostile(0, 1, 1, 0) && !DjHostile(0, 0, 0, 0) && !DjHostile(0, 0, -999, 0) && !DjHostile(0, 0, 1, -999));
}
static void Where(void) {
    static const char kT[] = "id\tregion_byte\tlesson\treplay_mission_id\tmission_class\r\n# note\nA\t0xdf\t1\t0xF5E5\tdojo-way\r\nB\t0xdf\t0\t0x6E65\tdojo-way\nC\t0xdf\t0\t0xC1D9\tprologue\nD\t0x10\t1\t0x77\tmain\nE\t0xdf\t0\t-\tdojo-way";
    DjMission m[8];
    const int n = DjParse(kT, m, 8);
    CHECK(n == 3 && m[0].mission == 0xF5E5 && m[0].world == 0xDF && m[0].dojo && m[0].lesson && !m[1].lesson && !m[2].dojo && m[2].lesson);
    CHECK(DjParse("a\tb\n1\t2\n", m, 8) == -1 && DjParse("", m, 8) == -1 && DjParse(0, m, 8) == -1 && DjParse(kT, m, 1) == 1);
    DjParse(kT, m, 8);
    CHECK(DjPlace(m, n, 0x6E65, 0xDF, 0, 0) == DJ_DOJO && DjPlace(m, n, 0xF5E5, 0xDF, 0, 0) == (DJ_DOJO | DJ_LESSON));
    CHECK(!DjPlace(m, n, 0xC1D9, 0xDF, 0, 0) && !DjPlace(m, n, 0, 0xDF, 0, 0) && !DjPlace(m, n, 0x6E65, 0x10, 0, 0) && !DjPlace(m, n, 0x77, 0x10, 0, 1));
    CHECK(DjPlace(m, n, 0, 1, 1, 0) == DJ_PRACTICE && DjPlace(m, n, 0x77, 0x10, 1, 0) == (DJ_PRACTICE | DJ_LESSON) && DjPlace(m, n, 0x6E65, 0xDF, 0, 1) == (DJ_DOJO | DJ_LESSON));
}
static DjEnt g_e[DJ_ENTS];
static void Enemies(void) {
    const DjOwn none = {0, 0, 100}, inf = {1, 1, 100}, lvl = {1, 0, 50}, plain = {1, 0, 100};
    uint64_t out = 0;
    DjEnt* a = DjSee(g_e, 0x1000, 7, 0x2000);
    CHECK(a && DjSee(g_e, 0x1000, 7, 0x2000) == a && DjByHp(g_e, 0x2038) == a && !DjByHp(g_e, 0x2000) && !DjByHp(g_e, 0));
    int wrote = 0; for (int i = 0; i < 20; ++i) if (DjStart(a, &none, 50, 0, 1000, 1000, &out)) { ++wrote; CHECK(out == 500 && i == DJ_SETTLE); }
    CHECK(wrote == 1);
    DjEnt* b = DjSee(g_e, 0x1000, 8, 0x2000); CHECK(b && !b->started);  // same address, another enemy
    b->started = 1; b = DjSee(g_e, 0x1000, 8, 0x3000); CHECK(b && !b->started && !DjByHp(g_e, 0x2038));
    DjSweep(g_e); CHECK(DjByHp(g_e, 0x3038) == b); DjSweep(g_e); CHECK(!DjByHp(g_e, 0x3038));  // not seen in a scan = gone
    for (int i = 0; i < DJ_ENTS; ++i) CHECK(DjSee(g_e, 0x10000 + 16 * i, 1, 0x90000 + 0x1000 * i) != 0);
    CHECK(!DjSee(g_e, 0x5, 1, 0x6));
    DjEnt s;
#define START(own, pct, win, cur) (memset(&s, 0, sizeof s), s.max = 1000, s.settle = DJ_SETTLE, DjStart(&s, own, pct, win, cur, 1000, &out))
    CHECK(START(&none, 50, 0, 1000) && START(&plain, 50, 0, 1000) && !START(&none, 50, 0, 400) && !START(&none, 100, 0, 1000));
    CHECK(!START(&none, 50, 1, 1000) && !s.started && !START(&inf, 50, 0, 1000) && !START(&lvl, 20, 0, 1000) && !START(&none, 50, 0, 0));
    CHECK(DjNoDie(1, DJ_DOJO, &none, 0) && !DjNoDie(0, DJ_DOJO, &none, 0) && !DjNoDie(1, 0, &none, 0) && !DjNoDie(1, DJ_DOJO | DJ_LESSON, &none, 0) && !DjNoDie(1, DJ_PRACTICE | DJ_LESSON, &none, 0));
    CHECK(!DjNoDie(1, DJ_DOJO, &none, 1) && !DjNoDie(1, DJ_DOJO, &inf, 0) && DjNoDie(1, DJ_DOJO, &lvl, 0));
    memset(&s, 0, sizeof s);
    CHECK(!DjRefill(&s, 1, &none, 100, 2000, 0, 1000, 1000, &out) && !DjRefill(&s, 1, &none, 100, 2000, 100, 300, 1000, &out) && !DjRefill(&s, 1, &none, 100, 2000, 2099, 300, 1000, &out));
    CHECK(DjRefill(&s, 1, &none, 100, 2000, 2100, 300, 1000, &out) && out == 1000);
    CHECK(DjRefill(&s, 1, &none, 80, 2000, 2200, 300, 1000, &out) && out == 800 && DjRefill(&s, 1, &lvl, 80, 2000, 2300, 300, 1000, &out) && out == 500);
    CHECK(!DjRefill(&s, 0, &none, 80, 2000, 2400, 300, 1000, &out) && !DjRefill(&s, 1, &none, 80, 0, 2500, 0, 1000, &out));
    CHECK(DjFloor(0, 0) == 1 && DjFloor(1, 0) == 2 && DjFloor(1, 100) == 101);
}
static void Shipped(const char* path) {
    static char text[1 << 20]; FILE* f = fopen(path, "rb");
    CHECK(f != 0); if (!f) return;
    text[fread(text, 1, sizeof text - 1, f)] = 0; fclose(f);
    DjMission m[32]; const int n = DjParse(text, m, 32); int dojo = 0, lesson = 0;
    for (int i = 0; i < n; ++i) { dojo += m[i].dojo; lesson += m[i].dojo && m[i].lesson; CHECK(!m[i].dojo || m[i].world == 0xDF); }
    CHECK(dojo == 9 && lesson == 4);
    CHECK(DjPlace(m, n, 0x6E65, 0xDF, 0, 0) == DJ_DOJO && DjPlace(m, n, 0xD759, 0xDF, 0, 0) == (DJ_DOJO | DJ_LESSON) && !DjPlace(m, n, 0xC1D9, 0xDF, 0, 0));
}
int main(int argc, char** argv) {
    Settings(); Damage(); Who(); Where(); Enemies();
    if (argc > 1) Shipped(argv[1]);
    printf("dojo_calc_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
