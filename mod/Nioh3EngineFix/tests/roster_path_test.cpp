// roster_path_test.cpp - GH #293: the Report box / crash report read Boss Rematch / Training ini + log where that mod keeps them
// (crash_guards/roster_path_calc.h + roster_dirs.h). Layout 2 = Mods\<Name>\<base>.dll beside its ini / log; layout 1 = game root.
#define _CRT_SECURE_NO_WARNINGS
#include <cassert>
#include <cstdio>
#include <cwchar>
#include <string>

#include "../../crash_guards/roster_dirs.h"

static bool g_have[8];
static const wchar_t* g_names[8];
static int g_nn = 0;
static bool FakeExists(const wchar_t* p) {
    for (int i = 0; i < g_nn; ++i)
        if (g_have[i] && wcscmp(p, g_names[i]) == 0) return true;
    return false;
}

static void MakeFile(const std::wstring& p) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    assert(h != INVALID_HANDLE_VALUE);
    CloseHandle(h);
}

int main() {
    using namespace roster_path;
    wchar_t out[260];
    {  // FolderOf: trailing separator kept, in place allowed, no separator / too small = 0
        const wchar_t* f = L"C:\\G\\Mods\\BossRematch\\Nioh3BossRematch.dll";
        assert(FolderOf(f, wcslen(f), out, 260) == wcslen(L"C:\\G\\Mods\\BossRematch\\") && wcscmp(out, L"C:\\G\\Mods\\BossRematch\\") == 0);
        wchar_t inplace[64] = L"D:/x/y/Nioh3.exe";
        assert(FolderOf(inplace, wcslen(inplace), inplace, 64) == 7 && wcscmp(inplace, L"D:/x/y/") == 0);
        assert(FolderOf(L"Nioh3.exe", 9, out, 260) == 0 && out[0] == 0);
        assert(FolderOf(f, wcslen(f), out, 5) == 0);
    }
    {  // IsRowModule: the layout-1 .asi and the layout-2 .dll, any case; nothing else
        assert(IsRowModule(L"Nioh3BossRematch.asi", 20, L"Nioh3BossRematch.asi"));
        assert(IsRowModule(L"nioh3bossrematch.DLL", 20, L"Nioh3BossRematch.asi"));
        assert(!IsRowModule(L"Nioh3BossRematchX.dll", 21, L"Nioh3BossRematch.asi"));
        assert(!IsRowModule(L"Nioh3BossRematch.exe", 20, L"Nioh3BossRematch.asi"));
        assert(!IsRowModule(L"Nioh3SoulCores.dll", 18, L"Nioh3BossRematch.asi"));
        assert(IsRowModule(L"Nioh3BossRematch.dllXYZ", 20, L"Nioh3BossRematch.asi"));  // counted string: only the first 20 chars
    }
    {  // Pick: first existing candidate in order (module folder, game root, own folder); none = first usable (the "(missing)" path)
        const wchar_t* dirs[3] = {L"C:\\G\\Mods\\BossRematch\\", L"C:\\G\\", L"C:\\G\\Performance\\EngineFix\\"};
        g_nn = 3;
        g_names[0] = L"C:\\G\\Mods\\BossRematch\\Nioh3BossRematch.ini";
        g_names[1] = L"C:\\G\\Nioh3BossRematch.ini";
        g_names[2] = L"C:\\G\\Performance\\EngineFix\\Nioh3BossRematch.ini";
        g_have[0] = g_have[1] = g_have[2] = true;
        assert(Pick(dirs, 3, L"Nioh3BossRematch.ini", FakeExists, out, 260) == 0 && wcscmp(out, g_names[0]) == 0);
        g_have[0] = false;  // layout 2 before the installer moved the ini: the root one keeps the player's settings
        assert(Pick(dirs, 3, L"Nioh3BossRematch.ini", FakeExists, out, 260) == 1 && wcscmp(out, g_names[1]) == 0);
        g_have[1] = false;
        assert(Pick(dirs, 3, L"Nioh3BossRematch.ini", FakeExists, out, 260) == 2);
        g_have[2] = false;  // nowhere: the module folder (where it belongs) is named
        assert(Pick(dirs, 3, L"Nioh3BossRematch.ini", FakeExists, out, 260) == 0 && wcscmp(out, g_names[0]) == 0);
        const wchar_t* noMod[3] = {nullptr, L"", L"C:\\G\\Performance\\EngineFix\\"};  // module not loaded, no root: old behaviour
        assert(Pick(noMod, 3, L"Nioh3BossRematch.ini", FakeExists, out, 260) == 2 && wcscmp(out, g_names[2]) == 0);
        assert(Pick(dirs, 3, L"Nioh3BossRematch.ini", FakeExists, out, 10) == -1 && out[0] == 0);
        assert(Pick(dirs, 3, L"", FakeExists, out, 260) == -1);
    }
    {  // roster_dirs on real files, report #293's layout: EngineFix in Performance\EngineFix, Boss Rematch in Mods\BossRematch
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        const std::wstring root = std::wstring(tmp) + L"n3roster293\\";
        const std::wstring ef = root + L"Performance\\EngineFix\\", br = root + L"Mods\\BossRematch\\", tr = root + L"Mods\\Training\\";
        CreateDirectoryW(root.c_str(), nullptr);
        CreateDirectoryW((root + L"Performance").c_str(), nullptr);
        CreateDirectoryW(ef.c_str(), nullptr);
        CreateDirectoryW((root + L"Mods").c_str(), nullptr);
        CreateDirectoryW(br.c_str(), nullptr);
        CreateDirectoryW(tr.c_str(), nullptr);
        MakeFile(br + L"Nioh3BossRematch.ini");
        MakeFile(br + L"Nioh3BossRematch.log");
        MakeFile(root + L"Nioh3Training.ini");  // not moved yet
        const mod_roster::Mod& BR = mod_roster::BossRematch();
        const mod_roster::Mod& TR = mod_roster::Training();
        wchar_t p[MAX_PATH * 2];
        // before the module load is seen: the caller's own folder (the 2.0.18 behaviour, "(missing)")
        assert(!roster_dirs::ModDir(BR));
        assert(roster_dirs::FilePath(BR, BR.ini, ef.c_str(), p, MAX_PATH * 2) && ef + BR.ini == p);
        // the loader callback sees Mods\BossRematch\Nioh3BossRematch.dll (counted strings, no NUL)
        const std::wstring full = br + L"Nioh3BossRematch.dll|junk";
        const size_t fl = full.size() - 5;
        roster_dirs::Note(full.c_str(), fl, full.c_str() + br.size(), fl - br.size());
        assert(roster_dirs::ModDir(BR) && br == roster_dirs::ModDir(BR));
        assert(std::wstring(roster_dirs::ModFile(BR)) == br + L"Nioh3BossRematch.dll");
        assert(roster_dirs::FilePath(BR, BR.ini, ef.c_str(), p, MAX_PATH * 2) && br + BR.ini == p);
        assert(roster_dirs::FilePath(BR, BR.log, ef.c_str(), p, MAX_PATH * 2) && br + BR.log == p);
        // a second load of another copy keeps the first folder
        const std::wstring other = root + L"Nioh3BossRematch.asi";
        roster_dirs::Note(other.c_str(), other.size(), other.c_str() + root.size(), other.size() - root.size());
        assert(br == roster_dirs::ModDir(BR));
        // Training loaded from Mods\Training, ini still in the game root: the root copy
        wcscpy_s(roster_dirs::g_root, root.c_str());
        roster_dirs::g_rootReady = 1;
        const std::wstring tfull = tr + L"Nioh3Training.dll";
        roster_dirs::Note(tfull.c_str(), tfull.size(), tfull.c_str() + tr.size(), tfull.size() - tr.size());
        assert(roster_dirs::FilePath(TR, TR.ini, ef.c_str(), p, MAX_PATH * 2) && root + TR.ini == p);
        // unrelated modules are ignored
        const std::wstring sc = root + L"Mods\\SoulCores\\Nioh3SoulCores.dll";
        roster_dirs::Note(sc.c_str(), sc.size(), sc.c_str() + sc.rfind(L'\\') + 1, sc.size() - sc.rfind(L'\\') - 1);
        assert(!roster_dirs::ModDir(mod_roster::kMods[3]));
        DeleteFileW((br + L"Nioh3BossRematch.ini").c_str());
        DeleteFileW((br + L"Nioh3BossRematch.log").c_str());
        DeleteFileW((root + L"Nioh3Training.ini").c_str());
        RemoveDirectoryW(br.c_str());
        RemoveDirectoryW(tr.c_str());
        RemoveDirectoryW((root + L"Mods").c_str());
        RemoveDirectoryW(ef.c_str());
        RemoveDirectoryW((root + L"Performance").c_str());
        RemoveDirectoryW(root.c_str());
    }
    printf("roster_path_test: ALL PASSED\n");
    return 0;
}
