// sections_abi.h - Page Section service (v3) (audit #1 / #3; user rules 2, 12 and 13). C and C++. No code that runs.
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
// places the section. A row is never lost because of its anchor: when the menu has no such place, or the place belongs to somebody
// else, the row is shown in its section's block too (row_order_calc.h), under the section's title.
// One section per mod and host is enough: "section.EngineFix.<Page>.<Mod>" names the mod's section.
//
// Model: rows are stateless snapshots; the host keeps the cursor.
//   count(&n)                 rows the section shows now: 0..N3SECTIONS_MAX_ROWS, or 0..N3SECTIONS_MAX_ROWS_LARGE with N3SEC_CAP_LARGE
//                             (a host before v3 shows the first 48). Rows may come and go between calls.
//   row(index, out, bytes)    fill one row. bytes = the row the host knows: 704 for v1, 752 (N3SectionRow) for v2, 856
//                             (N3SectionRowV3) for v3; never write more than that. A v3 host asks a table whose hdr.version is
//                             1 or 2 for a v2 row. Every row carries a stable key; the host remembers the KEY of the row under the cursor, never the index.
//   change(key, dir, note, n) the player pressed Left (-1), Right (+1) or A / Enter (0) on the row with that key. The provider
//                             applies and saves it (its own ini) and may write a short note (NUL-terminated, at most n bytes) the
//                             host shows under the list. N3SEC_NO_ROW: that key is gone (the host redraws).
//                             v2: dir N3SEC_DIR_RESET = that row back to its shipped default ("Reset this page" on the host page
//                             the row is on); a v1 provider answers N3SEC_BAD_ARG.
//   reset(note, n)            "Reset this page": every row of the section back to its shipped default. May be NULL.
//
// v3, each may be NULL (what the host does without it is in brackets):
//   revision(&rev)            a number that changes whenever count() or any row() would answer something else, live value texts
//                             included. The host re-reads the rows only when it moved [it reads every row on every page build].
//   help(key, out, bytes)     the full help of ONE row, asked for the row under the cursor only [what / effect of the row].
//   choice(key, i, ...)       entry i (0 .. choice_n-1) of a N3SEC_KIND_CHOICE row: the raw text set() takes and the shown text
//                             [Left / Right only].
//   set(key, raw, note, n)    the row to this raw value: a picked list entry, a dragged slider, a remote command. N3SEC_BAD_ARG: not a
//                             value of this row, nothing changed [change() steps only].
//   commit()                  the menu closed: save what is not saved yet. Only START the save (no file work on the caller's
//                             thread). N3SEC_BUSY: asked again next frame until another answer. Also asked while the owner is
//                             switched off, so an edit made before that is kept. A provider that saves on each press leaves it NULL.
//   status(out, bytes)        how that save stands, and lines of live numbers the host shows under the list on the pages it chose
//                             [neither].
//   title                     the name over the section's block when its rows bring no header ("Frame Pacing") [mod].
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

#define N3_SECTIONS_VERSION 4u  // v2: N3SectionRow.anchor, N3SEC_DIR_RESET; v3: N3SectionRowV3, caps, revision .. title; v4: N3SEC_ROW_NOT_DEFAULT
#define N3_SECTIONS_TABLE_MIN 1u
#define N3SECTIONS_SVC_PREFIX "section."
#define N3SECTIONS_MAX_ROWS 48u
#define N3SECTIONS_MAX_ROWS_LARGE 512u  // v3, with N3SEC_CAP_LARGE
#define N3SEC_DIR_RESET 2  // change(key, N3SEC_DIR_RESET, ...): the row back to its shipped default (v2)

// results
enum { N3SEC_OK = 0, N3SEC_BUSY = 1, N3SEC_UNAVAILABLE = 2, N3SEC_BAD_ARG = 3, N3SEC_NO_ROW = 4 };
// row flags
enum {
    N3SEC_ROW_INFO = 1u,     // shown, never selected (a status line)
    N3SEC_ROW_STEPPER = 2u,  // Left / Right step a value (the host draws it as a stepper, like its own number rows)
    N3SEC_ROW_DIM = 4u,      // not available on this game / PC: drawn dim
    N3SEC_ROW_RESET = 8u,    // the row has a shipped default (the host offers "Reset this page")
    // v3 (an older host ignores them, so the value text still says it in words: "  * changed", "  * restart to apply")
    N3SEC_ROW_CHANGED = 16u,  // differs from what the game started with
    N3SEC_ROW_RESTART = 32u,  // changed, and works only from the next start of the game
    N3SEC_ROW_NOT_DEFAULT = 128u,  // v4: a row with N3SEC_ROW_RESET that is not at its shipped default now ("Reset all mods" counts these)
    N3SEC_ROW_DISABLED = 64u  // cannot be changed now: shown and selectable, but the host sends no press (one drawn a frame earlier
                              // may still come: the provider refuses it too). value = the short reason,
                              // what / help = the long one. Usually with N3SEC_ROW_DIM. A reset is still sent
};
// N3SectionProvider.caps (v3)
enum {
    N3SEC_CAP_LARGE = 1u,  // the section can have more than N3SECTIONS_MAX_ROWS rows
    N3SEC_CAP_STAYS = 2u   // switching the owner off works from the next start of the game: until then it runs on, so its rows stay
};
// N3SectionRowV3.kind (without the callback that goes with it, set() or choice(), the host still goes by the flags)
enum {
    N3SEC_KIND_NONE = 0,    // not told: the host goes by the flags and the value text
    N3SEC_KIND_SWITCH = 1,  // raw "0" / "1"
    N3SEC_KIND_NUMBER = 2,  // lo .. hi in steps of step
    N3SEC_KIND_CHOICE = 3,  // choice_n entries (choice()), choice = the current one
    N3SEC_KIND_ACTION = 4,  // A runs it, Left / Right do nothing ("A: reset")
    N3SEC_KIND_MANUAL = 5   // changed outside the game only (a path in the ini)
};
// N3SectionStatus.save
enum { N3SEC_SAVE_IDLE = 0, N3SEC_SAVE_UNSAVED = 1, N3SEC_SAVE_RUNNING = 2, N3SEC_SAVE_OK = 3, N3SEC_SAVE_FAILED = 4 };
#define N3SECTIONS_STATUS_LINES 8u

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

