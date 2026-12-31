// outfitbody.h - the mod menu's Outfits > Body page: per outfit that is On, each body region On (shown) / Off (hidden), applied
// live. Logic: outfitbody_calc.h. Included right after outfits.h (it reuses the Outfits tab's game-thread
// queue, safety gate and look rebuild: a body change is one more step in that queue, kStepBody).
//
// Data: Mod Forge's <engine folder>\shrine-outfit-body.tsv (BodyPlan.cs) + each outfit's shrine-skins\<slug>\skin.json, the same
// overrides Mod Forge's outfit card > Body sub-tab edits. A change here writes skin.json and the table rows in memory; Mod
// Forge bakes it into the mask layer at its next start with the game closed. Mod Forge's Body sub-tab writes skin.json while the
// game runs: the worker sees the file change (of_run.h) and rereads and applies it.
//
// Threads: page side (see outfits.h) = page, file I/O, requests; game thread = the table write (outfits::GameTick -> ApplyGame).
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <string>

#include "outfitbody_calc.h"

namespace outfitbody {

inline Plan g_plan;
inline bool g_planOk = false;   // plan file read, consistent
inline int g_cur = 0;           // outfit shown on the page
inline bool g_adv = false;      // Advanced (Other (bit N)) rows open
inline char g_status[200] = "";
inline char g_planWhy[120] = "";
inline const char* g_hidden = "";  // why the game does not use the body parts of the outfits that are on (outfits::Shown), "" = it does
inline bool g_stale = false;     // the outfits that are on change body parts, and a game update is why the game does not use that
inline SRWLOCK g_lock = SRWLOCK_INIT;   // g_want / g_wrote / g_have (page side <-> game thread)
inline uint32_t g_want[kMaxRows];       // the rows' masks with the overrides set now
inline uint32_t g_wrote[kMaxRows];      // game thread: what we last wrote per plan row
inline bool g_have[kMaxRows];
inline int g_nRows = 0;                 // rows in g_want (the plan's row list, same order)
inline int g_rowNo[kMaxRows];           // table row of each
inline uint32_t g_rowKey[kMaxRows], g_rowBaked[kMaxRows];
inline volatile LONG g_reload = 0;      // the files changed on disk (worker): reread them
inline ULONGLONG g_nextCheck = 0;
inline bool g_bootDone = false;
inline volatile LONG g_blocked = 0;     // the last apply was refused: no automatic retry until the player acts / files change
inline void (*g_log)(const char*, ...) = nullptr;

inline std::wstring Root() { return outfits::EngineDir(); }  // our files: <game>\Nioh3Engine or <game> (common/engine_paths.h)
inline std::wstring PlanPath() { return Root() + L"\\shrine-outfit-body.tsv"; }
inline std::wstring SkinJsonPath(const char* slug) {
    std::wstring w;
    for (const char* p = slug; *p; ++p) w.push_back((wchar_t)(unsigned char)*p);
    return Root() + L"\\shrine-skins\\" + w + L"\\skin.json";
}
inline bool SlugOk(const char* s) {
    if (!s[0] || s[0] == '.') return false;
    for (const char* p = s; *p; ++p)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '-' || *p == '_' || *p == '.')) return false;
    return !strstr(s, "..");
}
inline bool WriteFileAtomic(const std::wstring& path, const std::string& data) {
    const std::wstring tmp = path + L".menu.tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    const BOOL ok = WriteFile(h, data.data(), (DWORD)data.size(), &w, nullptr) && w == data.size() && FlushFileBuffers(h);
    CloseHandle(h);
    if (ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(tmp.c_str());
    return false;
}

// Page side: g_want from the plan and the overrides now.
inline void Publish() {
    static uint32_t v[kMaxRows];
    Compute(g_plan, false, v);
    AcquireSRWLockExclusive(&g_lock);
    if (g_nRows != g_plan.nRows) {
        for (int i = 0; i < kMaxRows; ++i) g_have[i] = false;
    }
    g_nRows = g_plan.nRows;
    for (int i = 0; i < g_nRows; ++i) {
        g_want[i] = v[i];
        g_rowNo[i] = g_plan.rows[i].row;
        g_rowKey[i] = g_plan.rows[i].key;
        g_rowBaked[i] = g_plan.rows[i].baked;
    }
    ReleaseSRWLockExclusive(&g_lock);
}

inline void ReadSkins(Plan& p) {
    for (int i = 0; i < p.nSkins; ++i) {
        Skin& k = p.skin[i];
        uint32_t h = 0, s = 0;
        if (SlugOk(k.slug) && ReadOverrides(outfits::ReadSmallFile(SkinJsonPath(k.slug), 1024 * 1024), h, s)) k.hide = h, k.show = s;
    }
}
// Rereads the plan and every outfit's skin.json. Returns true when what the rows should hold changed.
inline bool Load() {
    static uint32_t before[kMaxRows];
    const int nBefore = g_planOk ? g_plan.nRows : -1;
    if (g_planOk) Compute(g_plan, false, before);
    const std::string txt = outfits::ReadSmallFile(PlanPath(), 1024 * 1024);
    static Plan p;
    const outfits::Shown shown = outfits::ReadShown();
    g_planWhy[0] = 0;
    g_hidden = txt.empty() || shown.bodies ? "" : shown.why;
    if (txt.empty()) snprintf(g_planWhy, sizeof g_planWhy, "no outfit is On (or Mod Forge has not written the body plan yet: start it once)");
    else if (g_hidden[0]) snprintf(g_planWhy, sizeof g_planWhy, "%s", g_hidden);
    else if (!ParsePlan(txt.c_str(), p)) snprintf(g_planWhy, sizeof g_planWhy, "the body plan file is from another Mod Forge version (start Mod Forge once)");
    else if (!SelfConsistent(p)) snprintf(g_planWhy, sizeof g_planWhy, "the body plan does not add up (start Mod Forge once with the game closed)");
    g_stale = false;
    if (g_hidden[0] && shown.stale && ParsePlan(txt.c_str(), p)) {
        ReadSkins(p);
        g_stale = Changes(p);
    }
    if (g_planWhy[0]) {
        g_planOk = false;
        return false;
    }
    ReadSkins(p);
    g_plan = p;
    g_planOk = true;
    if (g_cur >= g_plan.nSkins) g_cur = 0;
    Publish();
    if (nBefore != g_plan.nRows) return true;
    static uint32_t after[kMaxRows];
    Compute(g_plan, false, after);
    for (int i = 0; i < g_plan.nRows; ++i)
        if (after[i] != before[i]) return true;
    return false;
}

// The table in memory (data + count); false on a fault or no table yet.
inline bool ReadTable(uint8_t*& data, uint32_t& count) {
    data = nullptr;
    count = 0;
    if (!ofaddr::g.body.ok) return false;
    __try {
        const uintptr_t dir = *reinterpret_cast<const uintptr_t*>(ofaddr::g.body.mask.dir);
        if (!dir) return false;
        const uintptr_t obj = *reinterpret_cast<const uintptr_t*>(dir + ofaddr::g.body.mask.tableOff);
        if (!obj) return false;
        uint8_t* d = *reinterpret_cast<uint8_t* const*>(obj);
        if (!d) return false;
        const uint32_t n = TableCount(d);
        if (!n) return false;
        volatile uint8_t last = d[8 + (size_t)n * kRowBytes - 1];  // the whole table must be readable
        (void)last;
        data = d;
        count = n;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline int SafeCheck(const Plan& p, const uint8_t* d, uint32_t n) {
    __try {
        return CheckTable(p, d, n, g_wrote, g_have);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
    }
}
inline bool SafeWrite(uint8_t* d, uint32_t row, uint32_t v) {
    __try {
        volatile uint32_t* m = reinterpret_cast<volatile uint32_t*>(d + 8 + (size_t)row * kRowBytes + kMaskOff);
        *m = v;
        return *m == v;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Game thread (outfits::GameTick, kStepBody, under outfits::g_lock): write every row whose mask differs from g_want.
// Refused (-1) when the table in memory is not the one Mod Forge baked (another layer, a game patch, another mask plugin).
inline int ApplyGame(char* why, size_t cap) {
    if (!ofaddr::g.body.ok) {
        snprintf(why, cap, "the body mask table was not found on this game version");
        return -1;
    }
    uint8_t* d = nullptr;
    uint32_t n = 0;
    if (!ReadTable(d, n)) {
        snprintf(why, cap, "the body mask table is not loaded yet");
        return -1;
    }
    AcquireSRWLockExclusive(&g_lock);
    static Plan chk;  // the rows only (CheckTable reads rows / nRows)
    chk.nRows = g_nRows;
    for (int i = 0; i < g_nRows; ++i) chk.rows[i].row = g_rowNo[i], chk.rows[i].key = g_rowKey[i], chk.rows[i].baked = g_rowBaked[i];
    const int bad = SafeCheck(chk, d, n);
    int wrote = 0;
    if (bad != -1) {
        ReleaseSRWLockExclusive(&g_lock);
        InterlockedExchange(&g_blocked, 1);
        if (bad >= 0) snprintf(why, cap, "row %d of the game's body mask table is not what Mod Forge baked (start Mod Forge once with the game closed)", chk.rows[bad].row);
        else snprintf(why, cap, "the body mask table could not be read");
        return -1;
    }
    for (int i = 0; i < g_nRows; ++i) {
        if (RowMask(d, (uint32_t)g_rowNo[i]) == g_want[i]) {
            g_wrote[i] = g_want[i];
            g_have[i] = true;
            continue;
        }
        if (!SafeWrite(d, (uint32_t)g_rowNo[i], g_want[i])) {
            ReleaseSRWLockExclusive(&g_lock);
            snprintf(why, cap, "the body mask table could not be written (%d row(s) done)", wrote);
            return wrote ? wrote : -1;
        }
        g_wrote[i] = g_want[i];
        g_have[i] = true;
        ++wrote;
    }
    ReleaseSRWLockExclusive(&g_lock);
    return wrote;
}

// Page side: queue a body step through the Outfits tab's gate (applied on the first safe frame).
inline void Request(const char* what) {
    if (outfits::g_ensure) outfits::g_ensure();
    outfits::Step st;
    st.kind = outfits::kStepBody;
    st.slot = outfits::kBodySlot;
    snprintf(st.slug, sizeof st.slug, "%s", g_plan.nSkins && g_cur < g_plan.nSkins ? g_plan.skin[g_cur].slug : "");
    snprintf(st.name, sizeof st.name, "%s", what ? what : "body parts");
    InterlockedExchange(&g_blocked, 0);
    outfits::Enqueue(&st, 1);
}

// Page side: one region of the shown outfit On (shown) / Off (hidden); saved to its skin.json, then applied live.
inline void SetRegion(int region, bool on) {
    if (!g_planOk || g_cur < 0 || g_cur >= g_plan.nSkins || region < 0 || region >= g_plan.nRegions) return;
    Skin& k = g_plan.skin[g_cur];
    const Region& r = g_plan.region[region];
    if (!HasRows(k)) {
        snprintf(g_status, sizeof g_status, "%s has no body mask rows (no mask file and no known armor it replaces): nothing to change", k.name);
        return;
    }
    const Auto a = AutoOf(g_plan, g_cur);
    if (RegionOn(r, k, a) == on) return;
    const Mode m = ModeFor(r, on, a);
    uint32_t h = k.hide, s = k.show;
    SetMode(r, m, h, s);
    if (h == k.hide && s == k.show) return;
    const std::wstring path = SkinJsonPath(k.slug);
    const std::string j = SlugOk(k.slug) ? outfits::ReadSmallFile(path, 1024 * 1024) : std::string();
    const std::string out = j.empty() ? std::string() : WriteOverrides(j, h, s);
    if (out.empty() || !WriteFileAtomic(path, out)) {
        snprintf(g_status, sizeof g_status, "Could not save %s's body parts (skin.json) - nothing changed", k.name);
        if (g_log) g_log("OUTFITS: body parts %s %s -> %s refused - skin.json not written", k.slug, r.id, ModeName(m));
        return;
    }
    k.hide = h;
    k.show = s;
    Publish();
    snprintf(g_status, sizeof g_status, "%s: %s %s (saved; applying)", k.name, r.name, on ? "on" : "off");
    if (g_log) g_log("OUTFITS: body parts %s %s -> %s (hide %08X show %08X)", k.slug, r.id, ModeName(m), h, s);
    Request(r.name);
}
inline void ResetAll() {
    if (!g_planOk || g_cur < 0 || g_cur >= g_plan.nSkins) return;
    Skin& k = g_plan.skin[g_cur];
    if (!k.hide && !k.show) {
        snprintf(g_status, sizeof g_status, "%s: every part is already as the outfit has it", k.name);
        return;
    }
    const std::wstring path = SkinJsonPath(k.slug);
    const std::string j = SlugOk(k.slug) ? outfits::ReadSmallFile(path, 1024 * 1024) : std::string();
    const std::string out = j.empty() ? std::string() : WriteOverrides(j, 0, 0);
    if (out.empty() || !WriteFileAtomic(path, out)) {
        snprintf(g_status, sizeof g_status, "Could not save %s's body parts (skin.json) - nothing changed", k.name);
        return;
    }
    k.hide = k.show = 0;
    Publish();
    snprintf(g_status, sizeof g_status, "%s: every part as the outfit has it (saved; applying)", k.name);
    if (g_log) g_log("OUTFITS: body parts %s reset to Auto", k.slug);
    Request("reset");
}

// Page opened / A on the empty row.
inline void Refresh() {
    Load();
    g_nextCheck = 0;
}

// Worker, twice a second (cheap): files Mod Forge changed, the first apply after boot (overrides saved in game since the last
// bake), and a re-apply when the game reloaded the table (rows back to the baked value after a loading screen).
inline void Tick(ULONGLONG t, bool signalsOk) {
    if (InterlockedExchange(&g_reload, 0)) {
        if (Load() && signalsOk) {
            snprintf(g_status, sizeof g_status, "Body parts changed in Mod Forge: applying");
            if (g_log) g_log("OUTFITS: body parts changed by Mod Forge (its files changed)");
            Request("Mod Forge");
        }
        return;
    }
    if (t < g_nextCheck) return;
    g_nextCheck = t + 3000;
    if (!signalsOk) return;
    if (!g_bootDone) {
        g_bootDone = true;
        Load();
    }
    if (!g_planOk || !g_nRows || outfits::g_pending || g_blocked) return;
    if (outfits::g_ensure) outfits::g_ensure();
    if (!ofaddr::g.body.ok) return;
    uint8_t* d = nullptr;
    uint32_t n = 0;
    if (!ReadTable(d, n)) return;
    bool need = false;
    AcquireSRWLockShared(&g_lock);
    __try {
        for (int i = 0; i < g_nRows && !need; ++i)
            if ((uint32_t)g_rowNo[i] < n && RowKey(d, (uint32_t)g_rowNo[i]) == g_rowKey[i]) {
                const uint32_t m = RowMask(d, (uint32_t)g_rowNo[i]);
                need = m != g_want[i] && (m == g_rowBaked[i] || (g_have[i] && m == g_wrote[i]));
            }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        need = false;
    }
    ReleaseSRWLockShared(&g_lock);
    if (need) {
        if (g_log) g_log("OUTFITS: body parts differ from the table in memory (saved changes / reloaded table): applying");
        Request("saved body parts");
    }
}

// ---- page helpers ----------------------------------------------------------------------------------------------------
// Region rows shown: named regions always, Advanced ones only while open. Returns the count (indexes into g_plan.region).
inline int VisibleRegions(int* out, int cap) {
    int n = 0;
    if (!g_planOk) return 0;
    for (int i = 0; i < g_plan.nRegions && n < cap; ++i)
        if (!g_plan.region[i].Advanced() || g_adv) out[n++] = i;
    return n;
}
inline bool AnyAdvanced() {
    for (int i = 0; i < g_plan.nRegions; ++i)
        if (g_plan.region[i].Advanced()) return true;
    return false;
}
inline const Skin* Current() { return g_planOk && g_cur >= 0 && g_cur < g_plan.nSkins ? &g_plan.skin[g_cur] : nullptr; }
inline void Cycle(int dir) {
    if (!g_planOk || g_plan.nSkins < 1) return;
    g_cur = (g_cur + (dir < 0 ? g_plan.nSkins - 1 : 1)) % g_plan.nSkins;
}

}  // namespace outfitbody
