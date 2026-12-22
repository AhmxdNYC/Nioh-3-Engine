// liveflag_calc.h - pure rules of the v3 live on/off (Core flag table + loader dormant load). No Windows calls: tests/liveflag_test.cpp.
// [Mods] <Name> in Nioh3Engine.ini stays the single on/off key (Mods page and Mod Forge both write it).
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <wchar.h>
#include <string>
#include <utility>
#include <vector>

// Core.dll: which table a Nioh3Core_GetApi(want) caller gets. 0 = none, 2 = the v2 table (version 2, v2 size: an older loader /
// module checks version == 2), 3 = the v3 table (version 3, v3 size), 4 = the full v4 table. want 1 keeps getting the v2 table.
inline uint32_t CoreTableFor(uint32_t want, uint32_t have) {
    if (want == 0 || want > have) return 0;
    return want >= 4 ? 4u : want == 3 ? 3u : 2u;
}

// Loader: is this Core table usable, and as which version. 0 = no (ABI mismatch).
inline uint32_t LoaderCoreVersion(uint32_t version, uint32_t size, uint32_t v2size, uint32_t v3size) {
    if (version >= 3 && size >= v3size) return 3;
    if (version == 2 && size >= v2size) return 2;
    return 0;
}

// One section of Nioh3Engine.ini as one read gave it (GetPrivateProfileSectionW: "key=value\0key=value\0\0"). A file that is locked,
// missing or half written gives no keys, or not all of them. That is never an answer: whoever asks keeps what it knew (Merge, LiveFlagNext).
class Switches {
public:
    bool empty() const { return kv_.empty(); }
    void Parse(const wchar_t* multi) {
        kv_.clear();
        for (const wchar_t* p = multi; p && *p; p += wcslen(p) + 1) {
            const wchar_t* eq = wcschr(p, L'=');
            if (*p == L';' || !eq) continue;
            const std::wstring k = Trim(p, eq);
            if (!k.empty() && !Find(k.c_str())) kv_.push_back({k, Trim(eq + 1, eq + 1 + wcslen(eq + 1))});  // the first of two, as Windows reads it
        }
    }
    void Merge(const Switches& newer) {  // a key the newer read does not have stays
        for (const auto& n : newer.kv_) {
            bool had = false;
            for (auto& o : kv_)
                if (!_wcsicmp(o.first.c_str(), n.first.c_str())) { o.second = n.second; had = true; }
            if (!had) kv_.push_back(n);
        }
    }
    const wchar_t* Find(const wchar_t* key) const {  // nullptr = no such key
        for (const auto& e : kv_)
            if (!_wcsicmp(e.first.c_str(), key)) return e.second.c_str();
        return nullptr;
    }

private:
    static std::wstring Trim(const wchar_t* a, const wchar_t* b) {
        auto space = [](wchar_t c) { return c == L' ' || c == L'\t' || c == L'"'; };
        while (a < b && space(*a)) ++a;
        while (b > a && space(b[-1])) --b;
        return std::wstring(a, b);
    }
    std::vector<std::pair<std::wstring, std::wstring>> kv_;
};

// Core: the flag after a read of [Mods]. No value (no key, an empty one, no file) = as it was; anything but 0 is on, like the loader.
inline long LiveFlagNext(long was, const wchar_t* text) { return !text || !*text ? was : wcstol(text, nullptr, 10) != 0 ? 1 : 0; }

// Loader: is a mod on, from its [Mods] value as text ("" = the key is missing: the manifest's DefaultOn= decides).
inline bool ModOnFromIni(const wchar_t* text, bool defaultOn) {
    if (!text || !*text) return defaultOn;
    return wcstol(text, nullptr, 10) != 0;
}

// Load decision for one mod. enabled = [Mods] says on; liveToggle = its manifest has LiveToggle=1 (it reads its Core flag and stays
// idle until that turns 1); loadWhenOff = LoadWhenOff=1 (its Init undoes what it changed on disk); dormantOk = Core has v3 flags.
// 0 = skip ("off"), 1 = load normally, 2 = load dormant (idle until the flag turns on), 3 = load to clean up (off until a restart).
inline int LoaderLoadKind(bool enabled, bool liveToggle, bool loadWhenOff, bool dormantOk) {
    if (enabled) return 1;
    if (!dormantOk) return 0;  // without the flag its Init would take itself for on
    return liveToggle ? 2 : loadWhenOff ? 3 : 0;
}
