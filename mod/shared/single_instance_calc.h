// single_instance_calc.h - report #303: only ONE Nioh3Engine.asi may run per process. Pure rules (no Windows calls), tested by
// mod/n3engine/tests/single_instance_test.cpp; mod/n3engine/src/loader.cpp supplies the shared table (a named page keyed by the process id) and the atomics.
//
// Any ASI loader (Ultimate ASI Loader as dinput8/winmm/version, a dinput8 proxy) loads *.asi from the game folder AND from
// scripts\, plugins\ and update\. A copy of our loader left in one of those folders is mapped as a separate module, and
// without this guard each copy would start its own loader thread. Rules:
//   - every copy registers its path in the table (DllMain, serialized by the loader lock),
//   - the game-folder copy is preferred: a copy outside the game folder never claims while <game>\Nioh3Engine.asi exists
//     (that one is or will be loaded too, whatever order the ASI loader uses),
//   - otherwise the first copy to claim wins (an atomic compare-exchange on the owner slot); every other copy is inert:
//     no Core.dll, no modules, no hooks, no thread, one log line naming its path.
//   - the active game-folder copy moves the duplicates found on disk to Nioh3-old-asi-backup\<time>\<folder>\, so the next
//     launch has one copy (the stale-.asi move-aside of v2.0.4 / report #274).
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>

namespace n3single {

constexpr uint32_t kMagic = 0x4E334C31u;  // "N3L1"
constexpr int kMaxCopies = 8;
constexpr int kPathLen = 260;

// The shared page. Zero-filled by the OS on creation; the first copy writes magic/size.
struct Table {
    uint32_t magic;
    uint32_t size;
    volatile long owner;  // slot + 1 of the active copy, 0 = none yet
    volatile long count;  // copies registered (may exceed kMaxCopies; only the first kMaxCopies keep a path)
    wchar_t path[kMaxCopies][kPathLen];
};

// "Local\Nioh3Engine.Loader.<pid>": one name per process, so two games (or a test exe) never see each other.
inline void TableName(uint32_t pid, wchar_t* out, size_t n) { swprintf(out, n, L"Local\\Nioh3Engine.Loader.%u", pid); }

inline wchar_t Lower(wchar_t c) { return (c >= L'A' && c <= L'Z') ? (wchar_t)(c - L'A' + L'a') : c; }
inline bool EqI(const wchar_t* a, const wchar_t* b, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        if (Lower(a[i]) != Lower(b[i])) return false;
        if (!a[i]) return true;
    }
    return true;
}
// Length of the folder part including the last separator ("C:\G\x.asi" -> 5); 0 when there is none.
inline size_t DirLen(const wchar_t* p) {
    size_t k = 0;
    for (size_t i = 0; p && p[i]; ++i)
        if (p[i] == L'\\' || p[i] == L'/') k = i + 1;
    return k;
}
// Is this .asi in the game folder itself (the folder of Nioh3.exe), not in scripts\ / plugins\ / update\ or anywhere else?
inline bool InGameRoot(const wchar_t* self, const wchar_t* exe) {
    if (!self || !exe) return false;
    const size_t a = DirLen(self), b = DirLen(exe);
    return a && a == b && EqI(self, exe, a);
}
// The path below the game folder ("C:\G\scripts\x.asi" -> "scripts\x.asi"), or nullptr when the path is not under it.
inline const wchar_t* RelUnder(const wchar_t* path, const wchar_t* exe) {
    if (!path || !exe) return nullptr;
    const size_t b = DirLen(exe);
    if (!b || wcslen(path) <= b || !EqI(path, exe, b)) return nullptr;
    return path + b;
}

// May this copy try to become the active one? Not when it sits outside the game folder and the game folder has its own copy.
inline bool MayClaim(bool selfInRoot, bool rootCopyOnDisk) { return selfInRoot || !rootCopyOnDisk; }

struct Reg {
    int slot = -1;        // table slot holding our path (-1: table full)
    bool active = false;  // this copy runs the loader
    int owner = -1;       // slot of the active copy when known (-1: none registered yet, e.g. the game-folder copy loads later)
};

// Register one copy. inc(&count) returns the incremented value; cas(&owner, newValue, comparand) returns the previous value
// (InterlockedIncrement / InterlockedCompareExchange in the loader, plain code in the tests).
template <class Inc, class Cas>
inline Reg Register(Table& t, const wchar_t* self, bool selfInRoot, bool rootCopyOnDisk, Inc inc, Cas cas) {
    Reg r;
    if (t.magic != kMagic) { t.magic = kMagic; t.size = (uint32_t)sizeof(Table); }
    const long n = inc(&t.count);
    if (n >= 1 && n <= kMaxCopies) {
        r.slot = (int)(n - 1);
        size_t i = 0;
        for (; self && self[i] && i + 1 < (size_t)kPathLen; ++i) t.path[r.slot][i] = self[i];
        t.path[r.slot][i] = 0;
    }
    if (MayClaim(selfInRoot, rootCopyOnDisk)) {
        // a full table still lets the first copy run (slot -1 claims with the marker kMaxCopies + 1)
        const long mine = r.slot >= 0 ? r.slot + 1 : kMaxCopies + 1;
        const long prev = cas(&t.owner, mine, 0L);
        r.active = prev == 0;
        if (!r.active && prev >= 1 && prev <= kMaxCopies) r.owner = (int)(prev - 1);
        if (r.active) r.owner = r.slot;
    } else if (t.owner >= 1 && t.owner <= kMaxCopies) {
        r.owner = (int)(t.owner - 1);
    }
    return r;
}

// The one line an inert copy writes into <game>\Nioh3Engine.log (UTF-8 paths). owner = the active copy's path when it is
// registered already, else the game-folder copy that will run (rootCopy), else empty.
inline void InertLine(char* out, size_t n, const char* self, const char* owner, const char* rootCopy) {
    const char* who = owner && *owner ? owner : rootCopy && *rootCopy ? rootCopy : "another copy";
    snprintf(out, n,
             "inert duplicate %s: Nioh3Engine.asi already runs from %s in this process, so this copy loads nothing (no Core, no "
             "mods, no hooks). Keep only the game-folder Nioh3Engine.asi (report #303)",
             self && *self ? self : "?", who);
}

// Folders the ASI loaders scan besides the game folder; a copy of ours there is a duplicate the active copy moves aside.
constexpr int kDupDirs = 3;
inline const wchar_t* DupDir(int i) {
    static const wchar_t* const d[kDupDirs] = {L"update\\", L"scripts\\", L"plugins\\"};
    return i >= 0 && i < kDupDirs ? d[i] : L"";
}

// Should the active copy move this registered duplicate aside? Only when the active copy is the game-folder one (so the player
// keeps a working copy), only files below the game folder, never the active copy itself, never a file in a backup folder.
inline bool MoveAside(const wchar_t* dupPath, const wchar_t* selfPath, const wchar_t* exe, bool activeInRoot) {
    if (!activeInRoot || !dupPath || !*dupPath) return false;
    const wchar_t* rel = RelUnder(dupPath, exe);
    if (!rel) return false;
    const size_t n = wcslen(dupPath);
    if (selfPath && wcslen(selfPath) == n && EqI(dupPath, selfPath, n)) return false;
    static const wchar_t kBak[] = L"Nioh3-old-asi-backup\\";
    if (EqI(rel, kBak, wcslen(kBak))) return false;
    return true;
}

}  // namespace n3single
