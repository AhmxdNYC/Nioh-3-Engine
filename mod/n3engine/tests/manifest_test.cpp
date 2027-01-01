// Offline tests for src/manifest.h (TASK #197309): parse, bad input, value steps, load order. No Windows, no game.
#undef NDEBUG
#include <stdio.h>
#include <filesystem>
#include <map>
#include <string>
#include "../../shared/n3manifest.h"
#include "../src/tellbroken_calc.h"

static int g_n = 0, g_bad = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static bool P(const std::string& t, n3m::Manifest& m, std::string& e) { return n3m::Parse(t, m, e); }
static bool Bad(const std::string& t, const char* why) {
    n3m::Manifest m; std::string e;
    const bool ok = n3m::Parse(t, m, e);
    if (ok || e.find(why) == std::string::npos) { printf("  bad-case got ok=%d err='%s' want '%s'\n", ok, e.c_str(), why); return false; }
    return true;
}
// A slip: the mod still loads, without the bad row, and the note says what and why.
static bool Slip(const std::string& t, const char* why) {
    n3m::Manifest m; std::string e;
    const bool ok = n3m::Parse(t + "[Row]\nType=toggle\nLabel=Good\nSection=s\nKey=good\nDefault=1\n", m, e);
    if (ok && m.name == "A" && m.dll == "a.dll" && m.rows.size() == 1 && m.rows[0].label == "Good" && m.ignored.size() == 1 && m.ignored[0].find(why) != std::string::npos) return true;
    printf("  slip-case got ok=%d err='%s' note='%s' want '%s'\n", ok, e.c_str(), m.ignored.empty() ? "" : m.ignored[0].c_str(), why);
    return false;
}

