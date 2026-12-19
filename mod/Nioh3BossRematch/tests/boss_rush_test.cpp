// Boss Rush pure rules (boss_rematch/bossrush/bossrush_*_calc.h), offline: custom list parse / edit, state file, presets from the catalogue,
// run state transitions, win / death observers. Build: cl /EHsc /std:c++17 /I.. tests\boss_rush_test.cpp; run with the catalogue path.
#include <cstdio>
#include <fstream>
#include <sstream>
#include "boss_rematch/bossrush/bossrush_calc.h"
#include "boss_rematch/arena_pick_calc.h"
#include "training/rush_speed.h"  // test11 pulse checks run the real stepper
static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace brush;
using V = std::vector<std::string>;

static std::string Tsv(const std::vector<std::vector<std::string>>& rows) {
    std::string t = "# test\nid\tname\tregion\troute\treplay_mission_id\tmission_class\tstage_mission\tfight_conf\twarning\n";
    for (const auto& r : rows) { for (size_t i = 0; i < r.size(); ++i) { if (i) t += '\t'; t += r[i]; } t += '\n'; }
    return t;
}
int main(int argc, char** argv) {
    // ---- ids / custom list ----
    CHECK(ValidId("R15FF") && ValidId("XYoki") && ValidId("a_1") && !ValidId("") && !ValidId("R1 5") && !ValidId("R|1") && !ValidId(std::string(24, 'A')));
    CHECK(ParseList("") == V{});
    CHECK(ParseList("R1CBC|R15FF") == (V{"R1CBC", "R15FF"}));
    CHECK(ParseList(" R1CBC , R15FF;; R7B35 \r\n") == (V{"R1CBC", "R15FF", "R7B35"}));
    CHECK(ParseList("R1CBC|bad-id|R1CBC|R15FF") == (V{"R1CBC", "R15FF"}));  // invalid and repeated ids dropped
    {
        std::string many;
        for (int i = 0; i < kMaxEntries + 8; ++i) many += "B" + std::to_string(i) + "|";
        CHECK((int)ParseList(many).size() == kMaxEntries);
    }
    CHECK(JoinList({"R1CBC", "bad id", "R15FF"}) == "R1CBC|R15FF" && JoinList({}).empty());
    CHECK(ParseList(JoinList({"A1", "B2", "C3"})) == (V{"A1", "B2", "C3"}));
    {
        V l;
        CHECK(AddEntry(l, "A1") == kAdded && AddEntry(l, "B2") == kAdded && AddEntry(l, "A1") == kAddDup && AddEntry(l, "x y") == kAddBad);
        CHECK(l == (V{"A1", "B2"}));
        CHECK(MoveAt(l, 1, -1) == 0 && l == (V{"B2", "A1"}));
        CHECK(MoveAt(l, 0, -1) == 0 && l == (V{"B2", "A1"}));  // already first
        CHECK(MoveAt(l, 1, 1) == 1 && MoveAt(l, 5, 1) == -1);
        CHECK(RemoveAt(l, 0) && l == V{"A1"} && !RemoveAt(l, 3) && !RemoveAt(l, -1));
        V full;
        for (int i = 0; i < kMaxEntries; ++i) CHECK(AddEntry(full, "E" + std::to_string(i)) == kAdded);
        CHECK(AddEntry(full, "Z") == kAddFull && (int)full.size() == kMaxEntries);
    }
    // ---- state file ----
    {
        Settings s; s.custom = {"R15FF", "R7B35"}; s.preset = kGauntlet; s.hud = false; s.hudPos = N3HUD_POS_RIGHT;
        Settings t;
        CHECK(LoadText(SaveText(s), t) && t.custom == s.custom && t.preset == kGauntlet && !t.hud && t.hudPos == N3HUD_POS_RIGHT);
        CHECK(SaveText(s).find("on_death") == std::string::npos);  // the death setting is gone
        Settings o;  // a v1 file with on_death: the line is ignored, the rest still loads
        CHECK(LoadText("preset=dlc\non_death=retry\noverlay=0\n", o) && o.preset == kDlc && !o.hud);  // v1/v2 overlay= is the HUD switch
        Settings o2;
        CHECK(!LoadText("on_death=end\n", o2) && o2.preset == kStory && o2.hud && o2.hudPos == N3HUD_POS_LEFT);
        Settings d;
        CHECK(!LoadText("junk\nfoo=bar\npreset=nope\non_death=maybe\n", d) && d.preset == kStory && d.hud && d.custom.empty());
        CHECK(LoadText("preset = custom\ncustom = A1 | B2 | A1\n", d) && d.preset == kCustom && d.custom == (V{"A1", "B2"}));
    }
    // ---- Boss Rush HUD snapshot (bossrush_hud_calc.h -> Nioh3EngineFix_RushHud) ----
    {
        Settings h;
        CHECK(LoadText("hud=0\nhud_pos=top\n", h) && !h.hud && h.hudPos == N3HUD_POS_TOP);
        CHECK(LoadText("hud_pos=nowhere\n", h) && h.hudPos == N3HUD_POS_TOP);  // a bad value keeps the old one
        CHECK(SaveText(h).find("hud=0\n") != std::string::npos && SaveText(h).find("hud_pos=top\n") != std::string::npos && SaveText(h).find("overlay=") == std::string::npos);
        CHECK(HudPosStep(N3HUD_POS_LEFT, 1) == N3HUD_POS_RIGHT && HudPosStep(N3HUD_POS_TOP, 1) == N3HUD_POS_LEFT && HudPosStep(N3HUD_POS_LEFT, -1) == N3HUD_POS_TOP);
        CHECK(!strcmp(HudPosKey(HudPosParse("right", 0)), "right") && HudPosParse("x", 2) == 2);
        static N3RushHud s;
        Run r;
        HudInputs in;
        CHECK(!FillHud(r, 5000, in, s) && s.mode == N3HUD_HIDE && s.size == sizeof s && s.version == N3RUSHHUD_VERSION);  // no run
        std::vector<Entry> es(3);
        es[0].id = "A1"; es[0].name = "Alpha"; es[1].id = "B2"; es[1].name = "Beta"; es[2].id = "C3"; es[2].name = "Gamma";
        CHECK(Begin(r, es, "Test", 1000));
        r.diff = "Demon";
        in.wait = "game menu open";
        CHECK(FillHud(r, 1000, in, s) && s.mode == N3HUD_RUN && s.phase == N3HUD_QUEUED && s.nextSecs == -1 && !strcmp(s.status, "game menu open"));
        CHECK(s.cur == 0 && s.total == 3 && !strcmp(s.boss, "Alpha") && !strcmp(s.diff, "Demon") && s.nSplits == 3 && s.split[0].state == N3HUD_SPLIT_CURRENT);
        in.wait = "";
        CHECK(FillHud(r, 1000, in, s) && s.nextSecs == 0 && !s.status[0]);
        Posted(r, 2000); Started(r);
        in.speedPct = 145; in.speedEvent = "Fast";
        CHECK(FillHud(r, 9000, in, s) && s.phase == N3HUD_FIGHTING && s.runMs == 8000 && s.bossMs == 8000 && s.speedPct == 145 && !strcmp(s.speedEvent, "Fast"));
        CHECK(Won(r, 10000) && FillHud(r, 10500, in, s));
        CHECK(s.phase == N3HUD_QUEUED && s.nextSecs == 4 && !strcmp(s.boss, "Beta") && s.cleared == 1 && s.split[0].state == N3HUD_SPLIT_CLEARED && s.split[0].ms == 9000);
        CHECK(s.speedPct == 0 && !s.speedEvent[0]);  // the speed event only while fighting
        in.on = false;
        CHECK(!FillHud(r, 10500, in, s) && s.mode == N3HUD_HIDE);  // HUD off
        in.on = true; in.pos = 7;
        CHECK(FillHud(r, 10500, in, s) && s.pos == N3HUD_POS_LEFT);  // a bad position draws left
        Posted(r, 15000); Started(r);
        CHECK(Died(r, 20000));
        in.summaryUntil = 20000 + kSummaryShowMs;
        CHECK(FillHud(r, 21000, in, s) && s.mode == N3HUD_SUMMARY && s.outcome == N3HUD_OUT_DIED && !strcmp(s.outcomeText, "Died"));
        CHECK(s.runMs == 19000 && s.cleared == 1 && s.split[1].state == N3HUD_SPLIT_DIED && s.split[2].state == N3HUD_SPLIT_PENDING && strstr(s.status, "Died to Beta"));
        CHECK(!FillHud(r, 20000 + kSummaryShowMs, in, s));  // the card's time is over
        CHECK(s.infHp == 0 && !NoteInfHp(r, 1));  // a finished run notes nothing
        // 2.0.16-test6: the card stays through Training's return home and kSummaryAfterReturnMs after it
        const uint64_t until = 20000 + kSummaryShowMs;
        CHECK(SummaryHold(until, 21000, false) == until);                              // no return: unchanged
        CHECK(SummaryHold(until, 21000, true) == until);                               // returning, plenty left: unchanged
        CHECK(SummaryHold(until, until - 1000, true) == until - 1000 + kSummaryAfterReturnMs);  // returning near the end: extended
        CHECK(SummaryHold(until, until, true) == until && SummaryHold(0, 5000, true) == 0);    // over / none: stays over
        uint64_t u = until;  // a 25 s return (cross-world): the card lasts until 6 s after it ends
        for (uint64_t t = 21000; t <= 46000; t += 100) u = SummaryHold(u, t, true);
        CHECK(u == 46000 + kSummaryAfterReturnMs);
        // 2.0.16-test6: the player's Infinite health while the run is live goes on the card
        Run q;
        CHECK(Begin(q, es, "Test", 1000) && !NoteInfHp(q, 0) && NoteInfHp(q, 1) && !NoteInfHp(q, 1) && NoteInfHp(q, 2) && !NoteInfHp(q, 3) && !NoteInfHp(q, -1));
        CHECK(q.infHp == (N3HUD_INFHP_ON | N3HUD_INFHP_CANTDIE));
        CHECK(FillHud(q, 2000, in, s) && s.infHp == (N3HUD_INFHP_ON | N3HUD_INFHP_CANTDIE));
        Run q2; CHECK(Begin(q2, es, "Test", 1000) && FillHud(q2, 2000, in, s) && s.infHp == 0);  // a new run starts clean
        // 2.0.16-test8: Style Meter's cards wait for the run and its end card (through the return home)
        CHECK(!RushCardHold(Run{}, 5000, 0) && RushCardHold(q2, 2000, 0));
        Posted(q2, 2500); Started(q2); CHECK(Died(q2, 3000) && RushCardHold(q2, 4000, 3000 + kSummaryShowMs) && !RushCardHold(q2, 3000 + kSummaryShowMs, 3000 + kSummaryShowMs));
        // 2.0.16-test11 end card (user 02:14): Style Meter's result card rule, the same code (shared/result_card.h): fades in over 250 ms,
        // A armed after 800 ms closes it at once (350 ms fade), no fixed timer (ResultShowMs 0 = until confirm), Style Meter's card after it
        {
            EndCard e; EndCardOpen(e, 10000, 0);
            CHECK(e.open && EndCardUntil(e) == kNoDeadline && EndCardAlphaPermille(e, 10000) == 0 && EndCardAlphaPermille(e, 10125) == 500 && EndCardAlphaPermille(e, 10250) == 1000);
            CHECK(N3CARD_FADE_IN_MS == 250 && N3CARD_FADE_OUT_MS == 350 && N3CARD_ARM_MS == 800);
            // the button held from the kill does nothing; a press before the arm time does nothing; the card stays (no fixed timer)
            for (uint64_t t = 10000; t < 10800; t += 33) CHECK(!EndCardTick(e, t, true, true, false));
            CHECK(!EndCardTick(e, 10833, true, true, false));   // still held since the kill: must be released first
            CHECK(!EndCardTick(e, 10866, true, false, false));  // released
            CHECK(!EndCardTick(e, 600000, true, false, false) && e.open && EndCardAlphaPermille(e, 600000) == 1000);  // 10 minutes later: still up
            CHECK(!EndCardTick(e, 600033, false, true, false)); // a press while the menu is open / the game is not in front: ignored
            CHECK(!EndCardTick(e, 600066, true, false, false));
            CHECK(EndCardTick(e, 600100, true, true, false) && e.st.closed);  // A: closes now
            CHECK(EndCardUntil(e) == 600100 + N3CARD_FADE_OUT_MS && EndCardAlphaPermille(e, 600275) == 500);
            CHECK(RushCardHold(q2, 600300, EndCardUntil(e)));  // Style Meter's card waits for the fade out: no overlap
            CHECK(!EndCardTick(e, 600450, true, true, false) && !e.open && EndCardAlphaPermille(e, 600450) == 0 && !RushCardHold(q2, 600450, EndCardUntil(e)));
            Run dn = q2; N3RushHud hs; HudInputs hi; hi.summaryUntil = EndCardUntil(e);
            CHECK(!FillHud(dn, 600450, hi, hs));  // gone from the HUD too
            // a press during the arm time that is still held when armed does not count (a fresh press is needed), as Style Meter's
            EndCard f; EndCardOpen(f, 0, 0);
            CHECK(!EndCardTick(f, 100, true, false, false) && !EndCardTick(f, 500, true, true, false) && !EndCardTick(f, 900, true, true, false) && !EndCardTick(f, 950, true, false, false) && EndCardTick(f, 1000, true, true, false));
            // ResultShowMs > 0: it also times out like Style Meter's (fade out at the end), kept through the return home (SummaryHold)
            EndCard g; EndCardOpen(g, 0, 5000);
            CHECK(EndCardUntil(g) == 5000 && EndCardAlphaPermille(g, 4825) == 500 && !EndCardTick(g, 4000, true, false, false));
            CHECK(!EndCardTick(g, 4500, true, false, true) && EndCardUntil(g) == 4500 + kSummaryAfterReturnMs);  // returning: extended
            CHECK(!EndCardTick(g, 4500 + kSummaryAfterReturnMs, true, false, false) && !g.open);
            EndCard bad; EndCardOpen(bad, 0, 900); CHECK(bad.showMs == 0 && EndCardUntil(bad) == kNoDeadline);  // Style Meter's range: 0 or 2000 .. 600000
            // FillHud carries the card's opacity
            HudInputs ha; ha.summaryUntil = kNoDeadline; ha.alphaPermille = 640; N3RushHud hh;
            CHECK(FillHud(dn, 700000, ha, hh) && hh.mode == N3HUD_SUMMARY && hh.alphaPermille == 640 && hh.version >= 3);
            // the source: Style Meter and the end card call the same shared functions (no copy of the rule)
            auto rd = [](const char* path) { std::ifstream f(path, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); return ss.str(); };
            const std::string sm = rd("../style_meter/style_meter_game.h"), sd = rd("../style_meter/style_result_draw.h"), dr = rd("../boss_rematch/bossrush/bossrush_driver.h");
            CHECK(sm.find("N3CardPoll(&cs, now, ok && shown,") != std::string::npos && sm.find("N3CardAlphaNow(&cs, now, g_cfg_sr_show)") != std::string::npos);
            CHECK(sm.find("return N3CardConfirmDown();") != std::string::npos && sm.find("N3CardShowMsClamp(SmIni(ini, \"ResultShowMs\"") != std::string::npos);
            CHECK(sd.find("#define SR_ARM_MS N3CARD_ARM_MS") != std::string::npos && sd.find("return N3CardAlpha(ageMs, showMs, closeMs);") != std::string::npos);
            // test11 (user 02:28): the HUD's place / size rows step like the Style meter's rows (shared/hud_place.h), saved in the ini
            // test12: the default place is the user's (installed ini 02:44: HudX=990 HudY=200 HudScale=100)
            HudPlace pl; CHECK(pl.x == 990 && pl.y == 200 && pl.scale == 100 && kHudDefX == 990 && kHudDefY == 200 && kHudDefScale == 100);
            pl = HudPlaceStep(pl, 0, -1); CHECK(pl.x == 980);  // one 1 % step left
            pl = HudPlaceStep(pl, 0, -1); CHECK(pl.x == 970);
            pl = HudPlaceStep(pl, 1, 1); CHECK(pl.y == 210);
            pl = HudPlaceStep(pl, 0, 0); CHECK(pl.x == 990 && pl.y == 210);  // A: the default place
            { HudPlace old; old.x = -1; old = HudPlaceStep(old, 0, 1); CHECK(old.x == 1000); }  // an old '-1' steps from the default
            CHECK(HudPlaceClamp(-1, kHudDefX) == 990 && HudPlaceClamp(-7, kHudDefY) == 200 && HudPlaceClamp(1500, 0) == 1000 && HudScaleClamp(0) == 100);
            for (int i = 0; i < 200; ++i) pl = HudPlaceStep(pl, 1, 1);
            CHECK(pl.y == 1000);
            pl = HudPlaceStep(pl, 2, 1); CHECK(pl.scale == 115); pl = HudPlaceStep(pl, 2, -1); pl = HudPlaceStep(pl, 2, -1); CHECK(pl.scale == 85);
            for (int i = 0; i < 20; ++i) pl = HudPlaceStep(pl, 2, 1);
            CHECK(pl.scale == 200); pl = HudPlaceStep(pl, 2, 0); CHECK(pl.scale == 100);
            for (int v = 0; v <= 1000; v += 7) for (int d : {-1, 1}) CHECK(N3PlaceStep(v, d) == (((v + 5) / 10 * 10 + d * 10) < 0 ? 0 : ((v + 5) / 10 * 10 + d * 10) > 1000 ? 1000 : (v + 5) / 10 * 10 + d * 10));
            { char tb[40]; HudPlaceText(-1, kHudDefX, tb, sizeof tb); CHECK(!strcmp(tb, "99.0 % (default)")); HudPlaceText(984, kHudDefX, tb, sizeof tb); CHECK(!strcmp(tb, "98.4 %")); }
            { HudInputs hp; hp.place.x = 300; hp.place.y = 5000; hp.place.scale = 10; Run rr; std::vector<Entry> e1(1); e1[0].id = "R0001"; e1[0].name = "A";
              CHECK(Begin(rr, e1, "T", 0) && FillHud(rr, 100, hp, hh) && hh.placeX == 300 && hh.placeY == 1000 && hh.scalePct == 50); }
            const std::string ps = rd("../practice/practice_stats_menu.h"), hu = rd("../boss_rematch/bossrush/bossrush_hud.h");
            CHECK(ps.find("return N3PlaceStep(v, dir);") != std::string::npos && ps.find("return N3StepList(kSty[what].steps, v, dir);") != std::string::npos && ps.find("N3_SIZE_STEPS") != std::string::npos);
            CHECK(sm.find("N3PlaceAnchor(cr.right, g_cfg_sm_x,") != std::string::npos && sm.find("N3PlaceAnchor(cr.bottom, g_cfg_sm_y,") != std::string::npos);
            CHECK(hu.find("IniInt(L\"BossRush\", L\"HudX\", brush::kHudDefX)") != std::string::npos && hu.find("WritePrivateProfileStringW(L\"BossRush\", L\"HudScale\"") != std::string::npos);
            // test12 (user 02:47): the cancel lock rows head the Difficulty values page (every row, every tier; editing makes it Custom
            // from the tier's values, as the other sliders); each speed row names its Ki bar colour in that colour
            { int seen[kModCount] = {0}; for (int i = 0; i < kModCount; ++i) ++seen[ModPageOrder(i)];
              bool perm = true; for (int f = 0; f < kModCount; ++f) perm = perm && seen[f] == 1; CHECK(perm);
              CHECK(ModPageOrder(0) == kMRecovery && ModPageOrder(1) == kMCancelChance && ModPageOrder(2) == kMCancelCd && ModPageOrder(3) == kMBaseSpd); }
            CHECK(ModKiColour(kMFastPct) == 1 && ModKiColour(kMFastW) == 1 && ModKiColour(kMSlowPct) == 2 && ModKiColour(kMOdPct) == 3 && ModKiColour(kMBaseSpd) == 4 && ModKiColour(kMHpPct) == 0 && ModKiColour(kMCancelCd) == 0);
            CHECK(!strncmp(ModInfo(kMCancelChance).label, "Cancel lock", 11) && !strncmp(ModInfo(kMCancelCd).label, "Cancel lock", 11));
            { const std::string mn = rd("../boss_rematch/menu/boss_rush_menu.h"), tg = rd("../training/rush_speed_game.h");
              CHECK(mn.find("add(kItRushMod + brush::ModPageOrder(i));") != std::string::npos && mn.find("N3RkColor(vis, 0)") != std::string::npos);
              CHECK(mn.find("g_rushCfg.difficulty = brush::kDiffCustom;") != std::string::npos);  // a slider edit = Custom, the values kept
              CHECK(tg.find("N3T_API int Nioh3Training_RushKiColors(int on)") != std::string::npos && tg.find("WritePrivateProfileStringA(\"BossAI\", \"RushKiBarColors\"") != std::string::npos); }
            CHECK(dr.find("N3CardConfirmDown()") != std::string::npos && dr.find("brush::EndCardTick(") != std::string::npos && dr.find("kSummaryShowMs") == std::string::npos);
        }
    }
    // ---- presets from a synthetic catalogue ----
    {
        const std::string text = Tsv({
            {"R0001", "Alpha", "Sengoku", "R", "0x0001", "main", "100", "high", "-"},
            {"R0002", "Beta & Gamma", "Sengoku", "R", "0x0002", "main", "100", "high", "-"},
            {"R0003", "Delta", "Sengoku", "R", "0x0003", "main", "100", "high", "-"},
            {"R0004", "Eps", "Heian", "R", "0x0004", "main", "100", "high", "Known bug"},          // warning: never in a preset
            {"R0005", "Zeta", "Heian", "R", "0x0005", "main", "100", "high", "-"},
            {"R0006", "Eta", "Heian", "R", "0x0006", "named-linked-battle", "100", "high", "-"},  // not 'main'
            {"R0007", "Theta", "Keian DLC", "R", "0x0007", "main", "100", "high", "-"},
            {"R0008", "Iota", "Keian DLC", "R", "0x0008", "optional-crucible-story", "100", "high", "-"},
            {"R0009", "Kappa", "Rift", "R", "0x0009", "prologue", "100", "high", "-"},
            {"R000A", "Lambda", "Heian", "R", "0x000A", "main", "-", "-", "-"},                  // no Fight now start point
            {"D000B", "Mu", "Heian", "D", "0x000B", "main", "100", "high", "-"},                 // not route R
            {"XNu", "Nu", "Heian", "X", "-", "-", "-", "-", "-"},
        });
        std::vector<rcore::Row> rows;
        CHECK(rcore::ParseCatalogue(text, rows) == 12);
        CHECK(!strcmp(rows[0].missionClass, "main") && !strcmp(rows[8].missionClass, "prologue") && !rows[11].missionClass[0]);
        CHECK(PresetIds(kStory, rows) == (V{"R0009", "R0001", "R0002", "R0003", "R0005"}));
        CHECK(PresetIds(kDlc, rows) == V{"R0007"});
        CHECK(PresetIds(kGauntlet, rows) == (V{"R0003", "R0005"}));  // last single-boss main fight of Sengoku, then Heian
        CHECK(PresetIds(kCustom, rows).empty());
        CHECK(!strcmp(PresetName(kStory), "Main story") && !strcmp(PresetName(99), "?") && !strcmp(PresetKey(kDlc), "dlc") && !strcmp(PresetName(kCustom), "Custom"));
        CHECK(kCustom == kPresetCount - 1);  // Custom last: the copy row cycles the others
        CHECK(PresetIds(kStory, {}).empty());
        CHECK(PresetIds(kFinales, rows) == (V{"R0003", "R0005", "R0007"}));   // the last main fight of every region (DLC too)
        CHECK(PresetIds(kHardest5, rows) == PresetIds(kFinales, rows));        // fewer than five finales: all of them
        CHECK(PresetIds(kEverything, rows) == (V{"R0001", "R0002", "R0003", "R0005", "R0006", "R0007", "R0008", "R0009"}));
        CHECK(PresetIds(kBase, rows) == (V{"R0001", "R0002", "R0003", "R0005", "R0006", "R0009"}));
        CHECK(PresetIds(kKeian, rows) == (V{"R0007", "R0008"}) && PresetIds(kShimabara, rows).empty());
        CHECK(PresetIds(kSengoku, rows) == (V{"R0001", "R0002", "R0003"}) && PresetIds(kHeian, rows) == (V{"R0005", "R0006"}));
        CHECK(PresetIds(kDuos, rows) == V{"R0002"});
        // short runs (3 - 5 bosses on the shipped catalogue): rules over region / mission_class / names, never an id list
        CHECK(PresetIds(kOpeners, rows) == (V{"R0001", "R0005"}));  // the first single-boss main fight of each base-game region
        CHECK(PresetIds(kSengokuStory, rows) == (V{"R0001", "R0002", "R0003"}) && PresetIds(kHeianStory, rows) == V{"R0005"});
        CHECK(PresetIds(kKeianSolos, rows) == (V{"R0007", "R0008"}) && PresetIds(kShimabaraSolos, rows).empty());
        CHECK(PresetIds(kTagTeams, rows) == V{"R0002"} && PresetIds(kWarlords, rows).empty());  // Alpha / Delta: kind unknown
        for (int p = 0; p < kPresetCount; ++p) {
            CHECK(PresetShort(p) == (p >= kOpeners && p <= kDojoVeteran) && !(PresetShort(p) && PresetRandom(p)));
            if (PresetShort(p)) CHECK(!strcmp(PresetGroup(p), "Short runs (3 - 5 bosses)") && (int)PresetIds(p, rows).size() <= kShortMax);
        }
        {
            rcore::Row a; snprintf(a.name, sizeof a.name, "Alpha");
            rcore::Row b; snprintf(b.name, sizeof b.name, "Alpha & Beta");
            rcore::Row c; snprintf(c.name, sizeof c.name, "A & B & C");
            rcore::Row t; snprintf(t.name, sizeof t.name, "A & B & Ca...");
            CHECK(BossCount(a) == 1 && BossCount(b) == 2 && BossCount(c) == 3 && BossCount(t) == 0);
        }
        // names and keys are unique (the saved preset and every record key by them; RushRecPresetOf maps a run label back by name)
        for (int p = 0; p < kPresetCount; ++p)
            for (int q = p + 1; q < kPresetCount; ++q) CHECK(strcmp(PresetName(p), PresetName(q)) && strcmp(PresetKey(p), PresetKey(q)));
        for (int p = 0; p < kPresetCount; ++p) CHECK(strlen(PresetName(p)) <= 26);  // the picker's name column
        // the arena pick list (arena_pick_calc.h, shared by Training - Choose an arena and Boss Rush's arena picker): the filter stop,
        // one A-Z run by name, favorites first; the page's own membership rule
        {
            rcore::ListCycle lc;
            rcore::BuildListCycle(rows, lc);
            auto noFav = [](size_t) { return false; };
            const std::vector<int> all = rcore::ArenaPickItems(rows, lc, 0, 1000, ArenaListRow, noFav);
            CHECK(all.size() == 10);  // R0001..R0009 (Eps too: a warning hides a row from presets, not from the arena list) and D000B; no R000A, no XNu
            for (size_t i = 1; i < all.size(); ++i) CHECK(!rcore::CaseLess(rows[(size_t)(all[i] - 1000)].name, rows[(size_t)(all[i - 1] - 1000)].name));
            for (int it : all) CHECK(it >= 1000 && ArenaListRow(rows[(size_t)(it - 1000)]));
            auto fav = [](size_t i) { return i == 4 || i == 8; };  // Zeta, Kappa
            const std::vector<int> f = rcore::ArenaPickItems(rows, lc, 0, 0, ArenaListRow, fav);
            CHECK(f.size() == all.size() && f[0] == 8 && f[1] == 4 && f[2] == 0);  // favorites first (A-Z among them), then Alpha
            int favStop = -1, heian = -1;
            for (int st = 0; st < lc.Stops(); ++st) {
                if (lc.Kind(st) == 4) favStop = st;
                if (lc.Kind(st) == 2 && !strcmp(lc.Label(st), "Heian")) heian = st;
            }
            CHECK(favStop > 0 && rcore::ArenaPickItems(rows, lc, favStop, 0, ArenaListRow, fav) == (std::vector<int>{8, 4}));
            CHECK(rcore::ArenaPickItems(rows, lc, favStop, 0, ArenaListRow, noFav).empty());
            CHECK(heian > 0);
            for (int it : rcore::ArenaPickItems(rows, lc, heian, 0, ArenaListRow, noFav)) CHECK(!strcmp(rows[(size_t)it].region, "Heian"));
            CHECK(rcore::ArenaPickItems(rows, lc, heian, 0, ArenaListRow, noFav).size() == 4);  // Eps, Zeta, Eta, Mu
            // Training's own membership: the same rows plus a Picture Scroll arena (Waves), never a scroll fight or an X row
            rcore::Row w; snprintf(w.id, sizeof w.id, "E00"); snprintf(w.name, sizeof w.name, "Scroll"); snprintf(w.region, sizeof w.region, "Waves"); w.route = rcore::kE;
            rcore::Row x; x.route = rcore::kX; x.fightStart = 5; snprintf(x.region, sizeof x.region, "Heian");
            CHECK(rcore::TrainingArenaRow(w) && !ArenaListRow(w) && !rcore::TrainingArenaRow(x));
            for (const auto& r : rows) if (ArenaListRow(r)) CHECK(rcore::TrainingArenaRow(r));
        }
        // random: the same seed = the same draw, a different seed (usually) another; always distinct candidates, never a Dojo row
        {
            const V a = PresetIds(kRandom5, rows, 7), b = PresetIds(kRandom5, rows, 7), q = PresetIds(kQuick3, rows, 7);
            CHECK(a == b && a.size() == 5 && q.size() == 3 && IndexOf(q, "R0002") < 0);
            bool differs = false;
            for (uint32_t sd = 1; sd < 20 && !differs; ++sd) differs = PresetIds(kRandom5, rows, sd) != a;
            CHECK(differs);
            for (const auto& id : PresetIds(kRandom10, rows, 3)) CHECK(IndexOf(PresetIds(kEverything, rows), id) >= 0);
            CHECK(PresetIds(kRandom10, rows, 3).size() == 8);  // the pool is smaller than ten
            CHECK(PresetRandom(kQuick3) && PresetRandom(kRandom10) && !PresetRandom(kStory));
        }
        // test11 (user 2:17 / 2:18): presets never depend on the save; DLC rows the player does not own (locked) are left out of every
        // preset and every random draw, the rest unchanged
        {
            std::vector<char> lock(rows.size(), 0); lock[6] = lock[7] = 1;  // R0007 / R0008: Keian DLC, not owned
            const std::vector<char> none(rows.size(), 0);
            for (int p = 0; p < kPresetCount; ++p) {
                CHECK(PresetIds(p, rows, 5, &none) == PresetIds(p, rows, 5));
                for (const auto& id : PresetIds(p, rows, 5, &lock)) CHECK(id != "R0007" && id != "R0008");
            }
            CHECK(PresetIds(kDlc, rows, 0, &lock).empty() && PresetIds(kKeian, rows, 0, &lock).empty());
            CHECK(PresetIds(kFinales, rows, 0, &lock) == (V{"R0003", "R0005"}));
            CHECK(PresetIds(kStory, rows, 0, &lock) == PresetIds(kStory, rows));
            for (uint32_t sd = 1; sd < 40; ++sd) {
                const V d = PresetIds(kRandom10, rows, sd, &lock);
                CHECK(d.size() == 6 && IndexOf(d, "R0007") < 0 && IndexOf(d, "R0008") < 0);  // 8 candidates - 2 locked: all the others drawn
            }
            // a row's readiness: technical facts only (RowCan has no save-progress field); summon or own arena is enough
            RowCan c; CHECK(!strcmp(RowWhy(c), "not in the boss catalogue"));
            c.inCatalogue = true; c.pictureScroll = true; CHECK(!strcmp(RowWhy(c), "a Picture Scroll has no boss arena"));
            c.pictureScroll = false; CHECK(!strcmp(RowWhy(c), "no Fight now route"));
            c.bossRoute = true; CHECK(RowWhy(c) == nullptr);
            c.dlc = "Buy DLC support Team Ninja!"; c.summon = nullptr; CHECK(!strcmp(RowWhy(c), "Buy DLC support Team Ninja!"));
            c.dlc = nullptr; c.summon = "Training cannot summon it outside its arena"; c.ownArena = nullptr; CHECK(RowWhy(c) == nullptr);
            c.ownArena = "arena warp off"; CHECK(!strcmp(RowWhy(c), "Training cannot summon it outside its arena"));
            c.summon = nullptr; CHECK(RowWhy(c) == nullptr);
        }
        // yokai / human by name; a mixed or unknown fight is in neither
        CHECK(BossKind("Gozuki") == kKindYokai && BossKind("Takeda Shingen") == kKindHuman && BossKind("Alpha") == kKindUnknown);
        {
            rcore::Row y; snprintf(y.name, sizeof y.name, "Enenra & Jakotsu-baba");
            rcore::Row h; snprintf(h.name, sizeof h.name, "Okita Soji");
            rcore::Row m; snprintf(m.name, sizeof m.name, "Okita Soji & Onryoki & Tokugawa Yoshinobu");
            rcore::Row s; snprintf(s.name, sizeof s.name, "Ryomen Sukuna (The Mystery of Rajomon)");
            rcore::Row t; snprintf(t.name, sizeof t.name, "Gozuki & Mezuki & Onryoki & Hiruko...");
            CHECK(RowKind(y) == kKindYokai && RowKind(h) == kKindHuman && RowKind(m) == kKindMixed && RowKind(s) == kKindYokai && RowKind(t) == kKindUnknown);
        }
        for (int p = 0; p < kPresetCount; ++p) CHECK(PresetGroup(p) && PresetHelp(p) && strcmp(PresetName(p), "?"));
        // every preset key loads back
        for (int p = 0; p < kPresetCount; ++p) { Settings s; s.preset = p; Settings t; CHECK(LoadText(SaveText(s), t) && t.preset == p); }
    }
    // ---- presets from the shipped catalogue (argv[1]) ----
    if (argc > 1) {
        std::ifstream f(argv[1], std::ios::binary);
        std::stringstream ss; ss << f.rdbuf();
        std::vector<rcore::Row> rows;
        const int n = rcore::ParseCatalogue(ss.str(), rows);
        CHECK(n > 50);
        for (int p = 0; p < kCustom; ++p) {
            const V ids = PresetIds(p, rows, 12345);
            std::printf("preset %s (%d):", PresetName(p), (int)ids.size());
            for (const auto& id : ids) for (const auto& r : rows) if (id == r.id) std::printf(" %s=%s;", r.id, r.name);
            std::printf("\n");
            CHECK(!ids.empty() && (int)ids.size() <= kMaxEntries);
            for (const auto& id : ids) {  // every preset id is a catalogue row with a Fight now route and no warning
                const rcore::Row* row = nullptr;
                for (const auto& r : rows) if (id == r.id) row = &r;
                CHECK(row && row->route == rcore::kR && row->fightStart && !row->warning[0]);
            }
        }
        const V story = PresetIds(kStory, rows), dlc = PresetIds(kDlc, rows), g = PresetIds(kGauntlet, rows);
        CHECK(story.front() == "RC1D9" && IndexOf(story, "R1CBC") == 1 && IndexOf(story, "RB24D") < 0);  // prologue first; the warned row is left out
        for (const auto& id : dlc) CHECK(IndexOf(story, id) < 0);
        CHECK(IndexOf(dlc, "RF8CE") >= 0 && IndexOf(dlc, "R1359") >= 0);
        CHECK(g.size() >= 3 && g.size() <= 6);
        // the shipped catalogue: Everything fits the cap; the kinds and eras are what they say
        const V all = PresetIds(kEverything, rows), yk = PresetIds(kYokai, rows), hu = PresetIds(kHumans, rows), dj = PresetIds(kDojo, rows);
        CHECK((int)all.size() < kMaxEntries && all.size() >= 60);
        CHECK(IndexOf(yk, "R2EE9") >= 0 && IndexOf(yk, "R15FF") < 0 && IndexOf(hu, "R15FF") >= 0 && IndexOf(hu, "R2EE9") < 0 && IndexOf(hu, "R1DEA") < 0);
        CHECK(dj.size() == 9 && IndexOf(hu, "RF5E5") < 0);
        CHECK(PresetIds(kHardest5, rows) == (V{"R0C12", "RA4B4", "R1DEA", "RB3FE", "R4A21"}));
        CHECK(PresetIds(kQuick3, rows, 99).size() == 3 && PresetIds(kRandom10, rows, 99).size() == 10);
        for (const auto& id : PresetIds(kRandom10, rows, 99)) CHECK(IndexOf(dj, id) < 0);
        // the short runs on the shipped catalogue: 3 - 5 bosses each, exactly these (a catalogue change shows up here)
        for (int p = kOpeners; p <= kDojoVeteran; ++p) { const size_t k = PresetIds(p, rows).size(); CHECK(k >= 3 && k <= (size_t)kShortMax); }
        CHECK(PresetIds(kOpeners, rows) == (V{"R1CBC", "R2EE9", "R3513", "R4D8E"}));
        CHECK(PresetIds(kSengokuStory, rows) == (V{"R1CBC", "R0034", "R1C7C", "R0F7F", "R15FF"}));
        CHECK(PresetIds(kHeianStory, rows) == (V{"RC72E", "R2EE9", "R9A25", "REA75", "R7B35"}));
        CHECK(PresetIds(kEdoStory, rows) == (V{"R3513", "R0C12", "RA4B4"}));  // RB24D (A Sinister End) has a catalogue warning
        CHECK(PresetIds(kBakumatsuStory, rows) == (V{"R4D8E", "R401E", "R1DEA"}));
        CHECK(PresetIds(kKeianSolos, rows) == (V{"R1359", "RB3FE", "RDC12", "R3B58"}));
        CHECK(PresetIds(kShimabaraSolos, rows) == (V{"RF8CE", "R7BAC", "R4419", "R9C20"}));
        CHECK(PresetIds(kCrucibleYokai, rows) == (V{"R1352", "R23E5", "RCC53", "RDC12"}));
        CHECK(PresetIds(kWarlords, rows) == (V{"R1CBC", "R15FF", "R7B35", "R4D8E"}));
        CHECK(PresetIds(kDuellists, rows) == (V{"RC362", "R5CC4", "R3B58", "R4419"}));
        CHECK(PresetIds(kTagTeams, rows) == (V{"R0034", "R1C7C", "R9A25", "R0C12", "RA4B4"}));
        CHECK(PresetIds(kDojoVeteran, rows) == (V{"R1A5E", "R9BE4", "R2826"}));
        {   // no DLC owned: the DLC rows leave every short run (the existing DLC check), the base-game ones stay
            std::vector<char> lock(rows.size(), 0);
            for (size_t i = 0; i < rows.size(); ++i) lock[i] = IsDlcRegion(rows[i].region) ? 1 : 0;
            CHECK(PresetIds(kKeianSolos, rows, 0, &lock).empty() && PresetIds(kShimabaraSolos, rows, 0, &lock).empty());
            CHECK(PresetIds(kCrucibleYokai, rows, 0, &lock) == (V{"R1352", "R23E5", "RCC53"}) && PresetIds(kDuellists, rows, 0, &lock) == (V{"RC362", "R5CC4"}));
            CHECK(PresetIds(kOpeners, rows, 0, &lock) == PresetIds(kOpeners, rows) && PresetIds(kTagTeams, rows, 0, &lock) == PresetIds(kTagTeams, rows));
        }
        // the arena picker: Training's arena list (no Picture Scrolls, no X rows), grouped by region in catalogue order, A-Z inside
        const std::vector<int> ap = ArenaPickOrder(rows);
        CHECK(ap.size() >= 60);
        for (size_t i = 0; i < ap.size(); ++i) {
            const rcore::Row& r = rows[(size_t)ap[i]];
            CHECK(ArenaListRow(r) && r.route != rcore::kE && r.route != rcore::kX);
            if (i && !strcmp(rows[(size_t)ap[i - 1]].region, r.region)) CHECK(!rcore::CaseLess(r.name, rows[(size_t)ap[i - 1]].name));
        }
        CHECK(!strcmp(rows[(size_t)ap.front()].region, "Sengoku"));
    }
    // ---- run state ----
    {
        Run r;
        CHECK(!Begin(r, {}, "x", 10) && r.phase == kIdle);
        std::vector<Entry> es(3);
        es[0].id = "A"; es[0].name = "Alpha"; es[1].id = "B"; es[1].name = "Beta"; es[2].id = "C"; es[2].name = "Gamma";
        CHECK(Begin(r, es, "Main story", 1000) && r.Active() && r.phase == kQueued && r.cur == 0 && r.Total() == 3);
        CHECK(!Begin(r, es, "again", 1001));  // one run at a time
        CHECK(WantPost(r, 1000));
        Posted(r, 1100);
        CHECK(r.phase == kStarting && !WantPost(r, 2000) && !StartTimedOut(r, 1100 + kStartTimeoutMs) && StartTimedOut(r, 1101 + kStartTimeoutMs));
        Started(r);
        CHECK(r.phase == kFighting);
        CHECK(Won(r, 61000) && r.phase == kQueued && r.cur == 1 && r.e[0].cleared && r.e[0].splitMs == 60000);
        CHECK(NextInSecs(r, 61000) == 4 && NextInSecs(r, 61001) == 4 && NextInSecs(r, 62000) == 3 && NextInSecs(r, 64001) == 1 && NextInSecs(r, 65000) == 0);  // Next: in 4..1
        CHECK(!WantPost(r, 61000) && WantPost(r, 61000 + kBetweenMs) && r.Segment(62000) == 1000 && r.Elapsed(62000) == 61000);
        CHECK(!Won(r, 62000) && !Died(r, 62000));  // queued: no fight to win or die in
        Posted(r, 66000); Started(r);
        CHECK(Won(r, 91000) && r.e[1].splitMs == 30000 && r.cur == 2);
        Posted(r, 96000); Started(r);
        CHECK(Won(r, 101000) && r.phase == kDone && r.outcome == kCleared && !r.Active() && r.Cleared() == 3 && r.Elapsed(999999) == 100000);
        CHECK(r.Current() && r.Current()->id == "C" && r.Segment(200000) == 0);
        Finish(r, kAborted, 300000, "late");  // a finished run stays finished
        CHECK(r.outcome == kCleared && r.tEnd == 101000);
        // a death always ends the run, and nothing afterwards (the game's retry, Training's auto-retry, a later kill) continues it
        CHECK(Begin(r, es, "Gauntlet", 5) && r.phase == kQueued && r.deaths == 0 && r.Cleared() == 0);
        Posted(r, 10); Started(r);
        CHECK(Won(r, 20) && r.cur == 1);
        Posted(r, 30); Started(r);
        CHECK(Died(r, 40) && r.phase == kDone && !r.Active() && r.outcome == kDiedEnd && r.e[1].deaths == 1 && r.Cleared() == 1);
        CHECK(!strcmp(r.why, "Died to Beta (2/3)") && !strcmp(OutcomeText(r.outcome), "Died") && r.Elapsed(99999) == 35);
        CHECK(!Died(r, 50) && !Won(r, 60) && !WantPost(r, 99999) && NextInSecs(r, 41) == 0);
        Posted(r, 70); Started(r);
        CHECK(r.phase == kDone && r.cur == 1 && r.Cleared() == 1 && r.deaths == 1);
        // a death on the first boss, still starting
        CHECK(Begin(r, es, "Custom", 100) && WantPost(r, 100));
        Posted(r, 110);
        CHECK(Died(r, 120) && r.outcome == kDiedEnd && !strcmp(r.why, "Died to Alpha (1/3)"));
        // abort while queued, then a fresh run
        CHECK(Begin(r, es, "Custom", 50) && !Died(r, 55) && r.Active());  // queued: no fight to die in
        Finish(r, kAborted, 60, "ended from the menu");
        CHECK(r.phase == kDone && r.outcome == kAborted && !strcmp(OutcomeText(r.outcome), "Ended") && !strcmp(r.why, "ended from the menu"));
        CHECK(Begin(r, es, "Custom", 70) && r.Active());
    }
    // ---- win observer ----
    {
        WinWatch w;
        CHECK(!w.Step(1, 1, false, 100));          // not armed
        w.Arm(5);
        CHECK(!w.Step(5, 3, true, 100));           // boss mode on, no end yet
        CHECK(!w.Step(6, 3, false, 200));          // end seen: settling
        CHECK(!w.Step(6, 3, false, 200 + kWinSettleMs - 1));
        CHECK(w.Step(6, 3, false, 200 + kWinSettleMs) && !w.armed);
        CHECK(!w.Step(7, 3, false, 99999));        // fires once
        // a multi-phase fight: the next BossBattleMode starts inside the settle window, so the first end is not the win
        w.Arm(10);
        CHECK(!w.Step(11, 4, false, 1000) && !w.Step(11, 5, true, 2000) && !w.Step(11, 5, true, 9000));
        CHECK(!w.Step(12, 5, false, 10000) && w.Step(12, 5, false, 10000 + kWinSettleMs));
        // Training's roster still pending: held, the settle starts again when it lets go
        w.Arm(0);
        CHECK(!w.Step(1, 1, false, 100) && !w.Step(1, 1, false, 100 + kWinSettleMs, kWinSettleMs, true));
        CHECK(!w.Step(1, 1, false, 200 + kWinSettleMs) && w.Step(1, 1, false, 100 + 2 * kWinSettleMs));
        w.Arm(3); w.Disarm();
        CHECK(!w.Step(9, 9, false, 1 << 30));
    }
    // ---- death observer ----
    {
        DeathEdge d;
        CHECK(!d.Step(true, false));               // first sample dead (a load into a dead state): no edge
        CHECK(!d.Step(true, true) && d.Step(true, false) && !d.Step(true, false));
        CHECK(!d.Step(false, true) && !d.Step(true, true) && !d.Step(false, false) && d.Step(true, false));  // unknown never counts
        d.Reset();
        CHECK(!d.Step(true, false));
    }
    // ---- time text ----
    {
        char b[24];
        CHECK(!strcmp(TimeText(0, b, sizeof b), "0:00.0") && !strcmp(TimeText(61234, b, sizeof b), "1:01.2") && !strcmp(TimeText(3725000, b, sizeof b), "1:02:05"));
    }
    // ---- Rush modifiers: source contract (run from mod/Nioh3BossRematch, as build.bat does) ----
    // The rush page shows the Boss Matches page's own pre-pick rows (AddBossFightItems, the same item ids), so the same row text,
    // handlers and saved values apply to every rush fight. No copy of their logic, no death setting left.
    {
        auto slurp = [](const char* path) { std::ifstream f(path, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); return ss.str(); };
        auto count = [](const std::string& s, const std::string& w) { int k = 0; for (size_t at = s.find(w); at != std::string::npos; at = s.find(w, at + 1)) ++k; return k; };
        const std::string menu = slurp("../boss_rematch/menu/boss_rush_menu.h"), rem = slurp("../boss_rematch/rematch.cpp");
        CHECK(!menu.empty() && !rem.empty());
        CHECK(count(menu, "AddBossFightItems(add);") == 2);  // idle page and running page
        const size_t pg = rem.find("static void ItemsPageRematch(ItemAdd& add) {");
        CHECK(pg != std::string::npos && rem.find("AddBossFightItems(add);", pg) < rem.find("add.BossList()", pg));  // Boss Matches: the same rows, before the boss list
        CHECK(menu.find("bool IsRushItem(int item) { return item >= kItRushStart && item < kItRushLast; }") != std::string::npos);  // rush handlers never take a modifier row
        {   // test11 (user 2:17): no Boss Rush boss pick reads save progress (g_status = Boss Matches' beaten-on-this-save state); the only
            // g_status read left is RushArenaWhy's copy of CanMatchArena's clear-guard check (rematch.cpp), not a boss filter
            const std::string st = slurp("../boss_rematch/bossrush/bossrush_state.h"), drv = slurp("../boss_rematch/bossrush/bossrush_driver.h"),
                              rec = slurp("../boss_rematch/bossrush/bossrush_records.h"), lst = slurp("../boss_rematch/bossrush/bossrush_list_calc.h");
            const size_t a = st.find("const char* RushRowWhy(int row) {"), b = st.find("\n}", a);
            CHECK(a != std::string::npos && b != std::string::npos);
            const std::string body = a != std::string::npos && b != std::string::npos ? st.substr(a, b - a) : std::string("g_status");
            CHECK(body.find("g_status") == std::string::npos && body.find("beaten") == std::string::npos && body.find("DlcLockForRow(row)") != std::string::npos);
            CHECK(count(st, "g_status") == 1 && st.find("g_status[(size_t)row].load() != 2 && !g_clearGuardOk") != std::string::npos);
            CHECK(drv.find("g_status") == std::string::npos && rec.find("g_status") == std::string::npos && menu.find("g_status") == std::string::npos && lst.find("g_status") == std::string::npos);
            CHECK(st.find("brush::PresetIds(preset, g_rows, g_rushShuffle, &RushDlcLocked())") != std::string::npos);
            CHECK(menu.find("rcore::DlcLockRowName()") != std::string::npos);  // the pick list blocks a DLC row as Boss Matches' lists do
        }
        for (const char* w : {"DeathCfgToggle", "LvSyncToggle", "NoFinToggle", "TuneStep", "Nioh3Training_SetDeathCfg", "Nioh3Training_SetNoFinisher", "Nioh3Training_SetTuning"})
            CHECK(menu.find(w) == std::string::npos);  // no second copy of their logic
        CHECK(menu.find("kItRushDeath") == std::string::npos && menu.find("onDeath") == std::string::npos);
        // the modifier ids are outside the rush item range (fight rules are negative, Practice stats 0xD0000+)
        CHECK(rem.find("constexpr int kItDeathCut = -20") != std::string::npos);
    }
    // ---- difficulty presets / custom values / the per-boss config ----
    {
        const Mods d = DiffMods(kDiffDefault), v = DiffMods(kDiffVeteran), m = DiffMods(kDiffDemon), n = DiffMods(kDiffNightmare);
        CHECK(ModsStock(d) && !ModsStock(v) && !ModsStock(m) && !ModsStock(n));
        { const N3RushCfg dc = BuildRushCfg(d, 0, 1); CHECK(dc.on && BuildRushCfg(d, 7, 1).on && N3RushSpeedStock(&dc) && dc.hpPct == 100); }  // test11: Default on for the base-game HP, stock speed
        CHECK(v.v[kMChance] == 30 && m.v[kMChance] == 45 && n.v[kMChance] == 55);
        CHECK(v.v[kMEnrage] == 10 && m.v[kMEnrage] == 20 && n.v[kMEnrage] == 25);
        CHECK(v.v[kMHpPct] == 102 && v.v[kMDmgPct] == 102 && m.v[kMHpPct] == 104 && m.v[kMDmgPct] == 104 && n.v[kMHpPct] == 106 && n.v[kMDmgPct] == 106);  // test11: very light (user 02:09 / 02:20)
        CHECK(d.v[kMDmgPct] == 100 && ModInfo(kMDmgPct).def == 100 && ModInfo(kMDmgPct).lo == 50 && ModInfo(kMDmgPct).hi == 300 && ModInfo(kMMomDmg).hi == 10);  // Custom range kept, default 100
        for (int dd = 0; dd < kDiffCustom; ++dd) { const Mods x = DiffMods(dd); CHECK(x.v[kMMomDmg] == 0 && x.v[kMDmgPct] == 100 + 2 * dd && x.v[kMDmgPct] == x.v[kMHpPct]); for (int k = 0; k < 40; ++k) CHECK(BuildRushCfg(x, k, 1).dmgPct == x.v[kMDmgPct]); }  // no momentum damage: no stacking
        // 2.0.16-test8 health rule (user: only modest HP increases): Default stock, each tier a small step (<= 5 points), none above +25 %,
        // and the bosses' health never grows along the run (momentum is damage / speed only): no stacking
        CHECK(d.v[kMHpPct] == 100 && n.v[kMHpPct] == 106 && ModInfo(kMHpPct).lo == 100 && ModInfo(kMHpPct).hi == 150);  // test11: base game, Custom 100 .. 150
        // 2.0.16-test8 light tempo retune (user 01:11): every changed value within 20 % of test7's table; slower weighs more, the rest less
        {   static const int old[3][kModCount] = {
                {35, 10, 50, 130, 20, 80, 10, 130, 6, 20, 103, 150, 3, 1, 70, 100, 20, 6000},  // test7 table (the tempo retune's base)
                {50, 20, 45, 145, 15, 75, 20, 150, 8, 25, 106, 200, 5, 2, 50, 110, 30, 4500},
                {65, 25, 40, 160, 10, 70, 25, 170, 10, 30, 110, 260, 6, 2, 35, 115, 40, 3500}};
            for (int t = 0; t < 3; ++t) {
                const Mods x = DiffMods(kDiffVeteran + t);
                for (int f = 0; f < kMCancelChance; ++f) if (f != kMDmgPct && f != kMMomDmg) CHECK(std::abs(x.v[f] - old[t][f]) * 100 <= 20 * old[t][f]);
                const int sumNew = x.v[kMFastW] + x.v[kMSlowW] + x.v[kMOdW] + x.v[kMTempoW], sumOld = old[t][kMFastW] + old[t][kMSlowW] + old[t][kMOdW] + old[t][kMTempoW];
                CHECK(x.v[kMSlowW] * sumOld > old[t][kMSlowW] * sumNew);  // slower: a bigger share of the events
                CHECK(x.v[kMChance] < old[t][kMChance] && x.v[kMBaseSpd] <= old[t][kMBaseSpd]);  // more time at the base, base not higher
            }
        }
        for (int dd = 0; dd < kDiffCustom; ++dd) {
            const Mods x = DiffMods(dd);
            CHECK(x.v[kMHpPct] >= 100 && x.v[kMHpPct] <= 106 && (dd == 0 || x.v[kMHpPct] - DiffMods(dd - 1).v[kMHpPct] == 2));
            for (int k = 0; k < 40; ++k) CHECK(BuildRushCfg(x, k, 1).hpPct == x.v[kMHpPct]);
        }
        // test11 real max HP (rush_speed.h): base-game (learned) x tier; unknown base = the spawned value; hits scaled only if the write is undone
        CHECK(N3RushHpTarget(39165, 13515, 106) == 14325 && N3RushHpTarget(39165, 0, 100) == 39165 && N3RushHpTarget(45692, 0, 102) == 46605);
        {   // user 02:24: no hit multiplier at all: the player's hits on a rush boss are 100 % whatever the tier (and the fallback is gone)
            std::ifstream f("../training/rush_speed_game.h", std::ios::binary); std::stringstream ss; ss << f.rdbuf(); const std::string g = ss.str();
            CHECK(!g.empty() && g.find("g_rush_hpFallback") == std::string::npos && g.find("InterlockedExchange(&g_rush_toBoss, g_rhp.act && g_rhp.comp > 100 ? g_rhp.comp : 100); InterlockedExchange(&g_rush_byBoss, c.dmgPct);") != std::string::npos);  // test13: >= 100 always (arena level compensation only raises)
        }
        CHECK(N3RushHomeLearnOk(0, 0x10, 0x10, 13515, 13515) && !N3RushHomeLearnOk(1, 0x10, 0x10, 13515, 13515) && !N3RushHomeLearnOk(0, 0x10, 0xB1, 39165, 39165)
              && !N3RushHomeLearnOk(0, 0x10, 0x10, 9000, 13515) && !N3RushHomeLearnOk(0, 0, 0, 1, 1));
        CHECK(BuildRushCfg(n, 7, 1).hpPct == 106 && BuildRushCfg(d, 0, 1).hpPct == 100);  // test11: real max HP x the tier (Training), hits unscaled
        CHECK(BuildRushCfg(d, 0, 1).on == 1 && ModsStock(d));  // Default is stock but still on: every boss gets its base-game max HP
        { Mods lo = d; lo.v[kMHpPct] = 30; CHECK(ClampMods(lo).v[kMHpPct] == 100); }
        CHECK(v.v[kMOdW] > 0 && m.v[kMOdW] > v.v[kMOdW] && n.v[kMOdSec] == 9 && n.v[kMOdPct] == 170 && n.v[kMFastPct] == 150);  // rhythm2: 160 x base 108 hit the 170 cap (= overdrive)
        CHECK(m.v[kMMomDmg] == 0 && n.v[kMMomDmg] == 0 && n.v[kMMomSpd] == 2 && v.v[kMRecovery] == 70 && m.v[kMRecovery] == 50 && n.v[kMRecovery] == 35);
        CHECK(d.v[kMBaseSpd] == 100 && v.v[kMBaseSpd] == 100 && m.v[kMBaseSpd] == 105 && n.v[kMBaseSpd] == 108);
        for (int f : {kMChance, kMEnrage, kMFastPct, kMOdW, kMOdPct, kMOdSec, kMTempoW, kMHpPct, kMDmgPct, kMMomDmg, kMMomSpd, kMBaseSpd})
            CHECK(d.v[f] <= v.v[f] && v.v[f] <= m.v[f] && m.v[f] <= n.v[f]);  // each tier at least as hard
        CHECK(v.v[kMRecovery] > m.v[kMRecovery] && m.v[kMRecovery] > n.v[kMRecovery]);  // move cancelling: sooner each tier
        // move-cancel lockout: a chance per attack and a cooldown after a cancel; more and sooner each tier, Default = off (100 / 0)
        CHECK(d.v[kMCancelChance] == 100 && d.v[kMCancelCd] == 0);
        CHECK(v.v[kMCancelChance] == 15 && v.v[kMCancelCd] == 12000 && m.v[kMCancelChance] == 25 && m.v[kMCancelCd] == 9000 && n.v[kMCancelChance] == 35 && n.v[kMCancelCd] == 7000);
        // test10: the lockout is at least twice test8's on every tier and the chance lower (user 01:33 'lock noticeably longer')
        CHECK(v.v[kMCancelCd] >= 2 * 6000 && m.v[kMCancelCd] >= 2 * 4500 && n.v[kMCancelCd] >= 2 * 3500 && v.v[kMCancelChance] < 20 && m.v[kMCancelChance] < 30 && n.v[kMCancelChance] < 40);
        CHECK(n.v[kMCancelCd] == ClampMod(kMCancelCd, n.v[kMCancelCd]) && v.v[kMCancelCd] == ClampMod(kMCancelCd, v.v[kMCancelCd]));  // inside the Custom editor's range
        CHECK(BuildRushCfg(n, 0, 1).cancelChancePct == 35 && BuildRushCfg(n, 0, 1).cancelCdMs == 7000 && BuildRushCfg(d, 0, 1).cancelChancePct == 100);
        { const Mods old = ModsParse("0,0,0,100,0,100,0,100,6,0,100,100,0,0,50,100", d); CHECK(old.v[kMRecovery] == 50 && old.v[kMCancelChance] == 100 && old.v[kMCancelCd] == 0); }  // a v2 mods= line: no lockout
        { Mods c = d; c.v[kMCancelCd] = 99999; c.v[kMCancelChance] = -5; c = ClampMods(c); CHECK(c.v[kMCancelCd] == 15000 && c.v[kMCancelChance] == 0); }
        { N3RushCfg c = BuildRushCfg(n, 0, 1); c.cancelCdMs = 99999; c.cancelChancePct = 300; CHECK(N3RushSanitize(&c) && c.cancelCdMs == 30000 && c.cancelChancePct == 100); }
        for (int dd = 0; dd < kDiffCount; ++dd) { const Mods x = DiffMods(dd); for (int f = 0; f < kModCount; ++f) CHECK(x.v[f] == ClampMod(f, x.v[f])); }
        // momentum: boss k gets k steps
        const N3RushCfg c0 = BuildRushCfg(n, 0, 9), c4 = BuildRushCfg(n, 4, 9);
        CHECK(c0.on && c0.size == (int)sizeof(N3RushCfg) && c0.version == N3RUSH_VERSION && c0.dmgPct == 106 && c4.dmgPct == 106 && c0.basePct == 108 && c4.basePct == 116);
        CHECK(c0.chancePct == 55 && c0.enrageHpPct == 40 && c0.enrageAddPct == 25 && c0.hpPct == 106 && c0.recoveryPct == 35 && c0.odMaxMs == 6000 && c0.odMinMs == 4000 && c0.tempoW == 0 && c0.tempoSlowPct == 70 && c0.tempoFastPct == 140);
        CHECK(c0.fastPct == 150 && c0.odPct == 170 && c0.odCoolMs == 32000 && N3RushClampSpeed(c0.basePct * c0.fastPct / 100) == 162 && N3RushClampSpeed(c0.basePct * c0.slowPct / 100) == 75 && c0.slowMinMs == 6000 && c0.slowMaxMs == 9000);
        CHECK(c0.fastMinMs == 6000 && c0.fastMaxMs == 10000 && c0.odW == DiffMods(kDiffNightmare).v[kMOdW] / 2);  // test11 phases: held 6-10 s, overdrive rarer
        {   // test11 phases (user 02:11 'were fast for a bit / were slower for a bit'): per tier, 200 x 400 s on the real stepper. Faster /
            // slower phases 6-10 s, overdrive 4-6 s, normal phases 6-12 s, never the same non-normal phase twice in a row (no normal between
            // two events never happens either), and the mean boss speed within 3.5 points of test10's (106.2 / 118.8 / 127.6 %, sim).
            static const double wasMean[3] = {103.8, 112.7, 121.4};  // rhythm2 (sim, D:\uo-scratch\rhythm2): was 104.0 / 115.4 / 124.7 before the bag, od cooldown 32 s, Nightmare fast 150 %
            for (int t = 0; t < 3; ++t) {
                const N3RushCfg rc = BuildRushCfg(DiffMods(kDiffVeteran + t), 0, 1);
                double sum = 0, tot = 0; uint64_t evMin = ~0ull, evMax = 0, odMin = ~0ull, odMax = 0, nMin = ~0ull, nMax = 0; int repeats = 0, b2b = 0;
                for (uint32_t seed = 1; seed <= 200; ++seed) {
                    N3RushState st; N3RushReset(&st, seed * 7919u); int pk = 0, lastEv = 0; uint64_t es = 0, ne = 0;
                    for (uint64_t ms = 0; ms < 400000; ms += 50) {
                        const int p = N3RushStep(&rc, &st, ms, 100 - (int)(ms / 4000 % 100)); tot += 50; sum += p * 50.0;
                        if (st.kind == pk) continue;
                        if (st.kind) {
                            if (pk) ++b2b;
                            if (st.kind == lastEv) ++repeats;
                            if (ne) { const uint64_t w = ms - ne; if (w < nMin) nMin = w; if (w > nMax) nMax = w; }
                            es = ms; lastEv = st.kind;
                        } else {
                            const uint64_t d = ms - es;
                            if (pk == N3R_OD) { if (d < odMin) odMin = d; if (d > odMax) odMax = d; } else { if (d < evMin) evMin = d; if (d > evMax) evMax = d; }
                            ne = ms;
                        }
                        pk = st.kind;
                    }
                }
                const double mean = sum / tot;
                std::printf("phases tier %d: mean speed %.1f %% (rhythm2 %.1f), fast/slow %llu..%llu ms, overdrive %llu..%llu ms, normal %llu..%llu ms\n", t, mean, wasMean[t],
                            (unsigned long long)evMin, (unsigned long long)evMax, (unsigned long long)odMin, (unsigned long long)odMax, (unsigned long long)nMin, (unsigned long long)nMax);
                CHECK(evMin >= 6000 && evMax <= 10050 && nMin >= 4500 && nMax <= 13050 && repeats == 0 && b2b == 0);  // rhythm2: normal 4.5-10 s, breathers 11-13 s
                CHECK(odMin == ~0ull || (odMin >= 4000 && odMax <= 6050));
                CHECK(mean > wasMean[t] - 3.5 && mean < wasMean[t] + 3.5);
            }
        }
        CHECK(BuildRushCfg(n, 200, 9).basePct == 170 && BuildRushCfg(n, 200, 9).dmgPct == 106);  // clamps hold for a long run
        {   // test11 Modifiers (user 02:22 'slow mode only fast mode ... and cancel only'): the phase-picker filter on the real stepper, per tier.
            // Only the mode's phase kinds ever run; a phase-only mode has no move cancelling, Cancels only no phases at stock base speed,
            // None neither; health and damage stay the tier's; Mixed = the plain config.
            for (int t = kDiffVeteran; t <= kDiffNightmare; ++t) {
                const Mods x = DiffMods(t);
                for (int mode = 0; mode < kModeCount; ++mode) {
                    const N3RushCfg c = BuildRushCfgMode(x, 2, 11, mode), plain = BuildRushCfg(x, 2, 11);
                    CHECK(c.on == 1 && c.hpPct == plain.hpPct && c.dmgPct == plain.dmgPct && c.tempoW == 0);
                    if (mode == kModeMixed) CHECK(!memcmp(&c, &plain, sizeof c));
                    const bool cancels = mode == kModeMixed || mode == kModeCancels;
                    CHECK(cancels ? (c.cancelChancePct == x.v[kMCancelChance] && c.cancelCdMs == x.v[kMCancelCd] && c.recoveryPct == x.v[kMRecovery])
                                  : (c.cancelChancePct == 100 && c.cancelCdMs == 0 && c.recoveryPct == 100));
                    if (mode == kModeCancels || mode == kModeNone) CHECK(c.chancePct == 0 && c.enrageAddPct == 0 && c.basePct == 100 && c.fastW == 0 && c.slowW == 0 && c.odW == 0);
                    int seen[8] = {0}, prev = N3R_NONE, b2b = 0;
                    for (uint32_t seed = 1; seed <= 40; ++seed) {
                        N3RushState st; N3RushReset(&st, seed * 104729u); prev = N3R_NONE;
                        for (uint64_t ms = 0; ms < 400000; ms += 50) {
                            const int p = N3RushStep(&c, &st, ms, 100); (void)p;
                            if (st.kind >= 0 && st.kind < 8) ++seen[st.kind];
                            if (st.kind != N3R_NONE && prev != N3R_NONE && prev != st.kind) ++b2b;  // a normal phase between any two
                            prev = st.kind;
                        }
                    }
                    CHECK(b2b == 0 && seen[N3R_TEMPO] == 0);
                    CHECK((seen[N3R_FAST] > 0) == (mode == kModeMixed || mode == kModeFast));
                    CHECK((seen[N3R_SLOW] > 0) == (mode == kModeMixed || mode == kModeSlow));
                    CHECK((seen[N3R_OD] > 0) == (mode == kModeMixed || mode == kModeOd));
                    if (t == kDiffNightmare) std::printf("mode %-14s nightmare: fast %d slow %d od %d normal %d steps, cancel %d%%/%dms, base %d%%\n", ModeName(mode),
                                                         seen[N3R_FAST], seen[N3R_SLOW], seen[N3R_OD], seen[N3R_NONE], c.cancelChancePct, c.cancelCdMs, c.basePct);
                }
            }
            for (int mode = 0; mode < kModeCount; ++mode) { CHECK(ModeParse(ModeKey(mode), -1) == mode); Settings s; s.mode = mode; Settings u; CHECK(LoadText(SaveText(s), u) && u.mode == mode); }
            CHECK(ModeParse("bogus", kModeMixed) == kModeMixed && !strcmp(ModeName(99), "Mixed"));
            { Settings u; CHECK(LoadText("preset=story\n", u) && u.mode == kModeMixed); }  // an older file: Mixed
            CHECK(RecDiffPart(kDiffDemon, DiffMods(kDiffDemon)) == RecDiffPart(kDiffDemon, DiffMods(kDiffDemon), kModeMixed));
            CHECK(RecDiffPart(kDiffDemon, DiffMods(kDiffDemon), kModeFast) == "demon-" N3_RUSH_REC_RULES "-fast");
            CHECK(RecDiffPart(kDiffCustom, DiffMods(kDiffDemon), kModeCancels).find("-cancels") != std::string::npos);
            for (int a2 = 0; a2 < kModeCount; ++a2) for (int b2 = a2 + 1; b2 < kModeCount; ++b2) CHECK(RecDiffPart(kDiffNightmare, n, a2) != RecDiffPart(kDiffNightmare, n, b2));
        }
        { Mods b = d; b.v[kMBaseSpd] = 110; CHECK(!ModsStock(b) && BuildRushCfg(b, 0, 1).on && BuildRushCfg(b, 0, 1).basePct == 110); }
        { const Mods old = ModsParse("10,0,0,100,0,100,0,100,6,0,100,100,0,0,100", d); CHECK(old.v[kMChance] == 10 && old.v[kMBaseSpd] == 100); }  // a pre-base-speed mods= line
        Mods only = d; only.v[kMMomSpd] = 2;
        CHECK(!BuildRushCfg(only, 0, 1).on || BuildRushCfg(only, 0, 1).basePct == 100);
        CHECK(BuildRushCfg(only, 3, 1).on && BuildRushCfg(only, 3, 1).basePct == 106);
        // clamp / parse
        Mods wild = d; wild.v[kMFastPct] = 400; wild.v[kMSlowPct] = 10; wild.v[kMHpPct] = 900; wild.v[kMChance] = -5;
        wild = ClampMods(wild);
        CHECK(wild.v[kMFastPct] == 170 && wild.v[kMSlowPct] == 50 && wild.v[kMHpPct] == 150 && wild.v[kMChance] == 0);
        CHECK(ModsText(ModsParse(ModsText(n), d)) == ModsText(n));
        const Mods p = ModsParse("40,x,,999", d);
        CHECK(p.v[kMChance] == 40 && p.v[kMEnrage] == d.v[kMEnrage] && p.v[kMFastPct] == 170);
        // state file: a preset always loads its own values; Custom keeps the saved ones; stock default
        Settings s0;
        CHECK(s0.difficulty == kDiffDefault && ModsStock(s0.mods));
        Settings sv;
        CHECK(LoadText("difficulty=demon\nmods=1,2,3\n", sv) && sv.difficulty == kDiffDemon && ModsText(sv.mods) == ModsText(m));
        Settings sc; Mods cm = m; cm.v[kMChance] = 55;
        sc.difficulty = kDiffCustom; sc.mods = cm;
        Settings back;
        CHECK(LoadText(SaveText(sc), back) && back.difficulty == kDiffCustom && back.mods.v[kMChance] == 55 && ModsText(back.mods) == ModsText(cm));
        Settings junk;
        CHECK(LoadText("difficulty=impossible\n", junk) == false && junk.difficulty == kDiffDefault);
        CHECK(!strcmp(DiffName(kDiffNightmare), "Nightmare") && !strcmp(DiffKey(kDiffCustom), "custom"));
        Run rr; CHECK(rr.diff == "Default");
        // arena: every boss in the one picked arena (no per-boss arena mode); old arena= values map to the picker
        Settings sa; CHECK(sa.arenaBoss.empty());                                   // default: the default arena
        sa.arenaBoss = "R1CBC"; Settings sb;
        CHECK(LoadText(SaveText(sa), sb) && sb.arenaBoss == "R1CBC" && SaveText(sa).find("\narena=") == std::string::npos);
        sa.arenaBoss = kArenaFirstBoss; Settings sf;
        CHECK(LoadText(SaveText(sa), sf) && sf.arenaBoss == kArenaFirstBoss);       // "First boss's arena" (the picker's last row)
        for (const char* old : {"arena=own\n", "arena=here\n", "arena=first\n", "arena=one\n", "arena=moon\n"}) {
            Settings so; CHECK(LoadText(old, so) && so.arenaBoss.empty());           // v2 modes: the default arena
        }
        CHECK(PickTrip(true, true) == kTripNoBoss && PickTrip(false, true) == kTripTraining && PickTrip(false, false) == kTripNone && PickTrip(true, false) == kTripNoBoss);
        // live 2.0.16-test2 (23:06:34 Ibaraki Doji's arena, Training's trip): trip and first boss were two loads. With the trip carrying the
        // boss it is one post; Training's trip is preferred whenever it carries the boss; without that export the old order stays.
        CHECK(PickTripEx(false, true, true) == kTripTraining && TripWithBoss(PickTripEx(false, true, true), true));
        CHECK(PickTripEx(true, true, true) == kTripTraining && PickTripEx(true, true, false) == kTripNoBoss && PickTripEx(false, true, false) == kTripTraining);
        CHECK(PickTripEx(true, false, true) == kTripNoBoss && PickTripEx(false, false, true) == kTripNone && !TripWithBoss(kTripNoBoss, true) && !TripWithBoss(kTripTraining, false));
        // its start: the session counter (23:06:58.335 'RUSH session R1CBC'), a fight begin, or a refusal on arrival
        CHECK(TravelFightStep(3, 3, 0, 0, false) == kTfWait && TravelFightStep(3, 4, 0, 0, false) == kTfStarted && TravelFightStep(3, 3, 0, 0, true) == kTfStarted);
        CHECK(TravelFightStep(3, 3, 0, 1, false) == kTfRefused && TravelFightStep(3, 4, 0, 1, true) == kTfRefused);
        CHECK(std::string(PhaseName(kStarting)) == "starting" && std::string(PhaseName(kFighting)) == "fighting" && std::string(PhaseName(-1)) == "?");
        Settings sk; CHECK(LoadText("arena=own\narena_boss=R7B35\n", sk) && sk.arenaBoss == "R7B35");  // a v2 pick is kept
        Settings sx; CHECK(LoadText("arena_boss=bad id\n", sx) == false && sx.arenaBoss.empty());
        // the step per boss: NextArenaStep(fails, summonOk, bossIsArena, inArena, canTravel); never another arena
        CHECK(kArenaTries == 2);
        CHECK(NextArenaStep(0, true, false, false, true) == kStepTravel);    // not there yet: the trip first
        CHECK(NextArenaStep(0, true, false, true, true) == kStepSummon);     // verified in the arena: summon
        CHECK(NextArenaStep(1, true, false, false, true) == kStepTravel);    // one failed trip / mismatch: the retry
        CHECK(NextArenaStep(2, true, false, false, true) == kStepFail);      // still failing: the run ends
        CHECK(NextArenaStep(2, true, false, true, true) == kStepFail);
        CHECK(NextArenaStep(0, true, false, false, false) == kStepFail);     // no way to reach the arena: ends (no own-arena fallback)
        CHECK(NextArenaStep(0, true, true, false, false) == kStepFight);     // the arena's own boss: its Fight now lands there
        CHECK(NextArenaStep(0, true, true, true, true) == kStepSummon);      // ... or summoned when already there
        CHECK(NextArenaStep(0, false, false, true, true) == kStepBlocked);   // Training cannot summon it now: one failed attempt
        CHECK(NextArenaStep(1, false, false, true, true) == kStepBlocked && NextArenaStep(2, false, false, true, true) == kStepFail);
        CHECK(SummonFailText("Yamahime", "Takeda Shingen", "the trip was refused") == "Couldn't summon Yamahime in Takeda Shingen's arena (the trip was refused)");
        CHECK(SummonFailText("A", "B", nullptr) == "Couldn't summon A in B's arena");
        // the location check: mission first, then trigger box / arena point / boss placement
        {
            rcore::Row ar; ar.missionId = 0x1234; ar.arenaOk = true; ar.arena[0] = 1000; ar.arena[1] = 0; ar.arena[2] = 1000;
            const float in[3] = {3000, 100, 1000}, far[3] = {9000, 0, 1000}, high[3] = {1000, 2000, 1000};
            CHECK(InRunArena(ar, true, 0x1234, true, in) && !InRunArena(ar, true, 0x1235, true, in) && !InRunArena(ar, false, 0x1234, true, in));
            CHECK(!InRunArena(ar, true, 0x1234, false, in) && !InRunArena(ar, true, 0x1234, true, far) && !InRunArena(ar, true, 0x1234, true, high));
            ar.bossOk = true; ar.boss[0] = 9000; ar.boss[1] = 0; ar.boss[2] = 1000;
            CHECK(InRunArena(ar, true, 0x1234, true, far));  // near the boss placement
            rcore::Row none; const float z[3] = {0, 0, 0};
            CHECK(!InRunArena(none, true, 0, true, z));  // no mission id: never
            // Training's arena trip (an in-place swap keeps the old running mission): the position decides alone
            CHECK(InRunArena(ar, true, 0x9999, true, in, true) && InRunArena(ar, false, 0, true, in, true) && !InRunArena(ar, true, 0x9999, true, in, false));
            CHECK(!InRunArena(ar, true, 0x9999, false, in, true) && !InRunArena(none, true, 0, true, z, true));
        }
        // gate waits: a new reason is reported once; the same one held kGateWaitMaxMs ends the run; a paused game (style meter result
        // screen, pause menu) never times out; a clear gate resets
        {
            GateWait g; bool ch = false;
            CHECK(!g.Step(nullptr, 0, &ch) && !ch);
            CHECK(!g.Step("native replay/return still pending", 1000, &ch) && ch);
            CHECK(!g.Step("native replay/return still pending", 1000 + kGateWaitMaxMs - 1, &ch) && !ch);
            CHECK(g.Step("native replay/return still pending", 1000 + kGateWaitMaxMs, &ch) && !ch);
            CHECK(!g.Step("game paused", 5000, &ch) && ch);
            CHECK(!g.Step("game paused", 5000 + 10 * kGateWaitMaxMs, &ch, true) && !ch);    // the result screen: no limit
            CHECK(!g.Step("game paused", 5000 + 11 * kGateWaitMaxMs - 1, &ch, false));
            CHECK(!g.Step("", 9000, &ch) && !ch && g.why.empty());
            CHECK(!g.Step("loading", 9000, &ch) && ch);
        }
        // the trip: arrival needs kArrivedMs in the arena; a refusal / ending elsewhere / the timeout ends it without a summon
        {
            Trip t; CHECK(t.Step(false, true, false, 10) == kTripWait);  // not started
            t.Start(1000);
            CHECK(t.Step(false, true, false, 1100) == kTripWait && t.Step(false, true, false, 1100 + kArrivedMs) == kTripArrived && !t.on);
            t.Start(1000);
            CHECK(t.Step(false, true, false, 1100) == kTripWait && t.Step(false, false, false, 1200) == kTripWait && t.Step(false, true, false, 1300) == kTripWait
                  && t.Step(false, true, false, 1300 + kArrivedMs - 1) == kTripWait);  // left the arena: the count restarts
            t.Start(1000); CHECK(t.Step(true, true, false, 1001) == kTripRefused);
            t.Start(1000); CHECK(t.Step(false, false, true, 2000) == kTripWait && t.Step(false, false, true, 2000 + kMismatchMs) == kTripMismatch);
            t.Start(1000); CHECK(t.Step(false, false, false, 1000 + kTripTimeoutMs) == kTripTimeout);
            t.Start(1000, kTrainTripMismatchMs);  // Training's trip (a world switch may load first): a longer grace before "elsewhere"
            CHECK(t.Step(false, false, true, 2000) == kTripWait && t.Step(false, false, true, 2000 + kMismatchMs) == kTripWait && t.Step(false, false, true, 2000 + kTrainTripMismatchMs) == kTripMismatch);
            CHECK(!strcmp(TripText(kTripMismatch), "the trip ended outside that arena"));
        }
    }
    // ---- Rush modifiers: driver contract (the run's end always turns them off) ----
    {
        auto slurp = [](const char* path) { std::ifstream f(path, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); return ss.str(); };
        const std::string drv = slurp("../boss_rematch/bossrush/bossrush_driver.h");
        const size_t end = drv.find("void RushEnd(brush::Outcome o, const char* why) {");
        CHECK(end != std::string::npos && drv.find("RushModsSend(false, now);", end) < drv.find("\n}", end));
        CHECK(drv.find("if (!r.Active()) {\n        g_rushWatch.store(false); g_rushArenaRow.store(-1); RushModsSend(false, now);") != std::string::npos);
        const std::string tr = slurp("../training/rush_speed_game.h"), pst = slurp("../practice/practice_stats_game.h");
        CHECK(tr.find("const int on = lease && c.on && real - (ULONGLONG)lease < N3RUSH_LEASE_MS;") != std::string::npos);  // a lapsed lease = stock
        // paused (mod menu pause, F9 freeze, the game's pause, time scale 0): the event clock holds and no event starts or ends
        CHECK(tr.find("const ULONGLONG now = N3RushClockStep(&g_rush_clk, real, paused);") != std::string::npos);
        CHECK(tr.find("if (paused) return;") != std::string::npos && tr.find("if (paused) return;") < tr.find("N3RushStep(&c, &g_rush_st, now, hp)"));
        CHECK(tr.find("if (g_menu_frozen || g_dbg_frozen) return 1;") != std::string::npos && tr.find("gs && (gs[3] | gs[4])") != std::string::npos);
        CHECK(pst.find("RushTick(0); return; }  // loading") != std::string::npos);  // loading = stock
        CHECK(tr.find("static int RushBossSpeedPct(void) { return g_rush_live ? N3RushClampSpeed((int)g_rush_pct) : 0; }") != std::string::npos);  // the hook clamps again
        CHECK(pst.find("const int rush = RushBossSpeedPct();") != std::string::npos);
        // the run's arena: Training's own summon as a Boss Match, only with the player verified there (also on the game thread right
        // before the summon); the trip is the menu's 'Train in this arena' (g_arenaOnlyRow + Fight now); a failure is retried once, then
        // the run ends with "Couldn't summon <boss> in <arena>" - never another arena
        const std::string game = slurp("../boss_rematch/bossrush/bossrush_game.h"), rem = slurp("../boss_rematch/rematch.cpp");
        const std::string menu = slurp("../boss_rematch/menu/boss_rush_menu.h");
        CHECK(game.find("TrainingExport(\"Nioh3Training_Summon\")") != std::string::npos && game.find("SetPracticeNext(0);") < game.find("const int rc = rf ? rf(m,"));
        CHECK(game.find("if (!RushInArenaNow(ar, s)) { Refuse(") != std::string::npos && game.find("if (!RushInArenaNow(ar, s))") < game.find("const int rc = rf ? rf(m,"));
        CHECK(rem.find("else if (kind == kReqHere) ExecHere(row, s, t);") != std::string::npos);
        // every later boss: Fight now's own transition (entry loading screen, fade, in-place arena swap, settle) and ExecDirect's swap bookkeeping
        CHECK(game.find("TrainingExport(\"Nioh3Training_RushFight\")") != std::string::npos && game.find("rf ? rf(m, g_rows[(size_t)ar].missionId) : sum(m)") != std::string::npos);
        CHECK(game.find("ResumeArm(s.ms28, s.ms28, t, true);") != std::string::npos && rem.find("ResumeArm(s.ms28, s.ms28, t, true);") != std::string::npos);
        {
            const std::string pipes = slurp("../training/training_pipes.h"), fnow = slurp("../training/training_fightnow.h"), ec = slurp("../training/training_entry_cover.h");
            const size_t e0 = pipes.find("N3T_API int Nioh3Training_RushFight(");
            CHECK(e0 != std::string::npos && pipes.find("EntryLsBegin(", e0) != std::string::npos && pipes.find("FadeWant(1, \"same-world switch (Boss Rush)\")", e0) != std::string::npos);
            CHECK(ec.find("int ok = ra ? RushSwapImpl(m, ra) : FightNowImpl(m);") != std::string::npos);
            CHECK(fnow.find("return FightNowPlace(r);") != std::string::npos && fnow.find("const int ok = FightNowPlace(&c);") != std::string::npos);
            // the rush flow (training_rush_flow.h): the travel spawns no boss and starts no session; a rush fight is a rush session
            // (no Practice, retry, round-1 warp, Return gate or respawn-on-win); a beaten player ends it and counts as a loss
            const std::string rf = slurp("../training/training_rush_flow.h"), ses = slurp("../training/training_session.h"), gate = slurp("../training/training_gate.h");
            const std::string arena = slurp("../training/training_arena.h"), ne = slurp("../training/training_native_entry.h");
            CHECK(fnow.find("return StartArenaEx(ra->chr, ra->p, ra->b, ra->p[3] + 180.0f, ra->placement, 1);") != std::string::npos);
            CHECK(fnow.find("static int RushTravelPlace(ArenaRow* ra) {") != std::string::npos && fnow.find("TrainAttachArena", fnow.find("static int RushTravelPlace(")) > fnow.find("static int FightNowImpl(uint32_t mission) {"));
            CHECK(fnow.find("return RushTravelPlace(tr);") != std::string::npos && ne.find("!(r && g_rf.travel && r->mission == g_rf.travel)") != std::string::npos);
            // live 2.0.16-test2 (23:06): one load per trip + first fight. The trip carries the first boss and places it on arrival under the
            // same cover (RushTravelArrive -> RushSwapImpl), a refusal there falls back to the arena only and is counted for Boss Rematch
            {
                const size_t a0 = fnow.find("RushTravelArrive(g_rf.travel, g_rf.travelBoss, tr->mission, CurWorld(), tr->world)");
                CHECK(a0 != std::string::npos && fnow.find("if (RushSwapImpl(boss, tr->mission)) return 1;", a0) != std::string::npos);
                CHECK(fnow.find("InterlockedIncrement(&g_rf.travelRefused);", a0) < fnow.find("return RushTravelPlace(tr);", a0));
                CHECK(fnow.find("static int RushSwapImpl(uint32_t bossMission, uint32_t arenaMission);") < fnow.find("static int FightNowImpl(uint32_t mission) {"));
                CHECK(rf.find("N3T_API int Nioh3Training_RushTravelFight(uint32_t arenaMission, uint32_t bossMission)") != std::string::npos);
                CHECK(rf.find("g_rf.travelBoss = bossMission;") < rf.find("const int ok = FightNowEntry(ra->mission);"));
                CHECK(rf.find("InterlockedIncrement(&g_rf.sessions);") != std::string::npos && rf.find("N3T_API int Nioh3Training_RushSessions(void)") != std::string::npos);
                // the cross-world hold also holds the no-boss release (23:06:39.972: released in the same tick the hold began)
                const size_t h0 = arena.find("cross-world: holding boss spawn + control until the arena cells are in");
                CHECK(h0 != std::string::npos && arena.find("holding = 1;", h0) < arena.find("goto owner_wait;", h0));
                CHECK(arena.find("if (RushArenaRelease(g_ar.noBoss, duplicate, holding, g_ar.spawned, now - g_ar.tSpawn)) {") != std::string::npos);
                CHECK(arena.find("if (g_ar.noBoss && !duplicate) { g_ar.released = 1;") == std::string::npos);
                // the trace: placement (both poses), spawn (both positions), release, covers, hold, every hit, death / win inputs, the end
                CHECK(arena.find("RushTrace(RT_PLACED,") != std::string::npos && arena.find("RushTrace(RT_SPAWNED,") != std::string::npos && arena.find("RushTrace(RT_RELEASED,") != std::string::npos);
                CHECK(arena.find("RushTrace(RT_HOLD,") != std::string::npos && ec.find("RushTrace(on ? RT_COVER_ON : RT_COVER_OFF, \"loading screen") != std::string::npos);
                CHECK(ses.find("RushTrace(RT_LOST, \"death input:") != std::string::npos && ses.find("RushTrace(RT_WON, \"win input:") != std::string::npos);
                CHECK(rf.find("RushTrace(RT_FIGHT, \"player HP %llu -> %llu") != std::string::npos && rf.find("RushTrace(RT_ENDED, \"run end input:") != std::string::npos);
                // live 2.0.16-test3 23:34:24.589: RushLost healed the player and deleted the boss 1 ms after the floored lethal hit ("the boss
                // died by itself"). RushLost only starts the defeat; the boss is removed and the player healed at black (RushDefeatTick)
                {
                    const size_t l0 = rf.find("static void RushLost(void) {"), l1 = rf.find("\n}", l0);
                    const std::string lost = rf.substr(l0, l1 - l0);
                    CHECK(l0 != std::string::npos && lost.find("TrainStop(") == std::string::npos && lost.find("PlayerRecoverFull(") == std::string::npos && lost.find("RushDefeatBegin(&g_rf.defeat, now);") != std::string::npos);
                    CHECK(lost.find("if (g_rf.defeat.phase != RD_NONE) return;") < lost.find("InterlockedIncrement(&g_rf.losses);"));
                    const size_t t0 = rf.find("static void RushDefeatTick(DWORD now) {");
                    CHECK(t0 != std::string::npos && rf.find("else if (act == RDA_CLEANUP) {", t0) < rf.find("TrainStop(\"Boss Rush: player beaten\");", t0));
                    CHECK(rf.find("RushDefeatTick(GetTickCount());") != std::string::npos);
                }
            }
            CHECK(arena.find("if (!g_ar.spawned && !g_ar.noBoss) {") != std::string::npos && arena.find("int res = g_ar.noBoss ||") != std::string::npos);
            CHECK(fnow.find("g_rf.sessionNext = 1;\n    const int ok = FightNowPlace(&c);") != std::string::npos || fnow.find("g_rf.sessionNext = 1;\r\n    const int ok = FightNowPlace(&c);") != std::string::npos);
            CHECK(ses.find("if (g_tr.beaten && g_rf.session) { RushLost(); return; }") < ses.find("TrainRetry(\"player beaten (Practice: retry in place)\")"));
            CHECK(ses.find("!g_rf.session && now - g_tr.tWin >= (DWORD)g_cfg_tr_win") != std::string::npos && gate.find("if (g_tr.active && g_rf.session) return;") != std::string::npos);
            CHECK(rf.find("InterlockedIncrement(&g_rf.losses);") != std::string::npos && rf.find("TrainStop(\"Boss Rush: player beaten\");") != std::string::npos && rf.find("PlayerRecoveryWarp") == std::string::npos && rf.find("TrainRetry") == std::string::npos);
            CHECK(rf.find("g_practice_next = 0;") < rf.find("FightNowEntry(ra->mission)") && rf.find("SetPracticeNext") == std::string::npos);
            CHECK(rf.find("ArenaNativeDuplicateOf(g_rf.suppressPl, g_rf.suppressChr, g_rf.suppressWorld, \"RUSH arena boss\")") != std::string::npos);
            CHECK(pipes.find("RushSuppressSet(ra);") > e0);
        }
        CHECK(rem.find("kind == kReqField || kind == kReqHere || kind == kReqRushTravel;") != std::string::npos);  // DLC lock applies to it too
        CHECK(drv.find("g_arenaOnlyRow.store(ar);  // the menu's 'Train in this arena' trip") < drv.find("Post(kReqFight, ar,"));
        CHECK(drv.find("brush::NextArenaStep(g_rushArenaFails, !sumWhy, row == ar, g_rushInArena.load() == 1, !tripWhy)") != std::string::npos);
        // any arena: where Boss Matches has no no-boss trip, Training's rush travel (no boss, no Practice session); the summon has its own
        // gate (no native request), so does the travel. A Training rush loss ends the run like a death.
        CHECK(drv.find("SetPracticeNext(1)") == std::string::npos && drv.find("Post(kReqRushTravel, ar,") != std::string::npos && drv.find("g_rushArenaAnyMission.store(true);") != std::string::npos);
        CHECK(rem.find("kind == kReqHere || kind == kReqRushTravel ? RushHereGate(s) : Gates(s, false)") != std::string::npos && rem.find("else if (kind == kReqRushTravel) ExecRushTravel(row, s, t);") != std::string::npos);
        // 2.0.16-test2: the trip carries the first boss (one load); its start = Training's rush session, its refusal = one failed attempt
        CHECK(drv.find("brush::PickTripEx(!RushArenaWhy(ar), !RushTrainTripWhy(ar), carries)") != std::string::npos && drv.find("g_rushTravelBossRow.store(row);") < drv.find("Post(kReqRushTravel, ar, \"Boss Rush (to the run's arena with its boss"));
        CHECK(drv.find("brush::TravelFightStep(g_rushSessions0, RushTrainingSessions(), g_rushTravelRefused0, RushTrainingTravelRefused(), began)") != std::string::npos);
        CHECK(game.find("const int rc = withBoss ? f2(g_rows[(size_t)row].missionId, bm) : f(g_rows[(size_t)row].missionId);") != std::string::npos);
        CHECK(game.find("ResumeArm(s.ms28, s.ms28, t, true);", game.find("void ExecRushTravel(")) != std::string::npos);
        // trace: queue changes (the 10 s 'mission queue busy'), run phases, death / win inputs
        CHECK(rem.find("BossRush TRACE: mission queue changed") != std::string::npos && drv.find("BossRush TRACE: phase %s -> %s") != std::string::npos);
        CHECK(drv.find("BossRush TRACE: death inputs:") < drv.find("if (brush::Died(r, now))") && drv.find("BossRush TRACE: win inputs:") < drv.find("brush::Won(r, now);"));
        CHECK(drv.find("g_rushDeathSeen != d || lost") != std::string::npos && drv.find("RushTrainingFlowEnd(") != std::string::npos);
        CHECK(drv.find("RushNextStep() == brush::kStepSummon ? RushHereGate(s) : Gates(s, false)") != std::string::npos);
        {
            const size_t g0 = game.find("const char* RushHereGate(const Snap& s) {"), g1 = game.find("\n}", g0);
            const std::string hg = game.substr(g0, g1 - g0);
            CHECK(g0 != std::string::npos && hg.find("\"loading\"") != std::string::npos && hg.find("\"game paused\"") != std::string::npos);
            CHECK(hg.find("fight::g_active && RushTrainingSessionMode() != 2") != std::string::npos && hg.find("RosterStillPending()") != std::string::npos);
            CHECK(hg.find("phase == aQuarantined") != std::string::npos && hg.find("g_attemptWonSeq.load() == g_attempt.sequence") != std::string::npos);
            CHECK(hg.find("NativeGate(s)") != std::string::npos);  // online / co-op / session mode still refused
        }
        CHECK(menu.find("g_uiPages.Enter(uRushPresets, g_sel)") != std::string::npos && menu.find("g_uiPages.Enter(uRushArenas, g_sel)") != std::string::npos);
        // the arena picker is Training's arena list (arena_pick_calc.h): the same filter row, order, favorites; no copy of the sort
        {
            const std::string remc = slurp("../boss_rematch/rematch.cpp");
            CHECK(menu.find("rcore::ArenaPickItems(g_rows, g_listCycle, filtered ? ListStopRef() : 0, kItRushArenaPick, brush::ArenaListRow,") != std::string::npos);
            CHECK(menu.find("add(kItListFilter);") != std::string::npos && menu.find("FavHas(kFavTrain, g_rows[i].id)") != std::string::npos);
            CHECK(remc.find("rcore::ArenaPickItems(g_rows, g_listCycle, ListStopRef(), kItTeleport, rcore::TrainingArenaRow,") != std::string::npos);
            CHECK(remc.find("|| RushArenaListPage(); }") != std::string::npos && remc.find(": RushArenaRowOfItem(item);") != std::string::npos);
            CHECK(menu.find("SortItemsByName") == std::string::npos && menu.find("ArenaPickOrder") == std::string::npos);
        }
        CHECK(menu.find("if (brush::PresetRandom(g_rushCfg.preset)) RushReshuffle();") != std::string::npos);
        CHECK(drv.find("RushEnd(brush::kFailed, msg.c_str());") != std::string::npos && drv.find("brush::SummonFailText(boss, RushArenaName(), g_rushArenaWhy)") != std::string::npos);
        CHECK(drv.find("if (RushArenaFail(r, now, why, 2000))") != std::string::npos);    // a refused summon: the retry path
        CHECK(drv.find("RushArenaFail(r, now, brush::TripText(t), 0);") != std::string::npos);  // a failed trip / mismatch: the retry path
        CHECK(drv.find("own arena") == std::string::npos && drv.find("g_rushOwnOnly") == std::string::npos && game.find("where you stand") == std::string::npos);
        CHECK(menu.find("kItRushArena)") == std::string::npos && menu.find("add(kItRushArenaBoss);") != std::string::npos);  // only the picker
        // live 2.0.15-test2: after the first boss (Fight now, Training-placed boss) the run never went on. Training's "boss defeated" is
        // its own boss mode end, so the game's BossBattleModeEnd hook (NoteNativeWin) never ran, the won Fight now attempt never
        // retired, and every later request waited on "native replay/return still pending". The rush hands that win to Boss Matches
        // exactly as a native boss-mode end does (before the next boss is queued), and every gate wait is logged and bounded.
        const size_t won = drv.find("brush::Won(r, now);");
        CHECK(drv.find("if (retWon) { NoteNativeWin();") != std::string::npos && drv.find("if (retWon) { NoteNativeWin();") < won);
        CHECK(drv.find("g_rushGate.Step(gate, now, &changed, (s.st[3] | s.st[4]) != 0)") != std::string::npos);
        CHECK(drv.find("if (changed) Log(\"BossRush: %d/%d %s waits: %s\"") != std::string::npos);
        CHECK(rem.find("if (g_attemptWonDone.exchange(false) && g_attemptPhase.load() == aActive) RetireWonAttempt();") != std::string::npos);
        CHECK(rem.find("void NoteNativeWin() {  // any thread") != std::string::npos);
        CHECK(menu.find("g_rushGate.Reset();") != std::string::npos);
    }
    std::printf("boss rush: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
