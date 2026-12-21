// sections_calc.h - EngineFix's page-section host, the pure part (shared/abi/sections_abi.h; audit #1). No Windows, no Core:
// tests/sections_test.cpp drives it with fake providers.
//
// A page section is a block of rows another mod owns, drawn in place on an EngineFix page. The host knows a fixed table of
// section services (kSlots in menu/sections.h) and where each goes; this file holds the row-id encoding, the per-slot cache
// (the last rows a provider gave; kept when it answers BUSY) and the cursor-by-key rules.
#pragma once
#include <cstdint>
#include <cstring>
#include "../../../shared/abi/sections_abi.h"

namespace seccalc {

constexpr int kRowsPerSlot = (int)N3SECTIONS_MAX_ROWS;  // 48
constexpr int kSlotMax = 8;  // menu/sections.h: one section per mod (anchors place its rows), 0..3 the performance DLLs, 4..7 free
constexpr int kIdSpan = kRowsPerSlot * kSlotMax;  // menu ids reserved for section rows

// Menu id of row `index` of slot `slot` (first = the first reserved id). -1 when out of range.
inline int RowId(int first, int slot, int index) {
    if (slot < 0 || slot >= kSlotMax || index < 0 || index >= kRowsPerSlot) return -1;
    return first + slot * kRowsPerSlot + index;
}
// Slot and index of a section row id; false for any other id.
inline bool Decode(int first, int id, int& slot, int& index) {
    if (id < first || id >= first + kIdSpan) return false;
    slot = (id - first) / kRowsPerSlot;
    index = (id - first) % kRowsPerSlot;
    return true;
}

struct Cache {
    uint32_t n = 0;
    N3SectionRow rows[N3SECTIONS_MAX_ROWS] = {};
};

// Valid table: header size covers v1, the callbacks a host needs are set, caps / reserved are 0.
inline bool ValidTable(const N3SectionProvider* p) {
    return p && N3_SECTIONS_HAS(p, change) && p->count && p->row && p->change && p->mod && p->host && !p->reserved;
}

// Refresh one slot's cache. on = the owner's Core flag is 1 and the service is valid; otherwise the section has no rows.
// BUSY (count or a row) keeps what was drawn last; any other failure empties the section. A row with key 0 is dropped.
inline void Refresh(const N3SectionProvider* p, bool on, Cache& c) {
    if (!on || !ValidTable(p)) {
        c.n = 0;
        return;
    }
    uint32_t n = 0;
    const int r = p->count(&n);
    if (r == N3SEC_BUSY) return;
    if (r != N3SEC_OK) {
        c.n = 0;
        return;
    }
    if (n > N3SECTIONS_MAX_ROWS) n = N3SECTIONS_MAX_ROWS;
    Cache next;
    for (uint32_t i = 0; i < n; ++i) {
        N3SectionRow row{};
        const int rr = p->row(i, &row, (uint32_t)sizeof row);
        if (rr == N3SEC_BUSY) return;  // half a refresh is never shown: keep the old rows whole
        if (rr != N3SEC_OK || !row.key) continue;
        row.header[sizeof row.header - 1] = 0;
        row.label[sizeof row.label - 1] = 0;
        row.tech[sizeof row.tech - 1] = 0;
        row.value[sizeof row.value - 1] = 0;
        row.what[sizeof row.what - 1] = 0;
        row.effect[sizeof row.effect - 1] = 0;
        row.anchor[sizeof row.anchor - 1] = 0;
        next.rows[next.n++] = row;
    }
    c = next;
}

// Index of the row with this key, -1 when gone.
inline int FindKey(const Cache& c, uint32_t key) {
    if (!key) return -1;
    for (uint32_t i = 0; i < c.n; ++i)
        if (c.rows[i].key == key) return (int)i;
    return -1;
}

// Index of the row standing for host row "<section>.<key>", -1 when the owner has none (then the host shows nothing there).
inline int FindAnchor(const Cache& c, const char* section, const char* key) {
    if (!section || !key) return -1;
    const size_t sl = std::strlen(section);
    for (uint32_t i = 0; i < c.n; ++i) {
        const char* a = c.rows[i].anchor;
        if (!std::strncmp(a, section, sl) && a[sl] == '.' && !std::strcmp(a + sl + 1, key)) return (int)i;
    }
    return -1;
}
inline bool InBlock(const N3SectionRow& r) { return r.anchor[0] == 0; }  // no anchor: shown in the section's block

// Draw a header line above row i: it has one and the row before it (in the same section) has a different one, or none.
inline bool HeaderAbove(const Cache& c, uint32_t i, const char* prevHeaderOnPage) {
    if (i >= c.n || !c.rows[i].header[0]) return false;
    const char* prev = i ? c.rows[i - 1].header : prevHeaderOnPage;
    return !prev || std::strcmp(prev, c.rows[i].header) != 0;
}

inline bool Selectable(const N3SectionRow& r) { return (r.flags & N3SEC_ROW_INFO) == 0; }

// Forward one press to the provider by key (never by index: rows may come and go between the draw and the press).
// Returns the provider's result; N3SEC_UNAVAILABLE when the table cannot take it.
inline int Press(const N3SectionProvider* p, uint32_t key, int dir, char* note, uint32_t cap) {
    if (note && cap) note[0] = 0;
    if (!ValidTable(p) || !key) return N3SEC_UNAVAILABLE;
    const int r = p->change(key, dir == N3SEC_DIR_RESET ? N3SEC_DIR_RESET : dir < 0 ? -1 : dir > 0 ? 1 : 0, note, cap);
    if (note && cap) note[cap - 1] = 0;
    return r;
}

}  // namespace seccalc
