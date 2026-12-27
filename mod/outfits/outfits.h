// outfits.h - the mod menu's "Outfits" tab: wear an outfit mod Mod Forge has turned on, live, without finding its armor
// (human 2026-12-18 "Outfits tab in mod menu is goal"). Logic: outfits_core.h. Included by outfits.cpp.
// Threads: "page side" = the menu host's render thread (page callbacks) and this mod's worker, one at a time under the page lock
// (of_run.h); the change itself runs on the game thread (GameTick, from Core's tick) - test4 called the look rebuild from the
// render thread and crashed the game's model loaders.
//
// Picking an outfit sets the armor slots it replaced to that armor's look through the game's own appearance-change state
// (the transmog the game saves with your character), then asks the game to rebuild the player's look. Turning it
// off puts back what was there. The change is applied on the next frame where it is safe (see outfits::Blocked): never online,
// during a Soul Core transformation, with a game menu open, or while the game holds the player's controls.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <string>

#include "../common/engine_paths.h"  // our own files: engine root / Mods folder in either layout
#include "of_addr.h"  // where the game's code and data are
#include "outfits_core.h"

namespace outfits {

inline Outfit g_list[kMaxOutfits];
inline Unsafe g_unsafe;  // "unsafe" looks from shrine-outfits.tsv: items with one are never worn
inline int g_count = 0;
inline const char* g_hidden = "";  // why the game does not show the outfits that are on, "" = it does (then g_list is empty)
inline bool g_stale = false;        // outfits are on, and a game update is why the game does not show them
inline bool g_unbuilt = false;      // nothing is on here, but nothing was built for the game either (a new install that kept its outfits)
inline Saved g_saved;
inline bool g_savedLoaded = false;
inline volatile LONG g_pending = 0;  // steps queued (g_queue.n, set under g_lock): the game tick publishes the gate while > 0
inline SRWLOCK g_lock = SRWLOCK_INIT;  // g_list / g_count / g_saved / the gate snapshot (page side <-> game thread)
// The changes to apply, one per paced game-thread tick (g_lock). Wear steps hold items resolved and validated on the page
// thread at Request; each is checked once more on the game thread right before its write.
inline Queue g_queue;
inline bool g_collapsed[kSections] = {true, true, true, true, true, true, true};  // Outfits tab sections: closed until the player opens one (page side, this game session)
inline unsigned g_lack[kMaxOutfits] = {};   // pieces the game's own tables refuse, once g_lackKnown (page side)
inline bool g_lackKnown[kMaxOutfits] = {};
inline Pace g_pace;                     // game thread only
inline Gate g_gate;                     // published by the game tick (of_run.h) right before it is read
inline int g_gatePlayer = -1;
inline ULONGLONG g_gateAt = 0;
// "Show on any armor" (outfitany.h): while it is on, what each slot shows (false = off), and the status line of its look rebuild
inline bool (*g_planAny)(Plan&) = nullptr;
inline void (*g_showStatus)(char* out, size_t cap) = nullptr;
inline uint64_t g_listGen = 0;           // changes with the list
// Outfits > Body page (outfitbody.h): writes its rows on the game thread; returns rows changed, -1 = refused (why set)
inline int (*g_bodyApply)(char* why, size_t cap) = nullptr;
inline volatile LONG g_saveDirty = 0;   // the game thread changed g_saved: the worker writes the file
inline char g_status[160] = "";
inline void (*g_log)(const char*, ...) = nullptr;

inline std::wstring EngineDir() {  // no trailing backslash (common/engine_paths.h)
    wchar_t p[MAX_PATH * 2] = {};
    const DWORD n = N3P_EngineExeW(p, (DWORD)(sizeof p / sizeof p[0]));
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

// Our own record of what we changed: <engine root>\Nioh3Outfits.state (plain text, outfits_core FormatSaved).
inline std::wstring StatePath() { return EngineDir() + L"\\Nioh3Outfits.state"; }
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

inline std::wstring ShownPath() {
    wchar_t mods[MAX_PATH * 2] = {};
    N3P_ModsDirW(mods, (DWORD)(sizeof mods / sizeof mods[0]));
    return std::wstring(mods) + L"Outfits\\overlay\\overlay-status.txt";
}
inline Shown ReadShown() { return ParseShown(ReadSmallFile(ShownPath()).c_str()); }
inline bool WearsAny() {
    bool any = g_saved.worn[0] != 0;
    for (const auto& p : g_saved.piece) any |= p[0] != 0;
    return any;
}

// Reload shrine-outfits.tsv (cheap; done when the tab opens). Outfits the game does not show are not listed.
inline void Refresh() {
    const Shown shown = ReadShown();
    const std::string txt = ReadSmallFile(EngineDir() + L"\\shrine-outfits.tsv");
    const std::string st = g_savedLoaded ? std::string() : ReadSmallFile(StatePath());
    AcquireSRWLockExclusive(&g_lock);
    g_count = ParseList(txt.c_str(), g_list, kMaxOutfits, &g_unsafe);
    const char* const was = g_hidden;
    g_hidden = g_count && !shown.outfits ? shown.why : "";
    g_stale = g_hidden[0] && shown.stale;
    g_unbuilt = !g_count && !shown.outfits;
    const int listed = g_count;
    if (g_hidden[0]) g_count = 0;
    uint64_t gen = 14695981039346656037ull ^ (g_hidden[0] ? 1 : 0);
    for (const char c : txt) gen = (gen ^ (uint8_t)c) * 1099511628211ull;
    for (int i = 0; gen != g_listGen && i < kMaxOutfits; ++i) g_lack[i] = 0, g_lackKnown[i] = false;
    g_listGen = gen;
    if (!g_savedLoaded) {
        ParseSaved(st.c_str(), g_saved);
        g_savedLoaded = true;
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (g_log && strcmp(was, g_hidden)) {
        if (g_hidden[0]) g_log("OUTFITS: %d outfit(s) on in Mod Forge are not shown in the game: %s (overlay-status.txt). Open Mod Forge once", listed, g_hidden);
        else g_log("OUTFITS: the outfits are shown in the game again");
    }
}

// [G] (a global inside the image) and [[G]] (the heap block), as the game loads them; false on a fault.
inline bool ReadChain(uintptr_t& inner, uintptr_t& data) {
    inner = data = 0;
    __try {
        inner = *reinterpret_cast<const uintptr_t*>(ofaddr::g.wear.state.global);
        if (inner) data = *reinterpret_cast<const uintptr_t*>(inner);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// The live state words (2 sets x 40 u16) = [[G]] + off, or null while no save is loaded.
inline uint16_t* StateWords() {
    uintptr_t inner = 0, data = 0;
    if (!ofaddr::g.wear.ok || !ReadChain(inner, data)) return nullptr;
    return reinterpret_cast<uint16_t*>(StateBlockAddr(inner, data, ofaddr::g.wear.state.off, ofaddr::g.imgLo, ofaddr::g.imgHi));
}

inline bool CallSlotIndex(uint16_t key, int& idx) {
    __try {
        idx = ofaddr::g.wear.slotIndex(nullptr, key);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline bool CallRefresh() {
    __try {
        ofaddr::g.wear.refresh();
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
    const uintptr_t old = touched && ReadChain(inner, data) ? OldBlockAddr(inner, ofaddr::g.wear.state.off, ofaddr::g.imgLo, ofaddr::g.imgHi) : 0;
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

// The game's item / equip-model tables as they are in memory now, proven by TablesCrossCheck; false = don't trust them.
inline bool ReadTables(Tables& t) {
    t = Tables{};
    if (!ofaddr::g.wear.ok) return false;
    __try {
        const uintptr_t dir = *reinterpret_cast<const uintptr_t*>(ofaddr::g.wear.tables.dir);
        if (!dir) return false;
        const uintptr_t io = *reinterpret_cast<const uintptr_t*>(dir + ofaddr::g.wear.tables.itemOff);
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
        const uintptr_t chr = reinterpret_cast<uintptr_t (*)(int)>(ofaddr::g.wear.look.getPlayer)(0);
        if (!chr) return -1;
        const uintptr_t comp = *reinterpret_cast<const uintptr_t*>(chr + ofaddr::g.wear.look.comp);
        if (!comp) return -1;
        const uintptr_t o = *reinterpret_cast<const uintptr_t*>(comp);
        if (!o) return -1;
        const int32_t st = *reinterpret_cast<const volatile int32_t*>(o + ofaddr::g.wear.busy.state);
        const uint8_t pd = *reinterpret_cast<const volatile uint8_t*>(o + ofaddr::g.wear.busy.pending);
        return st != 0 || pd != 0 ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// Page side. Wearing: the outfit is resolved against the game's tables now; nothing is queued unless the piece passed
// every check. Turning one off needs no items.
inline void (*g_ensure)() = nullptr;  // of_run.h: find the game's code once (ofaddr::Resolve) before a request
inline void Enqueue(const Step* st, int n) {
    AcquireSRWLockExclusive(&g_lock);
    ExpandOld(g_saved, g_list, g_count);
    for (int i = 0; i < n; ++i) g_queue.Push(st[i]);
    InterlockedExchange(&g_pending, g_queue.n);
    ReleaseSRWLockExclusive(&g_lock);
}
inline void NoteLack(int i, const Resolved& r) {
    g_lack[i] = 0;
    for (int k = 0; k < r.nMiss; ++k)
        if (SlotGroup(r.miss[k]) >= 0) g_lack[i] |= 1u << SlotGroup(r.miss[k]);
    g_lackKnown[i] = true;
}
// The record as the loaded save has it (under g_lock); as it is while no save can be read. Never changes the record itself.
inline Saved SavedNow() {
    Saved sv = g_saved;
    ExpandOld(sv, g_list, g_count);
    uint16_t words[kSets][kWords];
    uint16_t* live = StateWords();
    if (!live || !CopyWords(live, words, false)) return sv;
    int idx[5];
    for (int g = 0; g < 5; ++g)
        if (!sv.piece[g][0] || !CallSlotIndex(kArmorKeys[g], idx[g])) idx[g] = -1;
    KeepShown(sv, words, idx);
    return sv;
}
inline Plan PlanNow() {
    AcquireSRWLockShared(&g_lock);
    Plan p;
    if (!g_planAny || !g_planAny(p)) p = Planned(SavedNow(), g_queue, g_list, g_count);
    ReleaseSRWLockShared(&g_lock);
    return p;
}
// A full set is on when every piece the game can show is on.
inline bool SetOn(int i, const Plan& p) {
    const unsigned all = PieceMask(g_list[i]), on = p.Mask(g_list[i].slug);
    if (!on || (on & all) == all) return on != 0;
    if (!g_lackKnown[i] && g_list[i].checked && ofaddr::g.wear.ok) {  // a set from an earlier session: ask the tables once
        Tables t;
        Resolved r;
        g_lackKnown[i] = true;
        if (ReadTables(t) && SafeResolve(t, g_list[i], r)) NoteLack(i, r);
    }
    const unsigned can = all & ~g_lack[i];
    return can && (on & can) == can;
}
// "YoRHa (Body, Legs) and Alice (Head)": the outfits that are on in these slots, without outfit i. Returns how many slots.
inline int Others(int i, unsigned slots, const Plan& p, char* out, size_t cap) {
    unsigned left = 0;
    for (int g = 0; g < 5; ++g)
        if ((slots >> g & 1) && p.piece[g][0] && strcmp(p.piece[g], g_list[i].slug)) left |= 1u << g;
    int cnt = 0;
    std::string s;
    for (int g = 0; g < 5; ++g) {
        if (!(left >> g & 1)) continue;
        const unsigned same = left & p.Mask(p.piece[g]);
        const char* name = p.piece[g];
        for (int k = 0; k < g_count; ++k)
            if (!strcmp(g_list[k].slug, p.piece[g])) name = g_list[k].name;
        const bool last = !(left & ~same);
        s += (s.empty() ? "" : last ? " and " : ", ") + std::string(name) + " (";
        const char* sep = "";
        for (int k = g; k < 5; ++k)
            if (same >> k & 1) s += std::string(sep) + SectionName(1 + k), sep = ", ", ++cnt;
        s += ")";
        left &= ~same;
    }
    snprintf(out, cap, "%s", s.c_str());
    return cnt;
}
// The outfit's validated pieces (false + g_status = why nothing can be shown).
inline bool ResolveFor(int i, Resolved& r) {
    if (g_ensure) g_ensure();
    r = Resolved{};
    if (i < 0 || i >= g_count) return false;
    const Outfit& o = g_list[i];
    if (!o.checked) {
        snprintf(g_status, sizeof g_status, "Can't show %s: start Nioh 3 Mod Forge once (it checks the outfit's files first). Nothing changed.", o.name);
        if (g_log) g_log("OUTFITS: %s refused - not checked by Mod Forge (older shrine-outfits.tsv)", o.slug);
        return false;
    }
    Tables t;
    const bool tabs = ReadTables(t);
    if (!tabs || !SafeResolve(t, o, r)) r = Resolved{};
    if (tabs && r.n) NoteLack(i, r);
    if (!r.n) {
        if (!r.nMiss && o.note[0]) snprintf(g_status, sizeof g_status, "Can't show %s: %s", o.name, o.note);
        else
            snprintf(g_status, sizeof g_status, "Can't show %s: %s", o.name,
                     tabs ? "no piece passed the safety checks (nothing changed)" : "the game's item tables were not found (nothing changed)");
        if (g_log) g_log("OUTFITS: %s refused - %s", o.slug, tabs ? "no piece passed the checks" : "tables not found");
        return false;
    }
    if (g_log) {
        char miss[64], picks[128];
        MissText(r, miss, sizeof miss);
        size_t n = 0;
        picks[0] = 0;
        for (int k = 0; k < r.n && n + 16 < sizeof picks; ++k)
            n += (size_t)snprintf(picks + n, sizeof picks - n, "%s%s=%04x", k ? " " : "", SlotName(r.p[k].slot), r.p[k].id);
        g_log("OUTFITS: %s resolved from the game's tables: %s%s%s", o.slug, picks, miss[0] ? "; can't show: " : "", miss);
    }
    return true;
}
inline Step WearStep(const Outfit& o, const Pick& p) {
    Step st;
    st.kind = kStepWear;
    st.slot = p.slot;
    st.id = p.id;
    snprintf(st.slug, sizeof st.slug, "%s", o.slug);
    snprintf(st.name, sizeof st.name, "%s", o.name);
    return st;
}
// A full set: every piece that passed, each its own step (head .. legs), through the same paced path as a single piece.
inline void RequestSet(int i) {
    Resolved r;
    if (!ResolveFor(i, r)) return;
    Step st[kMaxPicks];
    int n = 0;
    for (int g = 0; g < 5; ++g)
        for (int k = 0; k < r.n; ++k)
            if (r.p[k].slot == kArmorKeys[g] && n < kMaxPicks) st[n++] = WearStep(g_list[i], r.p[k]);
    char miss[64];
    MissText(r, miss, sizeof miss);
    unsigned slots = 0;
    for (int k = 0; k < n; ++k) slots |= 1u << SlotGroup(st[k].slot);
    char off[160];
    const int cnt = Others(i, slots, PlanNow(), off, sizeof off);
    snprintf(g_status, sizeof g_status, "%s: on%s%s%s%s", g_list[i].name, miss[0] ? ". Can't show: " : "", miss, cnt ? ". Turned off: " : "", off);
    Enqueue(st, n);
}
// One piece (g = 0 head .. 4 legs) of outfit i; the other slots keep what they show.
inline void RequestPiece(int i, int g) {
    if (g < 0 || g >= 5 || i < 0 || i >= g_count) return;
    if (!PieceWearable(g_list[i], g)) {
        snprintf(g_status, sizeof g_status, "Can't show %s: %s (Mod Forge did not offer this piece). Nothing changed.", g_list[i].name,
                 SectionName(1 + g));
        return;
    }
    Resolved r;
    if (!ResolveFor(i, r)) return;
    for (int k = 0; k < r.n; ++k)
        if (r.p[k].slot == kArmorKeys[g]) {
            const Step st = WearStep(g_list[i], r.p[k]);
            char off[160];
            const int cnt = Others(i, 1u << g, PlanNow(), off, sizeof off);
            snprintf(g_status, sizeof g_status, "%s %s: on%s%s", g_list[i].name, SectionName(1 + g), cnt ? ". Turned off: " : "", off);
            Enqueue(&st, 1);
            return;
        }
    snprintf(g_status, sizeof g_status, "Can't show %s: %s - it did not pass the safety checks (nothing changed)", g_list[i].name, SectionName(1 + g));
    if (g_log) g_log("OUTFITS: %s %s refused - no item passed the checks", g_list[i].slug, SlotName(kArmorKeys[g]));
}
// Off: these slots (bit g) show the game's own look again.
inline void RequestOff(const char* name, unsigned slots) {
    if (g_ensure) g_ensure();
    Step st[5];
    int n = 0;
    for (int g = 0; g < 5; ++g)
        if (slots >> g & 1) {
            st[n].kind = kStepRestoreSlot;
            st[n++].slot = kArmorKeys[g];
        }
    snprintf(g_status, sizeof g_status, "%s: off", name);
    Enqueue(st, n);
}
inline void RequestAllOff() {
    if (g_ensure) g_ensure();
    Step st;
    st.kind = kStepRestoreAll;
    Enqueue(&st, 1);
}

// Game thread, every frame while a request is pending (of_run.h): the safety signals for the game thread.
inline void PublishGate(const Gate& g, int playerNow, ULONGLONG now) {
    AcquireSRWLockExclusive(&g_lock);
    g_gate = g;
    g_gatePlayer = playerNow;
    g_gateAt = now;
    ReleaseSRWLockExclusive(&g_lock);
}
// Page side: give up on a request (sites missing / no game-thread tick).
inline void Drop(const char* why) {
    AcquireSRWLockExclusive(&g_lock);
    g_queue.n = 0;
    InterlockedExchange(&g_pending, 0);
    ReleaseSRWLockExclusive(&g_lock);
    snprintf(g_status, sizeof g_status, "%s", why);
}
// Page side: write the record after the game thread changed it.
inline void FlushState() {
    if (!InterlockedExchange(&g_saveDirty, 0)) return;
    AcquireSRWLockShared(&g_lock);
    char buf[4096];
    const int n = FormatSaved(g_saved, buf, sizeof buf);
    ReleaseSRWLockShared(&g_lock);
    if (n > 0) WriteState(buf);
}

// Game thread, once per frame: apply the next queued step once the gate allows and the previous change has finished loading.
// One step per paced tick: a full set changes one piece, waits for the look to finish loading, then the next.
inline void GameTick() {
    if (!g_pending) {
        g_pace.quietSince = 0;
        return;
    }
    const ULONGLONG now = GetTickCount64();
    AcquireSRWLockExclusive(&g_lock);
    if (!g_queue.n) {
        InterlockedExchange(&g_pending, 0);
        ReleaseSRWLockExclusive(&g_lock);
        return;
    }
    Gate gate = g_gate;
    const int playerNow = g_gatePlayer;
    const ULONGLONG at = g_gateAt;
    gate.sitesOk = gate.sitesOk && ofaddr::g.wear.ok;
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
    Step st;
    g_queue.Pop(st);
    InterlockedExchange(&g_pending, g_queue.n);
    const int left = g_queue.n;
    if (st.kind == kStepBody) {  // body parts: rows of the mask table, then the look rebuild (no appearance words)
        char why2[160] = "";
        const int rows = g_bodyApply ? g_bodyApply(why2, sizeof why2) : -1;
        bool rebuilt = false;
        if (rows > 0) {
            rebuilt = CallRefresh();
            g_pace.lastApply = now;
            g_pace.quietSince = 0;
        }
        if (rows < 0) snprintf(g_status, sizeof g_status, "Body parts not changed: %s", why2[0] ? why2 : "not available");
        else snprintf(g_status, sizeof g_status, rows ? "Body parts applied" : "Body parts already as set");
        ReleaseSRWLockExclusive(&g_lock);
        if (g_log) g_log("OUTFITS: body parts %d row(s) written, look rebuilt %s%s%s (game thread)", rows, rows <= 0 ? "not needed" : rebuilt ? "yes" : "NO (fault)",
                         why2[0] ? " - " : "", why2);
        return;
    }
    if (st.kind == kStepShow) {
        const bool rebuilt = CallRefresh();
        g_pace.lastApply = now;
        g_pace.quietSince = 0;
        if (g_showStatus) g_showStatus(g_status, sizeof g_status);
        ReleaseSRWLockExclusive(&g_lock);
        if (g_log) g_log("OUTFITS: look rebuilt for show on any armor: %s (game thread)", rebuilt ? "yes" : "NO (fault)");
        return;
    }
    CleanOldBlock();
    uint16_t words[kSets][kWords];
    int changed = 0, idx = -1;
    bool wrote = false, refreshed = false;
    char what[160];
    snprintf(what, sizeof what, "%s", st.kind == kStepRestoreAll ? "original look" : SlotName(st.slot));
    if (!CopyWords(live, words, false)) {
        snprintf(g_status, sizeof g_status, "Could not read the look (nothing changed)");
    } else if (st.kind == kStepRestoreAll) {
        changed = Restore(words, g_saved);
        snprintf(g_status, sizeof g_status, changed ? "Every outfit is off" : "Every outfit is off already");
        wrote = true;
    } else if (!CallSlotIndex(st.slot, idx) || idx < kArmorLo || idx > kArmorHi) {
        snprintf(g_status, sizeof g_status, "Skipped %s: the game has no slot for it (nothing changed)", SectionName(1 + SlotGroup(st.slot)));
    } else if (st.kind == kStepRestoreSlot) {
        changed = RestorePiece(words, g_saved, idx, st.slot);
        snprintf(g_status, sizeof g_status, "%s: the game's own look", SectionName(1 + SlotGroup(st.slot)));
        wrote = true;
    } else {
        // the piece validated at Request, checked again against the tables as they are now; a failure skips this piece only
        Tables t;
        if (!ReadTables(t) || !SafeCheck(t, st.id, st.slot)) {
            snprintf(g_status, sizeof g_status, "Skipped %s %s: it failed the safety check (nothing changed)", st.name, SectionName(1 + SlotGroup(st.slot)));
            if (g_log) g_log("OUTFITS: %s %s=%04x skipped - failed the check on the game thread", st.slug, SlotName(st.slot), st.id);
        } else {
            changed = WearPiece(words, g_saved, idx, st.slot, st.id, st.slug);
            snprintf(g_status, sizeof g_status, "%s %s: on", st.name, SectionName(1 + SlotGroup(st.slot)));
            snprintf(what, sizeof what, "%s %s=%04x", st.slug, SlotName(st.slot), st.id);
            wrote = changed > 0;
        }
    }
    if (left && strlen(g_status) + 24 < sizeof g_status)
        snprintf(g_status + strlen(g_status), sizeof g_status - strlen(g_status), " (%d more queued)", left);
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
    ReleaseSRWLockExclusive(&g_lock);
    if (wrote && g_log)
        g_log("OUTFITS: %s, %d state word(s) changed, look rebuilt %s, %d step(s) left (game thread)", what, changed,
              !changed ? "not needed" : refreshed ? "yes" : "NO (fault)", left);
}

}  // namespace outfits
