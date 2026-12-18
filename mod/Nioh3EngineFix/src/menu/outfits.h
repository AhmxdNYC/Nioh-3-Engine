// outfits.h - the mod menu's "Outfits" tab: wear an outfit mod Mod Forge has turned on, live, without finding its armor
// (human 2026-12-18 "Outfits tab in mod menu is goal"). Logic: outfits_core.h. Included by menu.cpp (Present thread).
//
// Picking an outfit sets the armor slots it replaced to that armor's look through the game's own appearance-change state
// (the transmog the game saves with your character), then asks the game to rebuild the player's look. "Original look"
// puts back what was there. The change is applied on the next frame where it is safe (see outfits::Blocked): never online,
// during a Soul Core transformation, with a game menu open, or while the game holds the player's controls.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <string>

#include "../outfits_core.h"

namespace outfits {

inline Outfit g_list[kMaxOutfits];
inline int g_count = 0;
inline Saved g_saved;
inline bool g_savedLoaded = false;
inline StateSite g_site;
inline int (*g_slotIndex)(void*, uint32_t) = nullptr;
inline void (*g_refresh)() = nullptr;
inline bool g_resolved = false, g_sitesOk = false;
inline uintptr_t g_imgLo = 0, g_imgHi = 0;  // Nioh3.exe image (the state block is never inside it)
inline volatile LONG g_pending = 0;  // 0 none, 1 + i = wear outfit i, -1 = original look
inline char g_status[160] = "";
inline void (*g_log)(const char*, ...) = nullptr;

inline std::wstring GameDir() {
    wchar_t p[MAX_PATH * 2] = {};
    const DWORD n = GetModuleFileNameW(nullptr, p, (DWORD)(sizeof p / sizeof p[0]));
    if (!n || n >= sizeof p / sizeof p[0]) return L".";
    std::wstring s(p, n);
    const size_t k = s.find_last_of(L"\\/");
    return k == std::wstring::npos ? L"." : s.substr(0, k);
}

inline std::string ReadSmallFile(const std::wstring& path, size_t cap = 256 * 1024) {
    std::string out;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return out;
    LARGE_INTEGER sz{};
    if (GetFileSizeEx(h, &sz) && sz.QuadPart > 0 && (size_t)sz.QuadPart <= cap) {
        out.resize((size_t)sz.QuadPart);
        DWORD got = 0;
        if (!ReadFile(h, &out[0], (DWORD)out.size(), &got, nullptr)) got = 0;
        out.resize(got);
    }
    CloseHandle(h);
    return out;
}

// Our own record of what we changed: <game>\Nioh3Outfits.state (plain text, outfits_core FormatSaved).
inline std::wstring StatePath() { return GameDir() + L"\\Nioh3Outfits.state"; }
inline void SaveState() {
    char buf[4096];
    const int n = FormatSaved(g_saved, buf, sizeof buf);
    if (n <= 0) return;
    const std::wstring p = StatePath(), tmp = p + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD w = 0;
    const BOOL ok = WriteFile(h, buf, (DWORD)strlen(buf), &w, nullptr);
    CloseHandle(h);
    if (ok) MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING);
    else DeleteFileW(tmp.c_str());
}

// Reload shrine-outfits.tsv (cheap; done when the tab opens).
inline void Refresh() {
    const std::string txt = ReadSmallFile(GameDir() + L"\\shrine-outfits.tsv");
    g_count = ParseList(txt.c_str(), g_list, kMaxOutfits);
    if (!g_savedLoaded) {
        ParseSaved(ReadSmallFile(StatePath()).c_str(), g_saved);
        g_savedLoaded = true;
    }
}

