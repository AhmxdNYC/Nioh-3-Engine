// Offline tests for src/manifest.h (TASK #197309): parse, bad input, value steps, load order. No Windows, no game.
#undef NDEBUG
#include <stdio.h>
#include <string>
#include "../../shared/n3manifest.h"

static int g_n = 0, g_bad = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static bool P(const std::string& t, n3m::Manifest& m, std::string& e) { return n3m::Parse(t, m, e); }
static bool Bad(const std::string& t, const char* why) {
    n3m::Manifest m; std::string e;
    const bool ok = n3m::Parse(t, m, e);
    if (ok || e.find(why) == std::string::npos) { printf("  bad-case got ok=%d err='%s' want '%s'\n", ok, e.c_str(), why); return false; }
    return true;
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
    CHECK(!P(full, m, e) && e.find("Default") != std::string::npos);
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

    // steps
    const n3m::Row& sl = [&]() -> const n3m::Row& { P(ok, m, e); return m.rows[1]; }();
    CHECK(n3m::Step(sl, 60, 1) == 65 && n3m::Step(sl, 150, 1) == 150 && n3m::Step(sl, 15, -1) == 15 && n3m::Step(sl, 99, 0) == 60);
    CHECK(n3m::Step(m.rows[0], 0, 0) == 1 && n3m::Step(m.rows[0], 1, 0) == 0 && n3m::Step(m.rows[0], 0, 1) == 1 && n3m::Step(m.rows[0], 1, -1) == 0);
    CHECK(n3m::Step(m.rows[2], 1, 1) == 0 && n3m::Step(m.rows[2], 0, -1) == 1);
    CHECK(n3m::Step(m.rows[3], 120, 1) == 0x79 && n3m::Step(m.rows[3], 0, -1) == 0x22 && std::string(n3m::KeyLabel(0x79)) == "F10");
    CHECK(n3m::Clamp(m.rows[1], 999) == 150 && n3m::Clamp(m.rows[2], 7) == 0 && n3m::Clamp(m.rows[3], 0x41) == 120 && n3m::Clamp(m.rows[0], 5) == 1);

    // bad input: skipped with a reason, never a crash
    CHECK(Bad("", "no [Mod]"));
    CHECK(Bad("Name=x\n", "expected key=value"));
    CHECK(Bad("[Mod]\nName=a b\nDll=a.dll\n", "Name"));
    CHECK(Bad("[Mod]\nName=\nDll=a.dll\n", "Name"));
    CHECK(Bad("[Mod]\nName=ThisNameIsWayTooLongForTheMenuKey_123\nDll=a.dll\n", "Name"));
    CHECK(Bad("[Mod]\nName=A\n", "Dll"));
    CHECK(Bad("[Mod]\nName=A\nDll=..\\x.dll\n", "Dll"));
    CHECK(Bad("[Mod]\nName=A\nDll=sub/x.dll\n", "Dll"));
    CHECK(Bad("[Mod]\nName=A\nDll=x.exe\n", "Dll"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\nIni=C:\\x.ini\n", "Ini"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\nIniIn=elsewhere\n", "IniIn"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\nColor=red\n", "unknown [Mod] key"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Mod]\n", "second [Mod]"));
    CHECK(Bad("[Row]\n[Mod]\nName=A\nDll=a.dll\n", "[Row] before [Mod]"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Rows]\n", "unknown block"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=dial\nLabel=x\nSection=s\nKey=k\nDefault=0\n", "Type"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=toggle\nSection=s\nKey=k\nDefault=0\n", "Label"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=toggle\nLabel=x\nKey=k\nDefault=0\n", "Section"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=toggle\nLabel=x\nSection=s\nKey=k=v\nDefault=0\n", "Section"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=toggle\nLabel=x\nSection=s\nKey=k\n", "Default"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=toggle\nLabel=x\nSection=s\nKey=k\nDefault=2\n", "outside"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=slider\nLabel=x\nSection=s\nKey=k\nDefault=0\nMin=5\nMax=5\n", "Min < Max"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=slider\nLabel=x\nSection=s\nKey=k\nDefault=0\nMin=0\nMax=10\nStep=0\n", "Step"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=slider\nLabel=x\nSection=s\nKey=k\nDefault=11\nMin=0\nMax=10\n", "outside"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=slider\nLabel=x\nSection=s\nKey=k\nDefault=abc\nMin=0\nMax=10\n", "Default"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=list\nLabel=x\nSection=s\nKey=k\nDefault=0\nItems=One\n", "Items"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=list\nLabel=x\nSection=s\nKey=k\nDefault=0\nItems=a,,b\n", "item empty"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Row]\nType=key\nLabel=x\nSection=s\nKey=k\nDefault=65\n", "key Default"));
    CHECK(Bad(std::string("[Mod]\nName=A\0\nDll=a.dll\n", 22), "binary"));
    CHECK(Bad("[Mod]\nName=A\nDll=a.dll\nTab=x\x01y\n", "control"));
    CHECK(Bad(std::string(17000, 'x'), "16384"));
    {   std::string many = "[Mod]\nName=A\nDll=a.dll\n";
        for (int i = 0; i < 49; ++i) many += "[Row]\nType=toggle\nLabel=x\nSection=s\nKey=k\nDefault=0\n";
        CHECK(Bad(many.substr(0, 16384), "")); }  // either too many rows or too large: both are a skip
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

    // the shipped example (build.bat runs this from mod/n3engine)
    {   std::string t; FILE* fp = nullptr;
        if (!fopen_s(&fp, "..\\stylemeter\\manifest.ini", "rb") && fp) { char b[5000]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest sm; std::string se;
        const bool ok2 = n3m::Parse(t, sm, se);
        if (!ok2) printf("  stylemeter manifest: %s\n", se.c_str());
        CHECK(ok2 && sm.name == "StyleMeter" && sm.tab == "Style Meter" && sm.display == "Style Meter" && sm.iniRoot && sm.ini == "Nioh3Training.ini" && sm.rows.size() == 9);
        CHECK(sm.rows.size() == 9 && sm.rows[8].type == n3m::kList && sm.rows[3].lo == 25 && sm.rows[3].hi == 400);
        bool on = false; for (auto& r : sm.rows) on = on || r.key == "StyleMeter";  // human 2026-12-19: the Mods page is the only on/off
        CHECK(sm.rows.size() == 9 && !on && sm.rows[0].label == "Show on screen"); }

    // TASK #197455: the shipped DPS Meter manifest (own mod, rows on Nioh3Training.ini [DpsMeter], defaults = DpsLoadIni / shipped ini)
    {   std::string t; FILE* fp = nullptr;
        if (!fopen_s(&fp, "..\\dpsmeter\\manifest.ini", "rb") && fp) { char b[5000]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest dm; std::string de;
        const bool ok3 = n3m::Parse(t, dm, de);
        if (!ok3) printf("  dpsmeter manifest: %s\n", de.c_str());
        CHECK(ok3 && dm.name == "DpsMeter" && dm.display == "DPS Meter" && dm.tab == "DPS Meter" && dm.dll == "Nioh3DpsMeter.dll" && dm.iniRoot && dm.ini == "Nioh3Training.ini");
        CHECK(dm.rows.size() == 5 && dm.rows[0].key == "TimerSec" && dm.rows[0].hi == 120);  // no "On" row (human 2026-12-19: Mods page)
        bool sec = true; for (auto& r : dm.rows) sec = sec && r.section == "DpsMeter"; CHECK(sec); }
    // TASK #197465: every shipped manifest of the mods split out of Training parses (a 27-char list item once made the
    // loader skip ExtraWeapons' tab in game). Name, Dll and row count are pinned.
    {   struct { const char* path; const char* name; const char* dll; size_t rows; } ship[] = {
            {"..\\extraweapons\\manifest.ini", "ExtraWeapons", "Nioh3ExtraWeapons.dll", 2},
            {"..\\artsproficiency\\manifest.ini", "ArtsProficiency", "Nioh3ArtsProficiency.dll", 1},
            {"..\\playerlog\\manifest.ini", "PlayerLog", "Nioh3PlayerLog.dll", 2},
            {"..\\tokoyamiwatch\\manifest.ini", "TokoyamiWatch", "Nioh3TokoyamiWatch.dll", 1},
            {"..\\stylemeter\\manifest.ini", "StyleMeter", "Nioh3StyleMeter.dll", 9},
        };
        for (auto& s : ship) {
            std::string t; FILE* fp = nullptr;
            if (!fopen_s(&fp, s.path, "rb") && fp) { char b[8000]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
            n3m::Manifest sm; std::string se;
            const bool sok = n3m::Parse(t, sm, se);
            if (!sok) printf("  %s: %s\n", s.path, se.c_str());
            CHECK(sok && sm.name == s.name && sm.dll == s.dll && sm.rows.size() == s.rows && sm.iniRoot && sm.ini == "Nioh3Training.ini");
        } }

    // Declarative [Feature] blocks + Description/SubPack metadata (EngineFix + CamKi + Weather manifests)
    {   CHECK(Bad("[Feature]\nId=X\nSection=S\nKey=K\n", "[Feature] before [Mod]"));
        CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Feature]\nId=bad id\nSection=S\nKey=K\n", "feature Id"));
        CHECK(Bad("[Mod]\nName=A\nDll=a.dll\n[Feature]\nId=Ok\nSection=S\n", "feature Section"));
        std::string t; FILE* fp = nullptr;
        if (!fopen_s(&fp, "..\\Nioh3EngineFix\\manifest.ini", "rb") && fp) { char b[16384]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest ef; std::string ee;
        const bool eok = n3m::Parse(t, ef, ee);
        if (!eok) printf("  Nioh3EngineFix manifest: %s\n", ee.c_str());
        CHECK(eok && ef.name == "EngineFix" && ef.dll == "Nioh3EngineFix.dll" && ef.ini == "Nioh3EngineFix.ini" && !ef.iniRoot);
        CHECK(ef.features.size() == 7 && ef.features[0].id == "GameMenuRepeat" && ef.features[0].subpack == "QoL & Visuals" && ef.features[0].def && ef.features[0].live);
        CHECK(ef.features[4].id == "ParticleAmount" && ef.features[4].subpack == "QoL & Visuals" && ef.features[4].onValue == "50" && ef.features[4].offValue == "100" && !ef.features[4].def && ef.features[4].live);
        CHECK(ef.features[5].id == "ControllerDisplay" && ef.features[5].subpack == "HUD & Meters" && !ef.features[5].def);
    }
    {   std::string t; FILE* fp = nullptr;
        if (!fopen_s(&fp, "..\\Nioh3CamKiProbe\\manifest.ini", "rb") && fp) { char b[8000]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest ck; std::string ce;
        const bool cok = n3m::Parse(t, ck, ce);
        if (!cok) printf("  CamKi manifest: %s\n", ce.c_str());
        CHECK(cok && ck.name == "CamKi" && ck.display == "Camera Customization" && ck.pack == "Engine Fix Side Mods" && ck.subpack == "QoL & Visuals");
    }
    // Jumpscare: own ini next to the dll, off until "Turn on" (Enabled Default=0), test hotkey off by default
    {   std::string t; FILE* fp = nullptr;
        if (!fopen_s(&fp, "..\\jumpscare\\manifest.ini", "rb") && fp) { char b[8000]; size_t k = fread(b, 1, sizeof b, fp); fclose(fp); t.assign(b, k); }
        n3m::Manifest js; std::string je;
        const bool jok = n3m::Parse(t, js, je);
        if (!jok) printf("  Jumpscare manifest: %s\n", je.c_str());
        CHECK(jok && js.name == "Jumpscare" && js.dll == "Nioh3Jumpscare.dll" && js.ini == "Nioh3Jumpscare.ini" && !js.iniRoot);
        CHECK(jok && js.pack == "Engine Fix Side Mods" && js.subpack == "Combat & Gameplay" && js.rows.size() == 9);
        CHECK(jok && js.rows.size() == 9 && js.rows[0].key == "Enabled" && js.rows[0].def == 0 && js.rows[8].key == "DebugKey" && js.rows[8].def == 0);
    }

    printf("manifest_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad ? 1 : 0;
}
