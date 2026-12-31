// sections_calc.h - the menu's page-section host, the pure part (shared/abi/sections_abi.h; audit #1). No Windows, no Core:
// tests/sections_test.cpp drives it with fake providers.
//
// A page section is a block of rows another mod owns, drawn in place on a menu page. The host (menu/sections.h) gives every
// section service a slot; this file holds the row ids, the per-slot cache (the last rows a provider gave; kept when it answers
// BUSY), presses by key and the save when the menu closes. Which page and place a row gets: row_order_calc.h.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>
#include "../../../shared/abi/sections_abi.h"

namespace seccalc {

constexpr int kRowsPerSlot = (int)N3SECTIONS_MAX_ROWS;            // 48: the rows of a slot with an id in the first block
constexpr int kRowsLarge = (int)N3SECTIONS_MAX_ROWS_LARGE;        // 512: the most rows of one section
constexpr int kSlotMax = 8;                                       // slots with an id in the first block (0..3 the performance DLLs)
constexpr int kSlotCap = 32;                                      // all slots
constexpr int kIdSpan = kRowsPerSlot * kSlotMax;                  // menu ids reserved in the first block (no menu id after it moves)
constexpr int kBigFirst = 0x100000;                               // every other section row: far above all other menu ids

// Menu id of seat `seat` of slot `slot` (first = the first reserved id). -1 when out of range.
inline int RowId(int first, int slot, int seat) {
    if (slot < 0 || slot >= kSlotCap || seat < 0 || seat >= kRowsLarge) return -1;
    return slot < kSlotMax && seat < kRowsPerSlot ? first + slot * kRowsPerSlot + seat : kBigFirst + slot * kRowsLarge + seat;
}
// Slot and seat of a section row id; false for any other id.
inline bool Decode(int first, int id, int& slot, int& seat) {
    if (id >= first && id < first + kIdSpan) {
        slot = (id - first) / kRowsPerSlot;
        seat = (id - first) % kRowsPerSlot;
        return true;
    }
    if (id < kBigFirst || id >= kBigFirst + kSlotCap * kRowsLarge) return false;
    slot = (id - kBigFirst) / kRowsLarge;
    seat = (id - kBigFirst) % kRowsLarge;
    return true;
}

inline uint32_t Hash(const char* s) {
    uint32_t h = 2166136261u;
    for (; *s; ++s) h = (h ^ (uint8_t)*s) * 16777619u;
    return h;
}

struct Item {
    N3SectionRowV3 r;
    int seat;         // fixed for a key as long as the game runs, so an id (the cursor) never slides to another row
    uint32_t anchor;  // Hash(r.v2.anchor)
    bool placed;      // the host shows it at its anchor; false = in the section's block (set by the host)
};
struct Cache {
    std::vector<Item> rows;
    std::vector<uint32_t> seatKey;  // the key that has (or last had) each seat
    std::vector<int> seatRow;       // its index in rows now, -1 = that row is gone
    std::vector<Item> next;         // scratch
    const N3SectionProvider* from = nullptr;
    uint64_t rev = 0;
    bool haveRev = false;
    uint32_t n() const { return (uint32_t)rows.size(); }
};

// The row of a seat, NULL when it is gone.
inline const Item* AtSeat(const Cache& c, int seat) {
    return seat >= 0 && seat < (int)c.seatRow.size() && c.seatRow[(size_t)seat] >= 0 ? &c.rows[(size_t)c.seatRow[(size_t)seat]] : nullptr;
}

// Valid table: header size covers v1, the callbacks a host needs are set, reserved is 0.
inline bool ValidTable(const N3SectionProvider* p) {
    return p && N3_SECTIONS_HAS(p, change) && p->count && p->row && p->change && p->mod && p->host && !p->reserved;
}
// a table built before v3 is asked for the row it knows
inline uint32_t RowBytes(const N3SectionProvider* p) { return p->hdr.version >= 3 ? (uint32_t)sizeof(N3SectionRowV3) : (uint32_t)sizeof(N3SectionRow); }
inline uint32_t RowLimit(const N3SectionProvider* p) { return p->hdr.version >= 3 && (p->caps & N3SEC_CAP_LARGE) ? N3SECTIONS_MAX_ROWS_LARGE : N3SECTIONS_MAX_ROWS; }

template <size_t N>
inline void End(char (&s)[N]) { s[N - 1] = 0; }

// Give every row of c.next its seat: the one its key had, else a new one, else (all used) the seat of a key that is gone.
inline void Seat(Cache& c) {
    std::vector<int> row(c.seatKey.size(), -1);
    std::vector<size_t> fresh;
    for (size_t i = 0; i < c.next.size(); ++i) {
        size_t s = i < c.rows.size() && c.rows[i].r.v2.key == c.next[i].r.v2.key ? (size_t)c.rows[i].seat : 0;  // same place as last time
        if (s >= c.seatKey.size() || c.seatKey[s] != c.next[i].r.v2.key)
            for (s = 0; s < c.seatKey.size() && c.seatKey[s] != c.next[i].r.v2.key;) ++s;
        if (s < c.seatKey.size() && row[s] < 0) { row[s] = (int)i; c.next[i].seat = (int)s; }
        else fresh.push_back(i);  // a new key (or a key given twice: the second one is a row of its own)
    }
    size_t gone = 0;
    for (size_t i : fresh) {
        size_t s = c.seatKey.size();
        if (s < (size_t)kRowsLarge) { c.seatKey.push_back(0); row.push_back(-1); }
        else { while (row[gone] >= 0) ++gone; s = gone; }  // at most kRowsLarge rows: a free one exists
        c.seatKey[s] = c.next[i].r.v2.key;
        row[s] = (int)i;
        c.next[i].seat = (int)s;
    }
    c.seatRow = std::move(row);
}

inline void Empty(Cache& c) {
    c.rows.clear();
    c.seatRow.assign(c.seatRow.size(), -1);
    c.haveRev = false;
}

// Refresh one slot's cache. on = the owner's Core flag is 1 and the service is valid; otherwise the section has no rows.
// BUSY (revision, count or a row) keeps what was drawn last; any other failure empties the section. A row with key 0 is dropped.
// A provider with a revision is read again only when it moved. Returns true when the rows were read again.
inline bool Refresh(const N3SectionProvider* p, bool on, Cache& c) {
    if (!on || !ValidTable(p)) {
        const bool had = !c.rows.empty();
        Empty(c);
        return had;
    }
    uint64_t rev = 0;
    bool haveRev = false;
    if (N3_SECTIONS_HAS(p, revision) && p->revision) {
        const int r = p->revision(&rev);
        if (r == N3SEC_BUSY) return false;
        haveRev = r == N3SEC_OK;
        if (haveRev && c.haveRev && c.from == p && c.rev == rev) return false;
    }
    uint32_t n = 0;
    const int r = p->count(&n);
    if (r == N3SEC_BUSY) return false;
    if (r != N3SEC_OK) {
        Empty(c);
        return true;
    }
    if (n > RowLimit(p)) n = RowLimit(p);
    c.next.clear();
    c.next.reserve(n);
    for (uint32_t i = 0; i < n; ++i) {
        Item it{};
        N3SectionRow& v = it.r.v2;
        const int rr = p->row(i, &v, RowBytes(p));
        if (rr == N3SEC_BUSY) return false;  // half a refresh is never shown: keep the old rows whole
        if (rr != N3SEC_OK || !v.key) continue;
        End(v.header); End(v.label); End(v.tech); End(v.value); End(v.what); End(v.effect); End(v.anchor); End(it.r.raw);
        it.anchor = Hash(v.anchor);
        it.placed = v.anchor[0] != 0;
        c.next.push_back(it);
    }
    Seat(c);
    std::swap(c.rows, c.next);
    c.from = p;
    c.rev = rev;  // read before the rows: a change in between moves it again, so the next refresh reads them again
    c.haveRev = haveRev;
    return true;
}

// Index of the row with this key, -1 when gone.
inline int FindKey(const Cache& c, uint32_t key) {
    if (!key) return -1;
    for (uint32_t i = 0; i < c.n(); ++i)
        if (c.rows[i].r.v2.key == key) return (int)i;
    return -1;
}

// anchor == "<section>.<key>"
inline bool AnchorIs(const char* anchor, const char* section, const char* key) {
    const size_t sl = std::strlen(section);
    return !std::strncmp(anchor, section, sl) && anchor[sl] == '.' && !std::strcmp(anchor + sl + 1, key);
}
// Index of the row standing for host row "<section>.<key>", -1 when the owner has none (then the host shows nothing there).
inline int FindAnchor(const Cache& c, const char* section, const char* key) {
    if (!section || !key) return -1;
    for (uint32_t i = 0; i < c.n(); ++i)
        if (AnchorIs(c.rows[i].r.v2.anchor, section, key)) return (int)i;
    return -1;
}

// Decide which rows sit at their anchor and which go to the section's block. hasPlace(anchor) = the host has a place for that
// anchor and gives it to this section. Of two rows with one anchor the first gets the place. No row is dropped.
// title = the name over the block for a row without a header of its own (never over a row that stands at its anchor).
template <class HasPlace>
inline void Place(Cache& c, const char* title, HasPlace&& hasPlace) {
    for (size_t i = 0; i < c.rows.size(); ++i) {
        Item& it = c.rows[i];
        it.placed = it.r.v2.anchor[0] != 0;
        for (size_t j = 0; j < i && it.placed; ++j)
            if (c.rows[j].placed && c.rows[j].anchor == it.anchor && !std::strcmp(c.rows[j].r.v2.anchor, it.r.v2.anchor)) it.placed = false;
        if (it.placed && !hasPlace(it.r.v2.anchor)) it.placed = false;
        if (!it.placed && it.r.v2.anchor[0] && !it.r.v2.header[0] && title) {
            std::snprintf(it.r.v2.header, sizeof it.r.v2.header, "%s", title);
        }
    }
}
inline const char* Title(const N3SectionProvider* p) { return N3_SECTIONS_HAS(p, title) && p->title && p->title[0] ? p->title : p->mod; }

// Draw a header line above the block row in seat `seat`: it has one and the block row before it has a different one, or none.
inline bool HeaderAbove(const Cache& c, uint32_t seat, const char* prevHeaderOnPage) {
    const Item* it = AtSeat(c, (int)seat);
    if (!it || !it->r.v2.header[0]) return false;
    const char* prev = prevHeaderOnPage;
    for (const Item* q = it; q-- != c.rows.data();)
        if (!q->placed) { prev = q->r.v2.header; break; }
    return !prev || std::strcmp(prev, it->r.v2.header) != 0;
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
// The row to a raw value (N3SectionRowV3.raw / choice()). N3SEC_UNAVAILABLE: this provider only steps.
inline int SetRaw(const N3SectionProvider* p, uint32_t key, const char* raw, char* note, uint32_t cap) {
    if (note && cap) note[0] = 0;
    if (!ValidTable(p) || !N3_SECTIONS_HAS(p, set) || !p->set || !key || !raw) return N3SEC_UNAVAILABLE;
    const int r = p->set(key, raw, note, cap);
    if (note && cap) note[cap - 1] = 0;
    return r;
}
// The help of one row; the row's own short texts when the provider has no longer ones (or is busy).
inline void Help(const N3SectionProvider* p, const N3SectionRow& r, N3SectionHelp& h) {
    std::memset(&h, 0, sizeof h);
    if (ValidTable(p) && N3_SECTIONS_HAS(p, help) && p->help && p->help(r.key, &h, (uint32_t)sizeof h) == N3SEC_OK) {
        End(h.what); End(h.effect); End(h.note);
        return;
    }
    std::memset(&h, 0, sizeof h);
    std::memcpy(h.what, r.what, sizeof r.what);
    std::memcpy(h.effect, r.effect, sizeof r.effect);
}
// Save state and status lines. false = the provider has none (or is busy: the host keeps the last ones).
inline bool Status(const N3SectionProvider* p, N3SectionStatus& s) {
    N3SectionStatus t{};
    if (!ValidTable(p) || !N3_SECTIONS_HAS(p, status) || !p->status || p->status(&t, (uint32_t)sizeof t) != N3SEC_OK) return false;
    if (t.line_n > N3SECTIONS_STATUS_LINES) t.line_n = N3SECTIONS_STATUS_LINES;
    for (N3SectionLine& l : t.line) End(l.text);
    s = t;
    return true;
}

// "Save when the menu closes", one per slot. Frame(open) once per frame with the menu's state: the provider is asked once per
// close. A BUSY answer asks again next frame, also when the menu is open again or the owner was switched off meanwhile.
struct Commit {
    bool wasOpen = false, due = false;
    uint32_t save = N3SEC_SAVE_IDLE, error = 0;  // the last answer about saving
    void Frame(const N3SectionProvider* p, bool open) {
        if (wasOpen && !open) due = true;
        wasOpen = open;
        if (!due) return;
        due = ValidTable(p) && N3_SECTIONS_HAS(p, commit) && p->commit && p->commit() == N3SEC_BUSY;
        if (!due && ValidTable(p) && N3_SECTIONS_HAS(p, status) && p->status) save = N3SEC_SAVE_RUNNING;  // until it says how that went
    }
    // N3SEC_SAVE_* now. A busy provider keeps its last answer: "busy" must not read as "nothing to save".
    uint32_t Save(const N3SectionProvider* p) {
        N3SectionStatus s{};
        if (!ValidTable(p) || !N3_SECTIONS_HAS(p, status) || !p->status) save = N3SEC_SAVE_IDLE;
        else if (Status(p, s)) save = s.save, error = s.save_error;
        return save;
    }
};

}  // namespace seccalc
