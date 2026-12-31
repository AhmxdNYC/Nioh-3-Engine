// area_punish_test.c - martial arts that clear a group (ai/area_punish.h, area_moves_gen.h): the list, the timing of the four answers.
#include <stdio.h>
#include <string.h>
#include "../../ai/area_punish.h"
static int fails;
#define CK(c) do { if (!(c)) { if (++fails < 20) printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static int Area(const char* n) { for (int i = 0; i < GC_MOVES; ++i) if (!strcmp(kGcMove[i].name, n)) return i + 1; return 0; }
int main(void) {
    int used[GC_MOVES + 1] = {0}, hits[GC_MOVES + 1] = {0}, own = 0; for (int i = 0; i < GC_ACTS; ++i) { const GcAct* r = &kGcAct[i]; CK(GcFind(r->skill, r->act) == r); if (i) CK(((uint32_t)r[-1].skill << 16 | r[-1].act) < ((uint32_t)r->skill << 16 | r->act));
        CK(r->first == GC_NOHIT || r->last > r->first); if (r->area == GC_OWN) ++own; else { CK(r->area <= GC_MOVES); ++used[r->area]; hits[r->area] += r->first != GC_NOHIT; } }
    CK(own > 20); for (int i = 1; i <= GC_MOVES; ++i) CK(used[i] && hits[i] && kGcMove[i - 1].reach >= 300 && kGcMove[i - 1].reach <= 700); CK(!GcFind(0x5766, 0x1234) && !GcFind(0, 0) && !GcFind(0xFFFF, 0xFFFF));
    // Twisting Spear: 143 frames of wind-up, armour from 20 to 50; let go early it goes on at frame 120
    const GcAct* t = GcFind(0x5766, 0x6319); CK(t && t->area == Area("Twisting Spear") && t->first == 143 && t->a0 == 20 && t->a1 == 50); const GcAct* e = GcFind(0x5766, 0x631A); CK(e && e->off == 120);
    if (t && e) { CK(GcStab(t, 0, 15, 100) == 1 && GcStab(t, 10, 15, 100) == 0 && GcStab(t, 30, 15, 100) == 0 && GcStab(t, 36, 15, 100) == 0 && GcStab(t, 39, 15, 100) == 1 && GcStab(t, 120, 15, 100) == 1 && GcStab(t, 126, 15, 100) == -1 && GcStab(t, 24, 15, 200) == 1);
        CK(GcRoom(t, 0, 100) == 45 && GcRoom(t, 129, 100) >= 9 && GcRoom(t, 129, 100) <= 10 && GcRoom(t, 129, 200) <= 5); CK(!GcLeave(t, 60, 100) && GcLeave(t, 120, 100) && !GcLeave(t, 142, 100) && !GcOver(t, 150) && GcOver(t, 156));
        CK(GcFrame(e, 1, 5) == 125.0f && GcFrame(e, 120, 125) == 125.0f && GcFrame(t, 0, 5) == 5.0f); CK(!GcAnswer(t, 143, 15, 0, 100) && GcAnswer(t, 149, 15, 0, 100) && !GcAnswer(t, 149, 15, 1, 100) && GcAnswer(t, 157, 15, 1, 100)); }
    // a wind-up without a hit (Rumbling Earth): a stab at any time, nobody leaves yet; armour to the end of an act: never
    const GcAct* w = GcFind(0x7D80, 0x62D1); CK(w && w->first == GC_NOHIT && GcStab(w, 5, 20, 100) == 1 && !GcLeave(w, 5, 100) && !GcOver(w, 200) && GcRoom(w, 5, 100) == 45); const GcAct* h = GcFind(0x7D80, 0x62D4); CK(h && GcStab(h, 40, 10, 100) == -1);
    // a long one is left while it runs
    const GcAct* b = GcFind(0xB162, 0x6334); CK(b && b->area == Area("Windswept") && GcLeave(b, 40, 100) && !GcLeave(b, 100, 100));
    CK(GcOff("Windstorm, twisting spear ,Tornado", "Twisting Spear") && GcOff("Tornado", "Tornado") && !GcOff("Tornado Edge", "Tornado") && !GcOff("", "Tornado") && !GcOff("Torn", "Tornado") && GcOff("bear's bane", "Bear's Bane"));
    printf("area_punish_test: %d acts, %d arts that clear groups, %d failed\n", GC_ACTS, GC_MOVES, fails); return fails != 0; }
