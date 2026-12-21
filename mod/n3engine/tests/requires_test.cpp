// Offline tests for shared/n3requires.h + the Requires= manifest key (report #304). Also checks every shipped manifest:
// each Requires= target and each n3requires.h entry is a real module (kMods or a shipped manifest), and nothing needs itself
// through a loop. Run from mod/n3engine (build.bat), so the shipped manifests are ..\<folder>\manifest.ini.
#undef NDEBUG
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string>
#include <vector>
#include "../../shared/n3manifest.h"
#include "../../shared/n3modlist.h"
#include "../../shared/n3requires.h"

static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static n3m::Found F(const char* text) {
    n3m::Found f;
    std::string e;
    if (!n3m::Parse(text, f.m, e)) printf("parse: %s\n", e.c_str());
    f.folder = f.m.name;
    return f;
}
static std::string Join(const std::vector<std::string>& v) {
    std::string s;
    for (auto& x : v) s += (s.empty() ? "" : ",") + x;
    return s;
}

int main() {
    n3m::Manifest m;
    std::string e;
    // parse: comma list, spaces, duplicates dropped, empty = none
    CHECK(n3m::Parse("[Mod]\nName=A\nDll=a.dll\nRequires=Training, BossRematch,training\n", m, e) && Join(m.needs) == "Training,BossRematch");
    CHECK(n3m::Parse("[Mod]\nName=A\nDll=a.dll\nRequires=\n", m, e) && m.needs.empty());
    CHECK(n3m::Parse("[Mod]\nName=A\nDll=a.dll\n", m, e) && m.needs.empty());
    CHECK(!n3m::Parse("[Mod]\nName=A\nDll=a.dll\nRequires=Bad Name\n", m, e) && e.find("Requires") != std::string::npos);
    CHECK(!n3m::Parse("[Mod]\nName=A\nDll=a.dll\nRequires=B,,C\n", m, e));
    CHECK(!n3m::Parse("[Mod]\nName=A\nDll=a.dll\nRequires=a\n", m, e) && e.find("itself") != std::string::npos);
    CHECK(!n3m::Parse("[Mod]\nName=A\nDll=a.dll\nRequires=B1,B2,B3,B4,B5,B6,B7,B8,B9\n", m, e));

    // table: manifests first; the built-in list only for names without a manifest
    std::vector<n3m::Found> found{F("[Mod]\nName=StyleMeter\nDll=s.dll\nRequires=Training\n"), F("[Mod]\nName=Top\nDll=t.dll\nRequires=StyleMeter\n"),
                                  F("[Mod]\nName=EnemyAI\nDll=e.dll\n")};
    auto t = n3req::Table(found);
    CHECK(n3req::NeedsOf(t, "stylemeter") && Join(*n3req::NeedsOf(t, "stylemeter")) == "Training");
    CHECK(n3req::NeedsOf(t, "EnemyAI") == nullptr);  // its manifest lists nothing: that wins over n3requires.h
    CHECK(n3req::NeedsOf(t, "BossInsert") == nullptr);  // 2.0.28: works with Training off (Bosses / Summon tools), no built-in row
    CHECK(n3req::NeedsOf(t, "DarkRealm") == nullptr);  // retired in 2.0.28: no module, no requirement
    CHECK(n3req::NeedsOf(n3req::Table({}), "EnemyAI") == nullptr);  // 2.0.28: the built-in list is empty
    { int bn0 = -1; n3req::Builtin(&bn0); CHECK(bn0 == 0); }

    // unmet: the report #304 case (StyleMeter on, Training off)
    auto u = n3req::Unmet(t, {"EngineFix", "StyleMeter"});
    CHECK(u.size() == 1 && u[0].first == "StyleMeter" && u[0].second == "Training");
    CHECK(n3req::Unmet(t, {"Training", "StyleMeter"}).empty());
    CHECK(n3req::Unmet(t, {"Top"}).size() == 1);

    // turning on: what it needs, transitively, nearest first, minus what is already on
    CHECK(Join(n3req::ToTurnOn(t, "Top", {})) == "StyleMeter,Training");
    CHECK(Join(n3req::ToTurnOn(t, "Top", {"Training"})) == "StyleMeter");
    CHECK(n3req::ToTurnOn(t, "Training", {}).empty());
    // turning off: what is on and needs it, transitively
    CHECK(Join(n3req::ToTurnOff(t, "Training", {"Training", "StyleMeter", "Top", "BossInsert", "EnemyAI", "CamKi"})) == "StyleMeter,Top");  // rule 13: Boss Insert / Enemy AI stay on
    CHECK(n3req::ToTurnOff(t, "Training", {"Training", "CamKi"}).empty());
    CHECK(Join(n3req::ToTurnOff(t, "StyleMeter", {"Training", "StyleMeter", "Top"})) == "Top");
    // a loop does not hang
    std::vector<n3m::Found> loop{F("[Mod]\nName=X\nDll=x.dll\nRequires=Y\n"), F("[Mod]\nName=Y\nDll=y.dll\nRequires=X\n")};
    auto tl = n3req::Table(loop);
    CHECK(Join(n3req::ToTurnOn(tl, "X", {})) == "Y");
    CHECK(Join(n3req::ToTurnOff(tl, "X", {"X", "Y"})) == "Y");

    // every shipped manifest: parses, and each Requires= target is a real module; the built-in list names real modules too
    std::vector<n3m::Found> shipped;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA("..\\*", &fd);
    CHECK(h != INVALID_HANDLE_VALUE);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.') continue;
            const std::string p = std::string("..\\") + fd.cFileName + "\\manifest.ini";
            FILE* fp = nullptr;
            if (fopen_s(&fp, p.c_str(), "rb") || !fp) continue;
            char b[n3m::kMaxText + 1];
            const size_t k = fread(b, 1, sizeof b, fp);
            fclose(fp);
            n3m::Found f;
            f.folder = fd.cFileName;
            const bool ok = n3m::Parse(std::string(b, k), f.m, e);
            if (!ok) printf("  %s: %s\n", p.c_str(), e.c_str());
            CHECK(ok);
            if (ok) shipped.push_back(f);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    CHECK(shipped.size() >= 8);
    std::vector<std::string> known;
    for (auto& km : kMods) { std::string s; for (const wchar_t* c = km.name; *c; ++c) s.push_back((char)*c); known.push_back(s); }
    for (auto& f : shipped) known.push_back(f.m.name);
    const auto ts = n3req::Table(shipped);
    int declared = 0;
    for (auto& d : ts) {
        const bool mine = n3req::Has(known, d.name);
        if (!mine) printf("  Requires table names an unknown mod %s\n", d.name.c_str());
        CHECK(mine);
        for (auto& r : d.needs) {
            ++declared;
            const bool ok = n3req::Has(known, r);
            if (!ok) printf("  %s Requires=%s: no module or shipped manifest has that name\n", d.name.c_str(), r.c_str());
            CHECK(ok);
        }
        // nothing needs itself through a chain
        const auto chain = n3req::ToTurnOn(ts, d.name, {});
        CHECK(!n3req::Has(chain, d.name));
    }
    int bn = 0;
    const auto* b = n3req::Builtin(&bn);
    for (int i = 0; i < bn; ++i) {
        bool hasManifest = false;
        for (auto& f : shipped) hasManifest = hasManifest || n3req::Same(f.m.name, b[i].name);
        if (hasManifest) printf("  %s ships a manifest.ini: declare Requires= there, not in n3requires.h\n", b[i].name);
        CHECK(!hasManifest);
    }
    // 2.0.28: no shipped mod needs Training any more (batch F: AP / PlayerLog / Tokoyami / EW; then Enemy AI and Boss Insert; DarkRealm retired)
    CHECK(n3req::NeedsOf(ts, "EnemyAI") == nullptr && n3req::NeedsOf(ts, "BossInsert") == nullptr);
    printf("requires_test: %d checks, %d failed (%d shipped manifests, %d declared requirements)\n", g_n, g_bad, (int)shipped.size(), declared);
    return g_bad ? 1 : 0;
}
