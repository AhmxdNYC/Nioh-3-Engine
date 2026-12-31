// Offline tests for shared/n3combo_calc.h + the Combo= manifest key: the table (manifests, then the built-in list), the lines a
// row shows (both mods name each other), the lit / dim / hidden rule and the text. Also checks every shipped manifest: each
// Combo= partner is a real module (kMods or a shipped manifest). Run from mod/n3engine (build.bat).
#undef NDEBUG
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string>
#include <vector>
#include "../../shared/n3manifest.h"
#include "../../shared/n3modlist.h"
#include "../../shared/n3combo_calc.h"
#include "../src/combotable_calc.h"

static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static n3m::Found F(const char* text) {
    n3m::Found f;
    std::string e;
    if (!n3m::Parse(text, f.m, e)) printf("parse: %s\n", e.c_str());
    f.folder = f.m.name;
    return f;
}
static std::string N(const wchar_t* w) {
    std::string s;
    for (; *w; ++w) s += (char)*w;
    return s;
}

int main() {
    // the rule: hidden / dim / lit
    CHECK(n3combo::StateOf(false, false) == n3combo::kHidden);
    CHECK(n3combo::StateOf(false, true) == n3combo::kHidden);  // "on" in [Mods] but no file: still hidden
    CHECK(n3combo::StateOf(true, false) == n3combo::kDim);
    CHECK(n3combo::StateOf(true, true) == n3combo::kLit);

    // the text: Mod Forge (long) and in game (compact, no longer when dim)
    using n3combo::Format;
    CHECK(Format("Boss Rematch", "style rank on the clear card", n3combo::kLit, false) == "With Boss Rematch: style rank on the clear card");
    CHECK(Format("Boss Rematch", "style rank on the clear card", n3combo::kDim, false) ==
          "With Boss Rematch: style rank on the clear card (turn on Boss Rematch)");
    CHECK(Format("Boss Rematch", "x", n3combo::kHidden, false).empty() && Format("Boss Rematch", "x", n3combo::kHidden, true).empty());
    CHECK(Format("Boss Rematch", "x", n3combo::kLit, true) == "With Boss Rematch: x");
    CHECK(Format("Boss Rematch", "x", n3combo::kDim, true) == "Turn on Boss Rematch: x");

    // the table: manifest lines, then the built-in list for names without a manifest; a manifest wins even when it lists none
    {   std::vector<n3m::Found> found = {
            F("[Mod]\nName=StyleMeter\nDll=s.dll\nCombo=BossRematch|card one\nCombo=BossRematch|card two\n"),
            F("[Mod]\nName=CamKi\nDll=c.dll\nCombo=BossRematch|camera\n"),
            F("[Mod]\nName=Plain\nDll=p.dll\n"),
            F("[Mod]\nName=stylemeter\nDll=dup.dll\nCombo=Training|second manifest of a name is ignored\n"),
        };
        const auto t = n3combo::Table(found);
        CHECK(t.size() == 3);  // no built-in lines: Boss Rematch's Training combo is in its own manifest now (D #8)
        CHECK(t.size() == 3 && t[0].mod == "StyleMeter" && t[0].partner == "BossRematch" && t[0].text == "card one");
        CHECK(t.size() == 3 && t[2].mod == "CamKi");
        std::vector<n3m::Found> withBr = found;
        withBr.push_back(F("[Mod]\nName=BossRematch\nDll=b.dll\nCombo=Training|trips\n"));
        const auto tb = n3combo::Table(withBr);
        CHECK(tb.size() == 4 && tb[3].mod == "BossRematch" && tb[3].partner == "Training");  // the manifest's Combo= line

        // a row shows both directions: Boss Rematch sees Style Meter (x2) and CamKi; Style Meter sees Boss Rematch
        const auto br = n3combo::LinesFor(tb, "bossrematch");
        CHECK(br.size() == 4 && br[0].other == "StyleMeter" && br[1].text == "card two" && br[2].other == "CamKi" && br[3].other == "Training");
        const auto sm = n3combo::LinesFor(tb, "StyleMeter");
        CHECK(sm.size() == 2 && sm[0].other == "BossRematch" && sm[1].other == "BossRematch");
        const auto tr = n3combo::LinesFor(tb, "Training");
        CHECK(tr.size() == 1 && tr[0].other == "BossRematch");  // F-tr: Boss Rematch's Training trips / Return-gate jumps
        CHECK(n3combo::LinesFor(t, "Plain").empty() && n3combo::LinesFor(t, "Nobody").empty());
    }

    // the built-in list: real modules, no manifest ships for them, short ASCII text that the manifest parser would accept
    std::vector<std::string> mods;
    for (auto& m : kMods) mods.push_back(N(m.name));
    auto isMod = [&](const std::string& s) { for (auto& m : mods) if (n3combo::Same(m, s)) return true; return false; };
    int nb = 0;
    const n3combo::BuiltinCombo* b = n3combo::Builtin(&nb);
    CHECK(nb == 0);  // every combo is declared in a manifest (Boss Rematch's Training line: mod/bossrush/manifest.ini)
    for (int i = 0; i < nb; ++i) {
        n3m::ComboDecl c;
        CHECK(isMod(b[i].mod) && isMod(b[i].partner) && !n3combo::Same(b[i].mod, b[i].partner));
        CHECK(n3m::ParseCombo(std::string(b[i].partner) + "|" + b[i].text, c) && c.text == b[i].text);
    }

    // every shipped manifest's Combo= lines: the parser kept them all, each partner is a real module, none is the mod itself
    // (every folder of mod\\ with a manifest: a new combo needs no change here)
    std::vector<std::string> folders;
    {   WIN32_FIND_DATAA w;
        const HANDLE h = FindFirstFileA("..\\*", &w);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (w.cFileName[0] != '.' && GetFileAttributesA((std::string("..\\") + w.cFileName + "\\manifest.ini").c_str()) != INVALID_FILE_ATTRIBUTES)
                    folders.push_back(w.cFileName);
            } while (FindNextFileA(h, &w));
            FindClose(h);
        }
        CHECK(folders.size() >= 20);
    }
    std::vector<n3m::Found> shipped;
    int declared = 0;
    for (const std::string& f : folders) {
        std::string path = std::string("..\\") + f + "\\manifest.ini", t;
        FILE* fp = nullptr;
        if (!fopen_s(&fp, path.c_str(), "rb") && fp) { char buf[16384]; size_t k = fread(buf, 1, sizeof buf, fp); fclose(fp); t.assign(buf, k); }
        n3m::Found fd;
        std::string e;
        const bool ok = n3m::Parse(t, fd.m, e);
        if (!ok) printf("  %s: %s\n", path.c_str(), e.c_str());
        CHECK(ok);
        int lines = 0;
        for (size_t p = t.find("\nCombo="); p != std::string::npos; p = t.find("\nCombo=", p + 1)) ++lines;
        CHECK((int)fd.m.combos.size() == lines);  // a shipped Combo= line the parser dropped is a typo
        for (auto& c : fd.m.combos) CHECK(isMod(c.partner) && !n3combo::Same(c.partner, fd.m.name));
        declared += (int)fd.m.combos.size();
        fd.folder = f;
        shipped.push_back(fd);
    }
    for (auto& fd : shipped)
        for (int i = 0; i < nb; ++i) CHECK(!n3combo::Same(fd.m.name, b[i].mod));  // ships a manifest: declare Combo= there instead
    const auto all = n3combo::Table(shipped);
    CHECK(declared >= 5 && (int)all.size() == declared + nb);
    // the shipped combos as people see them: each of the two mods' rows shows the other one
    auto both = [&](const char* a, const char* b, const char* text) {
        int n = 0;
        for (const auto& l : n3combo::LinesFor(all, a)) n += l.other == b && l.text == text;
        for (const auto& l : n3combo::LinesFor(all, b)) n += l.other == a && l.text == text;
        return n == 2;
    };
    CHECK(both("StyleMeter", "BossRush", "rank card after a boss fight, final score after a run"));
    CHECK(both("BossRush", "Weather", "random weather for each fight of a run"));
    CHECK(both("CamKi", "SoulCores", "camera follows big soul core forms"));

    // Core's list: one entry per two mods, with the names people see
    {   auto P = [](const std::vector<n3m::Found>& f) { return n3combo::Pairs(f); };
        const auto one = P({F("[Mod]\nName=AMod\nDisplayName=A Mod!\nDll=a.dll\nCombo=BMod|one\nCombo=GoneMod|three\n"), F("[Mod]\nName=BMod\nDll=b.dll\nCombo=amod|two\n")});
        CHECK(one.size() == 2 && one[0].mod == "AMod" && one[0].partner == "BMod" && one[0].modShown == "A Mod!" && one[0].text == "one; two");
        CHECK(one.size() == 2 && one[1].partner == "GoneMod" && one[1].partnerShown == "Gone Mod");  // not installed: its name, spaced
        CHECK(n3combo::Spaced("DPSMeter") == "DPS Meter" && n3combo::Spaced("Weather") == "Weather" && n3combo::Spaced("") == "");
        const auto real = P(shipped);
        for (size_t i = 0; i < real.size(); ++i) for (size_t k = i + 1; k < real.size(); ++k)
            CHECK(!(n3combo::Same(real[i].mod, real[k].partner) && n3combo::Same(real[i].partner, real[k].mod)));
        CHECK(real.size() >= 5);
    }

    // the ForCombo= rows: a pair's settings, never the mod's own rows
    {   const std::string row = "[Row]\nType=toggle\nLabel=Own\nSection=S\nKey=";
        const std::vector<n3m::Found> f = {
            F(("[Mod]\nName=AMod\nDll=a.dll\nCombo=BMod|one\n" + row + "Own\nDefault=1\n" + row + "Sw\nDefault=0\nForCombo=bmod\n" + row + "Extra\nDefault=1\nForCombo=BMod\n" +
               row + "Lost\nDefault=1\nForCombo=CMod\n[Row]\nType=key\nLabel=K\nSection=S\nKey=K\nDefault=0\nForCombo=BMod\n").c_str()),
            F("[Mod]\nName=BMod\nDll=b.dll\nCombo=AMod|two\n[Row]\nType=slider\nLabel=Points\nSection=S\nKey=P\nDefault=40\nMin=0\nMax=200\nStep=5\nForCombo=AMod\n")};
        CHECK(f[0].m.rows.size() == 1 && f[0].m.rows[0].key == "Own" && f[0].m.comboRows.size() == 2 && f[0].m.comboRows[0].forCombo == "BMod" && f[0].m.ignored.size() == 2);
        const auto p = n3combo::Pairs(f);
        const auto s = n3combo::Settings(f, p[0]);
        CHECK(p.size() == 1 && s.size() == 3);
        CHECK(s.size() == 3 && s[0].isSwitch && s[0].row.key == "Sw" && s[0].row.def == 0 && s[0].at == 0);  // the first toggle is the combo's own switch
        CHECK(s.size() == 3 && !s[1].isSwitch && s[1].row.type == n3m::kList && s[1].row.items.size() == 2 && s[1].row.def == 1);
        CHECK(s.size() == 3 && !s[2].isSwitch && s[2].row.type == n3m::kSlider && s[2].at == 1);
        n3combotab::Table t;
        N3ComboSetting c = {};
        c.size = sizeof c; c.kind = N3COMBO_SET_SWITCH; c.mod = "bmod"; c.partner = "AMod"; c.label = "L"; c.section = "S"; c.key = "K"; c.ini = L"x.ini";
        CHECK(!t.addSetting(c));  // no such combo
        CHECK(t.add("AMod", "BMod", "", "", "text") && t.addSetting(c) && !t.addSetting(c) && t.settingCount() == 1);  // one switch
        c.kind = N3COMBO_SET_SLIDER;
        CHECK(t.addSetting(c) && t.settingCount() == 2 && t.setting(1)->of == t.row(0) && !t.setting(2) && !t.setting(-1));
        c.ini = L"";
        CHECK(!t.addSetting(c));
        // the shipped ones: these combos have a switch of their own, one of them starts off
        int sw = 0, off = 0;
        for (const auto& q : n3combo::Pairs(shipped)) for (const auto& x : n3combo::Settings(shipped, q)) { sw += x.isSwitch; off += x.isSwitch && !x.row.def; }
        CHECK(sw >= 2 && off >= 1);
    }

    // its switches: all start on, one per pair, whoever asks first and in whichever order
    {   n3combotab::Table t;
        const volatile long* early = t.flag("BMod", "amod");  // a mod asks before the list is there
        CHECK(early && *early && t.count() == 0);
        CHECK(t.add("AMod", "BMod", "A Mod", "", "text") && t.count() == 1 && t.flag("AMod", "BMod") == early);
        CHECK(t.row(0)->mod == "AMod" && t.row(0)->partner == "BMod" && t.row(0)->partnerShown == "BMod" && t.row(0)->text == "text");
        CHECK(!t.add("BMod", "AMod", "", "", "again") && t.count() == 1 && !t.row(1) && !t.row(-1));
        CHECK(t.set("bmod", "AMOD", false) && !*early && t.set("AMod", "BMod", true) && *early);
        CHECK(t.set("CMod", "AMod", false) && *early && t.count() == 1);  // another pair; one nobody declares is not listed
        CHECK(!t.flag("AMod", "AMod") && !t.flag("", "x") && !t.flag(nullptr, "x") && !t.set("AMod", std::string(33, 'x').c_str(), false));
        CHECK(!t.add("X", "Y", "", "", "") && !t.add("X", "Y", "", "", nullptr));
        for (int i = 0; i < 700; ++i) t.flag("Many", ("n" + std::to_string(i)).c_str());
        CHECK(!t.flag("Many", "one_more") && t.flag("AMod", "BMod") == early && *early);  // full: the old ones stay where they are
    }
    using n3combotab::StateOf;
    CHECK(StateOf(-1, true) == N3COMBO_MISSING && StateOf(N3MOD_MISSING, true) == N3COMBO_MISSING && StateOf(N3MOD_LOADED, true) == N3COMBO_ON);
    CHECK(StateOf(N3MOD_LOADED, false) == N3COMBO_OFF && StateOf(N3MOD_OFF, false) == N3COMBO_OFF && StateOf(N3MOD_OFF, true) == N3COMBO_RESTART);
    CHECK(StateOf(N3MOD_FAULTED, true) == N3COMBO_BROKEN && StateOf(N3MOD_FAILED, true) == N3COMBO_BROKEN && StateOf(N3MOD_WAITING, true) == N3COMBO_ON);

    printf("combos_test: %d checks, %d failed (%d shipped Combo= lines, %d built-in)\n", g_n, g_bad, declared, nb);
    return g_bad ? 1 : 0;
}
