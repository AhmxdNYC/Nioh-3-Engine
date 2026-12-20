// report #303: single-instance rules for Nioh3Engine.asi (mod/shared/single_instance_calc.h).
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include "../../shared/single_instance_calc.h"

using namespace n3single;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static long Inc(volatile long* p) { return ++*p; }
static long Cas(volatile long* p, long v, long cmp) { const long old = *p; if (old == cmp) *p = v; return old; }

static const wchar_t* kExe = L"F:\\Games\\Nioh_3\\Nioh3.exe";
static const wchar_t* kRoot = L"F:\\Games\\Nioh_3\\Nioh3Engine.asi";
static const wchar_t* kScr = L"F:\\Games\\Nioh_3\\scripts\\Nioh3Engine.asi";
static const wchar_t* kUpd = L"F:\\Games\\Nioh_3\\update\\Nioh3Engine.asi";

static Reg Load(Table& t, const wchar_t* p, bool rootOnDisk = true) { return Register(t, p, InGameRoot(p, kExe), rootOnDisk, Inc, Cas); }
static int Actives(const Reg* r, int n) { int a = 0; for (int i = 0; i < n; ++i) a += r[i].active; return a; }

int main() {
    // paths
    CHECK(InGameRoot(kRoot, kExe));
    CHECK(InGameRoot(L"f:\\games\\NIOH_3\\nioh3engine.asi", kExe));  // case-insensitive
    CHECK(!InGameRoot(kScr, kExe));
    CHECK(!InGameRoot(kUpd, kExe));
    CHECK(!InGameRoot(L"F:\\Games\\Nioh_3x\\Nioh3Engine.asi", kExe));
    CHECK(!InGameRoot(L"Nioh3Engine.asi", kExe));
    CHECK(!InGameRoot(nullptr, kExe));
    CHECK(RelUnder(kScr, kExe) && wcscmp(RelUnder(kScr, kExe), L"scripts\\Nioh3Engine.asi") == 0);
    CHECK(RelUnder(kRoot, kExe) && wcscmp(RelUnder(kRoot, kExe), L"Nioh3Engine.asi") == 0);
    CHECK(!RelUnder(L"C:\\Other\\Nioh3Engine.asi", kExe));
    CHECK(!RelUnder(L"F:\\Games\\Nioh_3\\", kExe));
    {
        wchar_t n[64];
        TableName(3528, n, 64);
        CHECK(wcscmp(n, L"Local\\Nioh3Engine.Loader.3528") == 0);
    }
    // claim rule: outside the game folder never claims while the game-folder copy exists
    CHECK(MayClaim(true, true) && MayClaim(true, false) && MayClaim(false, false) && !MayClaim(false, true));

    {  // report #303 as the ASI loader did it: game folder, then scripts\, then update\ -> 1 active, 2 inert
        Table t{};
        Reg r[3] = {Load(t, kRoot), Load(t, kScr), Load(t, kUpd)};
        CHECK(r[0].active && !r[1].active && !r[2].active);
        CHECK(r[1].owner == 0 && r[2].owner == 0 && r[0].owner == 0);
        CHECK(t.count == 3 && t.owner == 1 && t.magic == kMagic && t.size == sizeof(Table));
        CHECK(wcscmp(t.path[0], kRoot) == 0 && wcscmp(t.path[1], kScr) == 0 && wcscmp(t.path[2], kUpd) == 0);
    }
    {  // reversed order (update\ and scripts\ first): the game-folder copy still wins; the early ones never claim
        Table t{};
        Reg r[3] = {Load(t, kUpd), Load(t, kScr), Load(t, kRoot)};
        CHECK(!r[0].active && !r[1].active && r[2].active);
        CHECK(r[0].owner == -1 && r[1].owner == -1);  // owner not known yet when they loaded
        CHECK(t.owner == 3);
    }
    {  // only a scripts\ copy (no game-folder copy): it runs, as before
        Table t{};
        Reg a = Load(t, kScr, false);
        CHECK(a.active);
        Reg b = Load(t, kUpd, false);  // a second one outside: first wins
        CHECK(!b.active && b.owner == 0);
    }
    {  // two copies in the game folder under different names: first wins
        Table t{};
        Reg a = Load(t, kRoot), b = Load(t, L"F:\\Games\\Nioh_3\\Nioh3Engine - Copy.asi");
        CHECK(a.active && !b.active && b.owner == 0);
    }
    {  // a full table: the paths past kMaxCopies are not kept, but exactly one copy is active
        Table t{};
        Reg r[kMaxCopies + 3];
        for (int i = 0; i < kMaxCopies + 2; ++i) r[i] = Load(t, kScr);
        r[kMaxCopies + 2] = Load(t, kRoot);
        CHECK(Actives(r, kMaxCopies + 3) == 1 && r[kMaxCopies + 2].active && r[kMaxCopies + 2].slot == -1);
        CHECK(t.owner == kMaxCopies + 1);
        Table u{};
        for (int i = 0; i < kMaxCopies; ++i) Load(u, kScr, false);  // no game-folder copy: slot 0 claims
        Reg late = Load(u, kScr, false);  // slot -1, no game-folder copy, but slot 0 claimed already
        CHECK(!late.active && late.slot == -1 && late.owner == 0);
    }
    {  // over-long path is cut, never overflows
        Table t{};
        std::wstring longp = L"F:\\Games\\Nioh_3\\" + std::wstring(400, L'a') + L".asi";
        Reg a = Load(t, longp.c_str());
        CHECK(a.slot == 0 && wcslen(t.path[0]) == (size_t)kPathLen - 1);
    }
    {  // the log line
        char b[512];
        InertLine(b, sizeof b, "F:\\G\\scripts\\Nioh3Engine.asi", "F:\\G\\Nioh3Engine.asi", "F:\\G\\Nioh3Engine.asi");
        CHECK(strstr(b, "inert duplicate F:\\G\\scripts\\Nioh3Engine.asi: Nioh3Engine.asi already runs from F:\\G\\Nioh3Engine.asi") == b);
        CHECK(strstr(b, "no Core, no mods, no hooks") != nullptr);
        InertLine(b, sizeof b, "X", "", "F:\\G\\Nioh3Engine.asi");
        CHECK(strstr(b, "already runs from F:\\G\\Nioh3Engine.asi") != nullptr);
        InertLine(b, sizeof b, "X", nullptr, nullptr);
        CHECK(strstr(b, "already runs from another copy") != nullptr);
        char tiny[16];
        InertLine(tiny, sizeof tiny, "X", "Y", "Z");
        CHECK(strlen(tiny) == 15);
    }
    {  // move-aside: only by the game-folder copy, only below the game folder, never itself or a backup
        CHECK(MoveAside(kScr, kRoot, kExe, true));
        CHECK(MoveAside(kUpd, kRoot, kExe, true));
        CHECK(MoveAside(L"F:\\Games\\Nioh_3\\Nioh3Engine - Copy.asi", kRoot, kExe, true));
        CHECK(!MoveAside(kScr, kRoot, kExe, false));
        CHECK(!MoveAside(kRoot, kRoot, kExe, true));
        CHECK(!MoveAside(L"f:\\games\\nioh_3\\NIOH3ENGINE.ASI", kRoot, kExe, true));
        CHECK(!MoveAside(L"C:\\Elsewhere\\Nioh3Engine.asi", kRoot, kExe, true));
        CHECK(!MoveAside(L"F:\\Games\\Nioh_3\\Nioh3-old-asi-backup\\20261220-010101\\scripts\\Nioh3Engine.asi", kRoot, kExe, true));
        CHECK(!MoveAside(L"", kRoot, kExe, true));
        CHECK(wcscmp(DupDir(0), L"update\\") == 0 && wcscmp(DupDir(1), L"scripts\\") == 0 && wcscmp(DupDir(2), L"plugins\\") == 0);
        CHECK(wcscmp(DupDir(3), L"") == 0);
    }
    if (g_fail) { printf("single_instance_test: %d FAIL\n", g_fail); return 1; }
    puts("single_instance_test OK");
    return 0;
}
