// rush_picks_build_test.cpp - Boss Rush "Run picks", the cards that look at how the player fights (common/run_cards_build_calc.h): weapon in hand, moves,
// Martial Arts, stances, styles, Signatures, the merged cards; and the style that is held in a fight and always given back.
#include <cstdio>
#include <cstring>
#include "common/tests/boss_run_ident.h"
#include "common/boss_run/bossrush_picks_calc.h"

static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace brush;
static PickFx Fx(std::initializer_list<const char*> keys) { PickRun p; PickStart(p, true, 1); for (const char* k : keys) { const int i = PickIndex(k); CHECK(i >= 0); ++p.taken[i]; } return PickSum(p, 1); }
struct Fight {  // a fight as the game thread runs it
    PickFx f; PickMood m; double t = 0;
    explicit Fight(const PickFx& x) : f(x) { PickMoodFight(m, 1, 1); Hand(0, 0, 1); Wait(3000); }
    void Hand(int style, int place, int weapon, int stance = 0) { PickOnHand(m.play, style, place, weapon, stance); }
    void Wait(int ms) { PickOnTime(m, ms); }
    int Act(uint32_t act, int skill = -1, bool art = false, bool core = false) { return PickOnAct(m.play, f.b, act, t += 100, skill, art, core); }
    int Pct() { return PickDealtNow(f, m, true); }
    int Taken() { return PickTakenNow(f, m, true); }
    int Hit(uint64_t left = 90, bool own = true) { PickBeforeHit(m.play, own); const int p = Pct(); PickOnHitBoss(m, f, left, 100); return p; }  // % this hit deals
    void Hurt() { PickOnHitMe(m, f, 90, 100); }
    std::string Note(const char* k) { return PickNote(k, f, m); }
};

