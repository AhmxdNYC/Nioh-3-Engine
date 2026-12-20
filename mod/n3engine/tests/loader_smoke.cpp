// Offline loader smoke (#162900). Run from a staged fake game root holding this exe, Nioh3Engine.asi, Common/Core.dll,
// stub dlls for ColorFilters/Diagnostics/FramePacing/Streaming/FpsShaders/EngineFix/DarkRealm/BossInsert/SoulCores/EnemyAI/StyleMeter/FrameMeter/ExtraWeapons/ArtsProficiency/PlayerLog/TokoyamiWatch/Training/CamKi/Jumpscare (BossRematch missing on purpose).
// Expects in Nioh3Engine.log: those modules loaded with init 7, BossRematch missing.
// "dbl": leftover root Nioh3ColorFilters.asi, Nioh3Diagnostics.asi, Nioh3FramePacing.asi, Nioh3Streaming.asi, Nioh3FpsShaders.asi, Nioh3Training.asi, Nioh3StyleMeter.asi, Nioh3FrameMeter.asi and Nioh3CamKiProbe.asi are skipped once each (TASK #196308).
#undef NDEBUG
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <share.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "../src/core_api.h"

static std::string ReadAll(const wchar_t* p) {
    std::string s;
    FILE* f = nullptr;
    // _wfsopen + _SH_DENYNO: _wfopen_s opens with _SH_SECURE (no other writer), so a poll that landed while the loader was
    // logging made its fopen("a") fail and those lines were lost (flaky "missing" FAILs)
    f = _wfsopen(p, L"rb", _SH_DENYNO);
    if (!f) return s;
    char b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
    fclose(f);
    return s;
}

