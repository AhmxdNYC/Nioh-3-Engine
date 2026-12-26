// reset_svc.h - the service "reset" (shared/abi/reset_abi.h): one "reset to defaults" for all mods. The words and the question are in reset_calc.h; here are the
// owners that were added, the lock and the order of the calls. Only the Menu tool includes it (tool_services.h) and the tests (common/tests/reset_fake.h).
// What the menu itself knows comes through g_host: the manifest rows of a mod, its own settings and the page sections, and whether a run is on.
#pragma once
#include <windows.h>
#include "reset_calc.h"

namespace resetsvc {
struct Host {
    int (*differ)(const char* mod) = nullptr;       // manifest rows of that mod that are not at their default; NULL = of every mod
    int (*reset)(const char* mod) = nullptr;        // sets them back; how many could not be
    int (*menuDiffer)() = nullptr;                  // the menu's own settings and the page sections ("Reset all mods", the menu's thread)
    int (*menuReset)() = nullptr;
    bool (*running)() = nullptr;                    // a run is on, or a save is held
    bool (*harmless)(const char* mod) = nullptr;    // a mod without an owner that cannot change a run
    void (*log)(const char* line) = nullptr;
};
inline Host g_host;
inline resetcalc::Book g_book;
inline resetcalc::Ask g_ask;
inline SRWLOCK g_lock = SRWLOCK_INIT;
struct Hold { Hold() { AcquireSRWLockExclusive(&g_lock); } ~Hold() { ReleaseSRWLockExclusive(&g_lock); } };

inline resetcalc::Book Owners() { Hold h; return g_book; }
inline bool Asked(const char* what) { Hold h; return g_ask.Press(what, GetTickCount64()); }
inline void DropAsk() { Hold h; g_ask.Drop(); }
inline int32_t Add(const N3ResetOwner* o) { Hold h; return resetcalc::Add(g_book, o); }
inline void Say(char* s, int32_t n, const char* t) { if (s && n > 0) std::snprintf(s, (size_t)n, "%s", t); }
inline void Log(const char* what, const char* say) { char b[400]; std::snprintf(b, sizeof b, "reset %s: %s", what, say); if (g_host.log) g_host.log(b); }

// Why not now, or NULL. An owner knows best (a match of its own is on); the menu asks the Trips tool for a run of anybody.
inline const char* Blocked(const N3ResetOwner* o, bool harmless) {
    if (o && o->busy) if (const char* why = o->busy()) return why;
    return !harmless && g_host.running && g_host.running() ? resetcalc::kBlocked : nullptr;
}
inline int32_t Finish(const char* what, char* say, int32_t n, int asked, int failed) {
    char b[200];
    const int32_t r = resetcalc::SayDone(b, sizeof b, asked, failed);
    Log(what, b);
    Say(say, n, b);
    return r;
}
inline int Count(const N3ResetOwner& o, int page) { const int d = o.differ(page); return d > 0 ? d : 0; }

inline int32_t PressMod(const char* mod, const char* name, char* say, int32_t n) {  // name: what the player reads when the mod has no owner
    const resetcalc::Book b = Owners();
    const int i = resetcalc::Find(b, mod);
    const N3ResetOwner* o = i >= 0 ? &b.o[i] : nullptr;
    const bool harmless = o ? (o->flags & N3RESET_F_HARMLESS) != 0 : g_host.harmless && g_host.harmless(mod);
    if (const char* why = Blocked(o, harmless)) { DropAsk(); Say(say, n, why); return N3RESET_REFUSED; }
    const int rows = g_host.differ ? g_host.differ(mod) : 0, own = o ? Count(*o, 0) : 0, all = rows + own;
    if (!all) { DropAsk(); return Finish(mod, say, n, 0, 0); }
    if (!Asked(mod)) {
        char t[320];
        resetcalc::SayAsk(t, sizeof t, all, o ? o->name : name ? name : mod, o ? o->keeps : nullptr);
        Say(say, n, t);
        return N3RESET_ASK;
    }
    int failed = rows && g_host.reset ? g_host.reset(mod) : 0;
    if (own) failed += o->reset(0);
    return Finish(mod, say, n, all, failed);
}
// The menu's thread. Every owner is asked first: one that says no stops it all, so nothing is half reset.
inline int32_t PressAll(char* say, int32_t n) {
    const resetcalc::Book b = Owners();
    const char* why = Blocked(nullptr, false);
    for (int i = 0; i < b.n && !why; ++i) if (b.o[i].busy) why = b.o[i].busy();
    if (why) { DropAsk(); Say(say, n, why); return N3RESET_REFUSED; }
    const int rows = g_host.differ ? g_host.differ(nullptr) : 0, menu = g_host.menuDiffer ? g_host.menuDiffer() : 0;
    int own[resetcalc::kOwners] = {}, all = rows + menu;
    for (int i = 0; i < b.n; ++i) all += own[i] = Count(b.o[i], 0);
    if (!all) { DropAsk(); return Finish("all", say, n, 0, 0); }
    if (!Asked("*")) {
        char t[320];
        resetcalc::SayAsk(t, sizeof t, all, nullptr, nullptr);
        Say(say, n, t);
        return N3RESET_ASK;
    }
    int failed = rows && g_host.reset ? g_host.reset(nullptr) : 0;
    if (menu && g_host.menuReset) failed += g_host.menuReset();
    for (int i = 0; i < b.n; ++i) if (own[i]) failed += b.o[i].reset(0);
    return Finish("all", say, n, all, failed);
}
inline int32_t Press(int32_t id, int32_t page, char* say, int32_t n) {
    const resetcalc::Book b = Owners();
    if (id < 1 || id > b.n) { Say(say, n, "That does not work right now."); return N3RESET_REFUSED; }
    const N3ResetOwner& o = b.o[id - 1];
    if (!page) return PressMod(o.mod, o.name, say, n);
    DropAsk();
    if (const char* why = Blocked(&o, (o.flags & N3RESET_F_HARMLESS) != 0)) { Say(say, n, why); return N3RESET_REFUSED; }
    const int differ = Count(o, page);
    return Finish(o.mod, say, n, differ, differ ? o.reset(page) : 0);
}
inline const char* Text(int32_t row, int32_t part) { return resetcalc::Text(row, part); }
inline const N3ResetApi kReset = {N3_SVC_HDR(N3ResetApi, N3_RESET_VERSION), Add, Press, Text};
}  // namespace resetsvc