int main() {
    const std::string full =
        "\xEF\xBB\xBF; comment\r\n"
        "[Mod]\r\nName=StyleMeter\r\nVersion=1.2\r\nDll=Nioh3StyleMeter.dll\r\nTab=Style\r\nIni=Nioh3Training.ini\r\nIniIn=root\r\n"
        "[Row]\nType=toggle\nLabel=Style meter\nSection=StyleMeter\nKey=StyleMeter\nDefault=0\nHelp=Shows the rank.\n"
        "[Row]\nType=slider\nLabel=Letter size\nSection=StyleMeter\nKey=LetterPct\nDefault=60\nMin=15\nMax=150\nStep=5\n"
        "[Row]\nType=list\nLabel=Bar look\nSection=StyleMeter\nKey=BarStyle\nDefault=0\nItems=Classic, Thin\n"
        "[Row]\nType=key\nLabel=Hotkey\nSection=StyleMeter\nKey=Hotkey\nDefault=0x78\n";
    n3m::Manifest m; std::string e;
    // key Default is decimal only: 0x78 must fail; use 120 (F9)
    CHECK(P(full, m, e) && m.rows.size() == 3 && m.ignored.size() == 1 && m.ignored[0].find("row Default must be") != std::string::npos);
    std::string ok = full; ok.replace(ok.find("0x78"), 4, "120");
    CHECK(P(ok, m, e));
    CHECK(m.name == "StyleMeter" && m.version == "1.2" && m.dll == "Nioh3StyleMeter.dll" && m.tab == "Style" && m.display == "Style");
    CHECK(m.ini == "Nioh3Training.ini" && m.iniRoot);
    CHECK(m.rows.size() == 4);
    CHECK(m.rows[0].type == n3m::kToggle && m.rows[0].help == "Shows the rank.");
    CHECK(m.rows[1].type == n3m::kSlider && m.rows[1].lo == 15 && m.rows[1].hi == 150 && m.rows[1].step == 5 && m.rows[1].def == 60);
    CHECK(m.rows[2].type == n3m::kList && m.rows[2].items.size() == 2 && m.rows[2].items[1] == "Thin" && m.rows[2].hi == 1);
    CHECK(m.rows[3].type == n3m::kKey && m.rows[3].def == 120);

    {   // a color row: one row and its three sliders behind it; the mod's own choices, then the shared colours
        const std::string c = "[Mod]\nName=Cc\nDll=c.dll\n[Row]\nType=color\nLabel=Glow\nSection=Glow\nKey=Preset\nDefault=0\nItems=Off\n"
            "[Row]\nType=color\nLabel=Text\nSection=Look\nKey=TextColor\nDefault=3\nItems=As it is, Pale\nHue=45\n[Row]\nType=toggle\nLabel=T\nSection=Look\nKey=T\nDefault=0\n";
        CHECK(P(c, m, e) && m.ignored.empty() && m.rows.size() == 9);
        const auto& r = m.rows;
        CHECK(r[0].type == n3m::kColor && r[0].front == 1 && r[0].parent == -1 && (int)r[0].items.size() == 1 + COLOR_COUNT && r[0].items[0] == "Off" && r[0].items[1] == "Red" && r[0].items[10] == "My own colour");
        CHECK(r[1].type == n3m::kSlider && r[1].parent == 0 && r[1].section == "Glow" && r[1].key == "Hue" && r[1].def == 200 && r[1].hi == 355 && r[1].step == 5);
        CHECK(r[2].key == "Saturation" && r[2].def == 80 && r[2].hi == 100 && r[3].key == "Brightness" && r[3].def == 100 && r[3].parent == 0);
        CHECK(r[4].front == 2 && r[4].def == 3 && r[5].key == "TextColorHue" && r[5].def == 45 && r[5].parent == 4 && r[7].key == "TextColorBrightness" && r[8].type == n3m::kToggle && r[8].parent == -1);
        CHECK(n3m::Step(r[0], 0, -1) == COLOR_COUNT && n3m::Step(r[0], COLOR_COUNT, 1) == 0 && n3m::Clamp(r[0], 99) == 0 && n3m::Clamp(r[0], 10) == 10 && n3m::Clamp(r[0], 1 + COLOR_COUNT) == 0);
        std::string both = "[Mod]\nName=Cc\nDll=c.dll\n[Row]\nType=color\nLabel=All\nSection=All\nKey=Preset\nDefault=0\nItems=Each its own,All off\nSets=all\n" + c.substr(c.find("[Row]"));
        CHECK(P(both, m, e) && m.ignored.empty() && m.rows.size() == 13 && m.rows[0].all && !m.rows[4].all);
        std::vector<int> v = {0, 200, 80, 100, 7, 10, 20, 30, 3, 45, 80, 100, 1}, own, kept = v;
        const auto go = [&](int row, int to) { std::vector<int> now = v; now[row] = to; v = n3m::Together(m, row, v, now, own); };
        go(0, 2); CHECK((v == std::vector<int>{2, 200, 80, 100, 1, 10, 20, 30, 2, 45, 80, 100, 1}));   // all red, each in its own numbers; the sliders and the switch stay
        go(0, 1); CHECK(v[4] == 0 && v[8] == 0); go(0, 0); CHECK(v == kept);                              // all off; each its own again: as they were
        go(1, 90); CHECK((v == std::vector<int>{11, 90, 80, 100, 10, 90, 80, 100, 11, 90, 80, 100, 1}));   // a slider of the row for all: an own colour for all
        go(5, 30); CHECK(v[0] == 0 && v[4] == 10 && v[5] == 30 && v[9] == 90 && own.empty());              // one of them afterwards
        go(0, 0); CHECK(v[5] == 30); go(12, 0); CHECK(v[12] == 0 && v[0] == 0);
        P(c, m, e);
        std::string bad = c; bad.replace(bad.find("Hue=45"), 6, "Hue=400"); CHECK(P(bad, m, e) && m.rows.size() == 5 && m.ignored.size() == 1);
        std::string many = "[Mod]\nName=Cc\nDll=c.dll\n";
        for (int i = 0; i < 48; ++i) many += "[Row]\nType=color\nLabel=G\nSection=S\nKey=K" + std::to_string(i) + "\nDefault=0\n";
        CHECK(P(many, m, e) && m.rows.size() == n3m::kMaxShownRows && !m.ignored.empty()); }
    // text and copy rows: the ini value is text, Default= is optional and never a number that has to parse
    CHECK(P("[Mod]\nName=Tx\nDll=t.dll\n[Row]\nType=text\nLabel=Code\nSection=S\nKey=K\n[Row]\nType=Copy\nLabel=Out\nSection=S\nKey=O\nDefault=none yet\n", m, e) && m.ignored.empty() && m.rows.size() == 2);
    CHECK(m.rows[0].type == n3m::kText && m.rows[0].Texty() && m.rows[0].defText.empty() && m.rows[1].type == n3m::kCopy && m.rows[1].defText == "none yet");
    CHECK(n3m::Clamp(m.rows[0], 7) == 0 && n3m::Step(m.rows[1], 3, 1) == 3);
    CHECK(P("[Mod]\nName=Tx\nDll=t.dll\n[Row]\nType=memo\nLabel=Code\nSection=S\nKey=K\nDefault=0\n", m, e) && m.rows.empty() && m.ignored.size() == 1);  // an older menu drops only the row it does not know

    // defaults: Tab = Name, Ini = <Name>.ini in the mod folder, no rows is fine
    CHECK(P("[Mod]\nName=Foo_2\nDll=foo.DLL\n", m, e) && m.tab == "Foo_2" && m.display == "Foo_2" && m.ini == "Foo_2.ini" && !m.iniRoot && m.rows.empty());

    // DisplayName wins over Tab for the shown name (TASK #197409)
    CHECK(P("[Mod]\nName=A_b\nDisplayName=A b\nTab=Ab tab\nDll=a.dll\n", m, e) && m.display == "A b" && m.tab == "Ab tab" && m.name == "A_b");
    CHECK(P("[Mod]\nName=Cd\nTab=C d\nDll=c.dll\n", m, e) && m.display == "C d");
    // Card: the mods shown as one. A bad one is left out and noted, the mod stays
    CHECK(P("[Mod]\nName=A\nDll=a.dll\nCard=Bosses\n", m, e) && m.card == "Bosses" && m.ignored.empty());
    CHECK(P("[Mod]\nName=A\nDll=a.dll\n", m, e) && m.card.empty());
    CHECK(P("[Mod]\nName=A\nDll=a.dll\nCard=" + std::string(33, 'x') + "\n", m, e) && m.card.empty() && m.ignored.size() == 1);
    // Core v4 tools: Tool=1 marks a hidden tool; Uses= lists the tools a mod uses when present (deduplicated, names only)
    CHECK(P("[Mod]\nName=Combat\nDll=Nioh3Combat.dll\nTool=1\n", m, e) && m.tool && m.uses.empty());
    CHECK(P("[Mod]\nName=Cd\nDll=c.dll\n", m, e) && !m.tool);
    CHECK(P("[Mod]\nName=Rp\nDll=r.dll\nLoadFirst=1\nTool=1\n", m, e) && m.loadFirst && m.ignored.empty());
    CHECK(P("[Mod]\nName=Cd\nDll=c.dll\nLoadFirst=1\n", m, e) && !m.loadFirst && P("[Mod]\nName=Cd\nDll=c.dll\nTool=1\n", m, e) && !m.loadFirst);
    CHECK(P("[Mod]\nName=Tl\nDll=t.dll\nTool=1\nTell=It is gone.\nTellWhen=Menu.Enabled, Hud.Counter\n", m, e) && m.tell == "It is gone." && m.tellWhen.size() == 2 && m.tellWhen[1].first == "Hud" && m.tellWhen[1].second == "Counter" && m.ignored.empty());
    CHECK(P("[Mod]\nName=Cd\nDll=c.dll\nTell=x\n", m, e) && m.tell.empty());  // tools only
    CHECK(P("[Mod]\nName=Tl\nDll=t.dll\nTool=1\nTell=x\nTellWhen=Menu.Enabled,Hud\n", m, e) && m.tellWhen.empty() && m.ignored.size() == 1);
    CHECK(P("[Mod]\nName=BossRush\nDll=b.dll\nUses=Summon, Combat,summon\n", m, e) && m.uses.size() == 2 && m.uses[1] == "Combat" && m.needs.empty());
    CHECK(!P("[Mod]\nName=Br\nDll=b.dll\nUses=Sum mon\n", m, e) && e.find("Uses") != std::string::npos);

    // the files a report may read: the log beside the DLL by default, or as the manifest says; a bad value is ignored, never fatal
    CHECK(P("[Mod]\nName=Cd\nDll=Nioh3Cd.dll\n", m, e) && m.log == "Nioh3Cd.log" && !m.logRoot && m.reportFile.empty() && !m.reportLogLines && !m.reportIni && !m.iniNamed);
    CHECK(P("[Mod]\nName=Cd\nDll=c.dll\nIni=c.ini\nLog=None\nReportFile=Nioh3PlayerLog.txt\nReportLogLines=40\nReportIni=1\n", m, e) && m.log.empty() && m.iniNamed && m.reportFile == "Nioh3PlayerLog.txt" && m.reportLogLines == 40 && m.reportIni);
    CHECK(P("[Mod]\nName=Cd\nDll=c.dll\nLog=other.log\nLogIn=root\n", m, e) && m.log == "other.log" && m.logRoot);
    CHECK(P("[Mod]\nName=Cd\nDll=c.dll\nLog=..\\x.log\nLogIn=desktop\nReportFile=C:\\x.txt\nReportLogLines=0\n", m, e) && m.log == "c.log" && !m.logRoot && m.reportFile.empty() && !m.reportLogLines && m.ignored.size() == 4);

    // steps
    const n3m::Row& sl = [&]() -> const n3m::Row& { P(ok, m, e); return m.rows[1]; }();
    CHECK(n3m::Step(sl, 60, 1) == 65 && n3m::Step(sl, 150, 1) == 150 && n3m::Step(sl, 15, -1) == 15 && n3m::Step(sl, 99, 0) == 60);
    CHECK(n3m::Step(m.rows[0], 0, 0) == 1 && n3m::Step(m.rows[0], 1, 0) == 0 && n3m::Step(m.rows[0], 0, 1) == 1 && n3m::Step(m.rows[0], 1, -1) == 0);
    CHECK(n3m::Step(m.rows[2], 1, 1) == 0 && n3m::Step(m.rows[2], 0, -1) == 1);
    CHECK(n3m::Step(m.rows[3], 120, 1) == 0x79 && n3m::Step(m.rows[3], 0, -1) == 0x22 && std::string(n3m::KeyLabel(0x79)) == "F10");
    CHECK(n3m::Clamp(m.rows[1], 999) == 150 && n3m::Clamp(m.rows[2], 7) == 0 && n3m::Clamp(m.rows[3], 0x41) == 120 && n3m::Clamp(m.rows[0], 5) == 1);

    // bad input: skipped with a reason, never a crash
    CHECK(Bad("", "no [Mod]"));
    CHECK(Bad("Name=x\n", "no [Mod]"));
    CHECK(Bad("[Mod]\nName=a b\nDll=a.dll\n", "Name"));
    CHECK(Bad("[Mod]\nName=\nDll=a.dll\n", "Name"));
    CHECK(Bad("[Mod]\nName=ThisNameIsWayTooLongForTheMenuKey_123\nDll=a.dll\n", "Name"));
    CHECK(Bad("[Mod]\nName=A\n", "Dll"));
    CHECK(Bad("[Mod]\nName=A\nDll=..\\x.dll\n", "Dll"));
    CHECK(Bad("[Mod]\nName=A\nDll=sub/x.dll\n", "Dll"));
    CHECK(Bad("[Mod]\nName=A\nDll=x.exe\n", "Dll"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\nIni=C:\\x.ini\n", "Ini"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\nIniIn=elsewhere\n", "IniIn"));
    // forward compatible: unknown keys / blocks are ignored and listed, never a reason to skip the mod (a newer release's key
    // must not hide an older menu's tab)
    CHECK(P("[Mod]\nName=A\nDll=a.dll\nColor=red\n[Row]\nType=toggle\nLabel=L\nSection=S\nKey=K\nDefault=1\nGlow=2\n"
            "[Feature]\nId=F\nSection=S\nKey=K2\nSparkle=1\n[Future]\nAnything at all\nX=1\n[Row]\nType=slider\nLabel=M\nSection=S\nKey=K3\nDefault=5\nMin=0\nMax=9\n", m, e) &&
          m.rows.size() == 2 && m.features.size() == 1 && m.rows[1].hi == 9 && m.ignored.size() == 4 &&
          m.ignored[0] == "line 4: unknown [Mod] key color" && m.ignored[1] == "line 11: unknown [Row] key glow" &&
          m.ignored[2] == "line 16: unknown [Feature] key sparkle" && m.ignored[3] == "line 17: unknown block [Future]");
    CHECK(P("[Mod]\nName=A\nDll=a.dll\n", m, e) && m.ignored.empty() && !m.overlay);
    CHECK(P("[Mod]\nName=A\nDll=a.dll\nOverlay=1\n", m, e) && m.ignored.empty() && m.overlay);  // the loader serves its overlay folder
    {   std::string many = "[Mod]\nName=A\nDll=a.dll\n"; for (int i = 0; i < 40; ++i) many += "K" + std::to_string(i) + "=1\n";
        CHECK(P(many, m, e) && m.ignored.size() == n3m::kMaxIgnored); }
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Mod]\n", "second [Mod]"));
    CHECK(Slip("[Row]\n[Mod]\nName=A\nDll=a.dll\n", "row Type must be"));
    CHECK(P("[Mod]\nName=A\nDll=a.dll\n[Rows]\n", m, e) && m.ignored.size() == 1);
    CHECK(Slip("[Mod]\nName=A\nDll=a.dll\nno equals sign\n", "expected key=value"));
    CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=dial\nLabel=x\nSection=s\nKey=k\nDefault=0\n", "Type"));
    CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=toggle\nSection=s\nKey=k\nDefault=0\n", "Label"));
    CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=toggle\nLabel=x\nKey=k\nDefault=0\n", "Section"));
    CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=toggle\nLabel=x\nSection=s\nKey=k=v\nDefault=0\n", "Section"));
    CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=toggle\nLabel=x\nSection=s\nKey=k\n", "Default"));
    CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=toggle\nLabel=x\nSection=s\nKey=k\nDefault=2\n", "outside"));
    CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=slider\nLabel=x\nSection=s\nKey=k\nDefault=0\nMin=5\nMax=5\n", "Min < Max"));
    {   // OffWhile=: greyed out while another value of the same ini is on
        n3m::Manifest om; std::string oe;
        CHECK(P("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=toggle\nLabel=x\nSection=s\nKey=k\nDefault=0\nOffWhile=AiMaster.Enable\n[Row]\nType=toggle\nLabel=y\nSection=s\nKey=j\nDefault=0\n", om, oe) &&
              om.rows.size() == 2 && om.rows[0].offSection == "AiMaster" && om.rows[0].offKey == "Enable" && om.rows[1].offKey.empty() && om.ignored.empty());
        for (const char* bad : {"Enable", ".Enable", "AiMaster.", "[a].b", "a.b=c"})
            CHECK(Slip((std::string("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=toggle\nLabel=x\nSection=s\nKey=k\nDefault=0\nOffWhile=") + bad + "\n").c_str(), "OffWhile"));
    }
    CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=slider\nLabel=x\nSection=s\nKey=k\nDefault=0\nMin=0\nMax=10\nStep=0\n", "Step"));
    CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=slider\nLabel=x\nSection=s\nKey=k\nDefault=11\nMin=0\nMax=10\n", "outside"));
    CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=slider\nLabel=x\nSection=s\nKey=k\nDefault=abc\nMin=0\nMax=10\n", "Default"));
    CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=list\nLabel=x\nSection=s\nKey=k\nDefault=0\nItems=One\n", "Items"));
    CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=list\nLabel=x\nSection=s\nKey=k\nDefault=0\nItems=a,,b\n", "item empty"));
    CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=key\nLabel=x\nSection=s\nKey=k\nDefault=65\n", "key Default"));
    CHECK(Bad(std::string("[Mod]\nName=A\0\nDll=a.dll\n", 22), "binary"));
    CHECK(Slip("[Mod]\nName=A\nDll=a.dll\nTab=x\x01y\n", "control"));
    CHECK(P("[Mod]\nName=A\nDll=a.dll\nTab=My\tmod\n", m, e) && m.tab == "My mod" && m.ignored.size() == 1);
    CHECK(Bad(std::string(17000, 'x'), "16384"));
    {   std::string many = "[Mod]\nName=A\nDll=a.dll\n";
        for (int i = 0; i < 81; ++i) many += "[Row]\nType=toggle\nLabel=x\nSection=s\nKey=k\nDefault=0\n";
        CHECK(P(many, m, e) && m.rows.size() == 80 && m.ignored.size() == 1); }  // one row too many: the first 80 stay
    // a line with no newline at the end still counts
    CHECK(P("[Mod]\nName=A\nDll=a.dll", m, e) && m.dll == "a.dll");

    // load order: folders by name (case-insensitive), built-ins left alone, the first of two same names wins
    std::vector<n3m::Found> f(5);
    f[0].folder = "zeta"; f[0].m.name = "Zeta";
    f[1].folder = "Beta"; f[1].m.name = "Twin";
    f[2].folder = "alpha"; f[2].m.name = "StyleMeter";
    f[3].folder = "Gamma"; f[3].m.name = "twin";
    f[4].folder = "delta"; f[4].m.name = "Delta";
    const auto plan = n3m::Plan(f, {"EngineFix", "StyleMeter"});
    CHECK(plan.size() == 5);
    CHECK(plan[0].first == 2 && plan[0].second == n3m::kBuiltin);
    CHECK(plan[1].first == 1 && plan[1].second == n3m::kLoad);
    CHECK(plan[2].first == 4 && plan[2].second == n3m::kLoad);
    CHECK(plan[3].first == 3 && plan[3].second == n3m::kDuplicate);
    CHECK(plan[4].first == 0 && plan[4].second == n3m::kLoad);
    CHECK(n3m::Plan({}, {"A"}).empty());

    // the loader's one list: Order= first, then folder names; our known modules keep their place without a manifest
    {   auto mk = [](const char* base, const char* folder, const char* name, int order) { n3m::Found x; x.base = base; x.folder = folder; x.m.name = name; x.m.order = order; return x; };
        auto names = [](const std::vector<n3m::LoadItem>& v) { std::string s; for (auto& i : v) s += (s.empty() ? "" : " ") + std::string(i.duplicate ? "!" : "") + i.name + (i.found < 0 ? "*" : ""); return s; };
        const std::vector<n3m::Known> kn = {{"One", "Mods\\One\\", true}, {"Two", "Performance\\Two\\", true}, {"Three", "Mods\\Three\\", false}};
        CHECK(names(n3m::LoadOrder({}, kn)) == "One* Two* Three*");  // no manifest at all: the old order
        CHECK(names(n3m::LoadOrder({mk("Mods\\", "zeta", "Zeta", -1), mk("Mods\\", "Alpha", "Alpha", -1), mk("Performance\\", "New", "New", 15), mk("Performance\\", "Two", "Two", 20)}, kn)) ==
              "One* New Two Three* Alpha Zeta");
        CHECK(names(n3m::LoadOrder({mk("Performance\\", "Two", "two", -1)}, kn)) == "One* two Three*");  // an older manifest without Order= keeps the place
        CHECK(names(n3m::LoadOrder({mk("Performance\\", "Two", "Two", 5)}, kn)) == "Two One* Three*");  // Order= decides
        // two folders, one name: our own folder, then the folder called like the mod, then by name; a copy never replaces ours
        CHECK(names(n3m::LoadOrder({mk("Mods\\", "A copy", "Two", 1), mk("Performance\\", "Two", "Two", 20)}, kn)) == "!Two One* Two Three*");
        CHECK(names(n3m::LoadOrder({mk("Mods\\", "A copy", "One", 1)}, kn)) == "!One One* Two* Three*");
        CHECK(names(n3m::LoadOrder({mk("Mods\\", "A copy", "X", -1), mk("Mods\\", "X", "X", -1)}, {})) == "!X X");
        CHECK(names(n3m::LoadOrder({mk("Mods\\", "B", "Twin", -1), mk("Mods\\", "C", "twin", -1)}, {})) == "Twin !twin"); }

    // the keys that replaced the lists in the loader, Mod Forge and the report index
    CHECK(P("[Mod]\nName=A\nDll=a.dll\n", m, e) && m.order == -1 && !m.liveToggle && !m.loadWhenOff && !m.beforeGame && m.defaultOn && m.reportArea.empty() && !m.iniPollMs && m.profileGroup.empty());
    CHECK(P("[Mod]\nName=A\nDll=a.dll\nOrder=60\nLiveToggle=1\nLoadWhenOff=1\nBeforeGame=1\nDefaultOn=0\nReportArea=Meters\nIniPollMs=500\nProfileGroup=Gameplay\n", m, e) &&
          m.order == 60 && m.liveToggle && m.loadWhenOff && m.beforeGame && !m.defaultOn && m.reportArea == "meters" && m.iniPollMs == 500 && m.profileGroup == "gameplay" && m.ignored.empty());
    CHECK(P("[Mod]\nName=A\nDll=a.dll\nOrder=x\nReportArea=a b\nIniPollMs=-1\nProfileGroup=other\nDefaultOn=1\n", m, e) &&
          m.order == -1 && m.reportArea.empty() && !m.iniPollMs && m.profileGroup.empty() && m.defaultOn && m.ignored.size() == 4);  // bad value: ignored, the mod stays

    CHECK(P("[Mod]\nName=A\nDll=a.dll\nSettingsHeading=Camera & Look\n", m, e) && m.ignored.empty());
    CHECK(P(("[Mod]\nName=A\nDll=a.dll\nSettingsHeading=" + std::string(41, 'x') + "\n").c_str(), m, e) && m.ignored.size() == 1);

    // Every shipped manifest (build.bat runs this from mod/n3engine): it parses, nothing in it is ignored (a 27-character list item
    // once made the loader drop a whole tab), it has a name and a DLL, and no two mods share a name. What one mod's manifest
    // says (its rows, labels, features) is tested by that mod.
    {   namespace fs = std::filesystem;
        std::map<std::string, std::string> names;
        size_t found = 0;
        std::error_code ec;
        fs::recursive_directory_iterator it("..", ec), end;
        CHECK(!ec);
        for (; !ec && it != end; it.increment(ec)) {
            const std::string leaf = it->path().filename().string();
            if (it->is_directory()) {
                if (leaf == "tests" || leaf == "test" || leaf == "build" || leaf == "bin") it.disable_recursion_pending();
                continue;
            }
            if (leaf != "manifest.ini") continue;
            ++found;
            const std::string path = it->path().string();
            std::string t; FILE* fp = nullptr;
            if (!fopen_s(&fp, path.c_str(), "rb") && fp) { char b[4096]; for (size_t k; (k = fread(b, 1, sizeof b, fp)) != 0;) t.append(b, k); fclose(fp); }
            n3m::Manifest sm; std::string se;
            const bool sok = n3m::Parse(t, sm, se);
            const bool one = names.emplace(sm.name, path).second;
            if (!sok) printf("  %s: %s\n", path.c_str(), se.c_str());
            for (const auto& note : sm.ignored) printf("  %s: ignored: %s\n", path.c_str(), note.c_str());
            if (sok && !one) printf("  %s: the name %s is already used by %s\n", path.c_str(), sm.name.c_str(), names[sm.name].c_str());
            CHECK(sok && sm.ignored.empty() && !sm.name.empty() && !sm.dll.empty() && one);
        }
        CHECK(!ec);
        printf("manifest_test: %zu shipped manifests\n", found);
        CHECK(found >= 30);  // an empty or cut-short walk must not pass
    }

    // the Combo= lines of our mods (n3combo_calc.h); everything else one mod's manifest says is in that mod's tests/manifest_test.py
    auto shipped = [](const char* path, n3m::Manifest& sm) {
        std::string t, se; FILE* fp = nullptr;
        if (!fopen_s(&fp, path, "rb") && fp) { char b[4096]; for (size_t k; (k = fread(b, 1, sizeof b, fp)) != 0;) t.append(b, k); fclose(fp); }
        return n3m::Parse(t, sm, se);
    };
    {   n3m::Manifest sm;
        CHECK(shipped("..\\stylemeter\\manifest.ini", sm));
        CHECK(sm.combos.size() == 2 && sm.combos[0].partner == "BossRush" && sm.combos[0].text == "rank card after a boss fight, final score after a run");
        CHECK(sm.combos.size() == 2 && sm.combos[1].partner == "SoulCores"); }
    for (const char* path : {"..\\combatflow\\manifest.ini", "..\\artsproficiency\\manifest.ini", "..\\playerlog\\manifest.ini", "..\\tokoyamiwatch\\manifest.ini",
                             "..\\stylemeter\\manifest.ini"}) {
        n3m::Manifest sm;
        const bool sok = shipped(path, sm);
        CHECK(sok && sm.combos.size() == (sm.name == "StyleMeter" ? 2u : 0u));
    }
    {   n3m::Manifest ck;
        const bool cok = shipped("..\\Nioh3CamKiProbe\\manifest.ini", ck);
        CHECK(cok && ck.combos.size() == 1 && ck.combos[0].partner == "SoulCores" && ck.combos[0].text == "camera follows big soul core forms"); }
    for (const char* path : {"..\\jumpscare\\manifest.ini", "..\\carnage\\manifest.ini", "..\\outfits\\manifest.ini"}) {
        n3m::Manifest sm;
        CHECK(shipped(path, sm) && sm.combos.empty());
    }

    // Combo=Partner|text: optional, repeatable, a bad line is dropped (never a reason to skip the mod)
    {   CHECK(P("[Mod]\nName=A\nDll=a.dll\nCombo=B| does x \nCombo= C |y\n[Row]\nType=toggle\nLabel=L\nSection=S\nKey=K\nDefault=0\n", m, e) &&
              m.combos.size() == 2 && m.combos[0].partner == "B" && m.combos[0].text == "does x" && m.combos[1].partner == "C" && m.rows.size() == 1);
        CHECK(P("[Mod]\nName=A\nDll=a.dll\nCombo=B\nCombo=|x\nCombo=Bad name|x\nCombo=B|\nCombo=a|self\nCombo=B|x|y\n", m, e) && m.combos.empty());
        CHECK(P("[Mod]\nName=A\nDll=a.dll\nCombo=B|" + std::string(64, 'x') + "\nCombo=C|" + std::string(65, 'x') + "\n", m, e) &&
              m.combos.size() == 1 && m.combos[0].partner == "B");
        CHECK(P("[Mod]\nName=A\nDll=a.dll\nCombo=B|caf\xC3\xA9\n", m, e) && m.combos.empty());  // ASCII only
        CHECK(P("[Mod]\nName=A\nDll=a.dll\nCombo=B|1\nCombo=B|2\nCombo=B|3\nCombo=B|4\nCombo=B|5\n", m, e) && m.combos.size() == 4 && m.combos[3].text == "4");
        CHECK(P("[Mod]\nName=A\nDll=a.dll\n", m, e) && m.combos.empty());
        CHECK(P("[Mod]\nName=A\nDll=a.dll\n[Row]\nCombo=B|x\n", m, e) && m.combos.empty() && m.rows.empty() && !m.ignored.empty());  // a [Row] needs its own keys; Combo= there is not a combo
        CHECK(P("[Mod]\nName=A\nDll=a.dll\n[Feature]\nId=F\nSection=S\nKey=K\nCombo=B|x\n", m, e) && m.combos.empty() && m.ignored.size() == 1); }

    // Declarative [Feature] blocks
    {   CHECK(Bad("[Feature]\nId=X\nSection=S\nKey=K\n", "no [Mod] block"));
        CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Feature]\nId=bad id\nSection=S\nKey=K\n", "feature Id"));
        CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Feature]\nId=Ok\nSection=S\n", "feature Section"));
    }

    // 2.0.28 audit #8: [Hotkey] blocks (EngineFix's Hotkeys page lists them; no tab row), lenient: a bad block is dropped
    {   const std::string t = "[Mod]\nName=HkMod\nDll=HkMod.dll\n"
                              "[Hotkey]\nKind=key\nLabel=Open\nSection=Menu\nKey=Hotkey\nDefault=F7\nWhen=Menu.Overlay,Menu.Pad\nShift=Menu.Shift\nWhenOff=Menu.On\nHelp=h.\n"
                              "[Hotkey]\nKind=pad\nLabel=Gesture\nPad=Back + D-Up\nWhenOff=maybe\n"
                              "[Hotkey]\nKind=padmask\nLabel=Gate\nSection=Return\nKey=Buttons\nDefault=4096\n"
                              "[Hotkey]\nKind=pad\nLabel=No pad text\n"
                              "[Hotkey]\nKind=key\nLabel=Bad when\nSection=A\nKey=B\nWhen=NoDot\n"
                              "[Hotkey]\nKind=wheel\nLabel=Bad kind\nSection=A\nKey=B\n";
        n3m::Manifest hm; std::string he;
        const bool hok = n3m::Parse(t, hm, he);
        CHECK(hok && hm.rows.empty() && hm.hotkeys.size() == 3 && hm.ignored.size() == 4);  // the 4th: WhenOff=maybe, its block stays
        CHECK(hok && hm.hotkeys.size() == 3 && hm.hotkeys[0].whenOff == "Menu.On" && hm.hotkeys[1].whenOff.empty());
        CHECK(hok && hm.hotkeys.size() == 3 && hm.hotkeys[0].kind == n3m::kHkKey && hm.hotkeys[0].def == "F7" && hm.hotkeys[0].when.size() == 2 &&
              hm.hotkeys[0].when[1].first == "Menu" && hm.hotkeys[0].when[1].second == "Pad" && hm.hotkeys[0].shiftKey == "Shift");
        CHECK(hok && hm.hotkeys.size() == 3 && hm.hotkeys[1].kind == n3m::kHkPad && hm.hotkeys[1].pad == "Back + D-Up" && hm.hotkeys[2].kind == n3m::kHkPadMask);
    }
    // When=: the row that needs another one (not 0). A name that is no other row costs only that line
    {   const std::string h = "[Mod]\nName=A\nDll=a.dll\n[Row]\nType=color\nLabel=C\nSection=S\nKey=C\nDefault=0\n[Row]\nType=toggle\nLabel=L\nSection=S\nKey=K\nDefault=0\n",
                          t = "[Row]\nType=toggle\nLabel=On\nSection=S\nKey=On\nDefault=0\n";
        CHECK(P(h + "When=s.on\n" + t, m, e) && m.ignored.empty() && m.rows.size() == 6 && m.rows[4].when == 5 && m.rows[5].when == -1);
        CHECK(n3m::Lacks(m, 4, {0, 0, 0, 0, 0, 0}) == "On: ON" && n3m::Lacks(m, 4, {0, 0, 0, 0, 0, 1}).empty() && n3m::Lacks(m, 5, {0, 0, 0, 0, 0, 0}).empty() && n3m::Lacks(m, 4, {}).empty());
        for (const char* bad : {"When=S.K\n", "When=S.Gone\n"}) CHECK(P(h + bad + t, m, e) && m.rows.size() == 6 && m.rows[4].when == -1 && m.ignored.size() == 1);
        CHECK(shipped("..\\combotrials\\manifest.ini", m));
        for (int i = 0; i < (int)m.rows.size(); ++i) {
            std::vector<int> v(m.rows.size(), 1);
            v[0] = 0;  // Trial mode: Full
            CHECK(n3m::Lacks(m, i, v) == (m.rows[i].key == "Freeze" ? "Trial mode: One by one" : ""));
        }
    }
    // when the loader tells, and what (tellbroken_calc.h)
    {
        using namespace tellbroken;
        CHECK(AfterInit(true, 1) == kFine && AfterInit(true, -1) == kFine && AfterInit(true, 0) == kNotStarted && AfterInit(false, 1) == kNotStarted);
        n3m::Manifest w;
        CHECK(Wanted(w, [](const std::string&, const std::string&) { return 0; }));
        w.tellWhen = {{"A", "x"}, {"B", "y"}};
        CHECK(!Wanted(w, [](const std::string&, const std::string&) { return 0; }) && Wanted(w, [](const std::string& s, const std::string&) { return s == "B" ? 1 : 0; }));
        const std::wstring core = Text(L"Gone.", L"Common\\Core.dll", kOldCore);
        CHECK(core.rfind(L"Gone.\n\nThis file is from an older version:\nCommon\\Core.dll\n\n", 0) == 0 && core.find(L"Mod Forge.") != std::wstring::npos);
    }
    printf("manifest_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad ? 1 : 0;
}
