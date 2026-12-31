// ---- save (background thread: WritePrivateProfileString rewrites the file per key; Nioh3Menu.ini only) ------------------------------------
#include "../../../common/save_diff_calc.h"
struct SaveJob {
    std::wstring ini;                   // Nioh3Menu.ini
    std::vector<std::wstring> entries;  // section, key, value triples
};
volatile LONG g_saveState = 0;  // 0 idle, 1 running, 2 ok, 3 failed
volatile LONG g_saveErr = 0;
ULONGLONG g_saveShownAt = 0;
bool g_saveWatch = false;  // a save is on its way and nobody has seen how it ended

DWORD SaveRun(SaveJob* job) {  // one try; 0 or the first error
    DWORD err = 0;
    size_t ok = 0, same = 0;
    // B4 (audit M1): re-read the file right before writing. A key that already holds the value is left alone, so the
    // file is not rewritten for nothing and a value another writer (Mod Forge) put there in the meantime is never touched.
    const std::wstring& ini = job->ini;
    if (ini.empty()) err = job->entries.empty() ? 0 : ERROR_PATH_NOT_FOUND;  // an empty name would mean WIN.INI
    else {
        if (!job->entries.empty()) N3Menu_MakeFolder(ini.c_str());
        GetPrivateProfileStringW(nullptr, nullptr, nullptr, nullptr, 0, ini.c_str());  // drop any cached profile view
    }
    for (size_t i = 0; !ini.empty() && i + 2 < job->entries.size(); i += 3) {
        wchar_t cur[1024];
        const wchar_t kAbsent[] = L"\x01absent\x01";
        GetPrivateProfileStringW(job->entries[i].c_str(), job->entries[i + 1].c_str(), kAbsent, cur, 1024, ini.c_str());
        if (job->entries[i + 2] == cur) { ++same; continue; }
        if (WritePrivateProfileStringW(job->entries[i].c_str(), job->entries[i + 1].c_str(), job->entries[i + 2].c_str(),
                                       ini.c_str()))
            ++ok;
        else if (!err)
            err = GetLastError();
    }
    if (!ini.empty()) WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini.c_str());  // flush the profile cache
    if (err) MLOG("save: %zu of %zu keys written, first error %lu", ok, job->entries.size() / 3, err);
    else MLOG("save: %zu keys written to the ini (%zu already held that value)", ok, same);
    g_saveErr = (LONG)err;
    return err;
}
std::vector<std::wstring> g_saveLeft;  // what a failed save could not write: SaveThread sets it before state 3, StartSave takes it
DWORD WINAPI SaveThread(LPVOID p) {
    SaveJob* job = static_cast<SaveJob*>(p);
    DWORD err = SaveRun(job);
    for (int i = 1; err && i < savediff::kSaveTries; ++i) {  // keys already written are left alone
        Sleep(savediff::kSavePauseMs);
        err = SaveRun(job);
    }
    if (err) g_saveLeft.swap(job->entries);
    InterlockedExchange(&g_saveState, err ? 3 : 2);
    delete job;
    return 0;
}

// ---- B4 save discipline (audit M1): write only what the player changed ------------------------------------------------
// SaveCollect lists every key the menu can save, from in-memory state. The baseline is that list as it stood when the menu
// was last idle and clean (refreshed about once a second while the menu is closed with no unsaved change) or when the
// last save ran. StartSave writes only the keys whose value moved since (savediff::Pick), so a key the player never
// touched in game keeps whatever Mod Forge or a hand edit put in the file while the game runs: no more boot-time
// (g_boot*) values written over a newer edit.
std::vector<std::wstring> g_saveBase;
bool g_saveBaseValid = false;
ULONGLONG g_saveBaseTick = 0;

void SaveCollect(std::vector<std::wstring>& out) {
    auto add = [&](const wchar_t* sec, const wchar_t* key, const std::wstring& val) {
        out.push_back(sec);
        out.push_back(key);
        out.push_back(val);
    };
    auto b = [](bool v) { return std::wstring(v ? L"1" : L"0"); };
    osd::OverlaySettings& o = osd::Overlay();
    if (o.offUser) {
        add(L"Overlay", L"OffsetX", std::to_wstring(o.offX));
        add(L"Overlay", L"OffsetY", std::to_wstring(o.offY));
    }
    add(L"Overlay", L"FpsCounter", b(o.fpsCounter != 0));
    add(L"Menu", L"PauseHint", std::to_wstring(g_cfg.pauseHint));
    add(L"Menu", L"FreezeGame", b(g_cfg.freezeGame != 0));
    add(L"Menu", L"PanelWidth", std::to_wstring(std::clamp(g_cfg.panelCols, 58, 104)));
    add(L"Menu", L"PanelDock", g_cfg.panelDock == 1 ? L"Left" : g_cfg.panelDock == 2 ? L"Center" : L"Right");
    add(L"Menu", L"PanelOffsetX", std::to_wstring(std::clamp(g_cfg.panelPosX, -100, 100)));
    add(L"Menu", L"PanelOffsetY", std::to_wstring(std::clamp(g_cfg.panelPosY, 0, 100)));
    add(L"Menu", L"Look", g_cfg.look ? L"Classic" : L"New");
    add(L"Menu", L"LookHeight", std::to_wstring(std::clamp(g_cfg.lookHeightPct, 50, 96)));
    add(L"Menu", L"LookOffsetY", std::to_wstring(std::clamp(g_cfg.lookPosY, 0, 100)));
    add(L"Menu", L"PanelHeight", std::to_wstring(std::clamp(g_cfg.panelHeightPct, 50, 90)));
    {
        auto w = [](const std::string& s) {
            std::wstring o(s.size() + 1, L'\0');
            o.resize((size_t)std::max(0, MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, o.data(), (int)o.size()) - 1));
            return o;
        };
        add(L"Menu", L"TabOrder", w(g_cfg.tabOrder));
        add(L"Menu", L"TabHidden", w(g_cfg.tabHidden));
        add(L"Menu", L"RememberPosition", g_cfg.rememberPos ? L"1" : L"0");
    }
    add(L"Overlay", L"FrameTime", b(o.frameTime != 0));
    add(L"Overlay", L"SpeedFactor", b(o.speed != 0));
    {
        wchar_t w[32];
        swprintf(w, 32, L"%hs", osd::PositionName(o.pos));
        add(L"Overlay", L"Position", w);
        swprintf(w, 32, L"%.1f", o.scale);
        add(L"Overlay", L"Scale", w);
    }
}

