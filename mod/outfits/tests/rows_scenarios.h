// rows_scenarios.h - the page states behind tests/fixtures/rows_before_move.txt: what the Outfits and Outfits > Body pages showed
// while they were drawn by Engine Fix's menu (recorded on feat/perf-split 0fffb153d, before the move). rows_golden_test.cpp plays the
// same states on this mod's own page code and compares every row, value, color, help text and status line.
// The includer supplies: Page(which) = make page 0 (Outfits) / 1 (Body) current with its first row selected; Rows() = lines of the page;
// Select(i) = select the i-th selectable row, false = there is none; Act(dir) = A (0) / Left (-1) / Right (1) on the selected row;
// Help(what, effect); Line(i) = one line of the page as text.
#pragma once
#include <cstdio>
#include <cstring>
#include <string>

namespace scen {

inline const char* kPlan =
    "v\t1\n"
    "region\tneck\tNeck\tTorso\t00000010\n"
    "region\tchest\tChest & upper back\tTorso\t00000020\n"
    "region\thands\tHands\tArms\t00000005\n"
    "region\twrists\tWrists\tArms\t0000000a\n"
    "region\tknees\tKnees\tLegs\t04400000\n"
    "region\tfeet\tFeet\tLegs\t00024000\n"
    "region\tbit7\tOther (bit 7)\tAdvanced\t00000080\n"
    "region\tbit8\tOther (bit 8)\tAdvanced\t00000100\n"
    "skin\tm\tAlice SB X Nikke\t00000005\t00024000\t7ffffffa\t00000000\n"
    "op\tm\t0\taaaa0001\t7ffffffa\t00000000\n"
    "skin\tn\tYoRHa Uniform\t04400000\t00000000\t00000000\t00000000\n"
    "op\tn\t0\taaaa0001\t00000000\t00000000\n"
    "op\tn\t1\taaaa0002\t00000000\t00000000\n"
    "skin\tplain\tPlain\t00000000\t00000000\t00000000\t00000000\n"
    "row\t0\taaaa0001\t00003ff0\t7ffdbfff\n"
    "row\t1\taaaa0002\t00000000\t04400000\n";

inline const char* kThree =
    "outfit\talice\tAlice\tF\tReplaces: Thief's Cuirass (F)\t\t0df9:11111111,2b2f:22222222\tlooks-checked\t\n"
    "outfit\tyorha\tYoRHa\tFM\tReplaces: Thief's Greaves\t\t2b2f:33333333,09a9:44444444\tlooks-checked\tGreaves F: shown by Alice (turned on later)\n"
    "outfit\told\tOld\tF\tr\t1:0df9\n"
    "outfit\tnone\tNone\tM\t\t\t\tlooks-checked\tevery piece is shown by Alice\n";

inline std::string ReadAll(const char* path) {
    std::string s;
    if (FILE* f = fopen(path, "rb")) {
        char b[4096];
        size_t n;
        while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
        fclose(f);
    }
    return s;
}
inline void List(const std::string& tsv) {
    outfits::g_saved = outfits::Saved{};
    outfits::g_savedLoaded = true;
    outfits::g_status[0] = 0;
    for (bool& c : outfits::g_collapsed) c = false;
    outfits::g_count = outfits::ParseList(tsv.c_str(), outfits::g_list, outfits::kMaxOutfits, &outfits::g_unsafe);
}
inline void LoadPlan(const char* text) {
    outfitbody::g_adv = false;
    outfitbody::g_cur = 0;
    outfitbody::g_status[0] = outfits::g_status[0] = 0;
    outfitbody::g_planOk = text && outfitbody::ParsePlan(text, outfitbody::g_plan);
    snprintf(outfitbody::g_planWhy, sizeof outfitbody::g_planWhy, "%s", outfitbody::g_planOk ? "" : "no outfit is On (or Mod Forge has not written the body plan yet: start it once)");
}

// every line, then for each selectable row the page length and the help (the list folds around the selection when it is long)
template <class S>
void Dump(S& s, FILE* o, const char* name, int which) {
    s.Page(which);
    fprintf(o, "== %s\n", name);
    const int n = s.Rows();
    for (int i = 0; i < n; ++i) fprintf(o, "row|%s\n", s.Line(i).c_str());
    for (int i = 0; s.Select(i); ++i) {
        char what[320] = "", effect[320] = "";
        s.Help(what, effect);
        fprintf(o, "sel|%d|%d|%s|%s\n", i, s.Rows(), what, effect);
    }
}
template <class S>
void Press(S& s, FILE* o, int which, int row, int dir) {
    s.Page(which);
    const bool ok = s.Select(row);
    if (ok) s.Act(dir);
    fprintf(o, "act|%d|%d|%d|%s|pending %ld|%s\n", row, dir, ok ? 1 : 0, which ? outfitbody::g_status : outfits::g_status, (long)outfits::g_pending,
            [&] { static char b[80]; snprintf(b, sizeof b, "adv %d cur %d rows %d", outfitbody::g_adv, outfitbody::g_cur, s.Rows()); return b; }());
    outfits::Drop("");
}

template <class S>
void Run(S& s, FILE* o, const char* fixtures) {
    const std::string dir = fixtures;
    List("");
    Dump(s, o, "outfits: none", 0);
    Press(s, o, 0, 0, 0);
    List(kThree);
    Dump(s, o, "outfits: four outfits", 0);
    for (int i = 0; i < 26; ++i)
        for (int d = -1; d <= 1; ++d) {
            Press(s, o, 0, i, d);
            for (bool& c : outfits::g_collapsed) c = false;
        }
    outfits::g_collapsed[0] = outfits::g_collapsed[2] = outfits::g_collapsed[6] = true;
    Dump(s, o, "outfits: three sections folded", 0);
    List(kThree);
    snprintf(outfits::g_saved.piece[1], sizeof outfits::g_saved.piece[1], "yorha");
    snprintf(outfits::g_saved.piece[4], sizeof outfits::g_saved.piece[4], "yorha");
    snprintf(outfits::g_saved.piece[0], sizeof outfits::g_saved.piece[0], "gone-outfit");
    snprintf(outfits::g_status, sizeof outfits::g_status, "Wearing YoRHa Legs");
    Dump(s, o, "outfits: pieces worn", 0);
    List(kThree);
    snprintf(outfits::g_saved.worn, sizeof outfits::g_saved.worn, "alice");
    Dump(s, o, "outfits: one outfit worn (old record)", 0);
    List(ReadAll((dir + "/outfits7.tsv").c_str()));
    Dump(s, o, "outfits: seven, not checked", 0);
    List(ReadAll((dir + "/outfits8_thief2nier_alice.tsv").c_str()));
    Dump(s, o, "outfits: eight", 0);
    std::string big;
    for (int i = 0; i < outfits::kMaxOutfits; ++i)
        big += "outfit\ts" + std::to_string(i) + "\tS" + std::to_string(i) + "\tF\tr\t\t0df9:1,2b2f:2,07b7:3,403b:4,09a9:5\tlooks-checked\t\n";
    List(big);
    Dump(s, o, "outfits: 24 full sets (long list)", 0);
    List("");

    LoadPlan(nullptr);
    Dump(s, o, "body: no plan", 1);
    LoadPlan(kPlan);
    Dump(s, o, "body: first outfit", 1);
    outfitbody::g_adv = true;
    snprintf(outfitbody::g_status, sizeof outfitbody::g_status, "Alice SB X Nikke: Hands Hide (saved; applying)");
    snprintf(outfits::g_status, sizeof outfits::g_status, "Body parts applied");
    Dump(s, o, "body: advanced open", 1);
    LoadPlan(kPlan);
    outfitbody::g_cur = 1;
    Dump(s, o, "body: second outfit", 1);
    outfitbody::g_cur = 2;
    Dump(s, o, "body: outfit without body rows", 1);
    for (int i = 0; i < 12; ++i)
        for (int d = -1; d <= 1; ++d) {
            LoadPlan(kPlan);
            Press(s, o, 1, i, d);
        }
    LoadPlan(kPlan);
    outfitbody::g_cur = 2;
    Press(s, o, 1, 1, 0);
    Press(s, o, 1, 8, 0);
    LoadPlan(nullptr);
}

}  // namespace scen
