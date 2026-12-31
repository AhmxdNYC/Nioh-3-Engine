// consent_calc.h - the "Share data" rule. One owner writes one key ([Report] ShareData, in the ini of whoever runs the reports);
// nobody else keeps a copy and no other file is ever asked. Only a plain 1 is a yes: a missing, empty or unclear value is off.
// Pure. Test: tools/reports/tests/reports_core_test.cpp.
#pragma once
#include <cstdint>

namespace consent {

constexpr const wchar_t kSection[] = L"Report";
constexpr const wchar_t kKey[] = L"ShareData";
// 1 = the question "Share crash and bug data?" was on the screen, in the game or in Mod Forge. It is written as the question appears,
// with ShareData still off: closing it, a crash or a killed program all count as no, and nobody is asked twice.
constexpr const wchar_t kAskedKey[] = L"ShareAsked";

// the value as the ini gives it (nullptr / "" = no such key)
inline bool On(const wchar_t* v) {
    if (!v) return false;
    while (*v == L' ' || *v == L'\t') ++v;
    if (*v != L'1') return false;
    for (++v; *v == L' ' || *v == L'\t'; ++v) {}
    return *v == 0;
}

// A yes from before the question existed is an answer too.
inline bool Asked(const wchar_t* asked, const wchar_t* share) { return On(asked) || On(share); }

// What the owner may do for a state of the switch. Everything that touches the network or prepares for it goes through here.
struct May {
    bool installId;     // create or read the install id
    bool record;        // keep a crash record for upload
    bool send;          // open a connection to the report site
    bool dropPending;   // records of an earlier session that were never sent are deleted
};
inline constexpr May For(bool shareOn) { return {shareOn, shareOn, shareOn, !shareOn}; }

// Flipping the switch: it always counts at once. A yes that could not be written lasts this session only; a no that could not be
// written would come back as a yes at the next start, so the player must be told (keepsOldYes).
struct Flip { bool on, saved, keepsOldYes; };
inline constexpr Flip Set(bool on, bool written, bool fileSaysYes) { return {on, written, !on && !written && fileSaysYes}; }

}  // namespace consent
