// tellbroken_calc.h - what the player is told when a tool with Tell= in its manifest cannot run (pure). Without this a broken Menu tool
// says nothing at all: every other message of ours is drawn by it. The loader names no tool: the text and the switches are the tool's own.
#pragma once
#include <string>
#include <vector>
#include "../../shared/n3manifest.h"
#include "../../shared/own_box.h"

namespace tellbroken {

enum Why { kFine = 0, kNotLoaded, kNotStarted, kOldCore };

// Of a tool's Nioh3Mod_Init: 0 = it said it cannot work (start_line.h N3_CANNOT_WORK), anything else = it runs.
inline Why AfterInit(bool ran, int result) { return ran && result != 0 ? kFine : kNotStarted; }

// The player has at least one of the TellWhen= switches on. value(section, key) = the ini's number, 1 when it is absent; no TellWhen= = always.
template <class ValueFn>
bool Wanted(const n3m::Manifest& m, ValueFn value) {
    for (const auto& w : m.tellWhen)
        if (value(w.first, w.second) != 0) return true;
    return m.tellWhen.empty();
}

inline std::wstring Text(const std::wstring& tell, const std::wstring& file, Why why) {
    std::wstring s = tell + L"\n\n";
    if (why == kNotLoaded) s += L"This file is missing or could not be loaded:\n" + file + L"\n(Antivirus programs sometimes remove it.)";
    else if (why == kNotStarted) s += L"This file could not start:\n" + file;
    else s += L"This file is from an older version:\n" + file;
    return s + N3BOX_REPAIR;
}

}  // namespace tellbroken