// v3 (append): the v2 row followed by its value as data, for a host that draws sliders and lists or sets a value directly.
typedef struct N3SectionRowV3 {
    N3SectionRow v2;
    uint32_t kind;      // N3SEC_KIND_*
    uint32_t choice_n;  // N3SEC_KIND_CHOICE: entries choice() answers for
    int32_t choice;     // the current one, -1 = none of them (a value typed in the ini)
    uint32_t reserved;  // 0
    double lo, hi, step;  // N3SEC_KIND_NUMBER
    char raw[64];       // the value as set() takes it ("1", "0.85", "TopLeft"); cut when longer
} N3SectionRowV3;

typedef struct N3SectionHelp {
    char what[1024];      // what the row is, or why it is off now
    char effect[512];     // how and when it applies
    char note[256];       // one more line ("" = none): a warning that belongs to the current state
    uint32_t note_color;  // COLORREF, 0 = the host's default
    uint32_t reserved;    // 0
} N3SectionHelp;

typedef struct N3SectionLine {
    char text[240];
    uint32_t color;       // COLORREF, 0 = the host's default
} N3SectionLine;
typedef struct N3SectionStatus {
    uint32_t save;        // N3SEC_SAVE_*
    uint32_t save_error;  // N3SEC_SAVE_FAILED: the Windows error
    uint32_t line_n;      // <= N3SECTIONS_STATUS_LINES
    uint32_t reserved;    // 0
    N3SectionLine line[N3SECTIONS_STATUS_LINES];
} N3SectionStatus;

typedef struct N3SectionProvider {
    N3SvcHeader hdr;    // N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION)
    const char* mod;    // owner: the mod's [Mod] Name ("FramePacing"); the host checks its Core flag
    const char* host;   // host page the section belongs to ("EngineFix.Game"); must equal the <HostPage> in the name
    uint32_t caps;      // N3SEC_CAP_* (v3; 0 before)
    uint32_t reserved;  // 0
    int (*count)(uint32_t* rows);
    int (*row)(uint32_t index, N3SectionRow* out, uint32_t bytes);
    int (*change)(uint32_t key, int32_t dir, char* note, uint32_t note_cap);
    int (*reset)(char* note, uint32_t note_cap);  // may be NULL
    // ---- v3: each may be NULL; read only through N3_SECTIONS_HAS ----
    int (*revision)(uint64_t* rev);
    int (*help)(uint32_t key, N3SectionHelp* out, uint32_t bytes);
    int (*choice)(uint32_t key, uint32_t index, char* raw, uint32_t raw_cap, char* shown, uint32_t shown_cap);
    int (*set)(uint32_t key, const char* raw, char* note, uint32_t note_cap);
    int (*commit)(void);
    int (*status)(N3SectionStatus* out, uint32_t bytes);
    const char* title;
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
N3SECTIONS_SA(offsetof(N3SectionRowV3, kind) == 752 && offsetof(N3SectionRowV3, lo) == 768 && offsetof(N3SectionRowV3, raw) == 792 &&
              sizeof(N3SectionRowV3) == 856, "N3SectionRowV3 layout");
N3SECTIONS_SA(offsetof(N3SectionHelp, note_color) == 1792 && sizeof(N3SectionHelp) == 1800 && sizeof(N3SectionLine) == 244 &&
              sizeof(N3SectionStatus) == 16 + 8 * 244, "N3SectionHelp / N3SectionStatus layout");
#define N3SECTIONS_ROW_V1_SIZE 704u  // a v1 host passes bytes = 704: fill everything but anchor
#if INTPTR_MAX == INT64_MAX
N3SECTIONS_SA(offsetof(N3SectionProvider, mod) == 8 && offsetof(N3SectionProvider, host) == 16 && offsetof(N3SectionProvider, caps) == 24 &&
              offsetof(N3SectionProvider, count) == 32 && offsetof(N3SectionProvider, reset) == 56 && offsetof(N3SectionProvider, revision) == 64 &&
              offsetof(N3SectionProvider, title) == 112 && sizeof(N3SectionProvider) == 120, "N3SectionProvider layout");
#endif
#undef N3SECTIONS_SA

#endif  // N3_SECTIONS_ABI_H
