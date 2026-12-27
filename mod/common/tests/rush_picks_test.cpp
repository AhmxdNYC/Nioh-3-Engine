// rush_picks_test.cpp - Boss Rush "Run picks" (common/run_cards_calc.h): the cards, that a code gives everybody the same three, what cards add
// up to, the score, the health / Ki steps and their way back to normal, the buttons; the saved settings, the time that does not count, the HUD's list.
#include <cstdio>
#include <cstring>
#include <set>
#include "common/tests/boss_run_ident.h"
#include "common/boss_run/bossrush_calc.h"
#include "common/boss_run/bossrush_hud_calc.h"
#include "common/boss_run/bossrush_picks_calc.h"

static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace brush;
constexpr uint32_t kAll = kPnAll;
static int Card(const char* key) { for (int i = 0; i < PickCount(); ++i) if (!std::strcmp(PickAt(i).key, key)) return i; CHECK(!"card"); return 0; }
static PickRun With(std::initializer_list<const char*> keys) { PickRun p; PickStart(p, true, 1); for (const char* k : keys) ++p.taken[Card(k)]; return p; }

int main() {
    {   // the table: names fit the list, texts the card, keys are single, every kind can fill its place more than once
        std::set<std::string> keys;
        int kinds[3] = {};
        CHECK(PickCount() <= kPickMax);
        for (int i = 0; i < PickCount(); ++i) {
            const PickCard& c = PickAt(i);
            { const char* const say = PickPlain(c.key); CHECK(std::strlen(say) <= 30 && (say[0] || !std::strcmp(c.key, "nohealing") || !std::strcmp(c.key, "fasterfoe"))); }  // the plain words beside the name
            CHECK(keys.insert(c.key).second && std::strlen(c.name) <= 15 && std::strlen(c.text) <= 66 && (!c.two || std::strlen(c.two) <= 66) && (!c.three || std::strlen(c.three) <= 66) && c.max >= 1 && c.add);
            if (!(c.flags & kPfMerged)) CHECK(c.kind == kPkBuff ? c.score < 0 : c.score >= 0);
            PickFx f; c.add(f); const PickFx none; CHECK(std::memcmp(&f, &none, sizeof f) != 0);  // no card without an effect
            ++kinds[c.kind];
        }
        CHECK(kinds[0] >= 3 && kinds[1] >= 2 && kinds[2] >= 3);
    }
    {   // the same code = the same three, whoever plays, as long as the same cards are taken; one curse and one that is no curse are always there
        std::set<std::string> seen;
        for (int code = 1; code <= 400; ++code) {
            PickRun a, b; PickStart(a, true, code); PickStart(b, true, code);
            std::string way;
            for (int fight = 1; fight < 12; ++fight) {
                CHECK(PickDraw(a, fight, kAll) && PickDraw(b, fight, kAll) && !std::memcmp(a.offer, b.offer, sizeof a.offer) && PickOpen(a) && a.fight == fight);
                int k[3] = {};
                for (int o : a.offer) { ++k[PickAt(o).kind]; CHECK(a.taken[o] < PickAt(o).max); way += PickAt(o).key; }
                CHECK(k[kPkBuff] + k[kPkDeal] >= 1 && k[kPkCurse] >= 1);
                CHECK(a.offer[0] != a.offer[1] && a.offer[1] != a.offer[2] && a.offer[0] != a.offer[2]);
                const int t = (code + fight) % 3;
                CHECK(PickTake(a, t) == PickTake(b, t) && !PickOpen(a) && a.done == fight && PickTake(a, 0) < 0);
            }
            seen.insert(way);
        }
        CHECK(seen.size() == 400);
    }
    {   // every card comes up, the rare ones only in an elite fight, the merged ones never
        std::set<int> up, rare; int want = 0, wantRare = 0;
        PickHabit sam, nin; sam.ms[0] = nin.ms[1] = 60000; sam.weapons = nin.weapons = 0xFFFF; sam.arts = nin.arts = 3; sam.swaps = nin.swaps = 9;  // elite cards go with how it is played
        for (int code = 1; code < 3000; ++code) {
            PickRun p; PickStart(p, true, code); p.taken[Card("kibreaker")] = p.taken[Card("ironskin")] = 1; PickRun q = p;
            CHECK(PickDraw(p, 1, kAll) && PickDraw(q, 1, kAll, code % 2 ? &sam : &nin, true));
            for (int o : p.offer) { up.insert(o); CHECK(!(PickAt(o).flags & (kPfRare | kPfMerged))); }
            for (int o : q.offer) { rare.insert(o); CHECK(PickAt(o).flags & kPfRare); }
        }
        for (int o : up) CHECK(o < PickBossCount());  // the cards of the rooms stay there
        for (int i = 0; i < PickBossCount(); ++i) { const int f = PickAt(i).flags; want += !(f & (kPfRare | kPfMerged)); wantRare += (f & kPfRare) != 0; }
        CHECK((int)up.size() == want && (int)rare.size() == wantRare);
        if ((int)up.size() != want) for (int i = 0; i < PickCount(); ++i) if (!up.count(i) && !(PickAt(i).flags & 5)) std::printf("never up: %s\n", PickAt(i).key);
    }
    {   // a tool that is missing: its cards are never offered; nothing left = no pick, the run goes on
        for (int code = 1; code < 200; ++code) {
            PickRun p; PickStart(p, true, code);
            if (PickDraw(p, 1, kPnHit | kPnKi)) for (int o : p.offer) CHECK(!(PickAt(o).need & ~(uint32_t)(kPnHit | kPnKi)));
        }
        PickRun p; PickStart(p, true, 5); CHECK(!PickDraw(p, 3, 0) && !PickOpen(p) && p.done == 3);
        CHECK(PickTake(p, 0) == -1);
        PickRun off; PickStart(off, false, 5); CHECK(!PickOpen(off) && PickList(off, 0).empty() && PickSum(off, 0).dealt == 100);
    }
    {   // the code
        CHECK(PickCodeDigit(42810, 1, 1) == 43810 && PickCodeDigit(42810, 4, -1) == 42819 && PickCodeDigit(92810, 0, 1) == 2810);
        CHECK(PickCodeDigit(1, 4, -1) == 9 && PickCodeDigit(9, 4, 1) == 1 && PickCodeDigit(5, 7, 1) == 5);  // never 00000
        for (uint32_t i = 0; i < 5000; ++i) { const int c = PickCodeFrom(i * 977); CHECK(c >= 1 && c <= kPickCodeMax); }
    }
    {   // cards add up, for the run or for one fight; bounds
        PickRun p = With({"sharpedge", "sharpedge", "glasscannon", "thinblood"});
        PickFx f = PickSum(p, 2);
        CHECK(f.dealt == 164 && f.hpCap == 50 && f.kiRegen == 150 && f.score == 5);
        p.once = Card("nohealing"); p.onceFight = 3;
        CHECK(!PickSum(p, 2).noHeal && PickSum(p, 3).noHeal && !PickSum(p, 4).noHeal && PickSum(p, 3).score == 35);
        PickRun q = With({"ironskin", "ironskin", "ironskin"}); q.taken[Card("ironskin")] = 9; CHECK(PickSum(q, 0).taken == 40);
        // the boss's part goes on top of the difficulty and stays in the tool's own bounds
        N3RushCfg c{}; c.on = 1; c.basePct = 100; c.hpPct = 100; c.dmgPct = 110; c.recoveryPct = 80;
        PickRun b = With({"fasterfoe", "thickhide", "heavyblows", "relentless"});
        PickOnBoss(c, PickSum(b, 1));
        CHECK(c.on == 1 && c.basePct == 107 && c.hpPct == 100 && c.kiPct == 120 && c.dmgPct == 126 && c.recoveryPct == 60 && c.chancePct == 0);  // no rhythm on this tier: none is switched on
        N3RushCfg d{}; d.on = 0; d.basePct = 100; d.hpPct = 100; d.dmgPct = 100; d.recoveryPct = 100; const N3RushCfg d0 = d;
        PickOnBoss(d, PickFx{}); CHECK(d.basePct == d0.basePct && d.hpPct == d0.hpPct && d.kiPct == d0.kiPct && d.dmgPct == d0.dmgPct && d.recoveryPct == d0.recoveryPct && !d.on);  // no card: nothing
    }
    {   // the score
        PickRun p; PickStart(p, true, 1);
        CHECK(PickWon(p, 0, 0) == 2000 && PickWon(p, 0, 150000) == 1500 && PickWon(p, 0, 300000) == 1000 && PickWon(p, 0, 9999999) == 1000 && p.score == 5500);
        p.once = Card("allornothing"); p.onceFight = 4;
        CHECK(PickWon(p, 4, 300000) == 2000 && p.score == 7500);
        PickRun q = p; PickDied(q, 5); CHECK(q.score == 7500 && !q.lost);  // another fight: the score stays
        PickDied(p, 4); CHECK(!p.score && p.lost && PickEndLine(p, "") == "Run score 0 (all or nothing)");
        CHECK(PickEndLine(q, "Style rank S") == "Style rank S   \xC2\xB7   Run score 7,500" && PickScoreText(1234567) == "1,234,567");
        PickRun off; CHECK(PickEndLine(off, "Style rank S") == "Style rank S" && PickEndLine(off, nullptr).empty() && !PickWon(off, 0, 0));
        PickRun m = With({}); for (int i = 0; i < PickCount(); ++i) if (PickAt(i).kind == kPkBuff) m.taken[i] = PickAt(i).max;
        CHECK(PickScorePct(PickSum(m, 0)) == 50);  // never below half
    }
    {   // the list and the HUD's field
        PickRun p = With({"kibreaker", "kibreaker", "fasterfoe"}); p.score = 3400; p.once = Card("nohealing"); p.onceFight = 2;
        CHECK(PickList(p, 2) == "Score 3,400  x1.35\nNo Healing (this fight)\nKi Breaker x2\nFaster Foe");
        CHECK(PickList(p, 3) == "Score 3,400  x1.05\nKi Breaker x2\nFaster Foe");
        Run r; std::vector<Entry> e(2); e[0].id = e[1].id = "a"; CHECK(Begin(r, e, "T", 1000));
        const std::string l = PickList(p, 3); HudInputs in; in.picks = l.c_str(); static N3RushHud h;
        CHECK(FillHud(r, 2000, in, h) && h.version >= 5 && l == h.picks);
        in.picks = ""; CHECK(FillHud(r, 2000, in, h) && !h.picks[0]);
        // the pick's time does not count
        const uint64_t t = r.Elapsed(50000); r.held = 20000; CHECK(r.Elapsed(50000) == t - 20000);
    }
    CHECK(PickRecTag(false, 5).empty() && PickRecTag(true, 0) == "-picks3" && PickRecTag(true, 77) == "-picks3-77");
    {   // settings: off by default, kept, junk ignored
        Settings s; CHECK(!s.picks && !s.pickCode);
        s.picks = true; s.pickCode = 42810;
        Settings b; LoadText(SaveText(s), b); CHECK(b.picks && b.pickCode == 42810);
        Settings j; LoadText("picks=7\npick_code=123456\n", j); CHECK(!j.picks && !j.pickCode);
        LoadText("pick_code=-5\n", j); CHECK(!j.pickCode); LoadText("pick_code=\n", j); CHECK(!j.pickCode);
    }
    {   // health: half health holds it, and gives it back when the card is gone; dead = never touched
        const PickFx none; PickFx cap; cap.hpCap = 50;
        PickHp w;
        CHECK(!PickHpStep(w, 1, 1000, 1000, none, true, 0, 16));
        CHECK(PickHpStep(w, 1, 1000, 1000, cap, true, 0, 16) == 500 && !PickHpStep(w, 1, 500, 1000, cap, true, 0, 16) && !PickHpStep(w, 1, 200, 1000, cap, true, 0, 16));
        CHECK(!PickHpStep(w, 1, 0, 1000, cap, true, 50, 16) && !PickHpStep(w, 1, 0, 1000, none, false, 0, 16));
        CHECK(PickHpStep(w, 1, 200, 1000, none, false, 0, 16) == 700 && !PickHpStep(w, 1, 700, 1000, none, false, 0, 16));  // once
        PickHpStep(w, 1, 900, 1000, cap, true, 0, 16); CHECK(!PickHpStep(w, 2, 300, 1000, none, false, 0, 16));  // another character
        CHECK(!PickHpStep(w, 1, 5, 0, cap, true, 9, 16) && !PickHpStep(w, 1, 2000, 1000, cap, true, 9, 16));      // not a health
        // healing cards, never over the most, not with No Healing
        PickHp h; CHECK(PickHpStep(h, 1, 500, 1000, none, true, 30, 16) == 530 && PickHpStep(h, 1, 990, 1000, none, true, 30, 16) == 1000);
        PickFx no; no.noHeal = 1; PickHp n;
        CHECK(!PickHpStep(n, 1, 500, 1000, no, true, 30, 16) && PickHpStep(n, 1, 700, 1000, no, true, 0, 16) == 500 && !PickHpStep(n, 1, 450, 1000, no, true, 0, 16));
        CHECK(PickHpStep(n, 1, 460, 1000, no, true, 0, 16) == 450 && !PickHpStep(n, 1, 700, 1000, no, false, 0, 16) && !PickHpStep(n, 1, 700, 1000, no, true, 0, 16));  // healing between fights is fine
        // Blood Bargain: 0.3 % a second, stops at 10 %, never kills
        PickFx d; d.drain = 30; PickHp b; uint64_t v = 100000;
        for (int i = 0; i < 1000; ++i) if (const uint64_t x = PickHpStep(b, 1, v, 100000, d, true, 0, 10)) v = x;
        CHECK(v >= 96990 && v <= 97010);
        v = 10050; for (int i = 0; i < 1000; ++i) if (const uint64_t x = PickHpStep(b, 1, v, 100000, d, true, 0, 10)) v = x;
        CHECK(v == 10000); CHECK(!PickHpStep(b, 1, 4000, 100000, d, true, 0, 16) && !PickHpStep(b, 1, 90000, 100000, d, false, 0, 16));
    }
    {   // Ki: only plain recovery changes; costs, a Ki Pulse and big jumps are the game's
        PickKi w; CHECK(PickKiStep(w, 1, 50, 100, 150, false) < 0);
        CHECK(PickKiStep(w, 1, 51, 100, 150, false) == 51.5f && PickKiStep(w, 1, 40, 100, 150, false) < 0 && PickKiStep(w, 1, 60, 100, 150, false) < 0);
        CHECK(PickKiStep(w, 1, 61, 100, 150, true) < 0 && PickKiStep(w, 1, 62, 100, 50, false) == 61.5f && PickKiStep(w, 1, 62, 100, 100, false) < 0);
        CHECK(PickKiStep(w, 1, 0, 100, 150, false) < 0 && PickKiStep(w, 1, 1, 100, 150, false) < 0);
        CHECK(PickKiStep(w, 2, 2, 100, 150, false) < 0);
        PickKi m; PickKiStep(m, 1, 99, 100, 150, false); CHECK(PickKiStep(m, 1, 99.9f, 100, 150, false) == 100.f);
    }
    {   // Ready Arts: once a fight, only in one, and not before the gauge is there
        PickArts w; PickFx no, f; f.arts = 1;
        CHECK(!PickArtsNow(w, no, 0, 10, 1000) && !PickArtsNow(w, f, -1, 10, 1000) && !PickArtsNow(w, f, 0, 0, 0));
        CHECK(PickArtsNow(w, f, 0, 10, 1000) && !PickArtsNow(w, f, 0, 0, 1000) && !PickArtsNow(w, f, -1, 0, 1000) && PickArtsNow(w, f, 1, 0, 1000));
        CHECK(!PickArtsNow(w, f, 2, 1000, 1000) && !PickArtsNow(w, f, 2, 5, 1000));  // full already: that fight is done
    }
    CHECK(PickScale(1000, 120) == 1200 && PickScale(1, 40) == 1 && PickScale(0, 150) == 0 && PickScale(-5, 150) == -5 && PickScale(0x7FFFFFFF, 200) == 0x7FFFFFFF);
    {   // the buttons: what is still held from the fight does nothing, a press too early neither
        PickPad p; PickPadOpen(p, 1000);
        CHECK(!PickPadStep(p, kPbTake, 1000) && !PickPadStep(p, kPbTake, 3000) && !PickPadStep(p, 0, 3010) && PickPadStep(p, kPbTake, 3020) && p.sel == 1);
        PickPadOpen(p, 1000); PickPadStep(p, 0, 1000);
        CHECK(!PickPadStep(p, kPbTake, 1100) && !PickPadStep(p, 0, 1200));
        PickPadStep(p, kPbDown, 1300); CHECK(p.sel == 2); PickPadStep(p, kPbDown, 1330); CHECK(p.sel == 2);
        PickPadStep(p, 0, 1400); PickPadStep(p, kPbDown, 1500); CHECK(p.sel == 0); PickPadStep(p, kPbUp, 1600); CHECK(p.sel == 2); PickPadStep(p, kPbLeft, 1700); CHECK(p.sel == 2);
        CHECK(PickPadStep(p, kPbTake, 1800));
        // eight in two columns: up and down stay in theirs, left and right change it
        PickPadOpen(p, 1000, 8); PickPadStep(p, 0, 1000); CHECK(p.sel == 0 && p.n == 8);
        const auto go = [&](uint32_t b) { PickPadStep(p, b, 2000); PickPadStep(p, 0, 2000); return p.sel; };
        CHECK(go(kPbUp) == 3 && go(kPbDown) == 0 && go(kPbDown) == 1 && go(kPbRight) == 5 && go(kPbDown) == 6 && go(kPbDown) == 7 && go(kPbDown) == 4 && go(kPbUp) == 7 && go(kPbRight) == 3 && go(kPbLeft) == 7);
        for (int n = 2; n <= 8; ++n) { PickPadOpen(p, 0, n); PickPadStep(p, 0, 0); uint32_t seen = 1u << p.sel; for (int i = 0; i < 40; ++i) { const int s = go(i % 9 == 8 ? kPbRight : kPbDown); CHECK(s >= 0 && s < n); seen |= 1u << s; } CHECK(seen == (1u << n) - 1); }
    }
    std::printf("rush_picks: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
