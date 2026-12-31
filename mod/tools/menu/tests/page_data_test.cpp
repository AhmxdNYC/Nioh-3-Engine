// page_data_test.cpp - headings, tabs and pages from the manifests (menu/page_data_calc.h), with a made-up mod under a made-up heading that nothing
// but its own manifest knows. Built and run by ../build.bat.
#include <cstdio>
#include <fstream>
#include <sstream>
#include "../menu/page_data_calc.h"

static int g_bad = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++g_bad; } } while (0)

static n3m::Manifest M(const std::string& text) {
    n3m::Manifest m;
    std::string err;
    if (!n3m::Parse(text, m, err)) { printf("FAIL: %s\n", err.c_str()); ++g_bad; }
    for (const auto& i : m.ignored) { printf("FAIL: %s\n", i.c_str()); ++g_bad; }
    return m;
}
static std::string Names(const pagedata::Data& d, bool plain = false) {
    std::string s;
    for (const auto& g : d.List(plain)) s += (s.empty() ? "" : "|") + g.name;
    return s;
}

int main() {
    const std::string tool = "[Mod]\nName=Menu\nDll=M.dll\nTool=1\nCategory=One\n";
    const n3m::Manifest menu = M(tool + "Groups=Start,One|First,Two,*,End\nTextGroups=Start,End,*,Two,One|First\nOldGroups=Uno>One,Dos>Two\n"
                                 "OldTabs=A>Two,B>Two\nHudParts=X,Y\nCodes=AA|A code|One > A;BB|Another|Two\n");
    // a made-up mod and heading: at '*' without a word anywhere, at a place of its own with Groups=
    const std::string made = "[Mod]\nName=MadeUp\nDll=Made.dll\nDisplayName=Made up\nCategory=Fish\n";
    const std::string page = "[Row]\nType=page\nKey=page.MadeUp\nLabel=Pond\nShort=P\nNote=n\nHelp=h\nOrder=20\nFold=Water\nSession=1\nHome=1\nWhen=x.y\n";
    {
        const auto d = pagedata::From(std::vector<n3m::Manifest>{M(made + page), menu});
        CHECK(Names(d) == "Start|One|Two|*|End" && d.Rank("Fish") == d.Rank("*") && !d.Listed("Fish") && !d.AtEnd("Fish") && d.TabOf("Fish") == "Fish");
        CHECK(d.Rank("Two") < d.Rank("Fish") && d.Rank("Fish") < d.Rank("End") && d.TabAtEnd("End") && !d.TabAtEnd("First"));
        CHECK(d.pages.size() == 1 && d.pages[0].mod == "MadeUp" && d.pages[0].disp == "Made up" && d.pages[0].p.category == "Fish");
        const n3m::Page& p = d.pages[0].p;
        CHECK(p.svc == "page.MadeUp" && p.label == "Pond" && p.shortName == "P" && p.note == "n" && p.help == "h" && p.order == 20 && p.fold == "Water" && p.session == 1 && p.home && p.when == "x.y");
    }
    {
        const auto d = pagedata::From(std::vector<n3m::Manifest>{M(made + "Groups=One,Fish\n" + page), menu});
        CHECK(Names(d) == "Start|One|Fish|Two|*|End" && Names(d, true) == "Start|End|*|Two|One|Fish" && d.Listed("fish"));
        const auto b = pagedata::From(std::vector<n3m::Manifest>{menu, M(made + "Groups=Fish,Two\n")});
        CHECK(Names(b) == "Start|One|Fish|Two|*|End");
    }
    {   // old names: of a mod, of a page and of what a player saved
        const auto d = pagedata::From(std::vector<n3m::Manifest>{menu, M("[Mod]\nName=Old\nDll=O.dll\nCategory=uno\n[Row]\nType=page\nLabel=L\nCategory=Dos\n")});
        CHECK(d.Rank("Uno") == d.Rank("One") && d.TabOf("uno") == "First" && d.pages[0].p.category == "Two");
        CHECK(pagedata::GroupOfMod(d, M("[Mod]\nName=Old\nDll=O.dll\nCategory=uno\n")) == "One");
        CHECK(pagedata::GroupOfMod(d, M("[Mod]\nName=N\nDll=O.dll\n")) == pagedata::kLoose);
        const auto r = d.Renamed();  // where the tabs had names of their own (Two), the heading's old name is none of them
        CHECK(r.size() == 3 && r[0].first == "A" && r[1].first == "B" && r[2].first == "Uno");
        CHECK(d.hudParts.size() == 2 && d.codes.size() == 2 && d.codes[1].id == "BB" && d.codes[1].where == "Two");
    }
    {   // the menu's own manifest is gone: every heading is still there, as they come
        const auto d = pagedata::From(std::vector<n3m::Manifest>{M(made + page)});
        CHECK(d.groups.empty() && d.Rank("Fish") == 0 && d.TabOf("Fish") == "Fish" && !d.AtEnd("Fish"));
    }
    if (!g_bad) puts("page_data_test: ALL PASSED");
    return g_bad != 0;
}
