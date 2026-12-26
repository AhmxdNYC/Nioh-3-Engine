// reset_rows.h - "reset to defaults" (shared/reset_svc.h), the part the menu does itself: the manifest rows of every mod. A mod with a manifest needs to add nothing.
// Any thread: a mod's own page asks from a thread of its own, so the rows are a list of their own under a lock (Fill, from modtabs::Load) and a reset only
// marks the open page as old (g_stale, menu's thread).
// Not rows: what Mod Forge's "Reset all mods" keeps too (menu_reset_keeps_gen.h: codes, names, the switch for a whole mod), hotkeys, text and copy rows, and the pages the menu makes from other people's files (no defaults known).
#pragma once
#include <atomic>
#include <memory>
#include "../../../common/catsec.h"  // SectionText, WriteWaiting
#include "reset_keeps.h"

namespace resetrows {
struct Row { std::wstring section, key; int def; n3m::Row clamp; };
struct Mod { std::string name; bool harmless = false; std::wstring ini; std::vector<Row> rows; };
using List = std::vector<Mod>;
inline std::shared_ptr<const List> g_list;
inline SRWLOCK g_lock = SRWLOCK_INIT;
inline std::atomic<bool> g_stale{false};

inline std::shared_ptr<const List> Now() {
    AcquireSRWLockShared(&g_lock);
    auto l = g_list;
    ReleaseSRWLockShared(&g_lock);
    return l;
}
inline void Fill(List&& l) {
    auto p = std::make_shared<const List>(std::move(l));
    AcquireSRWLockExclusive(&g_lock);
    g_list.swap(p);
    ReleaseSRWLockExclusive(&g_lock);
}
inline bool IsHotkey(const n3m::Manifest& m, const n3m::Row& r) {
    if (r.type == n3m::kKey) return true;
    for (const auto& h : m.hotkeys) if (n3m::Lower(h.section) == n3m::Lower(r.section) && n3m::Lower(h.key) == n3m::Lower(r.key)) return true;
    return false;
}
template <class Wide>
inline Mod Of(const n3m::Manifest& m, const std::wstring& ini, bool harmless, Wide&& W) {
    Mod o;
    o.name = m.name; o.ini = ini; o.harmless = harmless;
    for (const auto* list : {&m.rows, &m.comboRows})
        for (const n3m::Row& r : *list)
            if (!r.Texty() && !IsHotkey(m, r) && !Kept(r.section.c_str(), r.key.c_str())) o.rows.push_back({W(r.section), W(r.key), r.def, r});
    return o;
}
// The rows of one mod's file that are not at their default; the menu shows a value it does not know as the nearest it does (n3m::Clamp).
template <class F>
inline void EachMoved(const Mod& m, F&& f) {
    catsec::SectionText file(m.ini);
    for (const Row& r : m.rows) {
        const std::wstring v = file.Get(r.section, r.key, L"");
        if (!v.empty() && n3m::Clamp(r.clamp, _wtoi(v.c_str())) != r.def) f(r);
    }
}
template <class F>
inline void EachMod(const char* mod, F&& f) {  // NULL = all
    if (const auto l = Now())
        for (const Mod& m : *l) if (!m.rows.empty() && (!mod || !_stricmp(m.name.c_str(), mod))) f(m);
}
inline int Differ(const char* mod) {
    int n = 0;
    EachMod(mod, [&](const Mod& m) { EachMoved(m, [&](const Row&) { ++n; }); });
    return n;
}
inline int Reset(const char* mod) {
    int failed = 0;
    EachMod(mod, [&](const Mod& m) {
        std::vector<const Row*> rows;
        EachMoved(m, [&](const Row& r) { rows.push_back(&r); });
        for (const Row* r : rows)
            if (catsec::WriteWaiting([&] { return WritePrivateProfileStringW(r->section.c_str(), r->key.c_str(), std::to_wstring(r->def).c_str(), m.ini.c_str()) != 0; })) ++failed;
        if (!rows.empty()) WritePrivateProfileStringW(nullptr, nullptr, nullptr, m.ini.c_str());
    });
    g_stale = true;
    return failed;
}
inline bool Has(const char* mod) { bool any = false; EachMod(mod, [&](const Mod&) { any = true; }); return any; }
inline bool Harmless(const char* mod) { bool yes = false; EachMod(mod, [&](const Mod& m) { yes = m.harmless; }); return yes; }
}  // namespace resetrows
