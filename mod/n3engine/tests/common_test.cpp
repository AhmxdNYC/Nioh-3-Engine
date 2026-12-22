#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <wchar.h>
#include <string.h>
#include "../src/hookreg.h"
#include "../src/sigscan.h"
#include "../../shared/n3modlist.h"
#include "../../shared/n3modules.h"

int main() {
    std::vector<int> v;
    assert(sig_parse("48 8B ?? 05", v) && v.size() == 4 && v[2] == -1 && v[3] == 5);
    assert(sig_parse("488B?05", v) && v.size() == 4);
    assert(!sig_parse("?? 48", v));  // leading wildcard rejected
    assert(!sig_parse("4G", v) && !sig_parse("", v) && !sig_parse("4", v));
    const uint8_t buf[] = {0, 0x48, 0x8B, 0x11, 0x06, 0x48, 0x8B, 0x22, 0x05, 9};
    sig_parse("48 8B ?? 05", v);
    assert(sig_find(buf, sizeof buf, v) == buf + 5);
    assert(sig_find(buf, 3, v) == nullptr);

    HookRegistry r;
    int a, b, c;
    void* out[4];
    assert(r.add(0x10, 5, &a, "Training") == 0);
    assert(r.add(0x10, 1, &b, "EngineFix") == 0);
    assert(r.add(0x10, 5, &c, "BossRematch") == 0);
    assert(r.add(0x10, 9, &a, "x") == -2 && r.add(0, 1, &a, "x") == -1);
    assert(r.list(0x10, out, 4) == 3 && out[0] == &b && out[1] == &c && out[2] == &a);
    assert(r.list(0x20, out, 4) == 0);

    // #163962: a module's layout-1 root .asi name (its leftover copy makes the loader skip the module)
    assert(legacy_asi_name(L"Mods\\Training\\Nioh3Training.dll") == L"Nioh3Training.asi");
    assert(legacy_asi_name(L"Performance/EngineFix/Nioh3EngineFix.dll") == L"Nioh3EngineFix.asi");
    assert(legacy_asi_name(L"Nioh3X") == L"Nioh3X.asi");
    for (auto& m : kMods) assert(legacy_asi_name(m.rel).size() > 4);
    // sibling lookup: kernel32.dll is loaded (layout-2 style .dll name); a missing module falls back to the caller's dir
    wchar_t w[MAX_PATH * 2];
    assert(N3ModW(L"kernel32") != NULL && N3ModW(L"Nioh3NoSuchMod") == NULL);
    assert(N3ModDirW(L"kernel32", w, MAX_PATH * 2) > 0 && w[wcslen(w) - 1] == L'\\');
    assert(N3ModIniW(L"kernel32", L"C:\\x", w, MAX_PATH * 2) && wcsstr(w, L"\\kernel32.ini") && !wcsstr(w, L"C:\\x"));
    assert(N3ModIniW(L"Nioh3NoSuchMod", L"C:\\x", w, MAX_PATH * 2) && wcscmp(w, L"C:\\x\\Nioh3NoSuchMod.ini") == 0);
    assert(N3ModIniW(L"Nioh3NoSuchMod", L"C:\\x\\", w, MAX_PATH * 2) && wcscmp(w, L"C:\\x\\Nioh3NoSuchMod.ini") == 0);
    assert(!N3ModIniW(L"Nioh3NoSuchMod", L"C:\\x", w, 8));
    char na[MAX_PATH * 2];
    assert(N3ModIniA("Nioh3NoSuchMod", "D:\\g", na, sizeof na) && strcmp(na, "D:\\g\\Nioh3NoSuchMod.ini") == 0);
    // #163438: a module's own file (log, player log) is in its folder when loaded, the fallback dir otherwise
    assert(N3ModFileW(L"kernel32", L"kernel32.log", L"C:\\x", w, MAX_PATH * 2) && wcsstr(w, L"\\kernel32.log") && !wcsstr(w, L"C:\\x"));
    assert(N3ModFileW(L"Nioh3NoSuchMod", L"Nioh3NoSuchMod.log", L"C:\\x", w, MAX_PATH * 2) && wcscmp(w, L"C:\\x\\Nioh3NoSuchMod.log") == 0);
    assert(N3ModFileW(L"Nioh3NoSuchMod", L"Nioh3PlayerLog.txt", L"C:\\x\\", w, MAX_PATH * 2) && wcscmp(w, L"C:\\x\\Nioh3PlayerLog.txt") == 0);
    assert(!N3ModFileW(L"Nioh3NoSuchMod", L"Nioh3NoSuchMod.log", L"C:\\x", w, 8));
    puts("common_test OK");
    return 0;
}
