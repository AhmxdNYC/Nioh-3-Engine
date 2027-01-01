// script_guard_test.c - nothing we swap, remove or add may hold up a mission (user 2026-12-31: "Never let this happen"). What the game's scripts, bases and groups depend on: script_ids_gen.h (tools/gen_script_ids.py).
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
#include "../../ai/ambush_site.h"
#include "../../ai/boss_swap.h"
#include "../../ai/jailer.h"
#include "../../ai/grudge.h"
#include "../../ai/field_boss.h"
#include "../../ai/empty_ground.h"
#include "script_ids_gen.h"
static int fails;
#define CK(c, ...) do { if (!(c)) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); ++fails; } } while (0)
static int Si(uint32_t pid) { for (int i = 0; i < SI_N; ++i) if (kSi[i].pid == pid) return kSi[i].k; return 0; }
static int Group(uint32_t g) { for (int i = 0; i < SI_NGROUP; ++i) if (kSiGroup[i] == g) return 1; return 0; }
static int BadSwap(uint32_t pid) { return (Si(pid) & SI_BODY) != 0; }   // a script plays something on him that was made for the game's own
static int BadGone(uint32_t pid) { return Si(pid) != 0; }               // a script waits for him, or a base counts him: he would never count as dead
int main(void) {
    int named = 0; for (int i = 1; i < SI_N; ++i) CK(kSi[i - 1].pid < kSi[i].pid, "the table is not sorted at %d", i);
    CK(SI_N > 1500 && SI_NGROUP > 100, "the table is too small: %d, %d", SI_N, SI_NGROUP);
    // the guard itself: these were wrong until 2026-12-31 and must be caught
    CK(BadGone(90105) && BadGone(94677) && BadGone(99005) && !BadSwap(99263), "A Fiery Invasion is not guarded"); CK(BadSwap(9020605) && BadSwap(79531) && BadSwap(8058454) && !BadSwap(576933) && !BadSwap(5), "the scenes are not guarded");
    for (int i = 0; i < GR_N; ++i) { if (kGrudge[i].now) CK(!BadSwap(kGrudge[i].pid), "Grudge Spirit %u is swapped, but a script acts on him", kGrudge[i].pid); else CK(!BadGone(kGrudge[i].pid), "Grudge Spirit %u is removed, but a script or a base waits for him", kGrudge[i].pid); named += Si(kGrudge[i].pid) != 0; }
    for (int i = 0; i < JO_N; ++i) { CK(!BadSwap(kJo[i].pid), "Jailer Oni %u is swapped, but a script acts on him", kJo[i].pid); CK(kJo[i].now, "Jailer Oni %u gets nobody", kJo[i].pid); named += Si(kJo[i].pid) != 0; }
    for (int i = 0; i < BS_N; ++i) { CK(!BadSwap(kBs[i].pid), "boss %u is swapped, but a script acts on him", kBs[i].pid); CK(kBs[i].now, "boss %u gets nobody", kBs[i].pid); named += Si(kBs[i].pid) != 0; }
    for (int i = 0; i < BSM_N; ++i) CK(!BadSwap(kBsMate[i].r.pid), "%u beside a swapped boss is swapped, but a script acts on him", kBsMate[i].r.pid);
    // whoever we add has no placement of the game; his group is a number under our own name in the summon service. Kept apart from the game's numbers all the same
    for (uint32_t g = 1; g <= FB_ALL + sizeof kFbWith / sizeof *kFbWith; ++g) CK(!Group(g), "group %u of an added boss is one the game counts", g);
    for (uint32_t g = 1; g <= EG_N; ++g) CK(!Group(g), "group %u of the empty ground is one the game counts", g);
    CK(strlen(FB_TAG) > 0 && strlen(EG_TAG) > 0 && strcmp(FB_TAG, EG_TAG), "the added ones have no name of their own");
    printf("%d swaps, %d of them named by a script or a base (only waits, all by the id they keep); %d failed\n", JO_N + BS_N + GR_N, named, fails); return fails != 0;
}
