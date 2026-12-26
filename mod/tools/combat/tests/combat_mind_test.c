// combat_mind_test.c - the service "runmind": leases, owners, bad numbers, who can play the enemies (combat_mind_calc.h).
#include <stdio.h>
#include "../combat_mind_calc.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    static MnState s; N3RunMind m = {sizeof m, 1, 3, 4, 100}, o = {sizeof o, 0, 0, 0, 0};
    CK(!MnGet(&s, &o, 1000) && MnNow(&s, 1000) == N3RM_NONE);
    CK(!MnWant(&s, 0, &m, 1000) && !MnWant(&s, "", &m, 1000) && MnWant(&s, "Roguelike", &m, 1000));
    CK(MnGet(&s, &o, 3999) && o.on == 1 && o.attackers == 3 && o.attackersBig == 4 && o.ratePct == 100 && !MnGet(&s, &o, 4000));   // 3 s without a word
    CK(MnWant(&s, "Roguelike", &m, 5000) && !MnWant(&s, "Other", &m, 6000) && !MnWant(&s, "Other", 0, 6000) && MnGet(&s, &o, 6000) && MnWant(&s, "Other", &m, 9000));
    CK(MnWant(&s, "Other", 0, 9100) && !MnGet(&s, &o, 9100));
    N3RunMind b = m; b.attackers = 0; CK(!MnWant(&s, "R", &b, 9200)); b = m; b.attackersBig = 2; CK(!MnWant(&s, "R", &b, 9200)); b = m; b.attackersBig = 9; CK(!MnWant(&s, "R", &b, 9200));
    b = m; b.ratePct = 49; CK(!MnWant(&s, "R", &b, 9200)); b = m; b.size = 8; CK(!MnWant(&s, "R", &b, 9200) && !MnGet(&s, &o, 9200));
    MnWant(&s, "R", &m, 9300); struct { uint32_t size; int32_t on, guard; } small = {8, 0, 77}; CK(MnGet(&s, (N3RunMind*)&small, 9300) && small.on == 1 && small.guard == 77); small.size = 4; CK(!MnGet(&s, (N3RunMind*)&small, 9300));
    CK(MnHere(&s, "EnemyAI", N3RM_READY, 10000) && MnNow(&s, 12999) == N3RM_READY && MnNow(&s, 13000) == N3RM_NONE && MnHere(&s, "EnemyAI", N3RM_RUNS, 13000) && MnNow(&s, 13001) == N3RM_RUNS);
    CK(!MnHere(&s, "EnemyAI", 3, 13000) && !MnHere(&s, 0, 1, 13000) && MnHere(&s, "EnemyAI", N3RM_CANNOT, 13000) && MnNow(&s, 9999999) == N3RM_CANNOT);
    CK(MnFresh(5000, 4990));   // renewed a moment after `now` was read
    printf(fails ? "combat_mind_test: %d FAILED\n" : "combat_mind_test: OK\n", fails); return fails != 0;
}
