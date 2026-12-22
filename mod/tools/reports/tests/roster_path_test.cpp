// roster_path_test.cpp - GH #293: the Report box / crash report read Boss Rematch / Training ini + log where that mod keeps them
// (roster_path_calc.h + roster.h: which mods those are comes from Core's module table). Layout 2 = Mods\<Name>\<base>.dll beside its ini / log; layout 1 = game root.
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include <cassert>
#include <cstdio>
#include <cwchar>
#include <string>

#include "fake_modules.h"
#include "../src/roster.h"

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
    constexpr uint32_t kOurs = N3MOD_F_OURS | N3MOD_F_MANIFEST, kIni = kOurs | N3MOD_F_REPORT_INI;
    {  // no Core, or an older one: only Engine Fix is known, and nothing breaks
        roster::Seed();
        assert(!roster::g_api && roster::Count() == 0 && !roster::Row(0) && !roster::At(0).m && !roster::ByKey(L"Training").m);
        assert(!roster::Runs(roster::ByKey(L"Training")) && !roster::SharesIni(roster::ByKey(L"Training")));
        assert(roster::IsOurName("Nioh3EngineFix.dll") && roster::IsOurName("nioh3enginefix.ASI") && !roster::IsOurName("Nioh3Training.dll"));
        assert(!roster::IsOurName(nullptr) && !roster::IsOurName(""));
    }
    {  // the table on real files, report #293's layout: Engine Fix in Performance\EngineFix, Boss Rematch in Mods\BossRematch
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        const std::wstring root = std::wstring(tmp) + L"n3roster293\\";
        const std::wstring ef = root + L"Performance\\EngineFix\\", br = root + L"Mods\\BossRematch\\", tr = root + L"Mods\\Training\\";
        for (const std::wstring& d : {root, root + L"Performance", ef, root + L"Mods", br, tr}) CreateDirectoryW(d.c_str(), nullptr);
        MakeFile(br + L"Nioh3BossRematch.ini");
        MakeFile(br + L"Nioh3BossRematch.log");
        MakeFile(root + L"Nioh3Training.ini");  // not moved yet
        using fake_modules::AddMod;
        fake_modules::Add(root + L"Common\\Core.dll");
        AddMod(ef + L"Nioh3EngineFix.dll", kIni, "EngineFix", L"Nioh3EngineFix.ini", L"Nioh3EngineFix.log");
        AddMod(br + L"Nioh3BossRematch.dll", kIni, "BossRematch", L"Nioh3BossRematch.ini", L"Nioh3BossRematch.log");
        AddMod(tr + L"Nioh3Training.dll", kIni, "Training", L"Nioh3Training.ini", L"Nioh3Training.log", N3MOD_OFF);
        AddMod(root + L"Mods\\CamKi\\Nioh3CamKiProbe.dll", kOurs, "CamKi", L"Nioh3CamKiProbe.ini", L"Nioh3CamKiProbe.log");
        AddMod(root + L"Mods\\NewThing\\Nioh3NewThing.dll", kIni, "NewThing", L"Nioh3NewThing.ini", L"");  // named nowhere in our code
        AddMod(root + L"Mods\\FancyHud\\Nioh3FancyHud.dll", N3MOD_F_MANIFEST | N3MOD_F_REPORT_INI, "FancyHud", L"Nioh3FancyHud.ini", L"Nioh3FancyHud.log");
        AddMod(root + L"Mods\\SoulCores\\Nioh3SoulCores.dll", kIni, "SoulCores", L"Nioh3SoulCores.ini", L"Nioh3SoulCores.log", N3MOD_SKIPPED);
        AddMod(root + L"Nioh3SoulCores.asi", N3MOD_F_OURS | N3MOD_F_OLD_COPY, "SoulCores", L"Nioh3SoulCores.ini", L"Nioh3SoulCores.log", N3MOD_WAITING);
        AddMod(root + L"Mods\\Copy\\Nioh3Copy.dll", kIni, "Copy", L"Nioh3Copy.ini", L"", N3MOD_SKIPPED);  // its name is taken
        roster::Seed();
        assert(roster::g_api && roster::Count() == 10);
        wcscpy_s(roster::g_root, root.c_str());
        roster::g_rootReady = 1;

        const roster::Entry BR = roster::ByKey(L"BossRematch"), TR = roster::ByKey(L"Training"), CK = roster::ByKey(L"CamKiProbe");
        wchar_t p[MAX_PATH * 2];
        assert(BR.m && roster::Runs(BR) && roster::SharesIni(BR));
        assert(roster::Find(BR.files->ini, ef.c_str(), p, MAX_PATH * 2) && br + L"Nioh3BossRematch.ini" == p);
        assert(roster::Find(BR.files->log, ef.c_str(), p, MAX_PATH * 2) && br + L"Nioh3BossRematch.log" == p);
        // Training is off, its ini still in the engine root: the settings are found there, its old log is not this session's
        assert(TR.m && !roster::Runs(TR) && roster::SharesIni(TR));
        assert(roster::Find(TR.files->ini, ef.c_str(), p, MAX_PATH * 2) && root + L"Nioh3Training.ini" == p);
        // no file anywhere: the place it belongs is named; no name: nothing
        assert(roster::Find(TR.files->log, ef.c_str(), p, MAX_PATH * 2) && tr + L"Nioh3Training.log" == p);
        assert(!roster::Find(L"", ef.c_str(), p, MAX_PATH * 2) && p[0] == 0);
        assert(CK.m && roster::Runs(CK) && !roster::SharesIni(CK));  // its manifest does not ask for the settings
        // what the report lists, in load order: an old .asi stands in for its mod, a second folder of one name and other people's mods are out
        std::string list;
        for (int32_t i = 0; i < roster::Count(); ++i) {
            const roster::Entry e = roster::At(i);
            if (roster::SharesIni(e)) for (const wchar_t* c = e.files->dll; ; ++c) { list += *c ? (char)*c : ' '; if (!*c) break; }
        }
        assert(list == "Nioh3EngineFix.dll Nioh3BossRematch.dll Nioh3Training.dll Nioh3NewThing.dll Nioh3SoulCores.asi ");
        const roster::Entry SC = roster::ByKey(L"SoulCores");
        assert(roster::Runs(SC) && root + L"Nioh3SoulCores.log" == SC.files->log);
        // titles: the ones of the old list, letter for letter
        char t[200];
        auto title = [&](const wchar_t* key) { const roster::Entry e = roster::ByKey(key); roster::SettingsTitle(*e.m, roster::NameOf(e.files->ini), t, sizeof t); return std::string(t); };
        assert(title(L"EngineFix") == "mod settings (Nioh3EngineFix.ini)");
        assert(title(L"BossRematch") == "Boss Rematch settings (Nioh3BossRematch.ini)");
        assert(title(L"Training") == "Training settings (Nioh3Training.ini)");
        assert(title(L"NewThing") == "New Thing settings (Nioh3NewThing.ini)");
        // names (crashblame): the .dll and an old .asi of each of ours, nobody else's
        for (const char* n : {"Nioh3EngineFix.dll", "Nioh3Training.dll", "nioh3training.asi", "Nioh3CamKiProbe.dll", "Nioh3NewThing.dll"}) assert(roster::IsOurName(n));
        for (const char* n : {"Nioh3FancyHud.dll", "Nioh3Other.asi", "Core.dll", "Nioh3Training", "Nioh3Training.dll.off", "Nioh3Training.exe"}) assert(!roster::IsOurName(n));
        // versions a running mod publishes itself
        assert(roster::CtxVersionOf(L"Nioh3BossRematch.dll")->dotted && !roster::CtxVersionOf(L"Nioh3Training.asi")->dotted);
        assert(!roster::CtxVersionOf(L"Nioh3TrainingX.dll") && !roster::CtxVersionOf(L"Nioh3Weather.dll"));

        DeleteFileW((br + L"Nioh3BossRematch.ini").c_str());
        DeleteFileW((br + L"Nioh3BossRematch.log").c_str());
        DeleteFileW((root + L"Nioh3Training.ini").c_str());
        for (const std::wstring& d : {br, tr, root + L"Mods", ef, root + L"Performance", root}) RemoveDirectoryW(d.c_str());
    }
    printf("roster_path_test: ALL PASSED\n");
    return 0;
}
