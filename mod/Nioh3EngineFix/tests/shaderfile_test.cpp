// shaderfile_test (#165259): ShaderFiles swap / keep / restore rules on a fake game folder (no game, no Steam).
// Build: cl /nologo /EHsc /std:c++17 /W4 /Febuild\shaderfile_test.exe tests\shaderfile_test.cpp src\shaderfile.cpp
#include "../../perf/shaderfile.h"

#include <windows.h>

#include <cstdio>
#include <string>

using namespace shaderfile;

static int g_fail = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } \
    } while (0)

static void Put(const std::wstring& p, const std::string& s) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD w = 0;
    WriteFile(f, s.data(), (DWORD)s.size(), &w, nullptr);
    CloseHandle(f);
}
static std::string Get(const std::wstring& p) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return "<none>";
    std::string s(GetFileSize(f, nullptr) + 1, '\0');
    DWORD r = 0;
    ReadFile(f, &s[0], (DWORD)s.size(), &r, nullptr);
    CloseHandle(f);
    s.resize(r);
    return s;
}
static bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
static std::string Sha(const std::wstring& dir, const std::string& s) {
    Put(dir + L"\\h.tmp", s);
    std::string h = FileSha(dir + L"\\h.tmp");
    DeleteFileW((dir + L"\\h.tmp").c_str());
    return h;
}
static void Wipe(const std::wstring& d) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            std::wstring n = fd.cFileName;
            if (n == L"." || n == L"..") continue;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) Wipe(d + L"\\" + n);
            else DeleteFileW((d + L"\\" + n).c_str());
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(d.c_str());
}
static size_t Count(const std::vector<Outcome>& r, Act a) {
    size_t n = 0;
    for (auto& o : r) n += o.act == a;
    return n;
}

// shaderfile_test.exe swap <gameDir> <name> <mod file>: EF's own startup swap on a fake folder, for the Restore Vanilla
// end-to-end test (release\tests\test_shaderfile_e2e.py). The game's current file is taken as the game's version.
static int SwapMode(int argc, wchar_t** argv) {
    if (argc != 5) return 2;
    char name[64] = {};
    WideCharToMultiByte(CP_UTF8, 0, argv[3], -1, name, (int)sizeof(name) - 1, nullptr, nullptr);
    const std::string base = FileSha(std::wstring(argv[2]) + L"\\shader_dx12\\" + argv[3]);
    const std::string mod = Get(argv[4]);
    const std::string ours = FileSha(argv[4]);
    Item it{name, base.c_str(), ours.c_str(), mod.data(), mod.size()};
    const auto r = Apply(argv[2], &it, 1, wcscmp(argv[1], L"swap") == 0);
    for (auto& o : r) printf("%s\n", o.line.c_str());
    return r.size() == 1 && (r[0].act == Act::Swapped || r[0].act == Act::Restored) ? 0 : 1;
}

