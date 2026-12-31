// outfitbody_layout_test.cpp - Outfits > Body page file access (outfitbody.h) in both folder layouts, no game.
// The layout follows from the running exe's folder, so the test copies itself to <here>\obody_<layout>\Nioh3.exe and runs that.
//   cl /nologo /EHsc /std:c++17 /W4 /DUNICODE /D_UNICODE tests\outfitbody_layout_test.cpp && outfitbody_layout_test.exe
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>

#include "../outfits.h"
#include "../outfitbody.h"

static int g_fail = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            printf("FAIL line %d: %s\n", __LINE__, #c);                  \
            ++g_fail;                                                    \
        }                                                                \
    } while (0)

// one outfit that is On, no overrides baked, one mask row
static const char* kPlan =
    "v\t1\n"
    "region\thands\tHands\tArms\t00000005\n"
    "skin\tm\tAlice\t00000000\t00000000\t00000000\t00000000\n"
    "op\tm\t0\taaaa0001\t00000000\t00000000\n"
    "row\t0\taaaa0001\t00003ff0\t00003ff0\n";

static bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

static int Child(bool tidy) {
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const std::wstring game = std::wstring(exe).substr(0, std::wstring(exe).find_last_of(L'\\'));
    const std::wstring ours = tidy ? game + L"\\Nioh3Engine" : game, skin = ours + L"\\shrine-skins\\m";
    CreateDirectoryW((ours + L"\\shrine-skins").c_str(), nullptr);
    CreateDirectoryW(skin.c_str(), nullptr);
    CHECK(outfitbody::WriteFileAtomic(ours + L"\\shrine-outfit-body.tsv", kPlan));
    CHECK(outfitbody::WriteFileAtomic(skin + L"\\skin.json", "{\"slug\":\"m\",\"bodyHide\":0,\"bodyShow\":5}"));
    // the status file is found in the Mods folder of this layout; without it the game shows no outfit
    outfitbody::Load();
    CHECK(!outfitbody::g_planOk && outfitbody::g_hidden[0]);
    const std::wstring over = ours + L"\\Mods\\Outfits\\overlay";
    CreateDirectoryW((ours + L"\\Mods").c_str(), nullptr);
    CreateDirectoryW((ours + L"\\Mods\\Outfits").c_str(), nullptr);
    CreateDirectoryW(over.c_str(), nullptr);
    CHECK(outfitbody::WriteFileAtomic(over + L"\\overlay-status.txt", "active\tpackage\t5\tx\nactive\tmasks\t3\tx\n"));
    outfitbody::Load();
    DeleteFileW((over + L"\\overlay-status.txt").c_str());  // the next run starts without it
    CHECK(!outfitbody::g_hidden[0]);
    CHECK(outfitbody::g_planOk && outfitbody::g_plan.nSkins == 1);
    CHECK(outfitbody::g_plan.skin[0].show == 5 && outfitbody::g_plan.skin[0].hide == 0);  // skin.json beats the plan's baked value
    outfitbody::SetRegion(0, false);  // off = hidden
    uint32_t h = 0, s = 0;
    CHECK(outfitbody::ReadOverrides(outfits::ReadSmallFile(skin + L"\\skin.json"), h, s) && h == 5 && s == 0);
    CHECK(outfits::g_pending == 1);
    if (tidy) CHECK(!Exists(game + L"\\shrine-skins") && !Exists(game + L"\\shrine-outfit-body.tsv"));
    return g_fail ? 1 : 0;
}

static void Run(bool tidy) {
    wchar_t self[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    const std::wstring here = std::wstring(self).substr(0, std::wstring(self).find_last_of(L'\\'));
    const std::wstring game = here + (tidy ? L"\\obody_tidy" : L"\\obody_classic"), exe = game + L"\\Nioh3.exe";
    CreateDirectoryW(game.c_str(), nullptr);
    if (tidy) {
        CreateDirectoryW((game + L"\\Nioh3Engine").c_str(), nullptr);
        CHECK(outfitbody::WriteFileAtomic(game + L"\\Nioh3Engine\\Nioh3Engine.ini", "[Mods]\r\n"));
    }
    CHECK(CopyFileW(self, exe.c_str(), FALSE));
    std::wstring cmd = L"\"" + exe + L"\" " + (tidy ? L"tidy" : L"classic");
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi);
    CHECK(ok);
    if (!ok) return;
    DWORD rc = 1;
    CHECK(WaitForSingleObject(pi.hProcess, 30000) == WAIT_OBJECT_0);
    GetExitCodeProcess(pi.hProcess, &rc);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CHECK(rc == 0);
}

int main(int argc, char** argv) {
    if (argc > 1) return Child(!strcmp(argv[1], "tidy"));
    Run(false);
    Run(true);
    printf("outfitbody_layout_test: %s\n", g_fail ? "FAIL" : "all ok (classic + tidy)");
    return g_fail ? 1 : 0;
}
