// Offline tests for src/manifest.h (TASK #197309): parse, bad input, value steps, load order. No Windows, no game.
#undef NDEBUG
#include <stdio.h>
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

    // defaults: Tab = Name, Ini = <Name>.ini in the mod folder, no rows is fine
    CHECK(P("[Mod]\nName=Foo_2\nDll=foo.DLL\n", m, e) && m.tab == "Foo_2" && m.display == "Foo_2" && m.ini == "Foo_2.ini" && !m.iniRoot && m.rows.empty());

    // DisplayName wins over Tab for the shown name (TASK #197409)
    CHECK(P("[Mod]\nName=A_b\nDisplayName=A b\nTab=Ab tab\nDll=a.dll\n", m, e) && m.display == "A b" && m.tab == "Ab tab" && m.name == "A_b");
    CHECK(P("[Mod]\nName=Cd\nTab=C d\nDll=c.dll\n", m, e) && m.display == "C d");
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
        for (int i = 0; i < 49; ++i) many += "[Row]\nType=toggle\nLabel=x\nSection=s\nKey=k\nDefault=0\n";
        CHECK(P(many, m, e) && m.rows.size() == 48 && m.ignored.size() == 1); }  // one row too many: the first 48 stay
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

    // the shipped example (build.bat runs this from mod/n3engine)
    {   std::string t; FILE* fp = nullptr;
        if (!fopen_s(&fp, "..\\stylemeter\\manifest.ini", "rb") && fp) { static char b[n3m::kMaxText]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest sm; std::string se;
        const bool ok2 = n3m::Parse(t, sm, se);
        if (!ok2) printf("  stylemeter manifest: %s\n", se.c_str());
        CHECK(ok2 && sm.name == "StyleMeter" && sm.tab == "Style Meter" && sm.display == "Style Meter" && !sm.iniRoot && sm.ini == "Nioh3StyleMeter.ini" && sm.rows.size() == 26);  // tools batch B: own ini
        CHECK(sm.rows.size() == 26 && sm.rows[8].type == n3m::kList && sm.rows[3].lo == 25 && sm.rows[3].hi == 400);
        // 2.0.28 (user): every [StyleMeter] setting is in the Style Meter tab itself (sm_menu_keys 1..26; 0 = the Mods page switch)
        {   static const char* const keys[] = {"RankPtsPct", "DrainPct", "DecayDelayMs", "KiPerfectPts", "PopUps", "Motion", "StyleMeterScale", "PopUpMs",
                "HitPts", "DodgePts", "KiPts", "CounterPts", "NinjutsuPts", "SoulCorePts", "StyleSwitchPts", "WeaponSwapPts", "StartupBonusPct", "RepeatPct",
                "DecayRampPct", "StyleMeterX", "StyleMeterY", "StyleMeterOpacity", "AlwaysOn", "ResultCard", "ShowMeter", "ClassicRankColors"};
            for (const char* k : keys) { int c = 0; for (auto& r : sm.rows) c += r.key == k && r.section == "StyleMeter"; CHECK(c == 1); } }
        bool on = false; for (auto& r : sm.rows) on = on || r.key == "StyleMeter";  // human 2026-12-19: the Mods page is the only on/off
        CHECK(sm.rows.size() == 26 && !on && sm.rows[0].label == "Show on screen");
        // combos (n3combo_calc.h): two with Boss Rematch, and the Combo= lines do not change the row count
        CHECK(sm.combos.size() == 3 && sm.combos[0].partner == "BossRematch" && sm.combos[0].text == "rank card after each boss fight");
        CHECK(sm.combos.size() == 3 && sm.combos[1].partner == "BossRush" && sm.combos[1].text == "final style score and rank on the Boss Rush clear card");
        CHECK(sm.combos.size() == 3 && sm.combos[2].partner == "SoulCores"); }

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

    // TASK #197455: the shipped DPS Meter manifest (own mod, rows on Nioh3Training.ini [DpsMeter], defaults = DpsLoadIni / shipped ini)
    {   std::string t; FILE* fp = nullptr;
        if (!fopen_s(&fp, "..\\dpsmeter\\manifest.ini", "rb") && fp) { char b[5000]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest dm; std::string de;
        const bool ok3 = n3m::Parse(t, dm, de);
        if (!ok3) printf("  dpsmeter manifest: %s\n", de.c_str());
        CHECK(ok3 && dm.ignored.empty() && dm.name == "DpsMeter" && dm.display == "DPS Meter" && dm.tab == "DPS Meter" && dm.dll == "Nioh3DpsMeter.dll" && !dm.iniRoot && dm.ini == "Nioh3DpsMeter.ini");  // tools batch B: own ini
        CHECK(dm.rows.size() == 5 && dm.rows[0].key == "TimerSec" && dm.rows[0].hi == 120);  // no "On" row (human 2026-12-19: Mods page)
        bool sec = true; for (auto& r : dm.rows) sec = sec && r.section == "DpsMeter"; CHECK(sec); }
    // TASK #197465: every shipped manifest of the mods split out of Training parses (a 27-char list item once made the
    // loader skip ExtraWeapons' tab in game). Name, Dll and row count are pinned.
    // 2.0.28 (batch F): Extra Weapons and Arts Proficiency are their own mods (own ini beside the DLL, own row and card, never
    // Internal); Tokoyami Watch and Player Log are hidden tools (Tool=1, no rows, no tab, no ini key in the manifest; logging, always on).
    {   struct { const char* path; const char* name; const char* dll; size_t rows; const char* ini; bool root, internal, tool; } ship[] = {
            {"..\\extraweapons\\manifest.ini", "ExtraWeapons", "Nioh3ExtraWeapons.dll", 3, "Nioh3ExtraWeapons.ini", false, false, false},
            {"..\\artsproficiency\\manifest.ini", "ArtsProficiency", "Nioh3ArtsProficiency.dll", 1, "Nioh3ArtsProficiency.ini", false, false, false},
            {"..\\playerlog\\manifest.ini", "PlayerLog", "Nioh3PlayerLog.dll", 0, "Nioh3PlayerLog.ini", false, true, true},
            {"..\\tokoyamiwatch\\manifest.ini", "TokoyamiWatch", "Nioh3TokoyamiWatch.dll", 0, "Nioh3TokoyamiWatch.ini", false, true, true},
            {"..\\stylemeter\\manifest.ini", "StyleMeter", "Nioh3StyleMeter.dll", 26, "Nioh3StyleMeter.ini", false, false, false},
        };
        for (auto& s : ship) {
            std::string t; FILE* fp = nullptr;
            if (!fopen_s(&fp, s.path, "rb") && fp) { static char b[n3m::kMaxText]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
            n3m::Manifest sm; std::string se;
            const bool sok = n3m::Parse(t, sm, se);
            if (!sok) printf("  %s: %s\n", s.path, se.c_str());
            CHECK(sok && sm.ignored.empty() && sm.name == s.name && sm.dll == s.dll && sm.rows.size() == s.rows && sm.iniRoot == s.root && sm.ini == s.ini &&
                  sm.internal == s.internal && sm.tool == s.tool);
            CHECK(sok && sm.combos.size() == (sm.name == "StyleMeter" ? 3u : 0u));
        } }

    // Declarative [Feature] blocks + Description/Category metadata (EngineFix + CamKi + Weather manifests)
    {   CHECK(Bad("[Feature]\nId=X\nSection=S\nKey=K\n", "no [Mod] block"));
        CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Feature]\nId=bad id\nSection=S\nKey=K\n", "feature Id"));
        CHECK(Slip("[Mod]\nName=A\nDll=a.dll\n[Feature]\nId=Ok\nSection=S\n", "feature Section"));
        std::string t; FILE* fp = nullptr;
        if (!fopen_s(&fp, "..\\Nioh3EngineFix\\manifest.ini", "rb") && fp) { char b[16384]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest ef; std::string ee;
        const bool eok = n3m::Parse(t, ef, ee);
        if (!eok) printf("  Nioh3EngineFix manifest: %s\n", ee.c_str());
        CHECK(eok && ef.name == "EngineFix" && ef.dll == "Nioh3EngineFix.dll" && ef.ini == "Nioh3EngineFix.ini" && !ef.iniRoot);
        CHECK(ef.features.size() == 1);
        CHECK(ef.features[0].id == "ParticleAmount" && ef.features[0].category == "QoL & Visuals" && ef.features[0].key == "XPRT" && ef.features[0].onValue == "2" && ef.features[0].offValue == "0" && !ef.features[0].def && ef.features[0].live);
    }
    {   std::string t; FILE* fp = nullptr;  // the menu is a tool with switches: they write its own ini
        if (!fopen_s(&fp, "..\\tools\\menu\\manifest.ini", "rb") && fp) { char b[16384]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest mm; std::string me;
        const bool mok = n3m::Parse(t, mm, me);
        if (!mok) printf("  menu manifest: %s\n", me.c_str());
        CHECK(mok && mm.name == "Menu" && mm.dll == "Nioh3Menu.dll" && mm.ini == "Nioh3Menu.ini" && !mm.iniRoot);
        CHECK(mm.features.size() == 5 && mm.features[0].id == "GameMenuRepeat" && mm.features[0].category == "QoL & Visuals" && mm.features[0].def && mm.features[0].live);
        CHECK(mm.features[3].id == "ControllerDisplay" && mm.features[3].category == "HUD & Meters" && !mm.features[3].def);
    }
    {   std::string t; FILE* fp = nullptr;  // the prompt switch is a mod of its own: its card writes its own ini, nothing in Engine Fix's
        if (!fopen_s(&fp, "..\\skiploadprompt\\manifest.ini", "rb") && fp) { char b[8000]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest sp; std::string se;
        const bool sok = n3m::Parse(t, sp, se);
        if (!sok) printf("  skiploadprompt manifest: %s\n", se.c_str());
        CHECK(sok && sp.name == "SkipLoadPrompt" && sp.dll == "Nioh3SkipLoadPrompt.dll" && sp.ini == "Nioh3SkipLoadPrompt.ini" && !sp.iniRoot);
        CHECK(sp.features.size() == 1 && sp.features[0].id == "AutoContinueLoad" && sp.features[0].section == "General" && sp.features[0].key == "AutoContinueLoad" && !sp.features[0].def && sp.features[0].live);
    }
    {   std::string t; FILE* fp = nullptr;
        if (!fopen_s(&fp, "..\\Nioh3CamKiProbe\\manifest.ini", "rb") && fp) { char b[8000]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest ck; std::string ce;
        const bool cok = n3m::Parse(t, ck, ce);
        if (!cok) printf("  CamKi manifest: %s\n", ce.c_str());
        CHECK(cok && ck.name == "CamKi" && ck.display == "Camera Customization" && ck.category == "QoL & Visuals");
        CHECK(cok && ck.rows.empty() && ck.combos.size() == 1 && ck.combos[0].partner == "SoulCores" && ck.combos[0].text == "camera follows big soul core forms");
    }
    // Jumpscare: own ini next to the dll; on/off is the Mods page entry only (no "Turn on" row, B11), test hotkey off by default
    {   std::string t; FILE* fp = nullptr;
        if (!fopen_s(&fp, "..\\jumpscare\\manifest.ini", "rb") && fp) { char b[8000]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest js; std::string je;
        const bool jok = n3m::Parse(t, js, je);
        if (!jok) printf("  Jumpscare manifest: %s\n", je.c_str());
        CHECK(jok && js.name == "Jumpscare" && js.dll == "Nioh3Jumpscare.dll" && js.ini == "Nioh3Jumpscare.ini" && !js.iniRoot);
        CHECK(jok && js.category == "Combat & Gameplay" && js.rows.size() == 8);
        CHECK(jok && js.rows.size() == 8 && js.rows[0].key == "ChancePct" && js.rows[7].key == "DebugKey" && js.rows[7].def == 0);
        bool jsOnOffRow = false;
        for (auto& r : js.rows) jsOnOffRow = jsOnOffRow || r.key == "Enabled";
        CHECK(jok && !jsOnOffRow && js.combos.empty());
    }
    // 2.0.28 Boss Rush: its own mod (was in Boss Rematch); needs no other mod (no Requires), its settings live on its own tab (no rows)
    {   std::string t; FILE* fp = nullptr;
        if (!fopen_s(&fp, "..\\bossrush\\manifest.ini", "rb") && fp) { char b[8000]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest br; std::string be;
        const bool bok = n3m::Parse(t, br, be);
        if (!bok) printf("  BossRush manifest: %s\n", be.c_str());
        CHECK(bok && br.name == "BossRush" && br.dll == "Nioh3BossRush.dll" && br.ini == "Nioh3BossRush.ini" && !br.iniRoot && br.tab == "Boss Rush");
        CHECK(bok && br.needs.empty() && br.rows.empty() && br.category == "Combat & Gameplay");
    }

    // 2.0.28 Carnage Select: its own mod (was on Training's Player tab); needs no other mod, no rows (its own tab), no combos
    {   std::string t; FILE* fp = nullptr;
        if (!fopen_s(&fp, "..\\carnage\\manifest.ini", "rb") && fp) { char b[8000]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest cm; std::string ce;
        const bool cok = n3m::Parse(t, cm, ce);
        if (!cok) printf("  Carnage manifest: %s\n", ce.c_str());
        CHECK(cok && cm.name == "Carnage" && cm.dll == "Nioh3Carnage.dll" && cm.ini == "Nioh3Carnage.ini" && !cm.iniRoot && cm.tab == "Carnage Select");
        CHECK(cok && cm.needs.empty() && cm.rows.empty() && cm.combos.empty() && cm.category == "Combat & Gameplay");
    }

    // 2.0.28 Outfits: its own mod (was two pages of Engine Fix's menu); needs no other mod, no rows (its own tabs), no combos
    {   std::string t; FILE* fp = nullptr;
        if (!fopen_s(&fp, "..\\outfits\\manifest.ini", "rb") && fp) { char b[8000]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest om; std::string oe;
        const bool ook = n3m::Parse(t, om, oe);
        if (!ook) printf("  Outfits manifest: %s\n", oe.c_str());
        CHECK(ook && om.name == "Outfits" && om.dll == "Nioh3Outfits.dll" && om.tab == "Outfits" && !om.tool);
        CHECK(ook && om.needs.empty() && om.rows.empty() && om.combos.empty() && om.category == "QoL & Visuals");
    }

    // 2.0.28 Soul Cores (S25): its own mod (the forms were in Boss Rematch); needs no other mod, its settings live on its own tab (no rows)
    {   std::string t; FILE* fp = nullptr;
        if (!fopen_s(&fp, "..\\soulcores\\manifest.ini", "rb") && fp) { char b[8000]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest sc; std::string se;
        const bool sok = n3m::Parse(t, sc, se);
        if (!sok) printf("  SoulCores manifest: %s\n", se.c_str());
        CHECK(sok && sc.name == "SoulCores" && sc.dll == "Nioh3SoulCores.dll" && sc.ini == "Nioh3SoulCores.ini" && !sc.iniRoot && sc.tab == "Soul Cores");
        CHECK(sok && sc.needs.empty() && sc.rows.empty() && sc.category == "Combat & Gameplay");
    }

    // 2.0.28 audit #8: [Hotkey] blocks (EngineFix's Hotkeys page lists them; no tab row), lenient: a bad block is dropped
    {   const std::string t = "[Mod]\nName=HkMod\nDll=HkMod.dll\n"
                              "[Hotkey]\nKind=key\nLabel=Open\nSection=Menu\nKey=Hotkey\nDefault=F7\nWhen=Menu.Overlay,Menu.Pad\nShift=Menu.Shift\nHelp=h.\n"
                              "[Hotkey]\nKind=pad\nLabel=Gesture\nPad=Back + D-Up\n"
                              "[Hotkey]\nKind=padmask\nLabel=Gate\nSection=Return\nKey=Buttons\nDefault=4096\n"
                              "[Hotkey]\nKind=pad\nLabel=No pad text\n"
                              "[Hotkey]\nKind=key\nLabel=Bad when\nSection=A\nKey=B\nWhen=NoDot\n"
                              "[Hotkey]\nKind=wheel\nLabel=Bad kind\nSection=A\nKey=B\n";
        n3m::Manifest hm; std::string he;
        const bool hok = n3m::Parse(t, hm, he);
        CHECK(hok && hm.rows.empty() && hm.hotkeys.size() == 3 && hm.ignored.size() == 3);
        CHECK(hok && hm.hotkeys.size() == 3 && hm.hotkeys[0].kind == n3m::kHkKey && hm.hotkeys[0].def == "F7" && hm.hotkeys[0].when.size() == 2 &&
              hm.hotkeys[0].when[1].first == "Menu" && hm.hotkeys[0].when[1].second == "Pad" && hm.hotkeys[0].shiftKey == "Shift");
        CHECK(hok && hm.hotkeys.size() == 3 && hm.hotkeys[1].kind == n3m::kHkPad && hm.hotkeys[1].pad == "Back + D-Up" && hm.hotkeys[2].kind == n3m::kHkPadMask);
    }
    // the shipped Boss Rematch / Training manifests: built-in modules, no rows (no tab), their hotkeys only
    for (const char* hf : {"..\\Nioh3BossRematch\\manifest.ini", "..\\Nioh3Training\\manifest.ini"}) {
        std::string t; FILE* fp = nullptr;
        if (!fopen_s(&fp, hf, "rb") && fp) { char b[8000]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest hm; std::string he;
        const bool hok = n3m::Parse(t, hm, he);
        if (!hok) printf("  %s: %s\n", hf, he.c_str());
        CHECK(hok && hm.rows.empty() && hm.ignored.empty() && !hm.hotkeys.empty() && (hm.name == "BossRematch" ? hm.hotkeys.size() == 2 : hm.hotkeys.size() == 13));
    }
    // the shipped Menu tool says what the player loses, and its TellWhen= names switches that are in its own ini
    {
        auto read = [](const char* f) { std::string s; FILE* fp = nullptr; if (!fopen_s(&fp, f, "rb") && fp) { static char b[65536]; s.assign(b, fread(b, 1, sizeof b, fp)); fclose(fp); } return s; };
        n3m::Manifest mm; std::string me;
        CHECK(n3m::Parse(read("..\\tools\\menu\\manifest.ini"), mm, me) && !mm.tell.empty() && mm.tellWhen.size() == 3);
        const std::string ini = read("..\\tools\\menu\\Nioh3Menu.ini");
        for (const auto& w : mm.tellWhen) {
            const size_t s = ini.find("\n[" + w.first + "]"), k = s == std::string::npos ? s : ini.find("\n" + w.second + " =", s);
            CHECK(k != std::string::npos && ini.find("\n[", s + 1) > k);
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
