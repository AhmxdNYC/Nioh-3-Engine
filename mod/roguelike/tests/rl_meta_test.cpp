// rl_meta_test.cpp - Roguelike: unit tests for pure meta-progression (Embers, upgrades, refunds, milestones, TSV round-trip, RunStart/Shop/Drop integration).
#include <cstdio>
#include <cstring>
#include "../rl_run_calc.h"
#include "../rl_shop_calc.h"

static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; if (fails < 40) std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace rl;

int main() {
    // 1. Run Ember awards & difficulty scaling; assisted runs earn 0
    CHECK(MetaRunAward(0, 0, 0, false) == 0);
    CHECK(MetaRunAward(10, 2, 0, true) == 0);
    const int64_t def5 = MetaRunAward(5, 1, 0, false);
    const int64_t vet5 = MetaRunAward(5, 1, 1, false);
    const int64_t dem5 = MetaRunAward(5, 1, 2, false);
    const int64_t nm5 = MetaRunAward(5, 1, 3, false);
    CHECK(def5 == 45 && vet5 > def5 && dem5 > vet5 && nm5 > dem5);

    // 2. Milestones grant one-time bonuses and never double-grant
    Meta m; uint32_t fresh = 0;
    CHECK(MetaApplyRun(m, 5, 1, 0, true, &fresh) == 0 && !fresh && m.embers == 0 && m.runs == 0);
    const int64_t g1 = MetaApplyRun(m, 5, 1, 0, false, &fresh);
    CHECK(g1 == def5 + MileAt(kMileAct1).bonus && fresh == (1u << kMileAct1) && m.embers == g1 && m.runs == 1);
    const int64_t g2 = MetaApplyRun(m, 5, 1, 0, false, &fresh);
    CHECK(g2 == def5 && fresh == 0 && m.embers == g1 + g2 && m.runs == 2);
    const int64_t g3 = MetaApplyRun(m, 15, 3, 3, false, &fresh);
    CHECK((fresh & (1u << kMileAct2)) && (fresh & (1u << kMileAct3)) && (fresh & (1u << kMileDemon)) && (fresh & (1u << kMileNightmare)) && !(fresh & (1u << kMileAct1)));
    CHECK(g3 > 900 && m.miles == ((1u << kMileCount) - 1u));

    // 3. Buy up to max rank, toggle OFF zeroes bonuses, 100% Refund restores all Embers
    MetaApplyRun(m, 20, 4, 3, false, &fresh);  // enough Embers to max all 6 upgrades
    const int64_t beforeBuy = m.embers;
    for (int id = 0; id < kMetaCount; ++id) {
        for (int k = 1; k <= MetaAt(id).steps; ++k) CHECK(MetaAt(id).cost[k - 1] > 0 && MetaBuy(m, id) && m.rank[id] == k);
        CHECK(!MetaBuy(m, id) && m.rank[id] == MetaAt(id).steps && !MetaCost(id, m.rank[id]));
    }
    const MetaBonus on = MetaBonusOf(m, true, 1), off = MetaBonusOf(m, false);
    CHECK(on.Any() && !off.Any());
    CHECK(on.elixirs == 1 && on.freeRerolls == 1 && on.startSpiritPct == 30 && on.bonusStat == 3 && on.traitBonusPct == 15 && on.pouch == kPouchCore && MetaBonusOf(m, true, 0).pouch == kPouchAccessory);
    CHECK(m.embers + MetaSpent(m) == beforeBuy);

    { Meta one; one.rank[kMetaPouch] = 1; CHECK(MetaBonusOf(one, true, 1).pouch == kPouchAccessory && MetaBonusOf(one, true, -4).pouch == kPouchAccessory && !MetaBonusOf(Meta{}, true, 1).pouch); }  // a soul core only with the second step
    {   // what he bought from the first, dearer list comes back in full, once
        MetaFile f; for (const char* l : {"embers 7", "flask 3", "stats 1", "end 1"}) CHECK(MetaLine(l, &f));
        CHECK(MetaRenew(f) == 30 + 60 + 110 + 45 && f.m.embers == 252 && !f.m.rank[kMetaFlask] && !f.m.rank[kMetaStats] && f.Whole() && !MetaRenew(f) && f.m.embers == 252);
        MetaFile g; for (const char* l : {"prices 2", "embers 7", "flask 1", "end 1"}) CHECK(MetaLine(l, &g)); CHECK(!MetaRenew(g) && g.m.rank[kMetaFlask] == 1);
    }

    // 4. TSV round-trip serialization
    char buf[1024]; MetaFormat(m, buf, (int)sizeof buf);
    MetaFile file; char* p = buf;
    while (*p) {
        char* nl = std::strchr(p, '\n');
        if (nl) *nl = 0;
        CHECK(!file.Whole()); if (*p != '#') CHECK(MetaLine(p, &file));
        if (!nl) break;
        p = nl + 1;
    }
    const Meta& m2 = file.m; CHECK(file.Whole());
    for (const char* bad : {"", "embers", "embers -5", "embers 12x", "embers 99999999999999999999", "what 3", "flask\t"}) { MetaFile f; CHECK(!MetaLine(bad, &f) && !f.m.embers); }
    { MetaFile f; CHECK(MetaLine("flask 77\r\n", &f) && f.m.rank[kMetaFlask] == kMetaMaxRank); }
    CHECK(m2.embers == m.embers && m2.earned == m.earned && m2.miles == m.miles && m2.runs == m.runs);
    for (int i = 0; i < kMetaCount; ++i) CHECK(m2.rank[i] == m.rank[i]);

    // 5. RunStart + Shop + MakeDrop integration with MetaBonus ON vs OFF
    Run rPure, rMeta; Orders oPure, oMeta;
    CHECK(RunStart(rPure, 1234, kWarrior, 0, 0, oPure, 120, 0, off));
    CHECK(RunStart(rMeta, 1234, kWarrior, 0, 0, oMeta, 120, 0, on));
    CHECK(rMeta.stat[kConstitution] == rPure.stat[kConstitution] + 3 && rMeta.stat[kStrength] == rPure.stat[kStrength] + 3);
    CHECK(rMeta.freeRerolls == 1 && rPure.freeRerolls == 0 && rMeta.traitBonusPct == 15);
    CHECK(Accessories(rMeta) == 1 && Cores(rMeta) == 1 && RangedCount(rMeta) == 1);
    CHECK(Accessories(rPure) == 1 && Cores(rPure) == 0 && RangedCount(rPure) == 1);
    bool gotSpirit = false, gotAmmo = false; int elxMeta = 0;
    for (int i = 0; i < oMeta.n; ++i) {
        if (oMeta.o[i].item.kind == kItSupply && oMeta.o[i].item.supply == kSupGauge && oMeta.o[i].item.amount == 30) gotSpirit = true;
        if (oMeta.o[i].item.kind == kItSupply && oMeta.o[i].item.supply == kSupItem) gotAmmo = true;
        if (oMeta.o[i].item.kind == kItSupply && oMeta.o[i].item.supply == kSupElixir) elxMeta = oMeta.o[i].item.amount;
    }
    CHECK(gotSpirit && gotAmmo && elxMeta == kStartElixirs + 1);

    // Guiding Flame free reroll works with 0 Amrita
    Shop sh; Orders oShop;
    const n3run::PickFace f = ShopFace(rMeta, sh, 1, 0, true);
    CHECK(std::strstr(f.right, "Free (1 left)") != nullptr);
    ShopTake(rMeta, kShDoors, oShop);
    CHECK(rMeta.freeRerolls == 0 && rMeta.redo == 1);

    // Full refund restores exact spendable Embers
    const int64_t refunded = MetaRefund(m);
    CHECK(refunded > 0 && m.embers == beforeBuy && MetaSpent(m) == 0);
    for (int i = 0; i < kMetaCount; ++i) CHECK(m.rank[i] == 0);

    // with and without upgrades a code has the same rooms, and what the pouch gave keeps its place
    for (int code = 1; code <= 3000; ++code) for (int cls = 0; cls < kClasses; ++cls) {
        static Run a, b; static Orders oa, ob; CHECK(RunStart(a, code, cls, 0, 0, oa, 0, 0, off) && RunStart(b, code, cls, 0, 0, ob, 0, 0, on)); CHECK(ob.n < kOrdersMax);
        for (int i = 0; i < kDoors; ++i) CHECK(a.door[i].room.type == b.door[i].room.type && a.door[i].room.room == b.door[i].room.room && a.door[i].room.leader == b.door[i].room.leader && a.door[i].room.bossChr == b.door[i].room.bossChr && a.door[i].dropKind == b.door[i].dropKind);
        CHECK(b.coreAt[0] >= 0 && b.rank[b.coreAt[0]] == 1 && DefAt(b.coreAt[0]).kind == kItCore && b.accAt[0] >= 0 && DefAt(b.accAt[0]).kind == kItAccessory);
        for (int d = kArtDefs; d < kDefs; ++d) if (!b.rank[d] && (DefAt(d).kind == kItCore || DefAt(d).kind == kItAccessory)) CHECK(MakeOffer(b, d).item.slot == 1);
    }
    std::printf("rl_meta: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
