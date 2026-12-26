// reset_calc.h - the pure part of "reset to defaults" (shared/abi/reset_abi.h): the owners, the question before a big reset, the words. No Windows, no Core.
// reset_svc.h runs it; test: tools/menu/tests/reset_test.cpp.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "abi/reset_abi.h"

namespace resetcalc {
constexpr int kOwners = 48;
constexpr uint64_t kAskMs = 10000;  // so long the second press counts
constexpr int kAll = -1;            // Ask::what of "Reset all mods"

struct Book {
    N3ResetOwner o[kOwners] = {};
    int n = 0;
};
inline bool Same(const char* a, const char* b) {
    if (!a || !b) return false;
    for (; *a && *b; ++a, ++b) if ((*a | 32) != (*b | 32)) return false;
    return !*a && !*b;
}
inline int32_t Add(Book& b, const N3ResetOwner* o) {
    if (!o || o->size < sizeof *o || !o->mod || !o->mod[0] || !o->name || !o->name[0] || !o->differ || !o->reset) return 0;
    int i = 0;
    while (i < b.n && !Same(b.o[i].mod, o->mod)) ++i;
    if (i == kOwners) return 0;
    b.o[i] = *o;
    if (i == b.n) ++b.n;
    return i + 1;
}
inline int Find(const Book& b, const char* mod) { for (int i = 0; i < b.n; ++i) if (Same(b.o[i].mod, mod)) return i; return -1; }

// Two presses: the first asks. Another mod, or too late = asked again.
struct Ask {
    char what[40] = "";
    uint64_t until = 0;
    bool Press(const char* w, uint64_t now) {  // true = that was the second one
        const bool yes = until && now < until && !std::strncmp(what, w, sizeof what - 1);
        std::snprintf(what, sizeof what, "%s", w);
        until = yes ? 0 : now + kAskMs;
        return yes;
    }
    void Drop() { until = 0; }
};

inline const char* Text(int row, int part) {
    static const char* const t[3][3] = {
        {"Reset this page", "A: reset", "Sets the settings on this page back to their defaults, now."},
        {"Reset this mod", "A: reset", "Sets all settings of this mod back to their defaults. It asks first. Hotkeys are separate and stay as they are."},
        {"Reset all mods", "A: reset", "Sets the settings of every mod and of this menu back to their defaults. It asks first. Saves, scores, trials, codes and outfits stay, and so does "
                                       "which mods are on. Hotkeys are separate and stay too."}};
    return row >= 0 && row < 3 && part >= 0 && part < 3 ? t[row][part] : "";
}
constexpr const char* kBlocked = "Not now: a run is on or your save is protected. Reset after it ends.";

// n settings differ. name = the mod, NULL = all mods; keeps: the owner's sentence
inline void SayAsk(char* s, size_t cap, int n, const char* name, const char* keeps) {
    if (!name) std::snprintf(s, cap, "%d setting%s of your mods %s not at the default. Press A again to reset %s. Hotkeys stay.", n, n == 1 ? "" : "s", n == 1 ? "is" : "are", n == 1 ? "it" : "them");
    else std::snprintf(s, cap, "%s: %d setting%s %s not at the default. Press A again to reset %s. Hotkeys stay.%s%s", name, n, n == 1 ? "" : "s", n == 1 ? "is" : "are", n == 1 ? "it" : "them",
                       keeps && keeps[0] ? " " : "", keeps ? keeps : "");
}
// asked = how many differed, failed = how many of them could not be set
inline int32_t SayDone(char* s, size_t cap, int asked, int failed) {
    if (asked <= 0) { std::snprintf(s, cap, "Everything here is at its default already."); return N3RESET_SAME; }
    const int done = failed >= asked ? 0 : asked - failed;
    if (failed > 0) { std::snprintf(s, cap, "%d reset, %d could not be saved. Try again.", done, failed); return N3RESET_PART; }
    std::snprintf(s, cap, "%d setting%s reset. A few work only after a restart.", done, done == 1 ? "" : "s");
    return N3RESET_DONE;
}
}  // namespace resetcalc