int main() {
    {   // no card: whatever the player does, every hit is 100 %
        Fight a{PickFx{}};
        for (int i = 0; i < 200; ++i) {
            a.Hand(i / 7 % 2, i / 3 % 2, i % 16, i % 3); CHECK(!a.Act((uint32_t)(i % 5 + 1), i % 4, i % 3 == 0, i % 11 == 0));
            CHECK(a.Hit(i > 100 ? 40 : 90) == 100 && a.Taken() == 100 && PickBuildKi(a.f.b, a.m.play) == 100 && !PickBuildSpeed(a.f.b, a.m.play) && PickBuildRegen(a.f.b, a.m.play, 5) == 100 && !PickBuildHeal(a.f.b, a.m.play));
            a.Wait(700); if (i % 9 == 0) a.Hurt();
        }
    }
    {   // Twin Souls: the one on the back charges, 20 s for all of it, 8 s to use it
        Fight a{Fx({"twinsouls"})};
        CHECK(a.Pct() == 100); a.Wait(7000); CHECK(a.Note("twinsouls") == "other weapon 50%"); a.Hand(0, 1, 2); CHECK(a.Pct() == 150);
        a.Wait(7999); CHECK(a.Pct() == 150); a.Wait(1); CHECK(a.Pct() == 100);
        a.Wait(60000); a.Hand(0, 0, 1); CHECK(a.Pct() == 200 && a.Note("twinsouls") == "+100%, 8 s"); a.Hand(0, 1, 2); CHECK(a.Pct() == 100);
    }
    {   // Sworn Blade: grows with wins, a swap takes it all; the first seconds of a fight (a style that is put right) do not count
        PickRun p; PickStart(p, true, 1); ++p.taken[PickIndex("married")]; PickWon(p, 0, 300000); PickWon(p, 1, 300000);
        Fight a{PickSum(p, 2)}; CHECK(a.Pct() == 124 && a.Note("married") == "+24%");
        CHECK(!PickSettle(p, a.m, 1)); a.Hand(1, 0, 9); CHECK(a.Pct() == 100 && PickSettle(p, a.m, 1) == 4 && !p.wed && !PickSettle(p, a.m, 1));
        PickWon(p, 1, 300000); CHECK(!p.wed); PickWon(p, 2, 300000); CHECK(p.wed == 1);
        PickMood m; PickMoodFight(m, 1, 3); PickOnHand(m.play, 0, 0, 1, 0); PickOnTime(m, 1000); PickOnHand(m.play, 1, 0, 9, 8); CHECK(!m.play.swapped && !PickSettle(p, m, 3));
        PickMoodFight(m, 1, 4); PickOnTime(m, 5000); PickOnHand(m.play, 0, 0, 1, 0); CHECK(!m.play.swapped);  // the weapon he comes in with
    }
    {   // a swap inside one style counts as well, and a card of a weapon type only for the one in hand
        PickRun p; PickStart(p, true, 1); ++p.taken[PickIndex("married")]; PickWon(p, 0, 300000); Fight a{PickSum(p, 1)}; CHECK(a.Pct() == 112); a.Hand(0, 1, 5); CHECK(a.Pct() == 100 && PickSettle(p, a.m, 1) == 4 && !p.wed);
        PickBuildFx f; f.sig[4] = 1; PickPlay y; y.weapon = 4; CHECK(PickSigOf(f, y, 4) == 1 && !PickSigOf(f, y, 5)); PickOnHand(y, 0, 1, 5, 0); CHECK(!PickSigOf(f, y, 4));
    }
    {   // Dull Edge: each hit takes 4 %, 8 s on the back make it sharp
        Fight a{Fx({"dulledge"})};
        CHECK(a.Hit() == 140 && a.Hit() == 136); for (int i = 0; i < 60; ++i) a.Hit();
        CHECK(a.Pct() == 40); a.Hand(0, 1, 2); CHECK(a.Pct() == 140); a.Wait(7000); a.Hand(0, 0, 1); CHECK(a.Pct() == 40);
        a.Hand(0, 1, 2); a.Wait(8000); a.Hand(0, 0, 1); CHECK(a.Pct() == 140 && a.Note("dulledge") == "+40%");
    }
    {   // Numb Hands: once a fight, at half health, for that weapon and 20 s
        Fight a{Fx({"numbhands"})};
        a.Hit(51); CHECK(a.Pct() == 100); a.Hit(50); CHECK(a.Pct() == 10 && a.Note("numbhands") == "numb, 20 s"); a.Hand(0, 1, 2); CHECK(a.Pct() == 100 && a.Note("numbhands") == "this one works, 20 s");
        a.Hand(0, 0, 1); a.Wait(19999); CHECK(a.Pct() == 10); a.Wait(1); CHECK(a.Pct() == 100); a.Hit(20); CHECK(a.Pct() == 100);
    }
    {   // Never Twice, Thousand Cuts: a move counts once, however often it hits; hits that are not of the player's body do nothing
        Fight a{Fx({"nevertwice"})};
        for (uint32_t i = 1; i <= 8; ++i) { a.Act(i); const int want = 100 + 15 * (i > 6 ? 6 : (int)i); CHECK(a.Hit() == want && a.Hit() == want && a.Hit(90, false) == 100); }
        a.Act(8); CHECK(a.Hit() == 50 && a.Note("nevertwice") == "repeated"); a.Act(3); CHECK(a.Hit() == 115); a.Act(8); CHECK(a.Hit() == 50);
        a.Act(20); a.Act(21); CHECK(a.Hit() == 115);  // a swing at the air is no move
        a.Hand(0, 1, 2); a.Act(21); CHECK(a.Hit() == 130);  // the same number, another weapon
        Fight b{Fx({"thousandcuts"})};
        for (int i = 0; i < 12; ++i) { b.Act(5); CHECK(b.Hit() == 100 + 25 * (i > 8 ? 8 : i)); }
        b.Act(6); CHECK(b.Hit() == 100); b.Act(5); CHECK(b.Hit() == 100); b.Act(5); CHECK(b.Hit() == 125);
    }
    {   // Blood Arts, Forbidden Art: which one is forbidden is settled when the fight starts
        Fight a{Fx({"bloodarts"})};
        CHECK(a.Act(1, 77, true) == 50 && a.Hit() == 200 && !a.Act(2) && a.Hit() == 100); CHECK(!PickOnAct(a.m.play, a.f.b, 2, a.t, -1, true, false));  // still the same action
        for (int i = 0; i < 3; ++i) a.Act(1, 88, true);
        CHECK(a.m.play.banned == -1 && a.m.play.habit.arts == 4);
        a.f = Fx({"forbiddenart"}); a.Act(1, 88, true); CHECK(a.Hit() == 140 && a.Note("forbiddenart") == "none yet");
        PickMoodFight(a.m, 1, 2); CHECK(a.m.play.banned == 88); a.Act(1, 88, true); CHECK(a.Hit() == 10); a.Act(1, 77, true); CHECK(a.Hit() == 140); a.Act(2); CHECK(a.Hit() == 140 && a.Hit(90, false) == 140);
        PickMoodFight(a.m, 2, 0); CHECK(a.m.play.banned == -1 && !a.m.play.habit.arts);  // another run
    }
    {   // Three Masks: each fight gives every stance one of the three, all six ways come up, nothing in the Ninja style
        PickRun p; PickStart(p, true, 9); ++p.taken[PickIndex("threemasks")]; int seen = 0;
        for (int fight = 0; fight < 60; ++fight) {
            const PickFx f = PickSum(p, fight); PickPlay q; int sum = 0;
            for (q.stance = 0; q.stance < 3; ++q.stance) { const int m = PickMaskNow(f.b, q, f.seed); sum += 1 << m; if (!q.stance) seen |= 1 << m; CHECK(PickBuildDealt(f.b, q, f.seed, 0) == (m == 0 ? 150 : 100) && PickBuildTaken(f.b, q, f.seed, 0) == (m == 1 ? 50 : 100) && PickBuildRegen(f.b, q, f.seed) == (m == 2 ? 200 : 100)); }
            CHECK(sum == 7); q.stance = 8; CHECK(PickMaskNow(f.b, q, f.seed) == -1);
        }
        CHECK(seen == 7);
    }
    {   // Hungry Core, Endless Pouch
        Fight a{Fx({"hungrycore"})};
        CHECK(a.Act(9, -1, false, true) == 80 && a.Pct() == 150); a.Wait(19999); CHECK(a.Pct() == 150); a.Wait(1); CHECK(a.Pct() == 100);
        Fight b{Fx({"endlesspouch"})}; b.Act(3); CHECK(b.Hit() == 70 && b.Hit(90, false) == 100);
    }
    {   // the vows count in their own style only; Restless always
        Fight a{Fx({"roninsvow"})}, b{Fx({"shadowsvow"})}, c{Fx({"restless"})}, d{Fx({"lastsamurai", "tides", "tides"})};
        CHECK(a.Pct() == 160 && b.Pct() == 100 && c.Pct() == 135 && c.Note("restless") == "flips in 17 s"); a.Hand(1, 0, 9); b.Hand(1, 0, 9); CHECK(a.Pct() == 100 && b.Pct() == 160);
        d.f.tides = 0; CHECK(d.Pct() == 180); d.Hand(1, 0, 9); CHECK(d.Pct() == 100);
    }
    {   // Eclipse, Whirlwind
        Fight a{Fx({"eclipse"})}; CHECK(a.Pct() == 250 && a.Taken() == 50); a.Wait(9000); CHECK(a.Pct() == 50 && a.Taken() == 250 && a.Note("eclipse") == "the boss's, 12 s"); a.Wait(12000); CHECK(a.Pct() == 250);
        Fight b{Fx({"whirlwind"})}; for (uint32_t i = 1; i < 9; ++i) { b.Act(i); CHECK(b.Hit() == 100 + 20 * (i > 6 ? 6 : (int)i)); }
        b.Act(8); CHECK(b.Hit() == 100); b.Wait(60000); b.Hand(0, 1, 2); b.Act(50); CHECK(b.Pct() == 250);
    }
    {   // Signatures: only with their own weapon in hand
        auto with = [](const char* k, int w) { Fight a{Fx({k})}; a.Hand(w > 7, 0, w); return a; };
        for (int i = 0; i < PickCount(); ++i) if (PickAt(i).weapon >= 0) {
            Fight a = with(PickAt(i).key, (PickAt(i).weapon + 1) % 16); a.m.play.myHp = 20; a.m.half = true;
            for (int k = 0; k < 20; ++k) { a.Act((uint32_t)k + 1); CHECK(a.Hit(10) == 100 && a.Taken() == 100 && PickBuildKi(a.f.b, a.m.play) == 100 && !PickBuildSpeed(a.f.b, a.m.play) && !PickBuildHeal(a.f.b, a.m.play)); a.Wait(3000); }
        }
        Fight a = with("sig_spear", 0); a.Act(1); CHECK(a.Hit() == 150 && a.Hit() == 100); a.Act(1); CHECK(a.Hit() == 150);
        a = with("sig_sword", 1); for (int i = 1; i <= 15; ++i) CHECK(a.Hit() == (i % 5 ? 100 : 300));
        a = with("sig_glaive", 2); a.Hit(); CHECK(PickBuildHeal(a.f.b, a.m.play) == 4);
        a = with("sig_duals", 3); for (int i = 0; i < 20; ++i) CHECK(a.Hit() == 100 + 4 * (i > 12 ? 12 : i)); a.Hurt(); CHECK(a.Hit() == 100);
        a = with("sig_axe", 4); CHECK(PickBuildKi(a.f.b, a.m.play) == 160 && a.Pct() == 100);
        a = with("sig_odachi", 5); CHECK(a.Pct() == 140 && PickBuildSpeed(a.f.b, a.m.play) == -10);
        a = with("sig_fists", 6); CHECK(a.Pct() == 100); a.m.play.myHp = 50; CHECK(a.Pct() == 140); a.m.play.myHp = 0; CHECK(a.Pct() == 180);
        a = with("sig_hoko", 7); CHECK(a.Taken() == 70 && a.Pct() == 100);
        a = with("sig_ninjato", 8); CHECK(a.Pct() == 100); a.Wait(7000); CHECK(a.Pct() == 150); a.Hurt(); CHECK(a.Pct() == 100);
        a = with("sig_ninjaduals", 9); CHECK(PickBuildSpeed(a.f.b, a.m.play) == 12);
        a = with("sig_kusari", 10); for (int i = 1; i <= 16; ++i) { a.Hit(); CHECK(PickBuildHeal(a.f.b, a.m.play) == (i % 8 ? 0 : 30)); }
        a = with("sig_tonfa", 11); for (int i = 0; i < 20; ++i) { CHECK(PickBuildKi(a.f.b, a.m.play) == 100 + 5 * (i > 12 ? 12 : i)); a.Hit(); }
        a = with("sig_hatchets", 12); for (int i = 1; i <= 8; ++i) CHECK(a.Hit() == (i % 4 ? 100 : 200));
        a = with("sig_staff", 13); a.Act(1); CHECK(a.Hit() == 140); a.Act(1); CHECK(a.Hit() == 100); a.Act(2); CHECK(a.Hit() == 140 && a.Hit() == 140);
        a = with("sig_talons", 14); CHECK(a.Hit(51) == 100 && a.Hit(50) == 100 && a.Hit() == 140);
        a = with("sig_ninjahoko", 15); CHECK(a.Pct() == 115 && a.Taken() == 80);
    }
    // ---- the style: a small game that changes it when asked, sometimes refuses, and has its own lock ----
    struct Game { int style = 0, seal = 0, refuse = 0, asks = 0; PickStyle w; uint64_t who = 1;
        void Step(int want, int64_t part, bool calm, int dt = 16) {
            const PickStyleDo d = PickStyleStep(w, who, style, seal, want, part, calm, dt);
            if (d.lock >= 0) seal = d.lock;
            if (d.ask) { ++asks; CHECK(calm && !seal); if (refuse > 0) --refuse; else style = 1 - style; }
        } };
    {   // no such card: never asked, never locked, and the game's own lock is left alone
        Game g; for (int i = 0; i < 200; ++i) { g.style = i / 50 % 2; g.seal = i / 30 % 2; const int s = g.seal; g.Step(-1, -1, true); CHECK(!g.asks && g.seal == s && !PickStyleBusy(g.w)); }
    }
    {   // Shadow's Vow: into the style (however often the game refuses), locked, and back at the end
        Game g; g.refuse = 3; for (int i = 0; i < 200; ++i) g.Step(1, -1, true);
        CHECK(g.style == 1 && g.seal == 1 && g.asks == 4 && PickStyleBusy(g.w));
        g.seal = 0; g.Step(1, -1, true); CHECK(g.seal == 1);  // the game took it off: on again
        g.Step(-1, -1, false); CHECK(g.seal == 0 && g.style == 1 && PickStyleBusy(g.w));  // the lock at once, the style only when it is calm
        for (int i = 0; i < 100; ++i) g.Step(-1, -1, false);
        CHECK(g.style == 1); for (int i = 0; i < 100; ++i) g.Step(-1, -1, true);
        CHECK(g.style == 0 && !g.seal && !PickStyleBusy(g.w) && g.asks == 5);
    }
    {   // the right style already: only the lock; never asked while a menu, a scene or a trip is on
        Game g; for (int i = 0; i < 50; ++i) g.Step(0, -1, true);
        CHECK(!g.asks && g.seal == 1); g.Step(-1, -1, true); g.Step(-1, -1, true); CHECK(!g.seal && !PickStyleBusy(g.w) && !g.asks);
        Game h; for (int i = 0; i < 500; ++i) h.Step(1, -1, false);
        CHECK(!h.asks && !h.seal);
        Game k; k.seal = 1; for (int i = 0; i < 100; ++i) k.Step(1, -1, true);  // the game itself does not allow it now
        CHECK(!k.asks && k.seal == 1 && !k.w.locked); k.Step(-1, -1, true); CHECK(k.seal == 1);
    }
    {   // Restless: a flip every 20 s, none at the start; back to the player's own at the end; it gives up after a minute
        Game g; int flips = 0, was = 0;
        for (int ms = 0; ms < 100000; ms += 16) { g.Step(-1, ms / kFlipMs, true); if (g.style != was) { ++flips; was = g.style; CHECK(ms >= 20000); } }
        CHECK(flips == 4 && !g.seal && g.asks == 4); g.style = 1; for (int i = 0; i < 50; ++i) g.Step(-1, -1, true); CHECK(g.style == 0);
        Game h; for (int i = 0; i < 100; ++i) h.Step(1, -1, true);
        h.refuse = 1000; for (int i = 0; i < 5000; ++i) h.Step(-1, -1, true);
        CHECK(!PickStyleBusy(h.w) && h.asks < 60);
    }
    {   // another character (a load): the lock is not ours any more, the old style is still given back
        Game g; for (int i = 0; i < 100; ++i) g.Step(1, -1, true);
        g.who = 2; g.seal = 0; g.Step(-1, -1, false); CHECK(!g.seal && !g.w.locked); for (int i = 0; i < 100; ++i) g.Step(-1, -1, true); CHECK(g.style == 0 && !PickStyleBusy(g.w));
        Game n; n.who = 0; n.Step(1, -1, true); CHECK(!n.asks && !PickStyleBusy(n.w));
    }
    std::printf("rush_picks_build: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
