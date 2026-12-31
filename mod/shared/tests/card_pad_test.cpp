// card_pad_test.cpp - shared/card_pad_calc.h with the menu's lease (shared/mask_lease_calc.h): what the game gets of the pad while a
// result card is up, from the end of one fight into the next. No game.
#include <cstdio>
#include "../card_pad_calc.h"
#include "../mask_lease_calc.h"
static int checks, fails;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static const uint16_t A = 0x1000, X = 0x4000, LEFT = 0x0004;

// A card as Style Meter and Boss Rush run it: one look every 33 ms, and the game reads the pad in between.
struct Sim {
    N3CardFightNow s = {};
    N3CardPad p;
    N3CardState cs;
    masklease::Leases l;
    uint16_t held = 0, pad = 0, game = 0, card = 0;
    double now = 100000, t0 = now;
    bool up = true, closed = false;
    explicit Sim(int boss = 0) { s.known = 1; s.starts = 3; s.hits = 40; s.boss = s.hud = boss; N3CardPadOpen(&p); N3CardOpen(&cs, now); }
    void Tick() {
        now += 33;
        s.held = pad != 0;
        N3CardPadStep(&p, &s, now, t0);
        const int hide = N3CardPadHides(&p, &s, up && !closed);
        masklease::Set(l, "card", hide ? N3CARD_PAD_MINE : 0, hide ? 300 : 0, (uint64_t)now);
        card = N3CardPadFor(&p, pad);
        if (N3CardPoll(&cs, now, up, card & A)) closed = true;
        game = (uint16_t)(pad & ~masklease::Hide(masklease::Active(l, (uint64_t)now), pad, held));
    }
    void Run(double ms, uint16_t b = 0) { pad = b; for (const double e = now + ms; now < e;) Tick(); }
    uint16_t Press(uint16_t b) { Run(66); pad = b; Tick(); Tick(); const uint16_t g = game; Run(66); return g; }  // what the game got
};

int main() {
    {   // no fight: A closes the card and the game never sees it, not even while it is held on
        Sim c; c.Run(2000);
        CHECK(c.Press(LEFT) == 0 && !c.closed);
        c.pad = A; c.Tick(); CHECK(c.closed && c.game == 0);
        c.Run(500, A); CHECK(c.game == 0);
        CHECK(c.Press(A) == A);
    }
    {   // open card, fight starts, A reaches the game; the card ignores it and is still there; after the fight A closes it
        Sim c; c.Run(2000); CHECK(c.Press(LEFT | X) == X && !c.closed);
        ++c.s.starts; c.s.boss = c.s.hud = 1; c.Tick();
        CHECK(c.p.why == N3CARD_FIGHT && c.Press(A) == A && c.Press(LEFT) == LEFT && !c.closed && c.card == 0);
        c.Run(60000); CHECK(c.Press(A) == A && !c.closed);  // a long look at each other: the boss still stands
        ++c.s.hits; c.Run(100); c.s.boss = c.s.hud = 0;
        c.Run(3000); CHECK(c.Press(A) == A && !c.closed);  // just won
        c.Run(6000, A); CHECK(!c.closed);                    // A held from the fight into the calm closes nothing
        CHECK(c.Press(A) == A && c.closed);                  // given back stays given back: the game gets this one too
    }
    {   // a boss that a mod brings has no boss bar event: one more stands than before
        Sim c; c.Run(1000); c.s.boss = 1; c.Tick(); CHECK(c.p.why == N3CARD_FIGHT && c.Press(A) == A);
    }
    {   // the caller knows it first (a gauntlet: the next boss was hit, that is why the card came up)
        Sim c(1); c.s.own = 1; c.Tick(); CHECK(c.p.why == N3CARD_FIGHT && c.Press(A) == A && !c.closed);
    }
    {   // a hit, an attack, a dodge, each alone
        Sim h; h.Run(200); ++h.s.hits; h.Tick(); CHECK(h.p.why == N3CARD_HIT && h.Press(A) == A && !h.closed);
        Sim a; a.Run(2000); a.s.attack = 1; a.Tick(); a.s.attack = 0; CHECK(a.p.why == N3CARD_ATTACK && a.Press(A) == A);
        Sim d; d.Run(2000); d.s.dodge = 1; d.Tick(); d.s.dodge = 0; CHECK(d.p.why == N3CARD_DODGE && d.Press(LEFT) == LEFT);
        CHECK(d.p.fight == 0);  // a swing in the empty air is no fight: A still closes the card
        CHECK(d.Press(A) == A && d.closed);
    }
    {   // what still belongs to the old fight: its bosses standing (a lost fight) or falling, its last combo, a button held on
        Sim c(2); c.s.attack = 1; c.Run(1500, X); CHECK(!c.p.why && c.game == X);
        c.s.attack = 0; c.Run(200, X); c.s.attack = 1; c.Run(300, X); CHECK(!c.p.why);     // the combo's next swing
        c.s.boss = c.s.hud = 1; c.Run(100, X); c.s.boss = c.s.hud = 0; c.Run(100, X); CHECK(!c.p.why);
        c.s.attack = 0; c.Run(3000, X); c.s.attack = 1; c.Run(100, X); CHECK(!c.p.why);    // a charged blow let go late
        c.s.attack = 0; c.Run(700); CHECK(!c.p.why && c.Press(A) == 0 && c.closed);
        Sim m; m.Run(400); m.s.dodge = 1; m.Run(200); m.s.dodge = 0; m.Run(300); CHECK(!m.p.why);  // before the card listens at all
        // a hit that reaches nobody alive is not counted by card_fight.h: hits stays as it was, and nothing happens
        Sim n; n.Run(5000); CHECK(!n.p.why && n.Press(A) == 0);
    }
    {   // A is down when the game gets it back: no half press, the next one is whole
        Sim c; c.Run(500, A); CHECK(c.game == 0); ++c.s.hits; c.Run(400, A); CHECK(c.p.why && c.game == 0);
        CHECK(c.Press(A) == A && !c.closed);
    }
    {   // tools missing: nothing is hidden, the card works as before; a menu or a loading screen over it: nothing is hidden either
        Sim c; c.s.known = 0; c.Run(2000); CHECK(c.Press(A) == A && c.closed);
        Sim g; g.s.known = 0; g.Run(2000); g.s.known = 1; g.Run(66); CHECK(g.Press(LEFT) == 0);  // they come up later
        Sim u; u.Run(1000); u.up = false; u.Tick(); CHECK(u.Press(A) == A && !u.closed);
        ++u.s.starts; u.Run(100); u.up = true; u.Tick(); CHECK(u.p.why == N3CARD_FIGHT && u.Press(A) == A);  // the fight began behind it
    }
    {   // a new card starts over
        Sim c; c.Run(1000); ++c.s.hits; c.Tick(); CHECK(c.p.why); N3CardPadOpen(&c.p); c.Run(9000); CHECK(!c.p.why && c.Press(LEFT) == 0);
    }
    printf("card pad: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