int main(int argc, char** argv) {
    // "dbl" (#163962): a leftover root Nioh3Training.asi is in the folder; the loader must skip Training with a WRN.
    bool dbl = argc > 1 && strcmp(argv[1], "dbl") == 0;
    // "mf" (TASK #197309): manifest mods next to the 20 built-ins. The stub dll is copied into each test folder first.
    bool mf = argc > 1 && strcmp(argv[1], "mf") == 0;
    // "req" (report #304): Requires= from a manifest and from n3requires.h; a mod that loads without what it needs gets one WRN.
    const bool req = argc > 1 && strcmp(argv[1], "req") == 0;
    wchar_t dir[MAX_PATH];
    GetModuleFileNameW(nullptr, dir, MAX_PATH);
    *wcsrchr(dir, L'\\') = 0;
    std::wstring root = dir, log = root + L"\\Nioh3Engine.log";
    DeleteFileW(log.c_str());
    if (mf) {
        auto put = [&](const std::wstring& path, const char* text) {
            FILE* f = nullptr;
            if (_wfopen_s(&f, path.c_str(), L"wb") || !f) return false;
            fputs(text, f);
            fclose(f);
            return true;
        };
        // folder, manifest text, dll file to copy the stub to ("" = none)
        struct { const wchar_t* dir; const char* text; const wchar_t* dll; } t[] = {
            {L"Zeta", "[Mod]\nName=Zeta\nDll=Zeta.dll\n[Row]\nType=toggle\nLabel=On\nSection=Z\nKey=On\nDefault=1\n", L"Zeta.dll"},
            {L"Alpha", "[Mod]\nName=Alpha\nDll=..\\evil.dll\n", L""},
            {L"Beta", "[Mod]\nName=Twin\nDll=Twin.dll\n", L"Twin.dll"},
            {L"Gamma", "[Mod]\nName=Twin\nDll=Twin.dll\n", L"Twin.dll"},
            {L"Delta", "[Mod]\nName=Delta\nDll=Delta.dll\n", L""},
            {L"Eps", "[Mod]\nName=Eps\nDll=Eps.dll\n", L"Eps.dll"},
            {L"FaultMod", "[Mod]\nName=FaultMod\nDll=FaultMod.dll\n", L"FaultMod.dll"},
            {L"StyleMeter", "[Mod]\nName=StyleMeter\nDll=Nioh3StyleMeter.dll\n", L""},
        };
        const std::wstring stub = root + L"\\Mods\\CamKi\\Nioh3CamKiProbe.dll";
        for (auto& x : t) {
            const std::wstring d = root + L"\\Mods\\" + x.dir;
            CreateDirectoryW(d.c_str(), nullptr);
            if (!put(d + L"\\manifest.ini", x.text)) { puts("FAIL write manifest"); return 1; }
            if (*x.dll && !CopyFileW(stub.c_str(), (d + L"\\" + x.dll).c_str(), FALSE)) { puts("FAIL copy stub"); return 1; }
        }
        WritePrivateProfileStringW(L"Mods", L"Eps", L"0", (root + L"\\Nioh3Engine.ini").c_str());
    }
    if (req) {
        auto put = [&](const std::wstring& path, const char* text) {
            FILE* f = nullptr;
            if (_wfopen_s(&f, path.c_str(), L"wb") || !f) return false;
            fputs(text, f);
            fclose(f);
            return true;
        };
        const std::wstring stub = root + L"\\Mods\\CamKi\\Nioh3CamKiProbe.dll";
        CreateDirectoryW((root + L"\\Mods\\Needy").c_str(), nullptr);
        if (!put(root + L"\\Mods\\StyleMeter\\manifest.ini", "[Mod]\nName=StyleMeter\nDll=Nioh3StyleMeter.dll\nRequires=Training\n") ||
            !put(root + L"\\Mods\\Needy\\manifest.ini", "[Mod]\nName=Needy\nDll=Needy.dll\nRequires=Ghost, CamKi\n") ||
            !CopyFileW(stub.c_str(), (root + L"\\Mods\\Needy\\Needy.dll").c_str(), FALSE)) { puts("FAIL req staging"); return 1; }
        WritePrivateProfileStringW(L"Mods", L"Training", L"0", (root + L"\\Nioh3Engine.ini").c_str());
    }
    // "pl"/"plhost" (TASK #197602): NIOH3-Plugin-Loader plugins in plugins\ (build.bat stages them). The game's
    // "Nioh3_Mutex" is what the host waits for, so this exe creates it. plhost also loads a fake loader as dinput8.dll.
    // "plasi": the same fake loader renamed dinput8Proxy.asi (Mod Forge moved it aside for the ASI loader): still a host.
    bool pl = argc > 1 && strcmp(argv[1], "pl") == 0, plasi = argc > 1 && strcmp(argv[1], "plasi") == 0;
    bool plhost = plasi || (argc > 1 && strcmp(argv[1], "plhost") == 0);
    HANDLE gm = (pl || plhost) ? CreateMutexA(nullptr, TRUE, "Nioh3_Mutex") : nullptr;
    if ((pl || plhost) && !gm) { puts("FAIL mutex"); return 1; }
    if (plhost && !LoadLibraryW((root + (plasi ? L"\\dinput8Proxy.asi" : L"\\dinput8.dll")).c_str())) { puts("FAIL load fake host"); return 1; }
    // "sub" (v2.0.4, report #274): old layout-1 copies in update\ (already loaded, as the ASI loader does) and scripts\
    // (not loaded). The loader must move both to Nioh3-old-asi-backup\ and skip those modules this launch.
    // "sub2": the next launch, both modules load and nothing is left to move.
    bool sub = argc > 1 && strcmp(argv[1], "sub") == 0, sub2 = argc > 1 && strcmp(argv[1], "sub2") == 0;
    const std::wstring upd = root + L"\\update\\Nioh3EngineFix.asi", scr = root + L"\\scripts\\Nioh3Training.asi";
    if (sub) {
        const std::wstring stub = root + L"\\Mods\\CamKi\\Nioh3CamKiProbe.dll";
        CreateDirectoryW((root + L"\\update").c_str(), nullptr);
        CreateDirectoryW((root + L"\\scripts").c_str(), nullptr);
        if (!CopyFileW(stub.c_str(), upd.c_str(), FALSE) || !CopyFileW(stub.c_str(), scr.c_str(), FALSE)) { puts("FAIL stage sub"); return 1; }
        if (!LoadLibraryW(upd.c_str())) { puts("FAIL preload update copy"); return 1; }
        // root copies: DarkRealm's is older than its module (an old Mod Forge unpacked layout 2 over it: moved);
        // Weather's is newer than its module (an old schema-1 updater wrote it: kept, module skipped as before)
        auto stamp = [](const std::wstring& p, WORD year) {
            SYSTEMTIME st{}; st.wYear = year; st.wMonth = 1; st.wDay = 1; FILETIME ft; SystemTimeToFileTime(&st, &ft);
            HANDLE f = CreateFileW(p.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            bool ok = f != INVALID_HANDLE_VALUE && SetFileTime(f, nullptr, nullptr, &ft);
            if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
            return ok;
        };
        if (!CopyFileW(stub.c_str(), (root + L"\\Nioh3DarkRealm.asi").c_str(), FALSE) || !stamp(root + L"\\Nioh3DarkRealm.asi", 2020)
            || !CopyFileW(stub.c_str(), (root + L"\\Nioh3Weather.asi").c_str(), FALSE) || !stamp(root + L"\\Nioh3Weather.asi", 2099)) {
            puts("FAIL stage root copies"); return 1;
        }
    }
    // "stamp" (report #326): root .asi copies written AFTER their modules (newer file time) but older builds. EngineFix's copy
    // has an older MSVC link stamp than its module: proven old, moved. Training's copy has a zig hash stamp (not a time): moved
    // too, because a leftover layout-1 set is installed together. File times alone kept both and ran the old Training.
    const bool stampm = argc > 1 && strcmp(argv[1], "stamp") == 0;
    if (stampm) {
        const std::wstring stub = root + L"\\Mods\\CamKi\\Nioh3CamKiProbe.dll";
        auto setStamp = [](const std::wstring& p, DWORD v, bool older, DWORD* was) {
            FILE* f = nullptr;
            if (_wfopen_s(&f, p.c_str(), L"r+b") || !f) return false;
            IMAGE_DOS_HEADER d{};
            DWORD s = 0;
            bool ok = fread(&d, sizeof d, 1, f) == 1 && fseek(f, d.e_lfanew + 8, SEEK_SET) == 0 && fread(&s, 4, 1, f) == 1;
            if (ok) { if (was) *was = s; if (older) v = s - 86400; ok = fseek(f, d.e_lfanew + 8, SEEK_SET) == 0 && fwrite(&v, 4, 1, f) == 1; }
            fclose(f);
            return ok;
        };
        auto newTime = [](const std::wstring& p) {
            SYSTEMTIME st{}; st.wYear = 2099; st.wMonth = 1; st.wDay = 1; FILETIME ft; SystemTimeToFileTime(&st, &ft);
            HANDLE f = CreateFileW(p.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            bool ok = f != INVALID_HANDLE_VALUE && SetFileTime(f, nullptr, nullptr, &ft);
            if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
            return ok;
        };
        const std::wstring ef = root + L"\\Nioh3EngineFix.asi", tr = root + L"\\Nioh3Training.asi";
        DWORD was = 0;
        if (!CopyFileW(stub.c_str(), ef.c_str(), FALSE) || !CopyFileW(stub.c_str(), tr.c_str(), FALSE) || !setStamp(ef, 0, true, &was) ||
            !setStamp(tr, 0x12345678u, false, nullptr) || !newTime(ef) || !newTime(tr) || was < 0x67000000u) {
            puts("FAIL stage stamp copies"); return 1;
        }
    }
    // "mask_ok" / "mask_size" / "mask_new": Mod Forge's outfit body-mask layer 31 (archive\\lfm_order_31.bin + the file list
    // archive\\shrine-bodymask.fp). Unchanged game data: layer kept. A listed file changed or a new layer file: layer paused
    // (renamed to .stale) in DllMain and one WRN line.
    const char* mmode = argc > 1 && strncmp(argv[1], "mask_", 5) == 0 ? argv[1] + 5 : nullptr;
    const std::wstring adir = root + L"\\archive\\", order31 = adir + L"lfm_order_31.bin";
    if (mmode) {
        CreateDirectoryW(adir.c_str(), nullptr);
        auto put = [&](const wchar_t* n, const char* text) {
            FILE* f = nullptr;
            if (_wfopen_s(&f, (adir + n).c_str(), L"wb") || !f) return false;
            fputs(text, f);
            fclose(f);
            return true;
        };
        for (auto n : {L"lfm_order_31.bin.stale", L"archive_31.bin.stale", L"load_inf_31.bin.stale", L"lfm_order_21.bin"})
            DeleteFileW((adir + n).c_str());
        // The real game ships layers 00..20 (63 files) + our archive_31/load_inf_31: stage the same count.
        std::vector<std::wstring> files;
        for (int nn = 0; nn <= 20; ++nn)
            for (auto stem : {L"archive_", L"lfm_order_", L"load_inf_"}) {
                wchar_t n[40];
                swprintf(n, 40, L"%s%02d.bin", stem, nn);
                files.push_back(n);
            }
        files.push_back(L"archive_31.bin");
        files.push_back(L"load_inf_31.bin");
        for (auto& n : files) if (!put(n.c_str(), "data")) { puts("FAIL stage archive"); return 1; }
        if (!put(L"lfm_order_31.bin", "LFMO")) { puts("FAIL stage order"); return 1; }
        std::string fp;
        for (auto& n : files) {
            WIN32_FILE_ATTRIBUTE_DATA a;
            if (!GetFileAttributesExW((adir + n).c_str(), GetFileExInfoStandard, &a)) { puts("FAIL attr"); return 1; }
            char line[160];
            snprintf(line, sizeof line, "%ls %llu %llu\n", n.c_str(), ((unsigned long long)a.nFileSizeHigh << 32) | a.nFileSizeLow,
                     ((unsigned long long)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime);
            fp += line;
        }
        if (!put(L"shrine-bodymask.fp", fp.c_str())) { puts("FAIL fp"); return 1; }
        if (!strcmp(mmode, "size") && !put(L"archive_03.bin", "patched data")) { puts("FAIL patch"); return 1; }
        if (!strcmp(mmode, "new") && !put(L"lfm_order_21.bin", "LFMO")) { puts("FAIL new layer"); return 1; }
    }
    // "dormant" (v3 live on/off): [Mods] StyleMeter=0 loads it dormant (a meter: live toggle), Weather=0 stays off (not a live module).
    // Then [Mods] StyleMeter=1 on disk: Core's watcher flips the flag and calls the stub's Nioh3Mod_SetEnabled(1).
    const bool dormant = argc > 1 && strcmp(argv[1], "dormant") == 0;
    const std::wstring eini = root + L"\\Nioh3Engine.ini";
    if (dormant) {
        WritePrivateProfileStringW(L"Mods", L"StyleMeter", L"0", eini.c_str());
        WritePrivateProfileStringW(L"Mods", L"Weather", L"0", eini.c_str());
    }
    HMODULE h = LoadLibraryW((root + L"\\Nioh3Engine.asi").c_str());
    if (!h) { printf("FAIL load asi %lu\n", GetLastError()); return 1; }
    std::string s;
    // The loader works on its own thread and logs 'done' after the last module. Wait for that line, not a fixed
    // time: the first LoadLibrary of freshly built dlls can take seconds (AV scan of new files).
    const char* last = "Loader: done:";  // TASK #197728: plugins now init first, so 'done' is the last line in every mode
    for (int i = 0; i < 1200 && s.find(last) == std::string::npos; ++i) {
        Sleep(50);
        s = ReadAll(log.c_str());
    }
    const char* want[] = {"Core API v3", "ColorFilters loaded + init (7)", "Weather loaded + init (7)", "Diagnostics loaded + init (7)",
                          "FramePacing loaded + init (7)", "Streaming loaded + init (7)", "FpsShaders loaded + init (7)",
                          "EngineFix loaded + init (7)", "Stub: init ok, hook_register=0",
                          "BossRematch missing", "DarkRealm loaded + init (7)", "BossInsert loaded + init (7)",
                          "SoulCores loaded + init (7)", "EnemyAI loaded + init (7)", "StyleMeter loaded + init (7)",
                          "FrameMeter loaded + init (7)", "DpsMeter loaded + init (7)", "ExtraWeapons loaded + init (7)",
                          "ArtsProficiency loaded + init (7)", "PlayerLog loaded + init (7)", "TokoyamiWatch loaded + init (7)",
                          "Training loaded + init (7)", "CamKi loaded + init (7)", "Jumpscare loaded + init (7)", "done: 21 of 22 modules loaded"};
    const char* want_dbl[] = {"Core API v3", "EngineFix loaded + init (7)", "BossRematch missing",
                              "DarkRealm loaded + init (7)", "BossInsert loaded + init (7)",
                              "SoulCores loaded + init (7)", "EnemyAI loaded + init (7)",
                              "ColorFilters skipped: old Nioh3ColorFilters.asi in the game folder; delete it",
                              "Diagnostics skipped: old Nioh3Diagnostics.asi in the game folder; delete it",
                              "FramePacing skipped: old Nioh3FramePacing.asi in the game folder; delete it",
                              "Streaming skipped: old Nioh3Streaming.asi in the game folder; delete it",
                              "FpsShaders skipped: old Nioh3FpsShaders.asi in the game folder; delete it",
                              "StyleMeter skipped: old Nioh3StyleMeter.asi in the game folder; delete it",
                              "FrameMeter skipped: old Nioh3FrameMeter.asi in the game folder; delete it",
                              "Training skipped: old Nioh3Training.asi in the game folder; delete it",
                              "CamKi skipped: old Nioh3CamKiProbe.asi in the game folder; delete it",
                              "Weather loaded + init (7)",
                              "DpsMeter loaded + init (7)", "ExtraWeapons loaded + init (7)", "ArtsProficiency loaded + init (7)",
                              "PlayerLog loaded + init (7)", "TokoyamiWatch loaded + init (7)",
                              "Jumpscare loaded + init (7)", "done: 12 of 22 modules loaded"};
    int bad = 0;
    if (dormant) {
        for (const char* w : {"Core API v3", "StyleMeter loaded dormant ([Mods] StyleMeter=0, live toggle) + init (7)", "Weather off ([Mods] Weather=0)",
                              "FrameMeter loaded + init (7)", "done: 20 of 22 modules loaded"})
            if (s.find(w) == std::string::npos) { printf("FAIL dormant: missing '%s'\n", w); ++bad; }
        // version compat: a v2 caller gets a v2 table (version 2, v2 size), v3 the full one, a future v4 none
        HMODULE core = GetModuleHandleW(L"Core.dll");
        auto get = core ? (Nioh3Core_GetApi_t)GetProcAddress(core, "Nioh3Core_GetApi") : nullptr;
        const Nioh3CoreApi* a1 = get ? get(1) : nullptr; const Nioh3CoreApi* a2 = get ? get(2) : nullptr;
        const Nioh3CoreApi* a3 = get ? get(3) : nullptr; const Nioh3CoreApi* a4 = get ? get(4) : nullptr;
        if (!a2 || a2->version != 2 || a2->size != (uint32_t)NIOH3_CORE_API_V2_SIZE || !a1 || a1->version != 2) { puts("FAIL dormant: v2 table"); ++bad; }
        if (!a3 || a3->version != 3 || a3->size != sizeof(Nioh3CoreApi) || !NIOH3_CORE_HAS_V3(a3) || NIOH3_CORE_HAS_V3(a2)) { puts("FAIL dormant: v3 table"); ++bad; }
        if (a4 || (get && get(0))) { puts("FAIL dormant: v4 / v0 must be refused"); ++bad; }
        if (a3 && NIOH3_CORE_HAS_V3(a3)) {
            volatile long* f = a3->mod_flag("StyleMeter");
            volatile long* f2 = a3->mod_flag("stylemeter");
            volatile long* fx = a3->mod_flag("NoSuchModXyz");  // absent key = on
            const uint32_t g0 = a3->generation();
            if (!f || *f != 0 || f != f2 || !fx || *fx != 1) { printf("FAIL dormant: flags (%ld)\n", f ? *f : -9); ++bad; }
            WritePrivateProfileStringW(L"Mods", L"StyleMeter", L"1", eini.c_str());  // Mod Forge style: on disk, no signal (mtime poll)
            for (int i = 0; i < 100 && (*f != 1 || s.find("Stub: SetEnabled(1)") == std::string::npos); ++i) { Sleep(50); s = ReadAll(log.c_str()); }
            if (*f != 1 || a3->generation() == g0) { puts("FAIL dormant: flag did not turn on from the ini"); ++bad; }
            if (s.find("live: [Mods] StyleMeter=1") == std::string::npos || s.find("Stub: SetEnabled(1)") == std::string::npos) { puts("FAIL dormant: no SetEnabled(1)"); ++bad; }
            WritePrivateProfileStringW(L"Mods", L"StyleMeter", L"0", eini.c_str());
            a3->mods_changed();  // Mods page style: signal
            for (int i = 0; i < 100 && *f != 0; ++i) Sleep(20);
            if (*f != 0) { puts("FAIL dormant: mods_changed did not turn it off"); ++bad; }
        }
        WritePrivateProfileStringW(L"Mods", L"StyleMeter", nullptr, eini.c_str());
        WritePrivateProfileStringW(L"Mods", L"Weather", nullptr, eini.c_str());
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts("loader_smoke dormant OK");
        return 0;
    }
    if (mmode) {
        const bool kept = GetFileAttributesW(order31.c_str()) != INVALID_FILE_ATTRIBUTES;
        auto has = [&](const wchar_t* n) { return GetFileAttributesW((adir + n).c_str()) != INVALID_FILE_ATTRIBUTES; };
        const bool paused = has(L"lfm_order_31.bin.stale") && has(L"archive_31.bin.stale") && has(L"load_inf_31.bin.stale") &&
                            !has(L"archive_31.bin") && !has(L"load_inf_31.bin");
        const bool warned = s.find("outfit body masks paused") != std::string::npos;
        const bool ok = !strcmp(mmode, "ok") ? (kept && has(L"archive_31.bin") && !has(L"archive_31.bin.stale") && !warned)
                      : (!kept && paused && warned && s.find(!strcmp(mmode, "size") ? "archive_03.bin changed" : "new game data file lfm_order_21.bin") != std::string::npos);
        if (!ok) { printf("FAIL mask_%s kept=%d paused=%d warned=%d\n--- log ---\n%s", mmode, kept, paused, warned, s.c_str()); return 1; }
        printf("loader_smoke mask_%s OK\n", mmode);
        return 0;
    }
    if (plhost) {
        const char* skip = plasi ? "plugins: dinput8Proxy.asi is NIOH3-Plugin-Loader; it loads the 5 plugin(s), not us"
                                 : "plugins: dinput8.dll is NIOH3-Plugin-Loader; it loads the 5 plugin(s), not us";
        if (s.find(skip) == std::string::npos) { puts("FAIL plhost skip line"); ++bad; }
        if (s.find("nioh3_plugin_initialize true") != std::string::npos) { puts("FAIL plhost: a plugin was initialised next to the real loader"); ++bad; }
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts(plasi ? "loader_smoke plasi OK" : "loader_smoke plhost OK");
        return 0;
    }
    if (pl) {
        const char* want_pl[] = {"plugins\\APlug.dll: nioh3_plugin_initialize true (game 0.0.0.0)",
                                 "plugins\\BCrash.dll: nioh3_plugin_initialize faulted, left loaded (0xC0000005",
                                 "plugins\\CRefuse.dll: nioh3_plugin_initialize false, unloaded",
                                 "plugins\\DOff.dll off ([Plugins] DOff=0)",
                                 "plugins\\ENoExport.dll loaded (no nioh3_plugin_initialize export)",
                                 "Kplug: nioh3_plugin_initialize true", "Kplug loaded from manifest + plugin init",
                                 "plugins: 4 found, init before our modules", "plugins: 2 of 4 loaded"};
        for (auto w : want_pl)
            if (s.find(w) == std::string::npos) { printf("FAIL missing '%s'\n", w); ++bad; }
        if (s.find("FOld") != std::string::npos) { puts("FAIL a parked .dll.shrine-off plugin was loaded"); ++bad; }
        // TASK #197728: foreign plugins init BEFORE our modules (their start-up checks must see stock game code)
        if (s.find("APlug.dll: nioh3_plugin_initialize") > s.find("EngineFix loaded")) { puts("FAIL plugins must init before our modules"); ++bad; }
        if (s.find("plugins: 2 of 4 loaded") > s.find("ColorFilters loaded")) { puts("FAIL plugin pass not finished before our first module"); ++bad; }
        const std::string a = ReadAll((root + L"\\plugins\\APlug.dll.txt").c_str());
        const std::string k = ReadAll((root + L"\\Mods\\Kplug\\Kplug.dll.txt").c_str());
        if (a.find("api=1 ver=0.0.0.0 root=") != 0 || a.find("\\plugins\n") == std::string::npos) { printf("FAIL APlug param '%s'\n", a.c_str()); ++bad; }
        if (k.find("\\Mods\\Kplug\n") == std::string::npos) { printf("FAIL Kplug plugins_dir '%s'\n", k.c_str()); ++bad; }
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts("loader_smoke pl OK");
        return 0;
    }
    if (mf) {
        const char* want_mf[] = {"manifest Mods\\Alpha\\manifest.ini skipped: Dll must be",
                                 "manifest StyleMeter (Mods\\StyleMeter): built-in mod, menu rows only",
                                 "Twin loaded from manifest + init (7)", "manifest Twin in Mods\\Gamma skipped: another folder already has that name",
                                 "Delta missing (Mods\\Delta\\Delta.dll), skipped", "Eps off ([Mods] Eps=0)",
                                 "FaultMod Nioh3Mod_Init faulted (0xC0000005), left loaded",
                                 "Zeta loaded from manifest + init (7)", "CamKi loaded + init (7)",
                                 "done: 24 of 27 modules loaded (3 from manifests)"};
        for (auto w : want_mf)
            if (s.find(w) == std::string::npos) { printf("FAIL missing '%s'\n", w); ++bad; }
        if (s.find("CamKi loaded") > s.find("Twin loaded")) { puts("FAIL manifest mods must load after the built-ins"); ++bad; }
        if (s.find("Twin loaded") > s.find("Zeta loaded")) { puts("FAIL manifest folders must load in name order"); ++bad; }
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts("loader_smoke mf OK");
        return 0;
    }
    if (req) {
        const char* want_req[] = {
            "StyleMeter needs Training, which is off ([Mods] Training=0): StyleMeter does nothing this launch. Turn on Training in Mod Forge and restart",
            "EnemyAI needs Training, which is off ([Mods] Training=0)",
            "Needy needs Ghost, which is not installed",
            "Needy loaded from manifest + init (7)"};
        for (auto w : want_req)
            if (s.find(w) == std::string::npos) { printf("FAIL missing '%s'\n", w); ++bad; }
        if (s.find("Needy needs CamKi") != std::string::npos) { puts("FAIL a loaded requirement was reported"); ++bad; }
        if (s.find("FrameMeter needs") != std::string::npos && s.find("FrameMeter loaded") == std::string::npos) { puts("FAIL warned for a mod that is off"); ++bad; }
        if (s.find("needs Training") > s.find("done: ")) { puts("FAIL the Requires lines must come before the done line"); ++bad; }
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts("loader_smoke req OK");
        return 0;
    }
    if (stampm) {
        const char* w[] = {"old Nioh3EngineFix.asi in the game folder moved to Nioh3-old-asi-backup\\",
                           "old Nioh3Training.asi in the game folder moved to Nioh3-old-asi-backup\\",
                           "EngineFix skipped this launch: its old Nioh3EngineFix.asi was just moved out",
                           "Training skipped this launch: its old Nioh3Training.asi was just moved out",
                           "CamKi loaded + init (7)"};
        for (auto x : w)
            if (s.find(x) == std::string::npos) { printf("FAIL missing '%s'\n", x); ++bad; }
        if (GetFileAttributesW((root + L"\\Nioh3EngineFix.asi").c_str()) != INVALID_FILE_ATTRIBUTES ||
            GetFileAttributesW((root + L"\\Nioh3Training.asi").c_str()) != INVALID_FILE_ATTRIBUTES) { puts("FAIL old root copies still there"); ++bad; }
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts("loader_smoke stamp OK");
        return 0;
    }
    if (sub || sub2) {
        const bool gone = GetFileAttributesW(upd.c_str()) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW(scr.c_str()) == INVALID_FILE_ATTRIBUTES;
        if (!gone) { puts("FAIL old copies still in update\\ / scripts\\"); ++bad; }
        if (sub && GetFileAttributesW((root + L"\\Nioh3DarkRealm.asi").c_str()) != INVALID_FILE_ATTRIBUTES) { puts("FAIL older root copy not moved"); ++bad; }
        if (sub && GetFileAttributesW((root + L"\\Nioh3Weather.asi").c_str()) == INVALID_FILE_ATTRIBUTES) { puts("FAIL newer root copy was moved"); ++bad; }
        if (sub) DeleteFileW((root + L"\\Nioh3Weather.asi").c_str());
        if (sub) {
            const char* w[] = {"old Nioh3EngineFix.asi in update\\ moved to Nioh3-old-asi-backup\\",
                               "old Nioh3Training.asi in scripts\\ moved to Nioh3-old-asi-backup\\",
                               "EngineFix skipped: old Nioh3EngineFix.asi in the game folder; delete it",
                               "Training skipped this launch: its old Nioh3Training.asi was just moved out (the next launch loads the module)",
                               "old Nioh3DarkRealm.asi in the game folder moved to Nioh3-old-asi-backup\\",
                               "DarkRealm skipped this launch: its old Nioh3DarkRealm.asi was just moved out",
                               "Weather skipped: old Nioh3Weather.asi in the game folder; delete it",
                               "CamKi loaded + init (7)"};
            for (auto x : w)
                if (s.find(x) == std::string::npos) { printf("FAIL missing '%s'\n", x); ++bad; }
            if (s.find("EngineFix loaded") != std::string::npos || s.find("Training loaded") != std::string::npos) {
                puts("FAIL a module loaded next to its old copy"); ++bad;
            }
            WIN32_FIND_DATAW fd;
            HANDLE fh = FindFirstFileW((root + L"\\Nioh3-old-asi-backup\\*").c_str(), &fd);
            bool backed = false;
            if (fh != INVALID_HANDLE_VALUE) {
                do {
                    if (fd.cFileName[0] == L'.') continue;
                    const std::wstring b = root + L"\\Nioh3-old-asi-backup\\" + fd.cFileName;
                    backed = GetFileAttributesW((b + L"\\update\\Nioh3EngineFix.asi").c_str()) != INVALID_FILE_ATTRIBUTES
                          && GetFileAttributesW((b + L"\\scripts\\Nioh3Training.asi").c_str()) != INVALID_FILE_ATTRIBUTES;
                } while (!backed && FindNextFileW(fh, &fd));
                FindClose(fh);
            }
            if (!backed) { puts("FAIL old copies not in Nioh3-old-asi-backup\\<time>\\"); ++bad; }
        } else {
            for (auto x : {"EngineFix loaded + init (7)", "Training loaded + init (7)", "DarkRealm loaded + init (7)", "Weather loaded + init (7)"})
                if (s.find(x) == std::string::npos) { printf("FAIL missing '%s'\n", x); ++bad; }
            if (s.find("moved to Nioh3-old-asi-backup") != std::string::npos || s.find("skipped:") != std::string::npos || s.find("skipped this launch") != std::string::npos) {
                puts("FAIL second launch still found old copies"); ++bad;
            }
        }
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts(sub ? "loader_smoke sub OK" : "loader_smoke sub2 OK");
        return 0;
    }
    if (dbl) {
        for (auto w : want_dbl)
            if (s.find(w) == std::string::npos) { printf("FAIL missing '%s'\n", w); ++bad; }
        if (s.find("ColorFilters loaded") != std::string::npos) { puts("FAIL ColorFilters loaded next to its old .asi"); ++bad; }
        if (s.find("Diagnostics loaded") != std::string::npos) { puts("FAIL Diagnostics loaded next to its old .asi"); ++bad; }
        if (s.find("FramePacing loaded") != std::string::npos) { puts("FAIL FramePacing loaded next to its old .asi"); ++bad; }
        if (s.find("Streaming loaded") != std::string::npos) { puts("FAIL Streaming loaded next to its old .asi"); ++bad; }
        if (s.find("FpsShaders loaded") != std::string::npos) { puts("FAIL FpsShaders loaded next to its old .asi"); ++bad; }
        if (s.find("StyleMeter loaded") != std::string::npos) { puts("FAIL StyleMeter loaded next to its old .asi"); ++bad; }
        if (s.find("FrameMeter loaded") != std::string::npos) { puts("FAIL FrameMeter loaded next to its old .asi"); ++bad; }
        if (s.find("Training loaded") != std::string::npos) { puts("FAIL Training loaded next to its old .asi"); ++bad; }
        if (s.find("CamKi loaded") != std::string::npos) { puts("FAIL CamKi loaded next to its old .asi"); ++bad; }
    } else {
        for (auto w : want)
            if (s.find(w) == std::string::npos) { printf("FAIL missing '%s'\n", w); ++bad; }
        // fixed order: EngineFix, then DarkRealm, then Training, then CamKi
        if (s.find("ColorFilters loaded") > s.find("Diagnostics loaded")) { puts("FAIL ColorFilters order"); ++bad; }
        if (s.find("Diagnostics loaded") > s.find("FramePacing loaded")) { puts("FAIL Diagnostics order"); ++bad; }
        if (s.find("FramePacing loaded") > s.find("Streaming loaded")) { puts("FAIL FramePacing order"); ++bad; }
        if (s.find("Streaming loaded") > s.find("FpsShaders loaded")) { puts("FAIL Streaming order"); ++bad; }
        if (s.find("FpsShaders loaded") > s.find("EngineFix loaded")) { puts("FAIL FpsShaders order"); ++bad; }
        if (s.find("EngineFix loaded") > s.find("Training loaded")) { puts("FAIL order"); ++bad; }
        if (s.find("DarkRealm loaded") > s.find("Training loaded")) { puts("FAIL DarkRealm order"); ++bad; }
        if (s.find("BossInsert loaded") > s.find("Training loaded")) { puts("FAIL BossInsert order"); ++bad; }
        if (s.find("SoulCores loaded") > s.find("Training loaded")) { puts("FAIL SoulCores order"); ++bad; }
        if (s.find("EnemyAI loaded") > s.find("StyleMeter loaded")) { puts("FAIL StyleMeter order"); ++bad; }
        if (s.find("StyleMeter loaded") > s.find("FrameMeter loaded")) { puts("FAIL FrameMeter order"); ++bad; }
        if (s.find("FrameMeter loaded") > s.find("Training loaded")) { puts("FAIL FrameMeter before Training"); ++bad; }
        if (s.find("FrameMeter loaded") > s.find("DpsMeter loaded")) { puts("FAIL DpsMeter order"); ++bad; }
        if (s.find("DpsMeter loaded") > s.find("Training loaded")) { puts("FAIL DpsMeter before Training"); ++bad; }
        // TASK #197465: the four mods split out of Training load after DpsMeter and before Training, in list order
        if (s.find("FrameMeter loaded") > s.find("ExtraWeapons loaded")) { puts("FAIL ExtraWeapons order"); ++bad; }
        if (s.find("ExtraWeapons loaded") > s.find("ArtsProficiency loaded")) { puts("FAIL ArtsProficiency order"); ++bad; }
        if (s.find("ArtsProficiency loaded") > s.find("PlayerLog loaded")) { puts("FAIL PlayerLog order"); ++bad; }
        if (s.find("PlayerLog loaded") > s.find("TokoyamiWatch loaded")) { puts("FAIL TokoyamiWatch order"); ++bad; }
        if (s.find("TokoyamiWatch loaded") > s.find("Training loaded")) { puts("FAIL TokoyamiWatch before Training"); ++bad; }
        if (s.find("Training loaded") > s.find("CamKi loaded")) { puts("FAIL CamKi order"); ++bad; }
    }
    if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
    puts(dbl ? "loader_smoke dbl OK" : "loader_smoke OK");
    return 0;
}
