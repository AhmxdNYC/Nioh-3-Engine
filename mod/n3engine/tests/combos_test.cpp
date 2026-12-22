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
    CHECK(nb == 0);  // every combo is declared in a manifest (Boss Rematch's Training line: mod/Nioh3BossRematch/manifest.ini)
    for (int i = 0; i < nb; ++i) {
        n3m::ComboDecl c;
        CHECK(isMod(b[i].mod) && isMod(b[i].partner) && !n3combo::Same(b[i].mod, b[i].partner));
        CHECK(n3m::ParseCombo(std::string(b[i].partner) + "|" + b[i].text, c) && c.text == b[i].text);
    }

    // every shipped manifest's Combo= lines: the parser kept them all, each partner is a real module, none is the mod itself
    const char* folders[] = {"stylemeter", "dpsmeter", "extraweapons", "artsproficiency", "playerlog", "tokoyamiwatch", "jumpscare",
                             "weather", "Nioh3CamKiProbe", "Nioh3EngineFix", "bossrush", "carnage", "Nioh3BossRematch", "Nioh3Training"};
    std::vector<n3m::Found> shipped;
    int declared = 0;
    for (const char* f : folders) {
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
    CHECK(declared == 6 && (int)all.size() == declared + nb);
    // the shipped set as people see it: Boss Rematch's row lists Style Meter (rank card) and Training; Boss Rush's row lists
    // Style Meter (its clear card's final style score and rank, mod/bossrush/bossrush_style.h); Soul Cores' row lists Camera
    // Customization (the camera follows its big forms: Nioh3SoulCores_Camera* exports, mod/soulcores/forms_camera.inc)
    CHECK(n3combo::LinesFor(all, "BossRematch").size() == 2 && n3combo::LinesFor(all, "StyleMeter").size() == 3 &&
          n3combo::LinesFor(all, "CamKi").size() == 1 && n3combo::LinesFor(all, "Training").size() == 2 &&
          n3combo::LinesFor(all, "DpsMeter").empty() && n3combo::LinesFor(all, "Jumpscare").empty());
    {   const auto rush = n3combo::LinesFor(all, "BossRush");
        const auto sm = n3combo::LinesFor(all, "StyleMeter");
        CHECK(rush.size() == 1 && rush[0].other == "StyleMeter" && rush[0].text == "final style score and rank on the Boss Rush clear card");
        CHECK(sm.size() == 3 && sm[0].other == "BossRematch" && sm[1].other == "BossRush" && sm[2].other == "SoulCores");
        const auto sc = n3combo::LinesFor(all, "SoulCores");
        const auto ck = n3combo::LinesFor(all, "CamKi");
        CHECK(sc.size() == 3);  // Camera Customization + the Style Meter's soul core points + Training's infinite soul cores
        { int cam = 0; for (const auto& l : sc) cam += l.other == "CamKi" && l.text == "camera follows big soul core forms"; CHECK(cam == 1); }
        CHECK(ck.size() == 1 && ck[0].other == "SoulCores");
        for (const auto& l : n3combo::LinesFor(all, "BossRematch")) CHECK(l.other != "CamKi"); }

    printf("combos_test: %d checks, %d failed (%d shipped Combo= lines, %d built-in)\n", g_n, g_bad, declared, nb);
    return g_bad ? 1 : 0;
}
