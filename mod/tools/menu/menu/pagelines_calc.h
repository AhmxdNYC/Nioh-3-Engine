// pagelines_calc.h - every line of a hosted page of any length (shared/abi/pages_abi.h v4, copy_lines). Pure; tests/sections_test.cpp.
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>
#include "../../../shared/abi/pages_abi.h"

namespace pagelines {

inline bool Has(const N3PageProvider* p) { return N3PAGES_HAS(p, copy_lines) && (p->caps & N3PG_CAP_LIST) && p->copy_lines; }

// The whole page that belongs to a snapshot's generation. false = not now (busy, the page changed since the snapshot, or an older
// provider): `lines` is left as it was; the host shows the snapshot's own window, or what it drew last. chunk = lines per call.
inline bool Read(const N3PageProvider* p, uint64_t session, uint64_t generation, std::vector<N3PageLine>& lines, uint32_t chunk = 64) {
    if (!Has(p) || !chunk) return false;
    std::vector<N3PageLine> all;
    uint32_t total = 0;
    do {
        const uint32_t first = (uint32_t)all.size();
        all.resize((size_t)first + chunk);  // zeroed
        uint32_t now = 0;
        if (p->copy_lines(session, generation, first, chunk, all.data() + first, (uint32_t)sizeof(N3PageLine), &now) != N3PG_OK) return false;
        if (now > N3PAGES_MAX_LINES || (first && now != total)) return false;  // the parts do not belong together
        total = now;
    } while (all.size() < total);
    all.resize(total);
    for (N3PageLine& l : all)
        if (!std::memchr(l.row.text, 0, sizeof l.row.text) || l.row.selected > 1) return false;  // the snapshot's own rule
    lines.swap(all);
    return true;
}

// N3PG_CAP_NOTES: index of the " " line the page's notes come after; n = this page has none. text(i) = line i.
template <class T>
uint32_t NotesAt(const N3PageProvider* p, uint32_t n, T text) {
    if (!p || !(p->caps & N3PG_CAP_NOTES)) return n;
    for (uint32_t i = n; i-- > 0;) {
        const char* t = text(i);
        if (t[0] == ' ' && (!t[1] || (t[1] == '\t' && !t[2]))) return i;
    }
    return n;
}
// The footer's two parts: what the row does / how it applies. No line break: all of it is the second part.
inline const char* FooterApplies(const char* footer, char* what, size_t cap) {
    const char* nl = std::strchr(footer, '\n');
    const size_t k = nl ? (size_t)(nl - footer) < cap - 1 ? (size_t)(nl - footer) : cap - 1 : 0;
    std::memcpy(what, footer, k);
    what[k] = 0;
    return nl ? nl + 1 : footer;
}

}  // namespace pagelines