inline uintptr_t ImageSize(const uint8_t* base) {
    __try {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        return nt->Signature == IMAGE_NT_SIGNATURE ? nt->OptionalHeader.SizeOfImage : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

inline bool SafeDecode(const uint8_t* hs) {
    __try {
        return DecodeStateSite(hs, (uintptr_t)hs, g_site);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// find(sig, &first) = number of matches of a signature in Nioh3.exe's code (dllmain's patcher scan; 2 = "2 or more").
inline void Resolve(uint8_t* base, int (*find)(const char* sig, uint8_t** first)) {
    if (g_resolved || !base || !find) return;
    g_resolved = true;
    g_imgLo = (uintptr_t)base;
    g_imgHi = g_imgLo + ImageSize(base);
    uint8_t *hs = nullptr, *hk = nullptr;
    const int ns = find(kStateSig, &hs);
    const int nk = find(kSlotSig, &hk);
    const bool ok = ns == 1 && nk == 1 && hs && hk && g_imgHi > g_imgLo && SafeDecode(hs);
    if (ok) {
        g_slotIndex = reinterpret_cast<int (*)(void*, uint32_t)>(hk);
        g_refresh = reinterpret_cast<void (*)()>(g_site.refresh);
    }
    g_sitesOk = ok;
    if (g_log)
        g_log("OUTFITS: %s (state site %d hit(s)%s, slot index %d hit(s)%s)", ok ? "ready" : "not available on this game version", ns,
              ns == 1 ? "" : " - need 1", nk, nk == 1 ? "" : " - need 1");
    if (ok && g_log)
        g_log("OUTFITS: state = [+%llX]+%X, refresh +%llX, slot index +%llX", (unsigned long long)(g_site.global - (uintptr_t)base),
              g_site.off, (unsigned long long)(g_site.refresh - (uintptr_t)base), (unsigned long long)((uintptr_t)hk - (uintptr_t)base));
}

// [G] (a global inside the image) and [[G]] (the heap block), as the game loads them; false on a fault.
inline bool ReadChain(uintptr_t& inner, uintptr_t& data) {
    inner = data = 0;
    __try {
        inner = *reinterpret_cast<const uintptr_t*>(g_site.global);
        if (inner) data = *reinterpret_cast<const uintptr_t*>(inner);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// The live state words (2 sets x 40 u16) = [[G]] + off, or null while no save is loaded.
inline uint16_t* StateWords() {
    uintptr_t inner = 0, data = 0;
    if (!g_sitesOk || !ReadChain(inner, data)) return nullptr;
    return reinterpret_cast<uint16_t*>(StateBlockAddr(inner, data, g_site.off, g_imgLo, g_imgHi));
}

inline bool CallSlotIndex(uint16_t key, int& idx) {
    __try {
        idx = g_slotIndex(nullptr, key);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline bool CallRefresh() {
    __try {
        g_refresh();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline bool CopyWords(uint16_t* live, uint16_t (*w)[kWords], bool toGame) {
    __try {
        for (int s = 0; s < kSets; ++s)
            for (int i = 0; i < kWords; ++i) {
                uint16_t* p = reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(live) + s * kSetStride) + i;
                if (toGame) {
                    if (*p != w[s][i]) *p = w[s][i];
                } else {
                    w[s][i] = *p;
                }
            }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// 2.0.11-test3 wrote its words at [G] + off (inside the image) instead of [[G]] + off. Its record (no "v=" line) is put
// back there, word by word, only where our value is still there; then the record is cleared. Once per session.
inline void CleanOldBlock() {
    static bool done = false;
    if (done || !g_savedLoaded) return;
    done = true;
    if (g_saved.version >= kSavedVersion) return;
    int touched = 0, put = 0;
    for (auto& s : g_saved.touched)
        for (bool t : s) touched += t;
    uintptr_t inner = 0, data = 0;
    const uintptr_t old = touched && ReadChain(inner, data) ? OldBlockAddr(inner, g_site.off, g_imgLo, g_imgHi) : 0;
    if (old) {
        uint16_t w[kSets][kWords];
        if (CopyWords(reinterpret_cast<uint16_t*>(old), w, false)) {
            Saved tmp = g_saved;
            put = Restore(w, tmp);
            if (put) CopyWords(reinterpret_cast<uint16_t*>(old), w, true);
        }
    }
    g_saved = Saved{};
    SaveState();
    if (g_log) g_log("OUTFITS: old record (test3 build) cleared, %d of %d word(s) put back in the old place", put, touched);
}

inline const char* WornName() {
    for (int i = 0; i < g_count; ++i)
        if (g_saved.worn[0] && !strcmp(g_list[i].slug, g_saved.worn)) return g_list[i].name;
    return g_saved.worn[0] ? g_saved.worn : nullptr;
}

inline void Request(int what) { InterlockedExchange(&g_pending, what); }

// Present thread, once per frame: apply a pending request when the gate allows. The caller fills gate.sitesOk (its own
// signals are usable), gameMenu / controlOff / online / soulCoreForm; playerNow 1 = a player is loaded, 0 = none,
// -1 = can't tell (then a loaded save is the test). This adds the patterns and the state.
inline void Tick(Gate gate, int playerNow) {
    const LONG want = g_pending;
    if (!want) return;
    gate.sitesOk = gate.sitesOk && g_sitesOk;
    uint16_t* live = gate.sitesOk ? StateWords() : nullptr;
    gate.haveState = live != nullptr;
    gate.player = playerNow < 0 ? gate.haveState : playerNow > 0;
    const char* why = Blocked(gate);
    if (why[0]) {
        if (!gate.sitesOk) {
            InterlockedExchange(&g_pending, 0);
            snprintf(g_status, sizeof g_status, "Outfits are not available on this game version");
        } else {
            snprintf(g_status, sizeof g_status, "Waiting: %s", why);
        }
        return;
    }
    InterlockedExchange(&g_pending, 0);
    CleanOldBlock();
    uint16_t words[kSets][kWords];
    if (!CopyWords(live, words, false)) {
        snprintf(g_status, sizeof g_status, "Could not read the look (nothing changed)");
        return;
    }
    int changed = 0;
    if (want < 0) {
        changed = Restore(words, g_saved);
        snprintf(g_status, sizeof g_status, changed ? "Original look back" : "Already your own look");
    } else {
        const int i = (int)want - 1;
        if (i < 0 || i >= g_count) return;
        const Outfit& o = g_list[i];
        int idx[kMaxPicks];
        for (int k = 0; k < o.n; ++k)
            if (!CallSlotIndex(o.p[k].slot, idx[k])) idx[k] = -1;
        changed = Wear(words, g_saved, o, idx);
        if (!changed) {
            snprintf(g_status, sizeof g_status, "%s: no armor slot to change on this game version", o.name);
            return;
        }
        snprintf(g_status, sizeof g_status, "Wearing %s%s", o.name, o.female && !o.male ? " (female characters)" : "");
    }
    if (!CopyWords(live, words, true)) {
        snprintf(g_status, sizeof g_status, "Could not write the look (nothing changed)");
        return;
    }
    const bool refreshed = CallRefresh();
    SaveState();
    if (g_log)
        g_log("OUTFITS: %s, %d state word(s) changed, look rebuilt %s", want < 0 ? "original look" : g_saved.worn, changed,
              refreshed ? "yes" : "NO (fault)");
}

}  // namespace outfits
