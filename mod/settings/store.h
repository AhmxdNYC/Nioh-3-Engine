// Profile I/O is separate from the platform-independent value editor.
#pragma once
#include "model.h"
#include <array>
#include <string>
#include <windows.h>

namespace setting_ui {
inline std::wstring Wide(const char* s) {
    std::wstring out;
    while (*s) out.push_back((wchar_t)(unsigned char)*s++);
    return out;
}
template <size_t N>
struct Store {
    std::array<Value, N> values;
    // B4 save discipline (audit M1). `changed` means "edited in game this session" and drives the menu's
    // "restart to apply" marks, so it stays set. Whether a row still has to be WRITTEN is tracked here: a row is
    // written once per edit. Without this, a row edited once in game was rewritten by every later save, putting the
    // old in-game value back over a newer Mod Forge edit (store never cleared `changed`).
    std::array<unsigned, N> editSeq{};     // bumped by Change() (every in-game step, even back to an earlier value)
    std::array<unsigned, N> savedSeq{};    // editSeq when the row was last handed to a save
    std::array<std::string, N> savedText;  // text when the row was last handed to a save
    std::array<bool, N> saved{};           // the row was handed to a save at least once since Load
    void Load(const Def (&defs)[N], const wchar_t* ini) { LoadFrom(defs, [ini](const Def&) { return ini; }); }
    // iniOf(row) = the ini that row is saved in, for a table whose rows live in more than one file.
    template <class IniOf>
    void LoadFrom(const Def (&defs)[N], IniOf iniOf) {
        for (size_t i = 0; i < N; ++i) {
            values[i] = {Read(defs[i], iniOf(defs[i])), false};
            editSeq[i] = savedSeq[i] = 0;
            saved[i] = false;
            savedText[i].clear();
        }
    }
    // A row the player edited and that has not been saved since that edit.
    bool Unsaved(size_t i) const {
        return i < N && values[i].changed && (!saved[i] || editSeq[i] != savedSeq[i] || values[i].text != savedText[i]);
    }
    // Re-read the file for every row with no unsaved in-game edit (a Mod Forge or hand edit made while the game runs
    // shows up, and a later save cannot write a stale copy of it). Rows with an unsaved edit keep the player's value.
    // Returns the number of rows whose text changed.
    int Reload(const Def (&defs)[N], const wchar_t* ini) {
        int moved = 0;
        for (size_t i = 0; i < N; ++i) {
            if (Unsaved(i)) continue;
            std::string raw = Read(defs[i], ini);
            if (raw != values[i].text) { values[i].text = raw; ++moved; }
        }
        return moved;
    }
    bool Change(const Def (&defs)[N], size_t index, int dir) {
        if (index >= N) return false;
        std::string next;
        if (!Next(defs[index], values[index].text, dir, next)) return false;
        values[index] = {next, true};
        ++editSeq[index];
        return true;
    }
    // Emits only rows edited since they were last saved, then marks them saved (the flags clear; `changed` stays for the
    // menu marks). A failed write is logged by the caller; the value stays in memory and the next edit saves it again.
    template <class Sink>
    void Save(const Def (&defs)[N], Sink sink) {
        for (size_t i = 0; i < N; ++i) {
            if (!Unsaved(i) || defs[i].kind == Kind::Manual) continue;
            sink(Wide(defs[i].section).c_str(), Wide(defs[i].key).c_str(), Wide(values[i].text.c_str()));
            saved[i] = true;
            savedSeq[i] = editSeq[i];
            savedText[i] = values[i].text;
        }
    }

  private:
    static std::string Read(const Def& d, const wchar_t* ini) {
        wchar_t b[1024];
        GetPrivateProfileStringW(Wide(d.section).c_str(), Wide(d.key).c_str(), Wide(d.initial).c_str(), b,
                                 (DWORD)(sizeof(b) / sizeof(b[0])), ini);
        std::string raw;
        // Preserve manual unicode paths verbatim: they are never submitted to Save.
        for (const wchar_t* p = b; *p; ++p) raw.push_back(*p < 128 ? (char)*p : '?');
        return raw;
    }
};
}  // namespace setting_ui
