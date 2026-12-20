// install_check_test.cpp - GH #298 incomplete-install check (src/install_check_calc.h): fires on the old-updater root .asi
// layout of report #298, never on the 2.0.22 full-install layout (the release zip's file list) or the variants around it.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

#include "../src/install_check_calc.h"

using namespace installcheck;

namespace {
std::wstring Lower(std::wstring s) {
    for (auto& c : s)
        if (c >= L'A' && c <= L'Z') c = (wchar_t)(c - L'A' + L'a');
    for (auto& c : s)
        if (c == L'/') c = L'\\';
    return s;
}
// A folder as a set of relative file paths (forward or back slashes); folders are every parent of a file.
struct Tree {
    std::wstring root;
    std::set<std::wstring> files, dirs;
    Tree(const wchar_t* r, std::initializer_list<const wchar_t*> rel) : root(r) {
        for (const wchar_t* p : rel) {
            const std::wstring f = Lower(root + p);
            files.insert(f);
            for (size_t k = f.find_last_of(L'\\'); k != std::wstring::npos && k > root.size() - 1; k = f.find_last_of(L'\\', k - 1))
                dirs.insert(f.substr(0, k));
        }
    }
    Facts Run(const wchar_t* selfRel, bool loaded = false) const {
        return Gather(root + selfRel, root + L"Nioh3.exe", loaded, [&](const std::wstring& p) { return files.count(Lower(p)) != 0; },
                      [&](const std::wstring& p) { return dirs.count(Lower(p)) != 0; });
    }
};
const wchar_t* const kGame = L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Nioh3\\";
}  // namespace

int main() {
    assert(EndsWithI(L"x\\Nioh3EngineFix.ASI", L".asi") && !EndsWithI(L"x\\Nioh3EngineFix.dll", L".asi") && !EndsWithI(L"i", L".asi"));
    assert(DirOf(L"C:\\a\\b.exe") == L"C:\\a\\" && DirOf(L"b.exe").empty());
    assert(LoaderCandidate(L"C:\\g\\", 0) == L"C:\\g\\Nioh3Engine.asi" && LoaderCandidate(L"C:\\g\\", 2) == L"C:\\g\\plugins\\Nioh3Engine.asi");

    // the 2.0.22 full-install zip (Nioh3-2.0.22-full-install.zip: its .asi / .dll entries) - EngineFix is the Performance\ dll
    const Tree full(kGame, {L"Nioh3.exe", L"dinput8.dll", L"Nioh3Engine.asi", L"Common/Core.dll", L"Mods/ArtsProficiency/Nioh3ArtsProficiency.dll",
                            L"Mods/BossInsert/Nioh3BossInsert.dll", L"Mods/BossRematch/Nioh3BossRematch.dll", L"Mods/CamKi/Nioh3CamKiProbe.dll",
                            L"Mods/ColorFilters/Nioh3ColorFilters.dll", L"Mods/DarkRealm/Nioh3DarkRealm.dll", L"Mods/DpsMeter/Nioh3DpsMeter.dll",
                            L"Mods/EnemyAI/Nioh3EnemyAI.dll", L"Mods/ExtraWeapons/Nioh3ExtraWeapons.dll", L"Mods/FrameMeter/Nioh3FrameMeter.dll",
                            L"Mods/PlayerLog/Nioh3PlayerLog.dll", L"Mods/SoulCores/Nioh3SoulCores.dll", L"Mods/StyleMeter/Nioh3StyleMeter.dll",
                            L"Mods/TokoyamiWatch/Nioh3TokoyamiWatch.dll", L"Mods/Training/Nioh3Training.dll", L"Mods/Weather/Nioh3Weather.dll",
                            L"Mods/Jumpscare/Nioh3Jumpscare.dll", L"Mods/BossRush/Nioh3BossRush.dll", L"Performance/Diagnostics/Nioh3Diagnostics.dll",
                            L"Performance/EngineFix/Nioh3EngineFix.dll", L"Performance/FpsShaders/Nioh3FpsShaders.dll",
                            L"Performance/FramePacing/Nioh3FramePacing.dll", L"Performance/Streaming/Nioh3Streaming.dll"});
    Facts f = full.Run(L"Performance\\EngineFix\\Nioh3EngineFix.dll", true);
    assert(!Incomplete(f) && !f.selfAsi && f.loaderFile && f.modsDir);
    assert(!strcmp(ReportValue(f), "layout 2 (EngineFix .dll)"));
    // full install, loader not (yet) loaded / AV removed it: still EngineFix .dll -> never this notice
    assert(!Incomplete(full.Run(L"Performance\\EngineFix\\Nioh3EngineFix.dll", false)));
    // full install plus a stale root Nioh3EngineFix.asi that UAL loads (2.0.4 retires it, but if not): loader there -> quiet
    assert(!Incomplete(full.Run(L"Nioh3EngineFix.asi", false)));

    // report #298: the old updater's four root .asi (+ a third-party .asi), UAL dinput8 + winmm, nothing else
    const Tree r298(kGame, {L"Nioh3.exe", L"DINPUT8.dll", L"WINMM.dll", L"Nioh3EngineFix.asi", L"Nioh3Training.asi", L"Nioh3BossRematch.asi",
                            L"Nioh3CamKiProbe.asi", L"Nioh3CamKiProbe.ini", L"Nioh3Fix.asi", L"Nioh3Training.ini"});
    f = r298.Run(L"Nioh3EngineFix.asi", false);
    assert(Incomplete(f) && f.selfAsi && !f.loaderFile && !f.loaderLoaded && !f.modsDir);
    assert(strstr(ReportValue(f), "INCOMPLETE") == ReportValue(f));
    // the same, but the loader sits in plugins\ / scripts\ / update\, or is loaded, or a Mods\ folder exists: quiet
    for (const wchar_t* where : {L"plugins/Nioh3Engine.asi", L"scripts/Nioh3Engine.asi", L"update/Nioh3Engine.asi"}) {
        const Tree t(kGame, {L"Nioh3.exe", L"Nioh3EngineFix.asi", where});
        assert(!Incomplete(t.Run(L"Nioh3EngineFix.asi")));
    }
    assert(!Incomplete(r298.Run(L"Nioh3EngineFix.asi", true)));
    const Tree withMods(kGame, {L"Nioh3.exe", L"Nioh3EngineFix.asi", L"Mods/StyleMeter/Nioh3StyleMeter.dll"});
    f = withMods.Run(L"Nioh3EngineFix.asi");
    assert(!Incomplete(f) && !strcmp(ReportValue(f), "root .asi EngineFix, Mods\\ folder present"));
    // a root .asi EngineFix loaded from plugins\ (UAL) in the #298 layout: still incomplete (self .asi, no loader, no Mods)
    assert(Incomplete(r298.Run(L"plugins\\Nioh3EngineFix.asi")));
    // no game folder known: never fires
    assert(!Incomplete(Gather(L"Nioh3EngineFix.asi", L"Nioh3.exe", false, [](const std::wstring&) { return false; },
                              [](const std::wstring&) { return false; })));
    // the notice text the issue asked for, split over the two toast lines
    assert(std::string(kNotice1) + " " + kNotice2 ==
           "Mod install incomplete: meters and most mods can't load. Run Nioh3-Setup.exe or use Mod Forge to reinstall.");
    std::printf("install_check_test: PASS\n");
    return 0;
}
