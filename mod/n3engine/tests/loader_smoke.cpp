// Offline loader smoke (#162900). Run from a staged fake game root holding this exe, Nioh3Engine.asi, Common/Core.dll,
// stub dlls for ColorFilters/Diagnostics/FramePacing/Streaming/FpsShaders/EngineFix/BossInsert/SoulCores/EnemyAI/StyleMeter/FrameMeter/ExtraWeapons/ArtsProficiency/PlayerLog/TokoyamiWatch/Training/CamKi/Jumpscare/BossRush (BossRematch missing on purpose).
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

// "tools" (Core v4): a fake game pump call in this exe's code section, matching the tick pattern exactly once (n3svc::kTickPattern).
// Core chains its E8; the test then "is the game": it calls whatever the E8 now points to and checks the subscribers ran in order.
#pragma section(".text")
__declspec(allocate(".text")) static unsigned char g_fake_pump[] = {
    0xE8, 0, 0, 0, 0, 0x48, 0x8B, 0xD3, 0xE8, 0, 0, 0, 0, 0x48, 0x8B, 0x0D, 0x11, 0x22, 0x33, 0x44, 0xC3, 0xCC, 0xCC, 0xCC};
static volatile long g_pump_native_calls;
static uint64_t FakeNativePump(uint64_t c, uint64_t d, uint64_t r8, uint64_t r9) {
    InterlockedIncrement(&g_pump_native_calls);
    return c + d + r8 + r9;
}
static char g_tick_trace[64];
static void TickA(void* ctx) { size_t n = strlen(g_tick_trace); if (n < 60) { g_tick_trace[n] = *(const char*)ctx; g_tick_trace[n + 1] = 0; } }
static void TickFault(void*) { volatile int* z = nullptr; *z = 1; }
static int RunTools(const std::wstring& root, const std::wstring& log);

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
    if (argc > 1 && strcmp(argv[1], "tools") == 0) return RunTools(root, log);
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
            !put(root + L"\\Mods\\Needy\\manifest.ini", "[Mod]\nName=Needy\nDll=Needy.dll\nRequires=Ghost, CamKi\nCombo=CamKi|both on\nCombo=Training|partner off\nFutureKey=1\n") ||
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
        // root copies: BossInsert's is older than its module (an old Mod Forge unpacked layout 2 over it: moved);
        // Weather's is newer than its module (an old schema-1 updater wrote it: kept, module skipped as before)
        auto stamp = [](const std::wstring& p, WORD year) {
            SYSTEMTIME st{}; st.wYear = year; st.wMonth = 1; st.wDay = 1; FILETIME ft; SystemTimeToFileTime(&st, &ft);
            HANDLE f = CreateFileW(p.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            bool ok = f != INVALID_HANDLE_VALUE && SetFileTime(f, nullptr, nullptr, &ft);
            if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
            return ok;
        };
        if (!CopyFileW(stub.c_str(), (root + L"\\Nioh3BossInsert.asi").c_str(), FALSE) || !stamp(root + L"\\Nioh3BossInsert.asi", 2020)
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
    // "dupe" / "dupe_rev" (report #303): copies of Nioh3Engine.asi in scripts\ and update\ (scripts\ even has its own
    // Common\Core.dll). The ASI loader maps all three, game folder first ("dupe") or last ("dupe_rev"). Exactly one copy runs
    // (the game-folder one), the other two log one "inert duplicate" line each and load nothing; both are moved to the backup.
    const bool dupe = argc > 1 && strcmp(argv[1], "dupe") == 0, duperev = argc > 1 && strcmp(argv[1], "dupe_rev") == 0;
    const std::wstring dscr = root + L"\\scripts\\Nioh3Engine.asi", dupd = root + L"\\update\\Nioh3Engine.asi";
    const std::wstring dcore = root + L"\\scripts\\Common\\Core.dll";
    if (dupe || duperev) {
        for (auto d : {L"\\scripts", L"\\update", L"\\scripts\\Common"}) CreateDirectoryW((root + d).c_str(), nullptr);
        const std::wstring asi = root + L"\\Nioh3Engine.asi";
        if (!CopyFileW(asi.c_str(), dscr.c_str(), FALSE) || !CopyFileW(asi.c_str(), dupd.c_str(), FALSE) ||
            !CopyFileW((root + L"\\Common\\Core.dll").c_str(), dcore.c_str(), FALSE)) { puts("FAIL stage dupe copies"); return 1; }
    }
    if (duperev && (!LoadLibraryW(dupd.c_str()) || !LoadLibraryW(dscr.c_str()))) { printf("FAIL load dupe copies first %lu\n", GetLastError()); return 1; }
    HMODULE h = LoadLibraryW((root + L"\\Nioh3Engine.asi").c_str());
    if (!h) { printf("FAIL load asi %lu\n", GetLastError()); return 1; }
    if (dupe && (!LoadLibraryW(dscr.c_str()) || !LoadLibraryW(dupd.c_str()))) { printf("FAIL load dupe copies after %lu\n", GetLastError()); return 1; }
    std::string s;
    // The loader works on its own thread and logs 'done' after the last module. Wait for that line, not a fixed
    // time: the first LoadLibrary of freshly built dlls can take seconds (AV scan of new files).
    const char* last = "Loader: done:";  // TASK #197728: plugins now init first, so 'done' is the last line in every mode
    for (int i = 0; i < 1200 && s.find(last) == std::string::npos; ++i) {
        Sleep(50);
        s = ReadAll(log.c_str());
    }
    const char* want[] = {"Core API v4", "ColorFilters loaded + init (7)", "Weather loaded + init (7)", "Diagnostics loaded + init (7)",
                          "FramePacing loaded + init (7)", "Streaming loaded + init (7)", "FpsShaders loaded + init (7)",
                          "EngineFix loaded + init (7)", "Stub: init ok, hook_register=0",
                          "BossRematch missing", "BossInsert loaded + init (7)",
                          "SoulCores loaded + init (7)", "EnemyAI loaded + init (7)", "StyleMeter loaded + init (7)",
                          "FrameMeter loaded + init (7)", "DpsMeter loaded + init (7)", "ExtraWeapons loaded + init (7)",
                          "ArtsProficiency loaded + init (7)",
                          "Training loaded + init (7)", "CamKi loaded + init (7)", "Jumpscare loaded + init (7)", "BossRush loaded + init (7)", "done: 19 of 20 modules loaded"};
    const char* want_dbl[] = {"Core API v4", "EngineFix loaded + init (7)", "BossRematch missing",
                              "BossInsert loaded + init (7)",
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
                              "Jumpscare loaded + init (7)", "BossRush loaded + init (7)", "done: 10 of 20 modules loaded"};
    int bad = 0;
    if (dormant) {
        for (const char* w : {"Core API v4", "StyleMeter loaded dormant ([Mods] StyleMeter=0, live toggle) + init (7)", "Weather off ([Mods] Weather=0)",
                              "FrameMeter loaded + init (7)", "done: 18 of 20 modules loaded"})
            if (s.find(w) == std::string::npos) { printf("FAIL dormant: missing '%s'\n", w); ++bad; }
        // version compat: a v2 caller gets a v2 table (version 2, v2 size), v3 a v3 table, v4 the full one, a future v5 none
        HMODULE core = GetModuleHandleW(L"Core.dll");
        auto get = core ? (Nioh3Core_GetApi_t)GetProcAddress(core, "Nioh3Core_GetApi") : nullptr;
        const Nioh3CoreApi* a1 = get ? get(1) : nullptr; const Nioh3CoreApi* a2 = get ? get(2) : nullptr;
        const Nioh3CoreApi* a3 = get ? get(3) : nullptr; const Nioh3CoreApi* a4 = get ? get(5) : nullptr;
        const Nioh3CoreApi* a44 = get ? get(4) : nullptr;
        if (!a44 || a44->version != 4 || a44->size != sizeof(Nioh3CoreApi) || !NIOH3_CORE_HAS_V4(a44) || NIOH3_CORE_HAS_V4(a3)) { puts("FAIL dormant: v4 table"); ++bad; }
        if (!a2 || a2->version != 2 || a2->size != (uint32_t)NIOH3_CORE_API_V2_SIZE || !a1 || a1->version != 2) { puts("FAIL dormant: v2 table"); ++bad; }
        if (!a3 || a3->version != 3 || a3->size != (uint32_t)NIOH3_CORE_API_V3_SIZE || !NIOH3_CORE_HAS_V3(a3) || NIOH3_CORE_HAS_V3(a2)) { puts("FAIL dormant: v3 table"); ++bad; }
        if (a4 || (get && get(0))) { puts("FAIL dormant: v5 / v0 must be refused"); ++bad; }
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
    if (dupe || duperev) {
        auto count = [&](const char* w) { int c = 0; for (size_t k = s.find(w); k != std::string::npos; k = s.find(w, k + 1)) ++c; return c; };
        char rootA[MAX_PATH * 2];
        snprintf(rootA, sizeof rootA, "single instance: active copy %ls\\Nioh3Engine.asi (pid", root.c_str());
        if (count("single instance: active copy") != 1 || count(rootA) != 1) { puts("FAIL dupe: not exactly one active line (the game-folder copy)"); ++bad; }
        if (count("] Loader: inert duplicate ") != 2) { printf("FAIL dupe: %d inert lines, want 2\n", count("] Loader: inert duplicate ")); ++bad; }
        for (auto* d : {L"scripts", L"update"}) {
            char w[MAX_PATH * 3];
            snprintf(w, sizeof w, "inert duplicate %ls\\%ls\\Nioh3Engine.asi: Nioh3Engine.asi already runs from %ls\\Nioh3Engine.asi", root.c_str(), d, root.c_str());
            if (count(w) != 1) { printf("FAIL dupe: missing '%s'\n", w); ++bad; }
            snprintf(w, sizeof w, "duplicate %ls\\Nioh3Engine.asi moved to Nioh3-old-asi-backup\\", d);
            if (count(w) != 1) { printf("FAIL dupe: missing '%s'\n", w); ++bad; }
        }
        if (count("Core API v4") != 1 || count("done: 19 of 20 modules loaded") != 1 || count("ColorFilters loaded + init (7)") != 1) {
            puts("FAIL dupe: a second loader ran (Core / modules twice)"); ++bad;
        }
        if (GetModuleHandleW(dcore.c_str())) { puts("FAIL dupe: an inert copy loaded its Core.dll"); ++bad; }
        if (GetFileAttributesW(dscr.c_str()) != INVALID_FILE_ATTRIBUTES || GetFileAttributesW(dupd.c_str()) != INVALID_FILE_ATTRIBUTES) { puts("FAIL dupe: copies not moved"); ++bad; }
        if (GetFileAttributesW((root + L"\\Nioh3Engine.asi").c_str()) == INVALID_FILE_ATTRIBUTES) { puts("FAIL dupe: the game-folder copy was moved"); ++bad; }
        WIN32_FIND_DATAW fd;
        HANDLE fh = FindFirstFileW((root + L"\\Nioh3-old-asi-backup\\*").c_str(), &fd);
        bool backed = false;
        if (fh != INVALID_HANDLE_VALUE) {
            do {
                if (fd.cFileName[0] == L'.') continue;
                const std::wstring b = root + L"\\Nioh3-old-asi-backup\\" + fd.cFileName;
                backed = GetFileAttributesW((b + L"\\scripts\\Nioh3Engine.asi").c_str()) != INVALID_FILE_ATTRIBUTES
                      && GetFileAttributesW((b + L"\\update\\Nioh3Engine.asi").c_str()) != INVALID_FILE_ATTRIBUTES;
            } while (!backed && FindNextFileW(fh, &fd));
            FindClose(fh);
        }
        if (!backed) { puts("FAIL dupe: copies not in Nioh3-old-asi-backup\\<time>\\"); ++bad; }
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts(dupe ? "loader_smoke dupe OK" : "loader_smoke dupe_rev OK");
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
                                 "done: 22 of 25 modules loaded (3 from manifests)"};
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
            "Needy needs Ghost, which is not installed",
            "Needy loaded from manifest + init (7)"};
        for (auto w : want_req)
            if (s.find(w) == std::string::npos) { printf("FAIL missing '%s'\n", w); ++bad; }
        if (s.find("Needy needs CamKi") != std::string::npos) { puts("FAIL a loaded requirement was reported"); ++bad; }
        // 2.0.28 (rule 13): Enemy AI and Boss Insert work with Training off; no built-in requirement is reported for them
        if (s.find("EnemyAI needs") != std::string::npos || s.find("BossInsert needs") != std::string::npos) { puts("FAIL Enemy AI / Boss Insert reported as needing Training"); ++bad; }
        // mod combos: one INFO line per combo whose two mods both loaded, none when the partner is off
        if (s.find("combo: Needy + CamKi: both on") == std::string::npos) { puts("FAIL missing the live combo line"); ++bad; }
        if (s.find("combo: Needy + Training") != std::string::npos) { puts("FAIL a combo with a mod that is off was logged"); ++bad; }
        // forward compatible: a key this loader does not know is logged and skipped; Needy still loads (checked above)
        if (s.find("Needy\\manifest.ini: line 7: unknown [Mod] key futurekey (ignored: not known to this version)") == std::string::npos) { puts("FAIL missing the ignored-key line"); ++bad; }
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
        if (sub && GetFileAttributesW((root + L"\\Nioh3BossInsert.asi").c_str()) != INVALID_FILE_ATTRIBUTES) { puts("FAIL older root copy not moved"); ++bad; }
        if (sub && GetFileAttributesW((root + L"\\Nioh3Weather.asi").c_str()) == INVALID_FILE_ATTRIBUTES) { puts("FAIL newer root copy was moved"); ++bad; }
        if (sub) DeleteFileW((root + L"\\Nioh3Weather.asi").c_str());
        if (sub) {
            const char* w[] = {"old Nioh3EngineFix.asi in update\\ moved to Nioh3-old-asi-backup\\",
                               "old Nioh3Training.asi in scripts\\ moved to Nioh3-old-asi-backup\\",
                               "EngineFix skipped: old Nioh3EngineFix.asi in the game folder; delete it",
                               "Training skipped this launch: its old Nioh3Training.asi was just moved out (the next launch loads the module)",
                               "old Nioh3BossInsert.asi in the game folder moved to Nioh3-old-asi-backup\\",
                               "BossInsert skipped this launch: its old Nioh3BossInsert.asi was just moved out",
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
            for (auto x : {"EngineFix loaded + init (7)", "Training loaded + init (7)", "BossInsert loaded + init (7)", "Weather loaded + init (7)"})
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
        // fixed order: EngineFix, then BossInsert, then Training, then CamKi
        if (s.find("ColorFilters loaded") > s.find("Diagnostics loaded")) { puts("FAIL ColorFilters order"); ++bad; }
        if (s.find("Diagnostics loaded") > s.find("FramePacing loaded")) { puts("FAIL Diagnostics order"); ++bad; }
        if (s.find("FramePacing loaded") > s.find("Streaming loaded")) { puts("FAIL FramePacing order"); ++bad; }
        if (s.find("Streaming loaded") > s.find("FpsShaders loaded")) { puts("FAIL Streaming order"); ++bad; }
        if (s.find("FpsShaders loaded") > s.find("EngineFix loaded")) { puts("FAIL FpsShaders order"); ++bad; }
        if (s.find("EngineFix loaded") > s.find("Training loaded")) { puts("FAIL order"); ++bad; }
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
        if (s.find("ArtsProficiency loaded") > s.find("Training loaded")) { puts("FAIL ArtsProficiency before Training"); ++bad; }
        // 2.0.28: TokoyamiWatch and PlayerLog are tools (Mods\Tools), not modules of the fixed list
        if (s.find("TokoyamiWatch") != std::string::npos) { puts("FAIL TokoyamiWatch is not in the module list any more"); ++bad; }
        if (s.find("PlayerLog") != std::string::npos) { puts("FAIL PlayerLog is not in the module list any more"); ++bad; }
        if (s.find("Training loaded") > s.find("CamKi loaded")) { puts("FAIL CamKi order"); ++bad; }
    }
    if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
    puts(dbl ? "loader_smoke dbl OK" : "loader_smoke OK");
    return 0;
}

// ---- "tools" (Core v4, tools/README-tools.md) ----
// Mods\Tools\Stubsvc (Tool=1) publishes "stubsvc" before any mod loads; Mods\Tools\NoFlag (no Tool=1) is refused; a manifest mod
// with Uses= loads; then this process plays a mod and the game: get / acquire / release (the tool's watcher logs refs), the ledger,
// the tick on the fake pump call (order, gate, fault), fight context.
static bool PutFile(const std::wstring& path, const char* text) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"wb") || !f) return false;
    fputs(text, f);
    fclose(f);
    return true;
}
typedef struct StubSvcT { uint32_t size, version; int (*twice)(int); } StubSvcT;
static int RunTools(const std::wstring& root, const std::wstring& log) {
    const std::wstring tools = root + L"\\Mods\\Tools", stubTool = root + L"\\stub_tool.dll", stubMod = root + L"\\Mods\\CamKi\\Nioh3CamKiProbe.dll";
    CreateDirectoryW(tools.c_str(), nullptr);
    CreateDirectoryW((tools + L"\\Stubsvc").c_str(), nullptr);
    CreateDirectoryW((tools + L"\\NoFlag").c_str(), nullptr);
    CreateDirectoryW((root + L"\\Mods\\Usery").c_str(), nullptr);
    CreateDirectoryW((root + L"\\Mods\\Stubsvc").c_str(), nullptr);  // 2.0.28: an older layout's Mods\<tool name> folder (Mods\TokoyamiWatch)
    if (!PutFile(tools + L"\\Stubsvc\\manifest.ini", "[Mod]\nName=Stubsvc\nDll=Nioh3Stubsvc.dll\nTool=1\n") ||
        !PutFile(tools + L"\\NoFlag\\manifest.ini", "[Mod]\nName=NoFlag\nDll=Nioh3Stubsvc.dll\n") ||
        !PutFile(root + L"\\Mods\\Usery\\manifest.ini", "[Mod]\nName=Usery\nDll=Usery.dll\nUses=Stubsvc, Combat\n") ||
        !PutFile(root + L"\\Mods\\Stubsvc\\manifest.ini", "[Mod]\nName=Stubsvc\nInternal=1\nDll=Usery.dll\n") ||
        !CopyFileW(stubTool.c_str(), (tools + L"\\Stubsvc\\Nioh3Stubsvc.dll").c_str(), FALSE) ||
        !CopyFileW(stubTool.c_str(), (tools + L"\\NoFlag\\Nioh3Stubsvc.dll").c_str(), FALSE) ||
        !CopyFileW(stubMod.c_str(), (root + L"\\Mods\\Usery\\Usery.dll").c_str(), FALSE)) { puts("FAIL tools staging"); return 1; }
    HMODULE h = LoadLibraryW((root + L"\\Nioh3Engine.asi").c_str());
    if (!h) { printf("FAIL load asi %lu\n", GetLastError()); return 1; }
    std::string s;
    for (int i = 0; i < 1200 && s.find("Loader: done:") == std::string::npos; ++i) { Sleep(50); s = ReadAll(log.c_str()); }
    int bad = 0;
    auto need = [&](const char* w) { if (s.find(w) == std::string::npos) { printf("FAIL tools: missing '%s'\n", w); ++bad; } };
    need("Core API v4");
    need("Core v4: services ready");
    need("service 'stubsvc' v1 (16 bytes) published by Stubsvc");
    need("StubTool: refs 0");
    need("StubTool: publish 1 watch 1");
    need("tool Stubsvc loaded + init (5)");
    need("Mods\\Tools\\NoFlag skipped: its manifest has no Tool=1");
    need("Usery loaded from manifest + init (7)");
    need("manifest Stubsvc in Mods\\Stubsvc skipped: Stubsvc is a tool now (Mods\\Tools); delete the old folder");
    const size_t tl = s.find("tool Stubsvc loaded"), cf = s.find("ColorFilters loaded");
    if (tl == std::string::npos || cf == std::string::npos || tl > cf) { puts("FAIL tools: the tool must load before the mods"); ++bad; }
    if (s.find("Stubsvc off") != std::string::npos || s.find("Stubsvc loaded from manifest") != std::string::npos) { puts("FAIL tools: tool treated as a mod"); ++bad; }
    HMODULE core = GetModuleHandleW(L"Core.dll");
    auto get = core ? (Nioh3Core_GetApi_t)GetProcAddress(core, "Nioh3Core_GetApi") : nullptr;
    const Nioh3CoreApi* a = get ? get(4) : nullptr;
    if (!NIOH3_CORE_HAS_V4(a)) { puts("FAIL tools: no v4 table"); printf("--- log ---\n%s", s.c_str()); return 1; }
    // registry
    uint32_t sz = 0;
    const StubSvcT* t = (const StubSvcT*)a->svc_get("stubsvc", 1, &sz);
    if (!t || sz != sizeof(StubSvcT) || t->version != 1 || t->twice(21) != 42) { puts("FAIL tools: svc_get"); ++bad; }
    if (a->svc_get("STUBSVC", 2, nullptr) || a->svc_get("combat", 1, nullptr)) { puts("FAIL tools: too new / absent must be NULL"); ++bad; }
    if (a->svc_publish("stubsvc", 1, t, sz, "Impostor") != 0) { puts("FAIL tools: second owner must be refused"); ++bad; }
    if (a->svc_get("stubsvc", 1, nullptr) != t) { puts("FAIL tools: first owner must keep the name"); ++bad; }
    if (a->svc_acquire("stubsvc", "Usery") != 1 || a->svc_acquire("stubsvc", "Usery") != 1 || a->svc_acquire("stubsvc", "BossRush") != 2 ||
        a->svc_refs("stubsvc") != 2 || a->svc_release("stubsvc", "Usery") != 1 || a->svc_release("stubsvc", "Usery") != 1 ||
        a->svc_release("stubsvc", "BossRush") != 0) { puts("FAIL tools: refs"); ++bad; }
    if (a->svc_acquire("combat", "BossRush") != 1 || a->svc_release("combat", "BossRush") != 0) { puts("FAIL tools: refs before publish"); ++bad; }
    // ledger
    static unsigned char site[32];
    const uintptr_t sa = (uintptr_t)site;
    if (a->hook_claim(sa, 5, "Combat") != 1 || a->hook_claim(sa, 5, "combat") != 1 || a->hook_claim(sa + 4, 2, "Training") != 0 ||
        a->hook_claim(sa + 5, 5, "Training") != 1 || !a->hook_owner(sa + 4) || strcmp(a->hook_owner(sa + 4), "Combat") ||
        strcmp(a->hook_owner(sa + 5), "Training") || a->hook_owner(sa + 10)) { puts("FAIL tools: hook ledger"); ++bad; }
    // tick on the fake pump call: point its E8 at FakeNativePump first (the "game")
    {
        DWORD old = 0;
        VirtualProtect(g_fake_pump, sizeof g_fake_pump, PAGE_EXECUTE_READWRITE, &old);
        *(int32_t*)(g_fake_pump + 1) = (int32_t)((intptr_t)&FakeNativePump - (intptr_t)(g_fake_pump + 5));
        VirtualProtect(g_fake_pump, sizeof g_fake_pump, old, &old);
        FlushInstructionCache(GetCurrentProcess(), g_fake_pump, sizeof g_fake_pump);
    }
    static volatile long gateOn = 1, gateOff = 0;
    static const char cA = 'a', cB = 'b', cC = 'c', cD = 'd';
    if (a->tick_state() != 0) { puts("FAIL tools: tick state before the first add"); ++bad; }
    const int hB = a->tick_add(10, TickA, (void*)&cB, &gateOn, "Zed");
    const int hA = a->tick_add(-5, TickA, (void*)&cA, nullptr, "Mid");
    const int hC = a->tick_add(10, TickA, (void*)&cC, nullptr, "Alpha");   // same order as B: owner name first
    const int hD = a->tick_add(0, TickA, (void*)&cD, &gateOff, "Gated");   // gate 0: skipped
    const int hF = a->tick_add(1, TickFault, nullptr, nullptr, "Faulty");
    if (!hA || !hB || !hC || !hD || !hF || a->tick_add(3, TickA, (void*)&cA, nullptr, "Mid") != hA) { puts("FAIL tools: tick_add handles"); ++bad; }
    for (int i = 0; i < 200 && a->tick_state() == 0; ++i) Sleep(25);
    if (a->tick_state() != 1) { printf("FAIL tools: tick state %d\n", a->tick_state()); ++bad; }
    const char* own = a->hook_owner((uintptr_t)g_fake_pump);
    if (!own || strcmp(own, "Core.Tick")) { puts("FAIL tools: the pump call must be owned by Core.Tick"); ++bad; }
    typedef uint64_t (*PumpT)(uint64_t, uint64_t, uint64_t, uint64_t);
    // read the site through volatile: Core rewrote it behind the compiler's back
    volatile const unsigned char* vs = g_fake_pump;
    auto dest = [&]() {
        int32_t rel;
        unsigned char b[4];
        for (int i = 0; i < 4; ++i) b[i] = vs[1 + i];
        memcpy(&rel, b, 4);
        return (PumpT)(g_fake_pump + 5 + rel);
    };
    if (vs[0] != 0xE8 || dest() == (PumpT)&FakeNativePump) { puts("FAIL tools: pump call not chained"); ++bad; }
    else {
        g_tick_trace[0] = 0;
        const uint64_t r = dest()(1, 2, 3, 4);
        if (r != 10 || g_pump_native_calls != 1 || strcmp(g_tick_trace, "acb")) { printf("FAIL tools: frame 1 r=%llu native=%ld trace '%s'\n", (unsigned long long)r, g_pump_native_calls, g_tick_trace); ++bad; }
        gateOff = 1; a->tick_remove(hC); g_tick_trace[0] = 0;
        dest()(0, 0, 0, 0);
        if (strcmp(g_tick_trace, "adb") || g_pump_native_calls != 2) { printf("FAIL tools: frame 2 trace '%s'\n", g_tick_trace); ++bad; }
        s = ReadAll(log.c_str());
        need("tick: first game-thread tick");
        need("tick: Faulty (handle 5) faulted");
        if (s.find("tick: Faulty (handle 5) faulted") != s.rfind("tick: Faulty (handle 5) faulted")) { puts("FAIL tools: the fault must be logged once"); ++bad; }
    }
    // fight context
    a->ctx_set("fight.token", 77);
    a->ctx_set("Session.Mode", 2);
    if (a->ctx_get("fight.token", -1) != 77 || a->ctx_get("session.mode", -1) != 2 || a->ctx_get("nope", -3) != -3) { puts("FAIL tools: ctx"); ++bad; }
    s = ReadAll(log.c_str());
    need("StubTool: refs 1");
    need("StubTool: refs 2");
    need("service 'stubsvc' from Impostor refused: Stubsvc already publishes it");
    need("refused, Combat already owns it");
    if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
    puts("loader_smoke tools OK");
    return 0;
}
