// B4 save discipline (audit M1 / G4 A4 / LS C2 #2): the shared catalog store (mod/settings/store.h, used by EngineFix's
// catalog rows and Boss Rematch's Settings page) writes a row once per in-game edit, never again from a stale copy.
// Offline, a temp ini only.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <string>
#include <vector>
#include "../../settings/store.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

using setting_ui::Apply;
using setting_ui::Def;
using setting_ui::Kind;
static const Def kDefs[] = {
    {"General", "X", "X", "0", Kind::Choice, 0, 0, 0, "0|1|2|3", Apply::NextLaunch, "", -1, 0, false, ""},
    {"General", "Y", "Y", "0", Kind::Choice, 0, 0, 0, "0|1|2|3", Apply::NextLaunch, "", -1, 0, false, ""},
    {"General", "Path", "Path", "", Kind::Manual, 0, 0, 0, "", Apply::NextLaunch, "", -1, 0, false, ""},
};
constexpr size_t kN = sizeof(kDefs) / sizeof(kDefs[0]);

struct Ini {
    std::wstring path;
    Ini() {
        wchar_t dir[MAX_PATH];
        GetTempPathW(MAX_PATH, dir);
        path = std::wstring(dir) + L"n3_settings_store_test.ini";
        DeleteFileW(path.c_str());
    }
    ~Ini() { DeleteFileW(path.c_str()); }
    void Set(const wchar_t* k, const wchar_t* v) const { WritePrivateProfileStringW(L"General", k, v, path.c_str()); }
    std::wstring Get(const wchar_t* k) const {
        wchar_t b[64];
        GetPrivateProfileStringW(L"General", k, L"<none>", b, 64, path.c_str());
        return b;
    }
};

// Save the way the games do: every emitted (section, key, value) goes to the file.
static int SaveTo(setting_ui::Store<kN>& st, const Ini& ini) {
    int n = 0;
    st.Save(kDefs, [&](const wchar_t* s, const wchar_t* k, const std::wstring& v) {
        WritePrivateProfileStringW(s, k, v.c_str(), ini.path.c_str());
        ++n;
    });
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini.path.c_str());
    return n;
}

int main() {
    // The audit's case: X edited in game earlier this session and saved; Mod Forge then edits X while the game runs;
    // the player changes Y in game. The save must write Y only and keep Forge's X.
    {
        Ini ini;
        ini.Set(L"X", L"0");
        ini.Set(L"Y", L"0");
        setting_ui::Store<kN> st;
        st.Load(kDefs, ini.path.c_str());  // Boss Rematch loads once (UiSettingsPrepare)
        CHECK(st.Change(kDefs, 0, 1) && st.values[0].text == "1");
        CHECK(SaveTo(st, ini) == 1 && ini.Get(L"X") == L"1");
        CHECK(st.values[0].changed);  // the menu still marks it "changed, restart to apply"
        ini.Set(L"X", L"3");          // Mod Forge, game running
        CHECK(st.Change(kDefs, 1, 1));
        CHECK(SaveTo(st, ini) == 1);
        CHECK(ini.Get(L"X") == L"3");  // X preserved
        CHECK(ini.Get(L"Y") == L"1");  // Y saved
        // Nothing new edited: a save writes nothing.
        CHECK(SaveTo(st, ini) == 0 && ini.Get(L"X") == L"3");
        // Reload takes in Forge's X (the menu shows it; a later edit steps from it).
        CHECK(st.Reload(kDefs, ini.path.c_str()) == 1 && st.values[0].text == "3");
        CHECK(st.Change(kDefs, 0, -1) && st.values[0].text == "2");
        CHECK(SaveTo(st, ini) == 1 && ini.Get(L"X") == L"2");
    }
    // An edit back to the value saved earlier is still the player's change: it is written.
    {
        Ini ini;
        ini.Set(L"X", L"0");
        setting_ui::Store<kN> st;
        st.Load(kDefs, ini.path.c_str());
        st.Change(kDefs, 0, 1);
        SaveTo(st, ini);           // X = 1
        ini.Set(L"X", L"3");       // Forge
        st.Change(kDefs, 0, 1);    // 2
        st.Change(kDefs, 0, -1);   // back to 1
        CHECK(SaveTo(st, ini) == 1 && ini.Get(L"X") == L"1");
    }
    // Direct assignment (menu "reset page" sets text + changed) is written once, then not again.
    {
        Ini ini;
        ini.Set(L"Y", L"2");
        setting_ui::Store<kN> st;
        st.Load(kDefs, ini.path.c_str());
        st.values[1].text = "0";
        st.values[1].changed = true;
        CHECK(SaveTo(st, ini) == 1 && ini.Get(L"Y") == L"0");
        ini.Set(L"Y", L"3");  // Forge
        CHECK(SaveTo(st, ini) == 0 && ini.Get(L"Y") == L"3");
    }
    // Reload keeps an unsaved in-game edit; Manual rows are never written.
    {
        Ini ini;
        ini.Set(L"X", L"0");
        ini.Set(L"Path", L"C:\\keep");
        setting_ui::Store<kN> st;
        st.Load(kDefs, ini.path.c_str());
        st.Change(kDefs, 0, 1);
        ini.Set(L"X", L"3");
        st.Reload(kDefs, ini.path.c_str());
        CHECK(st.values[0].text == "1" && st.Unsaved(0));
        st.values[2].text = "C:\\other";
        st.values[2].changed = true;
        CHECK(SaveTo(st, ini) == 1 && ini.Get(L"X") == L"1" && ini.Get(L"Path") == L"C:\\keep");
    }
    // A live reload that sets {value, false} (EngineFix Shrine reload) leaves nothing to write.
    {
        Ini ini;
        setting_ui::Store<kN> st;
        st.Load(kDefs, ini.path.c_str());
        st.Change(kDefs, 0, 1);
        st.values[0] = {"2", false};
        CHECK(SaveTo(st, ini) == 0);
    }
    if (g_fail) { std::printf("settings_store_test: %d failure(s)\n", g_fail); return 1; }
    std::printf("settings_store_test: PASS (rows written once per edit; Forge edits kept)\n");
    return 0;
}
