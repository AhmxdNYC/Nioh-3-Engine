// site_format.h - what the report site takes in a crash record today, copied from site/api/crash.py. It answers 400 to any other log
// group or setting, and the whole record would be lost. So these names are the site's, not a list of our mods: which mod has a file is
// asked from Core's table (roster.h), and every other mod is in the record with its version ("mods") and its newest lines ("last").
// Test: tests/run_crashupload_test.py compares this with site/api/crash.py.
#pragma once
#include <cstring>

namespace site_format {

constexpr const char* kSuite = "EngineFix";  // the "mod" of a record, and the group of the newest log lines of the session

// "log": the groups with a place of their own; key = the module's file name without Nioh3 (roster::ByKey). wide = lines of up to 2047 characters (else 200). last = its lines are
// also in "last" (not one that writes a line every second).
// Boss Match's group is Boss Rush's now, which it became a part of; the site knows the old name only.
struct Group { const char* name; const wchar_t* key; bool wide, last; };
constexpr Group kGroups[] = {{"BossRematch", L"BossRush", false, true}, {"Training", L"Training", true, true}, {"CamKiProbe", L"CamKiProbe", false, false}};

// "settings": numeric values of these keys only, and whose ini they are in. name = what the site calls that mod: the soul core forms
// were part of Boss Rematch once.
struct Settings { const char* name; const wchar_t* key; };
constexpr Settings kSettings[] = {{"BossRematch", L"SoulCores"}, {"Training", L"Training"}};
inline bool TakesSetting(const char* name, const char* sec, const char* key) {
    static const char* const kSummon[] = {"KiBreakLog", "KiBreakNoFinisher", "KiBreakActFix", "KiBreakActFixMode", "KiBreakActBadIds", "KiBreakActGoodId",
                                          "MoveBlock", "MoveBlockFallback", "PlayerNoDeath", "SessionNoDeath", "PlayerCantDie"};
    static const char* const kTraining[] = {"RepeatGapMs", "BossAggro", "AggroFace", "AggroRangeCm", "AggroWalkTimeoutMs"};
    if (!strcmp(name, "BossRematch")) return !_stricmp(sec, "Spirit") && !_stricmp(key, "SoulCoreForms");
    if (!_stricmp(sec, "Summon"))
        for (const char* k : kSummon) if (!_stricmp(key, k)) return true;
    if (!_stricmp(sec, "Training"))
        for (const char* k : kTraining) if (!_stricmp(key, k)) return true;
    return !_strnicmp(sec, "Moves.", 6) && sec[6] && strspn(sec + 6, "0123456789") == strlen(sec + 6) &&
           (!_stricmp(key, "RepeatGapMs") || (!_strnicmp(key, "0x", 2) && key[2] && strspn(key + 2, "0123456789abcdefABCDEF") == strlen(key + 2)));
}
inline bool Numeric(const char* s) { return strspn(s, "0123456789abcdefABCDEFxX,+-. \t") == strlen(s); }  // "" is a list left empty on purpose

}  // namespace site_format
