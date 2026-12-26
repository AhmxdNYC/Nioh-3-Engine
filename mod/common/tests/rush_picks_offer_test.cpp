// rush_picks_offer_test.cpp - Boss Rush "Run picks", what is offered (common/run_cards_offer_calc.h): the way on, elite fights, the trader, cards that go
// with how the run is played, two cards that become one, and the words for each place.
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include "common/tests/boss_run_ident.h"
#include "common/boss_run/bossrush_picks_calc.h"

static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace brush;
static int Card(const char* key) { const int i = PickIndex(key); CHECK(i >= 0); return i < 0 ? 0 : i; }
static PickRun With(std::initializer_list<const char*> keys, int code = 1) { PickRun p; PickStart(p, true, code); for (const char* k : keys) ++p.taken[Card(k)]; return p; }
static bool Rare(int c) { return PickAt(c).flags & kPfRare; }

int main() {
    {   // the way: normal = three cards; elite = three rare ones and a harder boss for this fight only
        for (int code = 1; code < 200; ++code) {
            PickRun p = With({}, code); CHECK(PickWays(p, 1, kPnAll) && PickOpen(p) && p.stage == kStWay && PickTake(p, 0) == -1);
            PickRun e = p, t = p;
            CHECK(PickPress(p, 0, kPnAll).did == kDidWay && p.stage == kStCards && p.elite < 0); for (int o : p.offer) CHECK(!Rare(o));
            const PickResult r = PickPress(p, 1, kPnAll); CHECK(r.did == kDidCard && r.card >= 0 && !PickOpen(p) && p.done == 1);
            CHECK(PickPress(e, 1, kPnAll).did == kDidWay && e.elite == 1); for (int o : e.offer) CHECK(Rare(o));
            const PickFx f = PickSum(e, 1), g = PickSum(e, 2);
            CHECK(f.bossKi == kEliteKi && f.taken == 100 + kEliteDmg && f.bossSpeed == kEliteSpeed && f.score == kEliteScore && !g.bossKi && g.taken == 100 && !g.bossSpeed && !g.score);
            CHECK(PickPress(t, 2, kPnAll).did == kDidPoor && t.stage == kStWay && PickOpen(t));
            CHECK(PickPress(t, 1, kPnAll & ~(uint32_t)kPnBoss).did == kDidNo && t.stage == kStWay && t.elite < 0);
        }
        PickRun p = With({}); CHECK(!PickWays(p, 4, 0) && !PickOpen(p) && p.done == 4 && PickPress(p, 0, 0).did == kDidNo);
        PickRun e = With({}); e.elite = 2; CHECK(PickList(e, 2) == "Score 0  x1.50\nElite boss (this fight)" && PickList(e, 3) == "Score 0  x1.00");
    }
    {   // the trader: paid with score, never below nothing; a curse goes, or a card comes; or go on
        PickRun p = With({"shortbreath", "fasterfoe", "fasterfoe"}); p.score = 3500; CHECK(PickWays(p, 2, kPnAll) && PickPress(p, 2, kPnAll).did == kDidWay && p.stage == kStTrade && p.cut == Card("fasterfoe") && Rare(p.offer[0]));
        PickRun a = p, b = p, c = p; const int card = p.offer[0];
        PickResult r = PickPress(a, 0, kPnAll); CHECK(r.did == kDidCard && r.card == card && a.taken[card] == 1 && a.score == 1500 && !PickOpen(a) && a.done == 2);
        r = PickPress(b, 1, kPnAll); CHECK(r.did == kDidCut && r.card == Card("fasterfoe") && b.taken[r.card] == 1 && b.score == 2500 && !PickOpen(b));
        CHECK(PickPress(c, 2, kPnAll).did == kDidLeave && c.score == 3500 && !PickOpen(c) && c.done == 2 && !std::memcmp(c.taken, With({"shortbreath", "fasterfoe", "fasterfoe"}).taken, sizeof c.taken));
        PickRun d = With({"shortbreath"}); d.score = 1200; PickWays(d, 2, kPnAll); CHECK(PickPress(d, 2, kPnAll).did == kDidWay && PickPress(d, 0, kPnAll).did == kDidPoor && d.score == 1200 && PickOpen(d) && PickPress(d, 1, kPnAll).did == kDidCut && d.score == 200);
        PickRun n = With({}); n.score = 1500; PickWays(n, 2, kPnAll); CHECK(PickPress(n, 2, kPnAll).did == kDidPoor); n.score = 9000; PickPress(n, 2, kPnAll); CHECK(n.cut < 0 && n.offer[1] >= 0 && n.offer[1] != n.offer[0] && PickPress(n, 1, kPnAll).did == kDidCard && n.score == 7000);
    }
    {   // how the run is played decides: mostly one that fits, a curse, one that pulls away
        PickHabit nin; nin.ms[1] = 60000; nin.weapons = 1u << 8 | 1u << 14;
        PickHabit sam; sam.ms[0] = 60000; sam.weapons = 1u << 1; sam.swaps = 9; sam.arts = 6; sam.moves = 20; sam.throws = 3;
        const PickRun none = With({});
        CHECK(PickThemes(none, nin) == (kThNin | kThStay) && PickThemes(none, sam) == (kThSam | kThSwap | kThArts | kThCore) && PickThemes(none, PickHabit{}) == kThSam && PickThemes(With({"shadowsvow"}), sam) & kThNin);
        int fit = 0, away = 0, n = 0;
        for (int code = 1; code < 600; ++code) for (const PickHabit* h : {&nin, &sam}) {
            PickRun p = With({}, code), q = p, e = p; const int th = PickThemes(p, *h);
            CHECK(PickDraw(p, 1, kPnAll, h) && PickDraw(q, 1, kPnAll, h) && !std::memcmp(p.offer, q.offer, sizeof p.offer)); ++n;
            bool f = false, a = false, c = false;
            for (int o : p.offer) { f = f || PickFits(o, th) > 0; a = a || PickFits(o, th) < 0; c = c || PickAt(o).kind == kPkCurse; }
            fit += f; away += a; CHECK(c);
            CHECK(PickDraw(e, 1, kPnAll, h, true)); for (int o : e.offer) CHECK(PickAt(o).weapon < 0 || (h->weapons >> PickAt(o).weapon & 1));  // only the weapons he used
        }
        CHECK(fit * 10 > n * 6 && away * 10 > n * 6);
        PickHabit no; for (int i = 0; i < PickCount(); ++i) if (PickAt(i).weapon >= 0) CHECK(!PickMay(none, i, kPnAll, &no) && PickMay(none, i, kPnAll, nullptr));
        CHECK(!PickMay(none, Card("bloodarts"), kPnAll, &no) && PickMay(none, Card("bloodarts"), kPnAll, &sam) && !PickMay(none, Card("forbiddenart"), kPnAll, &no));
        CHECK(!PickMay(none, Card("roninsvow"), kPnAll & ~(uint32_t)kPnStyle, nullptr));
        CHECK(!PickMay(With({"roninsvow"}), Card("shadowsvow"), kPnAll, nullptr) && !PickMay(With({"lastsamurai"}), Card("restless"), kPnAll, nullptr) && PickMay(With({"roninsvow"}), Card("lonewolf"), kPnAll, nullptr));
    }
    {   // the plain ones are the filling, not the rule
        int plain = 0, all = 0;
        for (int code = 1; code < 2000; ++code) { PickRun p = With({}, code); PickDraw(p, 1, kPnAll); for (int o : p.offer) { ++all; plain += (PickAt(o).flags & kPfPlain) != 0; } }
        CHECK(plain > 0 && plain * 6 < all);
    }
    {   // two become one, however the second comes; the pair is not offered again; both parts and their score are gone
        for (int i = 0; i < kPairs; ++i) {
            const PickPair& k = PickPairAt(i); const int a = Card(k.a), b = Card(k.b), to = Card(k.to);
            CHECK(PickAt(to).flags & kPfMerged && !PickMay(With({}), to, kPnAll, nullptr));
            PickRun p = With({k.a, "tides"}); if (i == 2) p.taken[a] = 1;
            CHECK(PickMakes(p, b) == to && PickMakes(With({}), b) == -1);
            p.fight = 3; p.offer[0] = b; CHECK(PickTake(p, 0) == b && p.merged == to && p.taken[to] == 1 && !p.taken[a] && !p.taken[b]);
            CHECK(!PickMay(p, a, kPnAll, nullptr) && !PickMay(p, b, kPnAll, nullptr) && PickAt(to).score >= 0);
            p.fight = 4; p.offer[0] = Card("deepbreath"); PickTake(p, 0); CHECK(p.merged == -1);
        }
        CHECK(PickSum(With({"lastsamurai", "tides"}), 1).b.others == 1);
    }
    {   // the words: every place says something, and the prices
        PickRun p = With({"tides"}); p.score = 5000; PickWays(p, 1, kPnAll);
        CHECK(!std::strcmp(PickFaceOf(p, 0).name, "Normal Fight") && !std::strcmp(PickFaceOf(p, 1).text, "Boss: +40% Ki, +25% damage, +8% speed. One of three rare cards.") && !std::strcmp(PickFaceOf(p, 2).foot, "You have 5,000"));
        PickRun q = p; PickPress(q, 2, kPnAll); CHECK(!std::strcmp(PickFaceOf(q, 0).foot, "Costs 2,000 score") && !std::strcmp(PickFaceOf(q, 2).name, "Move on"));
        q = With({"fasterfoe"}); q.score = 5000; PickWays(q, 1, kPnAll); PickPress(q, 2, kPnAll); CHECK(!std::strcmp(PickFaceOf(q, 1).text, "Takes one Faster Foe away from you."));
        CHECK(!std::strcmp(PickCardFace(p, Card("twofaces"), 0).foot, "Makes Eclipse. Score +15%") && !std::strcmp(PickCardFace(p, Card("tides"), 0).foot, "You have 1. Score +10%") && !std::strcmp(PickCardFace(p, Card("lifethief"), 0).tag, "Boon") && !std::strcmp(PickCardFace(p, Card("lifethief"), 0).right, "Rare") && !std::strcmp(PickCardFace(p, Card("tides"), 0).right, "Common"));
        for (int i = 0; i < PickCount(); ++i) { const PickFace f = PickCardFace(p, i, 0); CHECK(f.name[0] && f.icon && std::strlen(f.text) == std::strlen(PickText(PickAt(i), p.taken[i]))); }
    }
    std::printf("rush_picks_offer: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
