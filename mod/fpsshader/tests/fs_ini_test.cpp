// fs_ini_test.cpp - Nioh3FpsShaders.dll's own settings: the shipped ini holds every key at its catalog default, and the rows it
// shows on EngineFix's pages read and write that ini. Not a game test. Built and run by ../build.bat (from mod/fpsshader).
#include <cstdio>
#include <cstring>
#include "../../common/catsec.h"
#include "../fs_catalog_gen.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

int main() {
    static_assert(ownercat::kRowN == 6);
    wchar_t shipped[MAX_PATH], tmp[MAX_PATH], ini[MAX_PATH];
    CHECK(GetFullPathNameW(L"Nioh3FpsShaders.ini", MAX_PATH, shipped, nullptr) != 0);
    GetTempPathW(MAX_PATH, tmp);
    swprintf(ini, MAX_PATH, L"%lsfs_ini_test_%lu.ini", tmp, GetCurrentProcessId());
    CHECK(CopyFileW(shipped, ini, FALSE));
    SetFileAttributesW(ini, FILE_ATTRIBUTE_NORMAL);
    char a[MAX_PATH];
    WideCharToMultiByte(CP_ACP, 0, ini, -1, a, MAX_PATH, nullptr, nullptr);
    CHECK(GetPrivateProfileIntW(L"Shaders", L"FileSwap", -9, ini) == 1);  // on, as in v2.0.27
    for (const auto& d : ownercat::kRows) {
        char v[MAX_PATH];
        GetPrivateProfileStringA(d.section, d.key, "?", v, MAX_PATH, a);
        CHECK(!strcmp(v, d.initial));
        CHECK(d.label[0] && d.help[0]);
    }
    catsec::Section s;
    s.Init(ownercat::kRows, ownercat::kRowN, ini);
    uint32_t n = 0;
    CHECK(s.Count(&n) == N3SEC_OK && n == 6);
    N3SectionRow r;
    CHECK(s.Row(0, &r, sizeof r) == N3SEC_OK && !strcmp(r.anchor, "ShaderSwap.Enabled") && !strcmp(r.label, "Enable custom shader swap") && !strcmp(r.value, "OFF"));
    CHECK(s.Row(4, &r, sizeof r) == N3SEC_OK && !strcmp(r.anchor, "ShaderHot.Enabled"));
    char note[96];
    CHECK(s.Change(1, 1, note, sizeof note) == N3SEC_OK);
    CHECK(GetPrivateProfileIntW(L"ShaderSwap", L"Enabled", -9, ini) == 1 && GetPrivateProfileIntW(L"ShaderHot", L"Enabled", -9, ini) == 0);
    CHECK(s.Row(0, &r, sizeof r) == N3SEC_OK && !strcmp(r.value, "ON  * restart to apply"));
    CHECK(s.Change(2, 1, note, sizeof note) != N3SEC_OK || s.Value("ShaderSwap", "Folder") == "Nioh3EngineFix_shaders");  // a path: edited in the ini only
    CHECK(s.Reset(note, sizeof note) == N3SEC_OK && GetPrivateProfileIntW(L"ShaderSwap", L"Enabled", -9, ini) == 0);
    CHECK(GetPrivateProfileIntW(L"Shaders", L"FileSwap", -9, ini) == 1);
    DeleteFileW(ini);
    std::printf(g_fail ? "fs_ini_test: %d FAILED\n" : "fs_ini_test: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
