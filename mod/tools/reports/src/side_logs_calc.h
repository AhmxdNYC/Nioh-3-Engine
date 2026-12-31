// side_logs_calc.h - which of several logs a report takes: the ones written last. Pure (tests/side_logs_test.cpp); side_logs_scan.h asks
// Core's table where they are.
#pragma once
#include <cwchar>
#include <string>
#include <vector>

namespace side_logs {

struct Found {
    std::wstring path, name;
    unsigned long long mtime;  // FILETIME as one number
    std::string mod;           // whose it is
    bool shared = false;       // Core's log: only the lines tagged with mod are this module's
};

// Newest first, one per file name, at most maxN.
inline std::vector<Found> PickNewest(std::vector<Found> all, size_t maxN) {
    std::vector<Found> out;
    for (size_t i = 0; i < all.size(); ++i) {
        size_t best = i;
        for (size_t j = i + 1; j < all.size(); ++j)
            if (all[j].mtime > all[best].mtime) best = j;
        std::swap(all[i], all[best]);
        bool dup = false;
        for (const Found& f : out) dup = dup || _wcsicmp(f.name.c_str(), all[i].name.c_str()) == 0;
        if (!dup) out.push_back(all[i]);
        if (out.size() >= maxN) break;
    }
    return out;
}

}  // namespace side_logs
