// sections_abi.h - Page Section service (v1) (audit #1 / #3; user rules 2, 12 and 13). C and C++. No code that runs.
//
// A page section is a block of rows that one mod owns and draws, embedded in a page another module hosts, in the exact place
// the rows have always had. EngineFix's Optimizations pages are the first host: the rows of Nioh3FramePacing / Nioh3Streaming /
// Nioh3Diagnostics / Nioh3FpsShaders sit between EngineFix's own rows, so the layout players know stays the same while each DLL
// owns its settings (its own ini, its own texts, its own live apply). A whole tab is a page provider instead (pages_abi.h).
//
// Service name: "section.<HostPage>.<Mod>[.<Block>]", e.g. "section.EngineFix.Game.FramePacing". The host keeps a fixed table of
// the section names it knows and where each one goes on its page (so the order never depends on load order). The table's owner
// field is the [Mod] Name / module stem; the host checks the owner's Core mod_flag: a mod that is off, or a missing service, has
// NO rows on the page (no placeholder, rule 13). Publish with the owner as the svc_publish mod name:
//     static const N3SectionProvider g_sec = {N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION), "FramePacing",
//                                             "EngineFix.Game", 0, 0, Count, Row, Change, Reset};
//     api->svc_publish("section.EngineFix.Game.FramePacing", N3_SECTIONS_VERSION, &g_sec, sizeof g_sec, "FramePacing");
//
// Anchors (v2): a row may name the host row it stands for ("Patches.RC" = the host's [Patches] RC catalog row, the place it has
// always had). The host keeps walking its own row lists in their old order and, wherever a row belongs to a section owner,
// shows that owner's row with the same anchor in that spot (or nothing when the owner is off or missing), so rows interleaved with
// the host's own and other mods' rows keep their exact places. Rows without an anchor are shown as one block where the host
// places the section. One section per mod and host is enough: "section.EngineFix.<Page>.<Mod>" names the mod's section.
//
// Model: rows are stateless snapshots; the host keeps the cursor.
//   count(&n)                 rows the section shows now (0..N3SECTIONS_MAX_ROWS). Rows may come and go between calls.
//   row(index, out, bytes)    fill one row (bytes = sizeof(N3SectionRow) the host knows: 704 for v1, 752 for v2). Every row carries a
//                             stable key; the host remembers the KEY of the row under the cursor, never the index.
//   change(key, dir, note, n) the player pressed Left (-1), Right (+1) or A / Enter (0) on the row with that key. The provider
//                             applies and saves it (its own ini) and may write a short note (NUL-terminated, at most n bytes) the
//                             host shows under the list. N3SEC_NO_ROW: that key is gone (the host redraws).
//                             v2: dir N3SEC_DIR_RESET = that row back to its shipped default ("Reset this page" on the host page
//                             the row is on); a v1 provider answers N3SEC_BAD_ARG.
//   reset(note, n)            "Reset this page": every row of the section back to its shipped default. May be NULL.
// Threading: the host calls from its render / menu thread. Every callback is try-only and non-blocking: N3SEC_BUSY when the
// provider's lock is held (the host keeps the rows it drew last), no game calls inside. Strings are copied into the caller's
// fixed buffers, never pointers that outlive the call. Modules stay loaded for the process lifetime.
//
// Versioning (tools/README-tools.md): append-only. A field added at the end of a struct bumps N3_SECTIONS_VERSION; a host reads
// it only when hdr.size covers it (N3_SECTIONS_HAS). The host asks svc_get for N3_SECTIONS_TABLE_MIN. A breaking change takes a
// new service prefix ("section2.").
#ifndef N3_SECTIONS_ABI_H
#define N3_SECTIONS_ABI_H
#include <stddef.h>
#include <stdint.h>
#include "n3svc.h"

#define N3_SECTIONS_VERSION 2u  // v2: N3SectionRow.anchor, N3SEC_DIR_RESET
#define N3_SECTIONS_TABLE_MIN 1u
#define N3SECTIONS_SVC_PREFIX "section."
#define N3SECTIONS_MAX_ROWS 48u
#define N3SEC_DIR_RESET 2  // change(key, N3SEC_DIR_RESET, ...): the row back to its shipped default (v2)

