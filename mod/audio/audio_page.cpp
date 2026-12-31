// audio_page.cpp - In-game F10 page provider for Live Boss Music + installed loose audio mods.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "../shared/page_kit.h"
#include "audio_mods.h"
#include "audio_page.h"
#include "audio_tracks.h"

namespace audiopage {
namespace {

enum : int { kMain = 1, kJukebox = 2 };
enum : int {
    kOpenJukebox = 1,
    kStopBgm,
    kVictorySting,
    kRefreshMods,
    kBack,
    kModFirst = 100,
    kTrackFirst = 500
};

constexpr uint32_t kWhite = 0x00DEE9EFu;
constexpr uint32_t kCyan = 0x00B8C4CEu;
constexpr uint32_t kGreen = 0x00B0D98Au;
constexpr uint32_t kYellow = 0x00F2C96Bu;
constexpr uint32_t kGray = 0x0098A3AAu;

SRWLOCK g_lock = SRWLOCK_INIT;
volatile long* g_on = nullptr;
std::wstring g_gameRoot;
HostOps g_ops{};
N3Pk g_kit;
audiomod::AudioModsState g_mods;
std::string g_status;
uint32_t g_lastPlayedHash = 0;

struct Guard {
    Guard() { AcquireSRWLockExclusive(&g_lock); }
    ~Guard() { ReleaseSRWLockExclusive(&g_lock); }
};

bool On() { return !g_on || *g_on != 0; }
void Line(N3PkSink* s, uint32_t color, const char* text) { n3pk_note(s, color, "%.110s\t", text); }
void Row(N3PkSink* s, int id, const char* label, const char* val, uint32_t valColor = kCyan) {
    n3pk_row_vc(s, id, kWhite, label, val, valColor);
}

void RefreshLocked() {
    g_mods = audiomod::ScanAudioMods(g_gameRoot);
}

void Rows(N3Pk* k, int page, N3PkSink* s) {
    Guard g;
    const bool ready = g_ops.bgmReady && g_ops.bgmReady();
    const uint32_t curHash = (ready && g_ops.currentBgmHash) ? g_ops.currentBgmHash() : 0;

    if (page == kJukebox) {
        n3pk_title(s, "Live Boss Music");
        Row(s, kStopBgm, "Restore Normal Music", ready ? "Restore" : "Loading...", ready ? kCyan : kGray);
        Row(s, kVictorySting, "Play Boss Victory Theme", ready ? "Play" : "Loading...", ready ? kCyan : kGray);
        for (int i = 0; i < audiomod::kBossTrackCount; ++i) {
            const auto& t = audiomod::kBossTracks[i];
            const bool playing = (curHash != 0 && curHash != 0xFFFFFFFFu && curHash == t.hash)
                || (g_lastPlayedHash == t.hash && curHash == t.hash);
            Row(s, kTrackFirst + i, t.name, playing ? "Playing" : "Play", playing ? kGreen : kCyan);
        }
        const bool onBack = k->depth > 0 && k->sel[k->depth - 1] == kBack;
        n3pk_row(s, kBack, onBack ? kWhite : kGray, "Back", nullptr);
        Line(s, kWhite, " ");
        if (!g_status.empty()) Line(s, kGreen, g_status.c_str());
        Line(s, kCyan, "Play any vanilla or custom boss theme live during gameplay.");
        return;
    }

    n3pk_title(s, "Audio & Live Music");
    n3pk_section(s, "Boss Music");
    {
        char jukeVal[64];
        if (!ready) {
            snprintf(jukeVal, sizeof jukeVal, "Waiting for game...");
        } else if (curHash != 0 && curHash != 0xFFFFFFFFu) {
            const char* nm = audiomod::FindTrackName(curHash);
            if (nm) snprintf(jukeVal, sizeof jukeVal, "Now: %.36s  >", nm);
            else snprintf(jukeVal, sizeof jukeVal, "Playing custom track  >");
        } else {
            snprintf(jukeVal, sizeof jukeVal, "%d tracks  >", audiomod::kBossTrackCount);
        }
        Row(s, kOpenJukebox, "Boss Music Jukebox", jukeVal, ready ? kGreen : kGray);
    }
    Row(s, kStopBgm, "Restore Normal Music", ready ? "Restore" : "Waiting...", ready ? kCyan : kGray);
    Row(s, kVictorySting, "Play Boss Victory Theme", ready ? "Play" : "Waiting...", ready ? kCyan : kGray);

    n3pk_section(s, "Audio Mod Manager");
    for (size_t i = 0; i < g_mods.mods.size() && i < 200; ++i) {
        const auto& m = g_mods.mods[i];
        char label[96], val[64];
        snprintf(label, sizeof label, "%.88s", m.displayName.c_str());
        if (!m.clashWith.empty() && m.enabled) {
            snprintf(val, sizeof val, "ON (Conflict: %.20s)", m.clashWith.c_str());
            Row(s, kModFirst + (int)i, label, val, kYellow);
        } else {
            Row(s, kModFirst + (int)i, label, m.enabled ? "ON" : "OFF", m.enabled ? kGreen : kGray);
        }
    }
    Row(s, kRefreshMods, "Rescan Audio Mods", g_mods.mods.empty() ? "None found" : "Rescan", kCyan);

    Line(s, kWhite, " ");
    if (!g_status.empty()) Line(s, kGreen, g_status.c_str());
    if (g_mods.mods.empty()) {
        Line(s, kCyan, "No custom audio mods found yet. Install sound or music mods via Mod Forge.");
    } else {
        char info[110];
        if (g_mods.hasLooseLoader) {
            snprintf(info, sizeof info, "%d audio %s installed (synced with Mod Forge)",
                     (int)g_mods.mods.size(), g_mods.mods.size() == 1 ? "mod" : "mods");
        } else {
            snprintf(info, sizeof info, "%d audio %s installed (LooseFileLoader plugin required to activate)",
                     (int)g_mods.mods.size(), g_mods.mods.size() == 1 ? "mod" : "mods");
        }
        Line(s, g_mods.hasLooseLoader ? kCyan : kYellow, info);
    }
}

const char* Footer(N3Pk*, int page, int id) {
    static char out[sizeof(N3PageSnapshot::footer)];
    Guard g;
    if (id == kBack) {
        snprintf(out, sizeof out, "Return to Audio & Live Music.\nAny boss music you started keeps playing until you restore normal music.");
        return out;
    }
    if (id == kOpenJukebox) {
        snprintf(out, sizeof out, "Pick any Nioh 3 boss theme to play live during gameplay (also plays custom music mods if installed).\nTakes effect immediately.");
        return out;
    }
    if (id == kStopBgm) {
        snprintf(out, sizeof out, "Stop the jukebox boss theme and return to normal stage or mission music.\nTakes effect immediately.");
        return out;
    }
    if (id == kVictorySting) {
        snprintf(out, sizeof out, "Play the boss-defeated victory music cue for the active boss theme.\nTakes effect immediately.");
        return out;
    }
    if (id == kRefreshMods) {
        snprintf(out, sizeof out, "Rescan your installed custom sound and music mods.\nChanges stay synced with Mod Forge.");
        return out;
    }
    if (page == kJukebox && id >= kTrackFirst && id < kTrackFirst + audiomod::kBossTrackCount) {
        const auto& t = audiomod::kBossTracks[id - kTrackFirst];
        snprintf(out, sizeof out, "Play %s live right now (uses your custom music mod if this theme is replaced).", t.name);
        return out;
    }
    if (id >= kModFirst && id < kModFirst + (int)g_mods.mods.size()) {
        const auto& m = g_mods.mods[(size_t)(id - kModFirst)];
        std::string what = m.description.empty()
            ? (m.displayName + " (" + std::to_string(m.banks.size()) + (m.banks.size() == 1 ? " sound file)" : " sound files)"))
            : m.description;
        if (!m.author.empty()) what += " by " + m.author;
        if (!m.clashWith.empty() && m.enabled) what += " | Conflicts with " + m.clashWith;
        snprintf(out, sizeof out, "%.180s\nToggle On/Off (synced with Mod Forge). Takes effect on next game launch.", what.c_str());
        return out;
    }
    snprintf(out, sizeof out, "Play any boss music theme live during gameplay, or enable and disable custom sound and music mods.");
    return out;
}

void Act(N3Pk* k, int page, int id, uint32_t action) {
    Guard g;
    if (id >= kModFirst && id < kModFirst + (int)g_mods.mods.size() &&
        (action == N3PG_ACCEPT || action == N3PG_LEFT || action == N3PG_RIGHT)) {
        const auto& mod = g_mods.mods[(size_t)(id - kModFirst)];
        if ((action == N3PG_LEFT && !mod.enabled) || (action == N3PG_RIGHT && mod.enabled)) return;
        const std::wstring folder = mod.folder;
        const std::string name = mod.displayName;
        bool nowOn = false;
        if (audiomod::ToggleAudioModFolder(g_gameRoot, folder, nowOn)) {
            RefreshLocked();
            g_status = name + (nowOn ? " enabled (applies on next launch)." : " disabled (applies on next launch).");
        } else {
            g_status = "Could not toggle " + name + " (files may be in use).";
        }
        return;
    }
    if (action != N3PG_ACCEPT) return;
    if (id == kBack) { n3pk_pop(k); return; }
    if (id == kOpenJukebox) { n3pk_push(k, kJukebox); return; }
    if (id == kStopBgm) {
        if (g_ops.stopBgm && g_ops.stopBgm()) {
            g_lastPlayedHash = 0;
            g_status = "Restored normal stage music.";
        } else {
            g_status = "Music controls are still loading. Try again in a moment.";
        }
        return;
    }
    if (id == kVictorySting) {
        if (g_ops.victorySting && g_ops.victorySting()) g_status = "Playing boss victory theme.";
        else g_status = "Music controls are still loading. Try again in a moment.";
        return;
    }
    if (id == kRefreshMods) {
        RefreshLocked();
        g_status = "Found " + std::to_string(g_mods.mods.size()) + (g_mods.mods.size() == 1 ? " audio mod." : " audio mods.");
        return;
    }
    if (page == kJukebox && id >= kTrackFirst && id < kTrackFirst + audiomod::kBossTrackCount) {
        const auto& t = audiomod::kBossTracks[id - kTrackFirst];
        if (g_ops.playBgm && g_ops.playBgm(t.hash)) {
            g_lastPlayedHash = t.hash;
            g_status = std::string("Now playing: ") + t.name;
        } else {
            g_status = "Music controls are still loading. Try again in a moment.";
        }
        return;
    }
}

void Entered() {
    Guard g;
    RefreshLocked();
}

const N3PkDef kDef = {Rows, Act, Footer, kMain};

int PAttach(uint64_t host, uint64_t* session) { return On() ? n3pk_attach(&g_kit, host, session) : N3PG_UNAVAILABLE; }
int PDetach(uint64_t session) { return n3pk_detach(&g_kit, session); }
int PPost(uint64_t session, uint64_t generation, uint32_t action) {
    if (!On() && action != N3PG_CLOSE) return N3PG_UNAVAILABLE;
    const bool enter = action == N3PG_OPEN || action == N3PG_RESUME;
    const int r = n3pk_post(&g_kit, session, generation, action);
    if (enter && r == N3PG_OK) Entered();
    return r;
}
int PCopy(uint64_t session, N3PageSnapshot* out, uint32_t bytes) { return On() ? n3pk_copy(&g_kit, session, out, bytes) : N3PG_UNAVAILABLE; }
int PLines(uint64_t session, uint64_t generation, uint32_t first, uint32_t count, N3PageLine* out, uint32_t bytes, uint32_t* total) {
    return On() ? n3pk_lines(&g_kit, session, generation, first, count, out, bytes, total) : N3PG_UNAVAILABLE;
}

const N3PageProvider kProvider = {
    N3_SVC_HDR(N3PageProvider, N3PAGES_VERSION),
    "Audio",
    "Audio & Live Music",
    N3PAGES_REQUIRED_CAPS | N3PG_CAP_VALUE_COLOR | N3PG_CAP_TALL | N3PG_CAP_LIST,
    0,
    PAttach,
    PDetach,
    PPost,
    PCopy,
    nullptr,
    nullptr,
    PLines,
    nullptr,
};

}  // namespace

void Init(volatile long* onFlag, const std::wstring& gameRoot, const HostOps& ops) {
    g_on = onFlag;
    g_gameRoot = gameRoot;
    g_ops = ops;
    n3pk_init(&g_kit, &kDef);
    Guard g;
    RefreshLocked();
}

const N3PageProvider* Provider() { return &kProvider; }

void Off() {
    AcquireSRWLockExclusive(&g_kit.lock);
    g_kit.open = 0;
    ++g_kit.gen;
    ReleaseSRWLockExclusive(&g_kit.lock);
}

}  // namespace audiopage
