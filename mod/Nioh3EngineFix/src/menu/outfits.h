// outfits.h - the mod menu's "Outfits" tab: wear an outfit mod Mod Forge has turned on, live, without finding its armor
// (human 2026-12-18 "Outfits tab in mod menu is goal"). Logic: outfits_core.h. Included by menu.cpp.
// Threads: the menu (Present thread) lists, requests and publishes the safety signals; the change itself runs on the game
// thread (GameTick, from gametick.h) - test4 called the look rebuild from Present and crashed the game's model loaders.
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
inline Unsafe g_unsafe;  // "unsafe" looks from shrine-outfits.tsv: items with one are never worn
inline int g_count = 0;
inline Saved g_saved;
inline bool g_savedLoaded = false;
inline StateSite g_site;
inline int (*g_slotIndex)(void*, uint32_t) = nullptr;
inline void (*g_refresh)() = nullptr;
inline bool g_resolved = false, g_sitesOk = false;
inline uintptr_t g_imgLo = 0, g_imgHi = 0;  // Nioh3.exe image (the state block is never inside it)
inline volatile LONG g_pending = 0;  // 0 none, 1 + i = wear outfit i, -1 = original look
inline SRWLOCK g_lock = SRWLOCK_INIT;  // g_list / g_count / g_saved / the gate snapshot (Present <-> game thread)
inline BusySite g_busy;
inline TablesSite g_tabs;
// The pick being applied, resolved and validated on the Present thread at Request (g_lock): only these items are written,
// each checked once more on the game thread right before the write.
inline Outfit g_reqOutfit;
inline Resolved g_reqRes;
inline RefreshSite g_rs;
inline Pace g_pace;                     // game thread only
inline Gate g_gate;                     // published by the Present thread (PublishGate)
inline int g_gatePlayer = -1;
inline ULONGLONG g_gateAt = 0;
inline volatile LONG g_saveDirty = 0;   // the game thread changed g_saved: the Present thread writes the file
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
inline void WriteState(const char* buf) {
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
    const std::string st = g_savedLoaded ? std::string() : ReadSmallFile(StatePath());
    AcquireSRWLockExclusive(&g_lock);
    g_count = ParseList(txt.c_str(), g_list, kMaxOutfits, &g_unsafe);
    if (!g_savedLoaded) {
        ParseSaved(st.c_str(), g_saved);
        g_savedLoaded = true;
    }
    ReleaseSRWLockExclusive(&g_lock);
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

inline bool SafeDecode(const uint8_t* hs, const uint8_t* hb, const uint8_t* ht) {
    __try {
        return DecodeStateSite(hs, (uintptr_t)hs, g_site) && DecodeBusySite(hb, g_busy) && DecodeTablesSite(ht, (uintptr_t)ht, g_tabs) &&
               DecodeRefresh(reinterpret_cast<const uint8_t*>(g_site.refresh), g_site.refresh, g_rs);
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
    uint8_t *hs = nullptr, *hk = nullptr, *hb = nullptr, *ht = nullptr;
    const int ns = find(kStateSig, &hs);
    const int nk = find(kSlotSig, &hk);
    const int nb = find(kBusySig, &hb);
    const int nt = find(kTablesSig, &ht);
    const bool ok = ns == 1 && nk == 1 && nb == 1 && nt == 1 && hs && hk && hb && ht && g_imgHi > g_imgLo && SafeDecode(hs, hb, ht);
    if (ok) {
        g_slotIndex = reinterpret_cast<int (*)(void*, uint32_t)>(hk);
        g_refresh = reinterpret_cast<void (*)()>(g_site.refresh);
    }
    g_sitesOk = ok;
    if (g_log)
        g_log("OUTFITS: %s (state site %d, slot index %d, look-busy check %d, item tables %d hit(s) - need 1 each)",
              ok ? "ready" : "not available on this game version", ns, nk, nb, nt);
    if (ok && g_log)
        g_log("OUTFITS: state = [+%llX]+%X, refresh +%llX, slot index +%llX", (unsigned long long)(g_site.global - (uintptr_t)base),
              g_site.off, (unsigned long long)(g_site.refresh - (uintptr_t)base), (unsigned long long)((uintptr_t)hk - (uintptr_t)base));
    if (ok && g_log)
        g_log("OUTFITS: look busy = character +%X != 0 or +%X != 0 (character = [GetPlayer +%llX (0) + %X])", g_busy.state,
              g_busy.pending, (unsigned long long)(g_rs.getPlayer - (uintptr_t)base), g_rs.comp);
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
    InterlockedExchange(&g_saveDirty, 1);
    if (g_log) g_log("OUTFITS: old record (test3 build) cleared, %d of %d word(s) put back in the old place", put, touched);
}

inline const char* WornName() {
    for (int i = 0; i < g_count; ++i)
        if (g_saved.worn[0] && !strcmp(g_list[i].slug, g_saved.worn)) return g_list[i].name;
    return g_saved.worn[0] ? g_saved.worn : nullptr;
}

// The game's item / equip-model tables as they are in memory now, proven by TablesCrossCheck; false = don't trust them.
inline bool ReadTables(Tables& t) {
    t = Tables{};
    if (!g_sitesOk) return false;
    __try {
        const uintptr_t dir = *reinterpret_cast<const uintptr_t*>(g_tabs.dir);
        if (!dir) return false;
        const uintptr_t io = *reinterpret_cast<const uintptr_t*>(dir + g_tabs.itemOff);
        const uintptr_t eo = *reinterpret_cast<const uintptr_t*>(dir + kEquipTableOff);
        if (!io || !eo) return false;
        const uint8_t* id = *reinterpret_cast<const uint8_t* const*>(io);
        const uint8_t* ed = *reinterpret_cast<const uint8_t* const*>(eo);
        if (!id || !ed) return false;
        t.nItems = TableCount(id);
        t.nEquip = TableCount(ed);
        t.items = id + 8;
        t.equip = ed + 8;
        if (!t.nItems || !t.nEquip) return false;
        volatile uint8_t last = t.items[(size_t)t.nItems * kItemStride - 1];  // the whole range must be readable
        last = t.equip[(size_t)t.nEquip * kEquipStride - 1];
        (void)last;
        return TablesCrossCheck(t);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        t = Tables{};
        return false;
    }
}
inline bool SafeResolve(const Tables& t, const Outfit& o, Resolved& r) {
    __try {
        r = ResolveOutfit(t, o, &g_unsafe);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        r = Resolved{};
        return false;
    }
}
inline bool SafeCheck(const Tables& t, uint16_t id, uint16_t slot) {
    __try {
        return !CheckItem(t, id, slot)[0];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline void MissText(const Resolved& r, char* out, size_t cap) {
    out[0] = 0;
    size_t n = 0;
    for (int i = 0; i < r.nMiss && n + 8 < cap; ++i) n += (size_t)snprintf(out + n, cap - n, "%s%s", i ? ", " : "", SlotName(r.miss[i]));
}

// The player's look: -1 no player / can't read, 0 idle, 1 a change is still loading or queued (game thread).
inline int LookState() {
    __try {
        const uintptr_t chr = reinterpret_cast<uintptr_t (*)(int)>(g_rs.getPlayer)(0);
        if (!chr) return -1;
        const uintptr_t comp = *reinterpret_cast<const uintptr_t*>(chr + g_rs.comp);
        if (!comp) return -1;
        const uintptr_t o = *reinterpret_cast<const uintptr_t*>(comp);
        if (!o) return -1;
        const int32_t st = *reinterpret_cast<const volatile int32_t*>(o + g_busy.state);
        const uint8_t pd = *reinterpret_cast<const volatile uint8_t*>(o + g_busy.pending);
        return st != 0 || pd != 0 ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// Present thread. Wearing: the outfit is resolved against the game's tables now; nothing is queued unless at least one
// piece passed every check. Original look (-1) needs no items.
inline void (*g_ensure)() = nullptr;  // present.h: find the game's code once (Resolve) before a request
inline void Request(int what) {
    if (g_ensure) g_ensure();
    if (what > 0) {
        if (what - 1 >= g_count) return;
        Tables t;
        Resolved r;
        const bool tabs = ReadTables(t);
        if (!tabs || !SafeResolve(t, g_list[what - 1], r)) r = Resolved{};
        if (!g_list[what - 1].checked) {
            InterlockedExchange(&g_pending, 0);
            snprintf(g_status, sizeof g_status, "Can't show %s: start Nioh 3 Mod Forge once (it checks the outfit's files first). Nothing changed.",
                     g_list[what - 1].name);
            if (g_log) g_log("OUTFITS: %s refused - not checked by Mod Forge (older shrine-outfits.tsv)", g_list[what - 1].slug);
            return;
        }
        if (!r.n) {
            InterlockedExchange(&g_pending, 0);
            if (!r.nMiss && g_list[what - 1].note[0])
                snprintf(g_status, sizeof g_status, "Can't show %s: %s", g_list[what - 1].name, g_list[what - 1].note);
            else
            snprintf(g_status, sizeof g_status, "Can't show %s: %s", g_list[what - 1].name,
                     tabs ? "no piece passed the safety checks (nothing changed)" : "the game's item tables were not found (nothing changed)");
            if (g_log) g_log("OUTFITS: %s refused - %s", g_list[what - 1].slug, tabs ? "no piece passed the checks" : "tables not found");
            return;
        }
        AcquireSRWLockExclusive(&g_lock);
        g_reqOutfit = g_list[what - 1];
        g_reqRes = r;
        ReleaseSRWLockExclusive(&g_lock);
        if (g_log) {
            char miss[64], picks[128];
            MissText(r, miss, sizeof miss);
            size_t n = 0;
            picks[0] = 0;
            for (int i = 0; i < r.n && n + 16 < sizeof picks; ++i)
                n += (size_t)snprintf(picks + n, sizeof picks - n, "%s%s=%04x", i ? " " : "", SlotName(r.p[i].slot), r.p[i].id);
            g_log("OUTFITS: %s resolved from the game's tables: %s%s%s", g_list[what - 1].slug, picks, miss[0] ? "; can't show: " : "", miss);
        }
    }
    InterlockedExchange(&g_pending, what);
}

// Present thread, every frame while a request is pending: the safety signals for the game thread.
inline void PublishGate(const Gate& g, int playerNow, ULONGLONG now) {
    AcquireSRWLockExclusive(&g_lock);
    g_gate = g;
    g_gatePlayer = playerNow;
    g_gateAt = now;
    ReleaseSRWLockExclusive(&g_lock);
}
// Present thread: give up on a request (sites missing / no game-thread tick).
inline void Drop(const char* why) {
    InterlockedExchange(&g_pending, 0);
    snprintf(g_status, sizeof g_status, "%s", why);
}
// Present thread: write the record after the game thread changed it.
inline void FlushState() {
    if (!InterlockedExchange(&g_saveDirty, 0)) return;
    AcquireSRWLockShared(&g_lock);
    char buf[4096];
    const int n = FormatSaved(g_saved, buf, sizeof buf);
    ReleaseSRWLockShared(&g_lock);
    if (n > 0) WriteState(buf);
}

// Game thread, once per frame: apply the newest request once the gate allows and the previous change has finished loading.
inline void GameTick() {
    const LONG want = g_pending;
    if (!want) {
        g_pace.quietSince = 0;
        return;
    }
    const ULONGLONG now = GetTickCount64();
    AcquireSRWLockExclusive(&g_lock);
    Gate gate = g_gate;
    const int playerNow = g_gatePlayer;
    const ULONGLONG at = g_gateAt;
    gate.sitesOk = gate.sitesOk && g_sitesOk;
    uint16_t* live = gate.sitesOk ? StateWords() : nullptr;
    gate.haveState = live != nullptr;
    gate.player = playerNow < 0 ? gate.haveState : playerNow > 0;
    const char* why = !at || now - at > 250 ? "the game is paused" : Blocked(gate);
    const int look = why[0] ? -1 : LookState();
    if (!why[0] && look < 0) why = "load your save first";
    if (why[0] || !PaceOk(g_pace, now, look != 0)) {
        snprintf(g_status, sizeof g_status, "Waiting: %s", why[0] ? why : "the last look change is still loading");
        if (why[0]) g_pace.quietSince = 0;
        ReleaseSRWLockExclusive(&g_lock);
        return;
    }
    if (InterlockedCompareExchange(&g_pending, 0, want) != want) {  // a newer pick arrived: take that one next frame
        ReleaseSRWLockExclusive(&g_lock);
        return;
    }
    CleanOldBlock();
    uint16_t words[kSets][kWords];
    int changed = 0;
    bool wrote = false, refreshed = false;
    if (!CopyWords(live, words, false)) {
        snprintf(g_status, sizeof g_status, "Could not read the look (nothing changed)");
    } else if (want < 0) {
        changed = Restore(words, g_saved);
        snprintf(g_status, sizeof g_status, changed ? "Original look back" : "Already your own look");
        wrote = true;
    } else {
        // only the validated picks, each checked again against the tables as they are now
        Outfit o = g_reqOutfit;
        Resolved r = g_reqRes;
        Tables t;
        const bool tabs = ReadTables(t);
        o.n = 0;
        int idx[kMaxPicks];
        for (int k = 0; k < r.n && tabs; ++k)
            if (SafeCheck(t, r.p[k].id, r.p[k].slot)) {
                if (!CallSlotIndex(r.p[k].slot, idx[o.n])) continue;
                o.p[o.n++] = r.p[k];
            } else if (r.nMiss < kMaxPicks) {
                r.miss[r.nMiss++] = r.p[k].slot;
            }
        changed = o.n ? Wear(words, g_saved, o, idx) : 0;
        char miss[64];
        MissText(r, miss, sizeof miss);
        if (changed) {
            snprintf(g_status, sizeof g_status, "Wearing %s%s%s%s", o.name, o.female && !o.male ? " (female characters)" : "",
                     miss[0] ? ". Can't show this piece: " : "", miss);
            wrote = true;
        } else {
            snprintf(g_status, sizeof g_status, "Can't show %s here (nothing changed)", o.name);
        }
    }
    if (wrote) {
        if (!CopyWords(live, words, true)) {
            snprintf(g_status, sizeof g_status, "Could not write the look (nothing changed)");
            wrote = false;
        } else if (changed) {
            refreshed = CallRefresh();
            g_pace.lastApply = now;
            g_pace.quietSince = 0;
        }
        InterlockedExchange(&g_saveDirty, 1);
    }
    char worn[64];
    snprintf(worn, sizeof worn, "%s", g_saved.worn);
    ReleaseSRWLockExclusive(&g_lock);
    if (wrote && g_log)
        g_log("OUTFITS: %s, %d state word(s) changed, look rebuilt %s (game thread)", want < 0 ? "original look" : worn, changed,
              !changed ? "not needed" : refreshed ? "yes" : "NO (fault)");
}

}  // namespace outfits