std::vector<std::wstring> SaveCollectNow() {
    std::vector<std::wstring> v;
    v.reserve(300);
    SaveCollect(v);
    return v;
}

void SaveBaseCapture() {
    g_saveBase = SaveCollectNow();
    g_saveBaseValid = true;
    g_saveBaseTick = GetTickCount64();
}

// Present thread, every frame (ProcessShrineReload): keep the baseline current while nothing is being edited.
void SaveBaseTick() {
    if (g_saveState == 3 && !g_saveLeft.empty()) g_dirty = true;  // still unsaved: closing the menu tries again
    if (g_open || g_dirty || g_saveState == 1) return;
    const ULONGLONG now = GetTickCount64();
    if (g_saveBaseValid && now - g_saveBaseTick < 1000) return;
    SaveBaseCapture();
}

// The save as the player sees it: the menu's own, then the sections' (each writes its own rows).
LONG SaveState() {
    if (g_saveState != 2) return g_saveState;
    uint32_t err = 0;
    const uint32_t s = secs::SaveNow(&err);
    if (s == N3SEC_SAVE_FAILED) g_saveErr = (LONG)err;
    return s == N3SEC_SAVE_RUNNING ? 1 : s == N3SEC_SAVE_FAILED ? 3 : 2;
}

// Present thread, every frame: most saves run as the menu closes, so its footer cannot say that one failed. The game view does.
void SaveFailTick() {
    if (!g_saveWatch) return;
    const LONG s = SaveState();
    if (s == 1) return;
    g_saveWatch = false;
    if (s != 3 || g_open) return;  // open: the footer says it
    char b[128];
    snprintf(b, sizeof b, "Some settings could not be saved (error %ld). Is the game folder write-protected?", (long)g_saveErr);
    SetCoverNoticeEx(b, RGB(255, 170, 60), 10000);
}

void StartSave() {
    secs::SaveAll();
    g_saveWatch = true;
    if (g_saveState == 1) return;
    SaveJob* job = new (std::nothrow) SaveJob;
    if (!job) return;
    job->ini = g_menuIni;
    const std::vector<std::wstring> now = SaveCollectNow();
    job->entries = savediff::Pick(g_saveBase, g_saveBaseValid, now, nullptr, 0);
    const size_t menuKeys = job->entries.size() / 3;
    auto add = [&](const wchar_t* sec, const wchar_t* key, const std::wstring& val) {
        job->entries.push_back(sec);
        job->entries.push_back(key);
        job->entries.push_back(val);
    };
    // Catalog rows: only the ones edited since the last save. Store::Save clears their edited flag (store.h), so a row
    // edited once is not written again over a later Mod Forge edit.
    g_configValues.Save(kConfigSettings, add);
    savediff::AddUnsaved(job->entries, g_saveLeft);
    g_saveLeft.clear();
    InterlockedExchange(&g_saveState, 1);
    g_saveShownAt = 0;
    MLOG("save: writing %zu changed keys (%zu menu, %zu catalog; %zu checked)", job->entries.size() / 3, menuKeys,
         job->entries.size() / 3 - menuKeys, now.size() / 3);
    for (size_t i = 0; i + 2 < job->entries.size() && i < 3 * 24; i += 3)
        MLOG("save:   [%ls] %ls = %ls", job->entries[i].c_str(), job->entries[i + 1].c_str(), job->entries[i + 2].c_str());
    g_saveBase = now;  // what is in memory now is the new reference: the next save writes only what moves after this
    g_saveBaseValid = true;
    g_saveBaseTick = GetTickCount64();
    if (HANDLE h = CreateThread(nullptr, 0, SaveThread, job, 0, nullptr)) {
        CloseHandle(h);
        g_dirty = false;
        InterlockedExchange(&g_shrineResyncBaseline, 1);
    } else {
        MLOG("save: CreateThread failed (%lu)", GetLastError());
        g_saveErr = (LONG)GetLastError();
        g_saveLeft.swap(job->entries);
        InterlockedExchange(&g_saveState, 3);
        delete job;
    }
}
