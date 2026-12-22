// shrine_reload.h - Present-thread live apply for settings written by the Shrine launcher.
// Included inside menu.cpp's anonymous namespace right after remote.h.
#pragma once
#include "../../../common/shrine_live.h"

struct ShrineSnapshot {
    std::array<std::string, kConfigN> cfg;
    bool valid = false;
};

SRWLOCK g_shrineLock = SRWLOCK_INIT;
volatile LONG g_shrinePending = 0;
ShrineSnapshot g_shrineStaged;
ShrineSnapshot g_shrineLast;
shrine_live::Watcher g_shrineWatcher;

static std::string ShrineIniStr(const wchar_t* ini, const char* sec, const char* key, const char* def) {
    wchar_t b[256] = {};
    GetPrivateProfileStringW(setting_ui::Wide(sec).c_str(), setting_ui::Wide(key).c_str(),
                             setting_ui::Wide(def).c_str(), b, 256, ini);
    std::string out;
    for (const wchar_t* p = b; *p; ++p) out.push_back(*p < 128 ? (char)*p : '?');
    return out;
}

// ini = Nioh3EngineFix.ini; the menu's own rows come from g_menuIni (IniOf)
static void ShrineReadSnapshot(const std::wstring& ini, ShrineSnapshot& out) {
    out.valid = false;
    if (ini.empty()) return;
    const wchar_t* f = ini.c_str();
    // Flush any cached Win32 INI profile view before reading fresh disk contents.
    GetPrivateProfileStringW(nullptr, nullptr, nullptr, nullptr, 0, f);
    if (!g_menuIni.empty()) GetPrivateProfileStringW(nullptr, nullptr, nullptr, nullptr, 0, g_menuIni.c_str());
    for (int i = 0; i < kConfigN; ++i) {
        const auto& d = kConfigSettings[i];
        out.cfg[(size_t)i] = ShrineIniStr(N3Menu_Has(d.section, d.key) ? g_menuIni.c_str() : f, d.section, d.key, d.initial);
    }
    // [Look]: Nioh3ColorFilters watches its own ini (audit #7)

    out.valid = true;
}

static void ShrineWatcherCallback(const std::wstring& iniPath, void*) {
    ShrineSnapshot snap;
    ShrineReadSnapshot(iniPath, snap);
    if (!snap.valid) return;
    AcquireSRWLockExclusive(&g_shrineLock);
    g_shrineStaged = std::move(snap);
    ReleaseSRWLockExclusive(&g_shrineLock);
    InterlockedExchange(&g_shrinePending, 1);
}

static void StartShrineWatch() {
    if (g_ini.empty()) return;
    if (GetFileAttributesW(g_ini.c_str()) == INVALID_FILE_ATTRIBUTES) {
        // Still allow watching if the parent folder exists (INI may be created later by Shrine).
        const std::wstring dir = shrine_live::DirOf(g_ini);
        if (GetFileAttributesW(dir.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    }
    ShrineReadSnapshot(g_ini, g_shrineLast);
    if (g_shrineWatcher.Start(g_ini, &ShrineWatcherCallback, nullptr, shrine_live::kDefaultEventName, 500, g_menuIni))
        MLOG("Shrine live-reload bridge active (event + .shrine-reload watcher)");
}

static void StopShrineWatch() {
    g_shrineWatcher.Stop();
}

static int ParseOverlayPos(const std::string& v) {
    if (!_stricmp(v.c_str(), "TopLeft")) return 0;
    if (!_stricmp(v.c_str(), "TopRight")) return 1;
    if (!_stricmp(v.c_str(), "BottomLeft")) return 2;
    if (!_stricmp(v.c_str(), "BottomRight")) return 3;
    return -1;
}

static bool ApplyShrineLegacy(int id, const std::string& v) {
    auto& o = osd::Overlay();
    switch (id) {
        case kFps: o.fpsCounter = atoi(v.c_str()) != 0; return true;
        case kFrameTime: o.frameTime = atoi(v.c_str()) != 0; return true;
        case kSpeed: o.speed = atoi(v.c_str()) != 0; return true;
        case kPos: {
            const int p = ParseOverlayPos(v);
            if (p < 0) return false;
            o.pos = p;
            return true;
        }
        case kScale:
            o.scale = std::clamp((float)atof(v.c_str()), 0.5f, 6.0f);
            return true;
        case kOffX:
            o.offX = std::clamp(atoi(v.c_str()), -1900, 1900);
            o.offUser = true;
            return true;
        case kOffY:
            o.offY = std::clamp(atoi(v.c_str()), -1060, 1060);
            o.offUser = true;
            return true;
        case kHint:
            g_cfg.pauseHint = std::clamp(atoi(v.c_str()), 0, 2);
            return true;
        case kFreeze:
            g_cfg.freezeGame = atoi(v.c_str()) != 0;
            return true;
        default:
            return false;
    }
}

static void ProcessShrineReload() {
    SaveBaseTick();  // B4: keep the in-game save baseline current while the menu is idle (save.h)
    if (InterlockedCompareExchange(&g_shrineResyncBaseline, 0, 1) == 1) {
        // After an in-game StartSave(), sync baseline from current in-memory values so we do not echo them back.
        for (int i = 0; i < kConfigN; ++i) g_shrineLast.cfg[(size_t)i] = g_configValues.values[(size_t)i].text;
    }
    if (InterlockedCompareExchange(&g_shrinePending, 0, 1) != 1) return;
    if (!TryAcquireSRWLockExclusive(&g_shrineLock)) {
        InterlockedExchange(&g_shrinePending, 1);
        return;
    }
    ShrineSnapshot snap = std::move(g_shrineStaged);
    ReleaseSRWLockExclusive(&g_shrineLock);
    if (!snap.valid) return;

    const bool wasDirty = g_dirty;
    // B4 (audit M1): whatever this reload moves in memory came from the file, not from the player. Take it into the save
    // baseline so the next in-game save does not write it back (and never writes a transformed copy over Forge's value).
    const std::vector<std::wstring> saveBefore = SaveCollectNow();
    int applied = 0;
    // Diff every catalog setting.
    for (int i = 0; i < kConfigN; ++i) {
        if (snap.cfg[(size_t)i] == g_shrineLast.cfg[(size_t)i]) continue;
        const auto& d = kConfigSettings[i];
        const std::string& v = snap.cfg[(size_t)i];
        g_configValues.values[(size_t)i] = {v, false};
        if (secs::PlaceOf(d.legacy)) continue;  // its owner reads the file itself
        if (d.apply != setting_ui::Apply::NextLaunch) {
            if (d.legacy == kFreeze) {
                ApplyShrineLegacy(kFreeze, v);
            } else {
                ApplyConfigValue(i);
            }
            ++applied;
            MLOG("Shrine live: [%s] %s -> %s", d.section, d.key, v.c_str());
        } else if (d.legacy >= 0 && ApplyShrineLegacy(d.legacy, v)) {
            ++applied;
            MLOG("Shrine live: [%s] %s -> %s", d.section, d.key, v.c_str());
        }
    }
    // [Look]: Nioh3ColorFilters re-reads its own ini when Mod Forge writes it (audit #7).
    g_shrineLast = std::move(snap);
    g_dirty = wasDirty;
    if (g_saveBaseValid) savediff::Absorb(g_saveBase, saveBefore, SaveCollectNow());
    if (applied > 0) MLOG("Shrine live reload applied %d setting(s)", applied);
}