int wmain(int argc, wchar_t** argv) {
    if (argc > 1) return SwapMode(argc, argv);
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring root = std::wstring(tmp) + L"shaderfile_test_" + std::to_wstring(GetCurrentProcessId());
    const std::wstring game = root + L"\\Nioh 3 (x86)";  // spaces + parens like Program Files (x86)
    CreateDirectoryW(root.c_str(), nullptr);
    CreateDirectoryW(game.c_str(), nullptr);
    CreateDirectoryW((game + L"\\shader_dx12").c_str(), nullptr);
    const std::string base = std::string("BASE-shader\0bytes", 17), ours = std::string("OURS-shader\0rewritten bytes", 27);
    const std::string hb = Sha(root, base), ho = Sha(root, ours);
    CHECK(hb.size() == 64 && hb != ho);
    // known vector: sha256("abc")
    CHECK(Sha(root, "abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const std::wstring gf = game + L"\\shader_dx12\\0x29ee0902.file";
    const std::wstring bak = game + L"\\Nioh3Mod_shader_dx12\\original\\0x29ee0902.file";
    const std::wstring tab = game + L"\\Nioh3Mod_shader_dx12\\shaders.txt";
    Item it{"0x29ee0902.file", hb.c_str(), ho.c_str(), ours.data(), ours.size()};

    // 1 game's own file -> swapped, original kept byte-exact, table written
    Put(gf, base);
    auto r = Apply(game, &it, 1, true);
    CHECK(Count(r, Act::Swapped) == 1);
    CHECK(Get(gf) == ours);
    CHECK(Get(bak) == base);
    CHECK(Get(tab).find("0x29ee0902.file " + hb + " " + ho + "\r\n") != std::string::npos);
    CHECK(!Exists(gf + L".nioh3-swap"));
    // 2 second launch -> nothing to do
    r = Apply(game, &it, 1, true);
    CHECK(Count(r, Act::AlreadyOurs) == 1 && Get(gf) == ours);
    // 3 Steam verify puts the original back -> swapped again, backup still exact
    Put(gf, base);
    r = Apply(game, &it, 1, true);
    CHECK(Count(r, Act::Swapped) == 1 && Get(gf) == ours && Get(bak) == base);
    // 4 game patch changes the file -> left alone, backup not overwritten
    Put(gf, "PATCHED-by-steam");
    r = Apply(game, &it, 1, true);
    CHECK(Count(r, Act::LeftUnknown) == 1 && Get(gf) == "PATCHED-by-steam" && Get(bak) == base);
    // 5 off with an unknown file -> left alone
    r = Apply(game, &it, 1, false);
    CHECK(Count(r, Act::LeftUnknown) == 1 && Get(gf) == "PATCHED-by-steam");
    // 6 off with our file -> original back byte-exact, backup removed
    Put(gf, ours);
    r = Apply(game, &it, 1, false);
    CHECK(Count(r, Act::Restored) == 1 && Get(gf) == base && !Exists(bak));
    // 7 off, game file already the game's -> nothing
    r = Apply(game, &it, 1, false);
    CHECK(Count(r, Act::AlreadyGame) == 1 && Get(gf) == base);
    // 8 off with our file but damaged backup -> refused, game file untouched
    Put(gf, ours);
    Put(bak, "damaged");
    r = Apply(game, &it, 1, false);
    CHECK(Count(r, Act::Failed) == 1 && Get(gf) == ours && Get(bak) == "damaged");
    // 9 on with a damaged backup and the game's file -> backup replaced by the real original, then swapped
    Put(gf, base);
    r = Apply(game, &it, 1, true);
    CHECK(Count(r, Act::Swapped) == 1 && Get(bak) == base && Get(gf) == ours);
    // 10 damaged embedded copy -> nothing changed
    Put(gf, base);
    const std::string bad = ours + "x";
    Item badIt{it.name, it.base, it.ours, bad.data(), bad.size()};
    r = Apply(game, &badIt, 1, true);
    CHECK(Count(r, Act::Failed) == 1 && Get(gf) == base);
    // 11 missing game file -> nothing
    DeleteFileW(gf.c_str());
    r = Apply(game, &it, 1, true);
    CHECK(Count(r, Act::Missing) == 1 && !Exists(gf));
    // 12 bad name refused, never written into the table
    Put(gf, base);
    Item evil{"..\\Nioh3.exe", hb.c_str(), ho.c_str(), ours.data(), ours.size()};
    r = Apply(game, &evil, 1, true);
    CHECK(Count(r, Act::Failed) == 1 && Get(tab).find("Nioh3.exe") == std::string::npos);
    // 13 read-only game file (cannot swap) -> game file unchanged, no temp left
    SetFileAttributesW(gf.c_str(), FILE_ATTRIBUTE_READONLY);
    r = Apply(game, &it, 1, true);
    CHECK(Count(r, Act::Failed) == 1 && Get(gf) == base && !Exists(gf + L".nioh3-swap"));
    SetFileAttributesW(gf.c_str(), FILE_ATTRIBUTE_NORMAL);

    for (auto& o : r) printf("  %s\n", o.line.c_str());
    Wipe(root);
    printf(g_fail ? "shaderfile_test: %d FAILED\n" : "shaderfile_test: ALL PASS%.0d\n", g_fail);
    return g_fail ? 1 : 0;
}
