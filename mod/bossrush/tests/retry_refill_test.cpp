// retry_refill_test.cpp - a match after a death: everything back once, before the fight (bossrush/one/retry_refill_calc.h). Built and run by build.bat.
#include <cstdio>
#include "../one/retry_refill_calc.h"
using namespace retry;
static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
struct World {
    Run r; In i; uint64_t t = 1000;
    int gave = 0, tries = 0, late = 0, on = 0;
    bool can = true;
    World() { i.known = i.match = i.may = true; i.deaths = 4; i.fights = 9; Go(100); }
    void Go(int ms) {
        for (int e = 0; e < ms; e += 16, t += 16) {
            const Do d = Tick(r, i, t);
            late += d == kLate; on += d == kFightOn;
            if (d == kGive) { ++tries; gave += can; Given(r, can); }
        }
    }
    void Die(int ms = 6000) { ++i.deaths; Go(ms); }
    void Load(int ms = 3700) { i.loading = true; i.may = false; Go(ms); i.loading = false; i.may = true; }
};
int main() {
    {   // as seen in the game: death, 6 s, load, 7 s in the arena, a load for the intro, the fight; three times
        World w; w.Go(30000); CHECK(!w.tries);
        for (int k = 1; k <= 3; ++k) {
            w.Die(); CHECK(w.gave == k - 1); w.Load(); w.Go(16); CHECK(w.gave == k);  // at once
            w.Go(7000); w.Load(2800); ++w.i.fights; w.Go(30000); CHECK(w.gave == k && w.tries == k && !w.late && !w.on);
        }
    }
    {   // loads without a death (the intro, a cut in the fight) and a new match give nothing
        World w; w.Load(); w.Go(9000); w.i.match = false; w.Go(100); w.Load(); w.i.match = true; w.Go(9000); CHECK(!w.tries); }
    {   // the load leads right into the fight: the first try is still his; not possible then = never later in it
        World w; w.Die(); w.i.loading = true; w.Go(3000); ++w.i.fights; w.i.loading = false; w.Go(16); CHECK(w.gave == 1);
        World v; v.can = false; v.Die(); v.i.loading = true; v.Go(3000); ++v.i.fights; v.i.loading = false; v.Go(16); v.can = true; v.Go(9000); CHECK(v.tries == 1 && !v.gave && v.on == 1);
    }
    {   // it is refused at first: again a little later; the fight begins, or 5 s: given up
        World w; w.can = false; w.Die(); w.Load(); w.Go(1000); CHECK(w.tries >= 3 && w.tries <= 5); w.can = true; w.Go(300); CHECK(w.gave == 1); w.Go(9000); CHECK(w.gave == 1);
        World f; f.can = false; f.Die(); f.Load(); f.Go(1000); ++f.i.fights; f.can = true; f.Go(9000); CHECK(!f.gave && f.on == 1);
        World s; s.can = false; s.Die(); s.Load(); s.Go(1000); s.i.waves = true; s.can = true; s.Go(9000); CHECK(!s.gave && s.on == 1);  // a scroll's wave
        World l; l.can = false; l.Die(); l.Load(); l.Go(6000); l.can = true; l.Go(9000); CHECK(!l.gave && l.late == 1);
    }
    {   // he dies again while it still tries: one refill, after the second load
        World w; w.can = false; w.Die(); w.Load(); w.Go(1000); w.can = true; w.Die(); CHECK(!w.gave); w.Load(); w.Go(9000); CHECK(w.gave == 1);
        World d; d.Die(500); d.Die(500); d.Load(); d.Go(9000); CHECK(d.gave == 1);  // counted twice
    }
    {   // he leaves instead, or the match ends: nothing at home
        World w; w.Die(); w.i.loading = true; w.Go(3000); w.i.loading = false; w.i.match = false; w.Go(3000); w.i.match = true; w.Go(9000); CHECK(!w.tries);
        World o; o.Die(1000); o.i.match = false; o.Go(100); o.i.match = true; o.Load(); o.Go(9000); CHECK(!o.tries);
    }
    {   // a death that is not in a match; one with no load after it (he goes on in the same fight), then a load of the fight itself
        World w; w.i.match = false; w.Die(); w.Load(); w.i.match = true; w.Go(9000); CHECK(!w.tries);
        World n; n.Die(21000); n.Load(); n.Go(9000); CHECK(!n.tries);
    }
    {   // online or no player yet: not asked at all; the state cannot be read for a moment: it waits; the Bosses tool comes later with its count
        World w; w.Die(); w.Load(); w.i.may = false; w.Go(9000); CHECK(!w.tries && w.late == 1);
        World u; u.Die(); u.i.known = false; u.Go(500); u.i.known = true; u.Load(); u.i.known = false; u.i.match = false; u.Go(300); u.i.known = u.i.match = true; u.Go(500); CHECK(u.gave == 1);
        World b; b.i.deaths = 0; b.Go(100); b.Load(); b.Go(9000); CHECK(!b.tries);
    }
    printf("retry_refill_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