// results
enum { N3SEC_OK = 0, N3SEC_BUSY = 1, N3SEC_UNAVAILABLE = 2, N3SEC_BAD_ARG = 3, N3SEC_NO_ROW = 4 };
// row flags
enum {
    N3SEC_ROW_INFO = 1u,     // shown, never selected (a status line)
    N3SEC_ROW_STEPPER = 2u,  // Left / Right step a value (the host draws it as a stepper, like its own number rows)
    N3SEC_ROW_DIM = 4u,      // not available on this game / PC: drawn dim
    N3SEC_ROW_RESET = 8u     // the row has a shipped default (the host offers "Reset this page")
};

typedef struct N3SectionRow {
    uint32_t key;          // stable id of this row inside the section (never 0)
    uint32_t flags;        // N3SEC_ROW_*
    uint32_t label_color;  // Windows COLORREF 0x00BBGGRR; 0 = the host's default for a row
    uint32_t value_color;  // 0 = the host's default for a value
    char header[48];       // group title drawn above this row when it differs from the previous row's ("" = none)
    char label[64];        // the row's name
    char tech[32];         // the short technical tag the host shows beside the name ("" = none)
    char value[64];        // the value text ("ON", "OFF", "< 3 >", ...)
    char what[320];        // help: what the row is
    char effect[160];      // help: how and when it applies
    // ---- v2 ----
    char anchor[48];       // "<Section>.<Key>" of the host row this row stands for ("" = shown in the section's block)
} N3SectionRow;

typedef struct N3SectionProvider {
    N3SvcHeader hdr;    // N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION)
    const char* mod;    // owner: the mod's [Mod] Name ("FramePacing"); the host checks its Core flag
    const char* host;   // host page the section belongs to ("EngineFix.Game"); must equal the <HostPage> in the name
    uint32_t caps;      // 0 (reserved for later capabilities)
    uint32_t reserved;  // 0
    int (*count)(uint32_t* rows);
    int (*row)(uint32_t index, N3SectionRow* out, uint32_t bytes);
    int (*change)(uint32_t key, int32_t dir, char* note, uint32_t note_cap);
    int (*reset)(char* note, uint32_t note_cap);  // may be NULL
    // ---- append new fields below, bump N3_SECTIONS_VERSION ----
} N3SectionProvider;

#define N3_SECTIONS_HAS(t, f) N3_SVC_HAS(t, N3SectionProvider, f)
N3_SVC_ASSERT_HDR(N3SectionProvider);

#if defined(__cplusplus)
#define N3SECTIONS_SA static_assert
#else
#define N3SECTIONS_SA _Static_assert
#endif
N3SECTIONS_SA(offsetof(N3SectionRow, header) == 16 && offsetof(N3SectionRow, label) == 64 && offsetof(N3SectionRow, tech) == 128 &&
              offsetof(N3SectionRow, value) == 160 && offsetof(N3SectionRow, what) == 224 && offsetof(N3SectionRow, effect) == 544 &&
              offsetof(N3SectionRow, anchor) == 704 && sizeof(N3SectionRow) == 752, "N3SectionRow layout");
#define N3SECTIONS_ROW_V1_SIZE 704u  // a v1 host passes bytes = 704: fill everything but anchor
#if INTPTR_MAX == INT64_MAX
N3SECTIONS_SA(offsetof(N3SectionProvider, mod) == 8 && offsetof(N3SectionProvider, host) == 16 && offsetof(N3SectionProvider, caps) == 24 &&
              offsetof(N3SectionProvider, count) == 32 && offsetof(N3SectionProvider, reset) == 56 && sizeof(N3SectionProvider) == 64,
              "N3SectionProvider v1 layout");
#endif
#undef N3SECTIONS_SA

#endif  // N3_SECTIONS_ABI_H
