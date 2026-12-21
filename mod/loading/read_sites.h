// read_sites.h - the game's 14 file-read call sites, once (M3 I-F2, docs/dev/rewrite-m3-io-notes.md H1).
// readprobe hooks them (index = its site number in logs and trace files), readfix serves at the sites marked RC / AQ,
// prefetch observes the PF sites and LoadStats counts the 7 sites with a read class. Before, the list existed four times
// (readprobe kRS, loadstats kSites kRead rows, readfix bitmasks over readprobe's order, docs); a reorder of one copy
// silently changed which sites readfix served. v2.02 RVAs; sources: notes\loading-ally-fixed.md 8.1, notes\loading.md §2.
#pragma once
#include <cstdint>

namespace readsites {

constexpr uint32_t kIatReadFile = 0x38E23B8, kIatReadFileEx = 0x38E26C8;

enum Role : uint8_t {
    kRC = 1,          // readfix RC may serve here (the 6 archive sites; never 1FD9CA3 = save data)
    kAQ = 2,          // readfix AQ may queue here (the 3 overlapped submit sites)
    kLazy = 4,        // readfix classifies unknown handles here (the layer sites whose handles FileOpenWin32 made)
    kOpenedOnly = 8,  // readfix takes only handles FileOpenWin32 opened after its hooks (FileStream site 32562BE)
    kPrefetch = 16,   // prefetch::Note observes this site
};

struct Site {
    uint32_t rva;
    int8_t ls;      // LoadStats read class (0 archive layer, 1 other), -1 = not a LoadStats site
    uint8_t roles;  // Role bits
    bool ex;        // ReadFileEx (else ReadFile)
    constexpr uint32_t Iat() const { return ex ? kIatReadFileEx : kIatReadFile; }
};

constexpr int kN = 14;  // 13 ReadFile + ReadFileEx (last)
constexpr Site kSites[kN] = {
    {0x311D17, 0, kRC | kLazy, false},
    {0x312DD2, 0, kRC | kLazy, false},
    {0x31305A, 0, kRC | kAQ | kLazy | kPrefetch, false},
    {0x3130D6, 0, kRC | kAQ | kLazy | kPrefetch, false},
    {0x740392, 1, kRC | kAQ | kLazy, false},
    {0x1FD9CA3, 1, 0, false},
    {0x32562BE, 1, kRC | kOpenedOnly, false},
    {0xAF5656, -1, 0, false},
    {0xBDCC46, -1, 0, false},
    {0xBF9485, -1, 0, false},
    {0xBF9647, -1, 0, false},
    {0xBF98E5, -1, 0, false},
    {0xBF9FC7, -1, 0, false},
    {0x631FD5, -1, kPrefetch, true},
};
constexpr int kEx = kN - 1;  // the ReadFileEx site
static_assert(kSites[kEx].ex, "ReadFileEx is the last site");

// bit i set = site i has the role
constexpr uint32_t Mask(uint8_t role) {
    uint32_t m = 0;
    for (int i = 0; i < kN; ++i)
        if (kSites[i].roles & role) m |= 1u << i;
    return m;
}
constexpr int LsCount() {
    int n = 0;
    for (int i = 0; i < kN; ++i) n += kSites[i].ls >= 0;
    return n;
}
static_assert(LsCount() == 7, "LoadStats logs \"%d/7 LoadStats sites\"");

}  // namespace readsites
