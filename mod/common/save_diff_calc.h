// save_diff_calc.h - B4 save discipline (audit M1): the in-game save writes ONLY the keys the player changed.
// Pure logic, no Win32. Included by menu/save.h inside menu.cpp's namespace, so it has no #include of its own: the
// includer provides <string>, <vector> and <cstring> (menu.cpp does; tests/save_diff_test.cpp does too).
//
// Model: an entry list is flat (section, key, value) triples, exactly what StartSave builds from in-memory state.
//   base  = the list as it was when the last save ran (or the menu was last idle and clean).
//   now   = the list at save time.
// A key is written only when its value in `now` differs from `base`, or it is new in `now` (a row that only appears once
// the player touched it, such as Overlay OffsetX). Keys the player never touched keep whatever is on disk, so a Mod Forge
// edit made while the game runs survives the next in-game save.
// Companions: some keys only make sense together. When any trigger key of a group is written, its companions are
// written too, even if unchanged (ExtraPerf levels need Preset = 0, or the file's preset overrides them next launch).
// A companion never triggers a write by itself.
// Absorb: when Mod Forge's live reload changes in-memory state, that change came from the file, not from the player, so
// the baseline takes it in (it must not be written back as a player edit).
#pragma once

namespace savediff {

struct Group {
    const wchar_t* section;
    const wchar_t* const* triggers;  // null-terminated key list; null = every key of the section that is not a companion
    const wchar_t* const* companions;  // null-terminated
};

inline bool KeyEq(const wchar_t* a, const wchar_t* b) { return _wcsicmp(a, b) == 0; }  // ini keys are case-insensitive

inline bool InList(const wchar_t* const* list, const wchar_t* key) {
    if (!list) return false;
    for (; *list; ++list)
        if (KeyEq(*list, key)) return true;
    return false;
}

// Index of (sec, key) in a triple list, from the end (a later duplicate wins, as it would on disk); -1 = absent.
inline long Find(const std::vector<std::wstring>& triples, const std::wstring& sec, const std::wstring& key) {
    for (size_t i = triples.size() / 3; i-- > 0;)
        if (KeyEq(triples[i * 3].c_str(), sec.c_str()) && KeyEq(triples[i * 3 + 1].c_str(), key.c_str())) return (long)(i * 3);
    return -1;
}

inline bool IsCompanion(const Group* groups, size_t n, const std::wstring& sec, const std::wstring& key) {
    for (size_t g = 0; g < n; ++g)
        if (KeyEq(groups[g].section, sec.c_str()) && InList(groups[g].companions, key.c_str())) return true;
    return false;
}

inline bool Triggers(const Group& g, const std::wstring& sec, const std::wstring& key) {
    if (!KeyEq(g.section, sec.c_str()) || InList(g.companions, key.c_str())) return false;
    return !g.triggers || InList(g.triggers, key.c_str());
}

// The triples of `now` to write. baseValid = false (no baseline was ever taken) keeps the old behaviour: write all.
inline std::vector<std::wstring> Pick(const std::vector<std::wstring>& base, bool baseValid, const std::vector<std::wstring>& now,
                                      const Group* groups, size_t ngroups) {
    if (!baseValid) return now;
    const size_t n = now.size() / 3;
    std::vector<char> take(n, 0);
    std::vector<char> fire(ngroups, 0);
    for (size_t i = 0; i < n; ++i) {
        const std::wstring& sec = now[i * 3];
        const std::wstring& key = now[i * 3 + 1];
        if (IsCompanion(groups, ngroups, sec, key)) continue;
        const long b = Find(base, sec, key);
        if (b >= 0 && base[(size_t)b + 2] == now[i * 3 + 2]) continue;
        take[i] = 1;
        for (size_t g = 0; g < ngroups; ++g)
            if (Triggers(groups[g], sec, key)) fire[g] = 1;
    }
    for (size_t i = 0; i < n; ++i) {
        if (take[i]) continue;
        for (size_t g = 0; g < ngroups && !take[i]; ++g)
            if (fire[g] && KeyEq(groups[g].section, now[i * 3].c_str()) && InList(groups[g].companions, now[i * 3 + 1].c_str()))
                take[i] = 1;
    }
    std::vector<std::wstring> out;
    for (size_t i = 0; i < n; ++i)
        if (take[i]) out.insert(out.end(), now.begin() + (long)(i * 3), now.begin() + (long)(i * 3 + 3));
    return out;
}

// A save that failed for good keeps its keys: the next one writes them too, unless it has a newer value for the same key.
inline void AddUnsaved(std::vector<std::wstring>& job, const std::vector<std::wstring>& left) {
    for (size_t i = 0; i + 2 < left.size(); i += 3)
        if (Find(job, left[i], left[i + 1]) < 0) job.insert(job.end(), left.begin() + (long)i, left.begin() + (long)(i + 3));
}
// Another program (a virus scanner, a backup, an editor) can hold the ini for a moment: that often a save tries, with a pause.
inline constexpr int kSaveTries = 12;
inline constexpr unsigned long kSavePauseMs = 250;

// A live reload moved in-memory state from `before` to `after`: those moves are the file's, not the player's.
// Every key whose value changed (or appeared) between the two becomes the baseline value.
inline void Absorb(std::vector<std::wstring>& base, const std::vector<std::wstring>& before, const std::vector<std::wstring>& after) {
    for (size_t i = 0; i + 2 < after.size(); i += 3) {
        const long p = Find(before, after[i], after[i + 1]);
        if (p >= 0 && before[(size_t)p + 2] == after[i + 2]) continue;
        const long b = Find(base, after[i], after[i + 1]);
        if (b >= 0) base[(size_t)b + 2] = after[i + 2];
        else base.insert(base.end(), after.begin() + (long)i, after.begin() + (long)i + 3);
    }
}

}  // namespace savediff
