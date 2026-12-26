// pages_abi.h - Page Provider service (table v1 / v4 / v5, snapshots v2 / v3 / v4) (tools plan 3.3, batch D; user rules 2 and 13). C and C++. No code that runs.
//
// A mod that has settings pages draws them itself, in its OWN tab. It publishes one const N3PageProvider table through the Core
// registry under the service name "page.<Mod>", where <Mod> is the mod's [Mod] Name / module stem (N3PagesSvcName). A mod that
// has a second tab in the layout players already know (Training's "Player") publishes it as "page.<Mod>.<Tab>"
// (N3PagesSvcNameTab); both tabs carry mod = "<Mod>", so turning the mod off removes both:
//     static const N3PageProvider g_pages = {N3_SVC_HDR(N3PageProvider, N3PAGES_VERSION), "Training", "Training", ...};
//     api->svc_publish("page.Training", N3PAGES_VERSION, &g_pages, sizeof g_pages, "Training");
// The menu host (Menu & Overlay) asks svc_get for the tab slots it knows (a fixed order keyed by service name, so the layout the
// player sees does not change) and draws exactly ONE tab per table it gets, titled N3PageProvider.title. No mod hosts another mod's pages. A mod that is off (Core mod_flag 0) has no tab: the host
// checks the flag; the provider answers N3PG_UNAVAILABLE meanwhile. A missing table means "no pages", never an error.
//
// Model (the same one Boss Rematch's bridge has used since #13223, rematch_menu_bridge.h v2, so existing providers adapt 1:1):
//   attach(host_token, &session)  reserve a session (the same host_token again returns the same session; another owner gets BUSY).
//                                 Wait for N3PG_F_READY in a snapshot before drawing or masking input.
//   post(session, generation, action)  queue one action. Only queued: the provider's own worker runs it. CLOSE ignores generation,
//                                 every other action needs the generation of the snapshot the host displayed (else STALE_GEN).
//   copy_snapshot(session, out, bytes)  the host sets out->size / out->version first. Never a partial copy; BUSY keeps the buffer.
//   present_cover(session, token)  the host drew the cover frame the provider asked for (N3PG_F_COVER); optional (may be NULL).
//   detach(session)               end the session; never starved behind normal actions.
//   goto_tab(session)             cross-tab jump (a "Boss Matches" row on the Training tab): the provider sets N3PG_F_GOTO together
//                                 with N3PG_F_CLOSE_REQ in a snapshot; the host then calls goto_tab once and opens the returned service
//                                 ("page.BossRematch") with N3PG_OPEN, or ignores it when that service is absent. NULL = never jumps.
//                                 Show such a row only while svc_get(target) is non-NULL.
// Every callback is try-only and non-blocking, any thread. Modules stay loaded for the process lifetime.
//
// Versioning (tools/README-tools.md): append-only. A field added at the end bumps N3PAGES_VERSION; a host reads it only when
// hdr.size covers it (N3PAGES_HAS / N3_SVC_HAS, shared/abi/n3svc.h). A breaking change takes a new service prefix ("page2.").
#ifndef N3_PAGES_ABI_H
#define N3_PAGES_ABI_H
#include <stddef.h>
#include <stdint.h>
#include "n3svc.h"

#define N3PAGES_VERSION 5u  // v5: menu_notes at the end of the table + N3PG_CAP_NOTES + a line break in the footer; v2: N3PG_CAP_VALUE_COLOR + snapshot v3; v3: N3PG_CAP_TALL + snapshot v4 (48 lines); v4: N3PG_CAP_LIST +
                            // copy_lines at the end of the table (a list of any length). Every older field stays where it was: a host asks svc_get for N3PAGES_TABLE_MIN, never for its own N3PAGES_VERSION
#define N3_PAGES_VERSION N3PAGES_VERSION  // abi_lock: the table version
#define N3PAGES_SVC_PREFIX "page."
#define N3PAGES_SNAPSHOT_VERSION 2u  // snapshot layout = rematch_menu_bridge::Snapshot v2 (static_assert in its adapter)
#define N3PAGES_SNAPSHOT_VERSION_VC 3u  // pages v2: N3PageSnapshotV3 (v2 + a color per row value); only from a provider with N3PG_CAP_VALUE_COLOR
#define N3PAGES_MAX_ROWS 24u
#define N3PAGES_TABLE_MIN 1u  // the oldest table a host binds (svc_get min_version): every pages version keeps the v1 table
#define N3PAGES_SNAPSHOT_VERSION_TALL 4u  // pages v3: N3PageSnapshotV4 (v3 + lines 24..47); only from a provider with N3PG_CAP_TALL
#define N3PAGES_MAX_ROWS_TALL 48u
#define N3PAGES_MAX_LINES 512u  // pages v4: lines of one page through copy_lines

// results
enum { N3PG_OK = 0, N3PG_BUSY = 1, N3PG_UNAVAILABLE = 2, N3PG_BAD_VERSION = 3, N3PG_STALE_SESSION = 4, N3PG_STALE_GEN = 5, N3PG_BAD_ARG = 6 };
// actions. OPEN = the tab's first page; RESUME = back on the page / row the tab was left on
enum { N3PG_OPEN = 0, N3PG_CLOSE = 1, N3PG_UP = 2, N3PG_DOWN = 3, N3PG_LEFT = 4, N3PG_RIGHT = 5, N3PG_PAGE_UP = 6, N3PG_PAGE_DOWN = 7,
       N3PG_ACCEPT = 8, N3PG_BACK = 9, N3PG_RESUME = 10, N3PG_ACTION_LAST = N3PG_RESUME };
// snapshot flags. HOST_MENU: nobody sets it since the "Mod menu" row is gone and the menu does nothing with it; the bit stays taken.
enum { N3PG_F_READY = 1u, N3PG_F_OPEN = 2u, N3PG_F_CLOSE_REQ = 4u, N3PG_F_COVER = 8u, N3PG_F_HOST_MENU = 16u, N3PG_F_EDITING = 32u, N3PG_F_GOTO = 64u };
// provider capabilities
enum { N3PG_CAP_SNAPSHOT = 1u, N3PG_CAP_INPUT = 2u, N3PG_CAP_EXCLUSIVE = 4u, N3PG_CAP_COVER = 8u,
       N3PG_CAP_VALUE_COLOR = 16u,
       N3PG_CAP_TALL = 32u,   // pages v3: copy_snapshot also fills N3PageSnapshotV4 (size / version 4 set by the host)  // pages v2: copy_snapshot also fills N3PageSnapshotV3 (size / version 3 set by the host)
       N3PG_CAP_LIST = 64u,   // pages v4: copy_lines gives every line of the page
       N3PG_CAP_NOTES = 128u }; // pages v5: the lines after the last line that is just " " are notes: the host keeps them in view under
                                // the list, however long the list is. An older host shows them as the last lines of the list
#define N3PAGES_REQUIRED_CAPS (N3PG_CAP_SNAPSHOT | N3PG_CAP_INPUT | N3PG_CAP_EXCLUSIVE)

typedef struct N3PageRow {
    char text[112];   // NUL-terminated
    uint32_t color;   // Windows COLORREF 0x00BBGGRR; the host adds alpha
    uint32_t selected;  // 0 / 1
} N3PageRow;

typedef struct N3PageSnapshot {
    uint32_t size, version;  // set by the host before copy_snapshot: sizeof(N3PageSnapshot), N3PAGES_SNAPSHOT_VERSION
    uint64_t generation;     // actionable model generation (not a draw count); never 0 in a valid snapshot
    uint64_t session;
    uint64_t worker_tick_ms;  // last worker publication (GetTickCount64 domain)
    uint32_t flags;           // N3PG_F_*
    uint32_t row_count;       // <= N3PAGES_MAX_ROWS
    N3PageRow rows[N3PAGES_MAX_ROWS];
    char footer[240];         // pages v5: may hold one \n: what the row does (white), then how it applies (gray). Without it: all gray
    char toast[160];
    uint32_t toast_color;
    uint32_t cover_phase;     // 0..6
    uint64_t cover_token, cover_deadline;
    char cover_reason[160];
} N3PageSnapshot;

// pages v2 (append): snapshot v3 = the v2 snapshot followed by one color per row for the text after the row's tab (the value column:
// "label\tvalue"), so a page can show ON in green next to a gray label like the host's own pages. 0 = the row's color. A host asks for
// it only from a provider with N3PG_CAP_VALUE_COLOR (out->size = sizeof(N3PageSnapshotV3), out->version = N3PAGES_SNAPSHOT_VERSION_VC);
// such a provider still answers a v2 request. Older providers answer N3PG_BAD_VERSION to v3: ask v2.
typedef struct N3PageSnapshotV3 {
    N3PageSnapshot v2;
    uint32_t value_color[N3PAGES_MAX_ROWS];  // Windows COLORREF 0x00BBGGRR, 0 = same as rows[i].color
} N3PageSnapshotV3;

// pages v3 (append): snapshot v4 = the v3 snapshot followed by lines 24..47, so a page as long as 2.0.27's (the Frame Meter page has
// 25 lines) shows every line at once instead of a 24-line window. v3.v2.row_count = min(row_count, 24) and v2.rows / v3.value_color
// hold lines 0..23 exactly as in v2 / v3; more_rows / more_value_color hold lines 24..row_count-1 (row_count > 24 only when
// v2.row_count == 24). A host asks for it only from a provider with N3PG_CAP_TALL (out->size = sizeof(N3PageSnapshotV4), out->version
// = N3PAGES_SNAPSHOT_VERSION_TALL); such a provider still answers v2 / v3. Older providers answer N3PG_BAD_VERSION to v4: ask v3 / v2.
typedef struct N3PageSnapshotV4 {
    N3PageSnapshotV3 v3;
    N3PageRow more_rows[N3PAGES_MAX_ROWS_TALL - N3PAGES_MAX_ROWS];         // lines 24..47
    uint32_t more_value_color[N3PAGES_MAX_ROWS_TALL - N3PAGES_MAX_ROWS];   // their value colors (0 = the row's color)
    uint32_t row_count;                                                     // all lines, 0..48
    uint32_t reserved;                                                      // 0
} N3PageSnapshotV4;

// pages v4 (append): a page longer than one snapshot. copy_lines(session, generation, first, count, out, bytes, total) copies lines
// first .. first+count-1 of the WHOLE page, unscrolled, into out[] (bytes = sizeof(N3PageLine) the host knows) and sets *total to the
// page's line count (<= N3PAGES_MAX_LINES); lines past the end are left untouched. generation = the one of the snapshot the host
// just took: another one is N3PG_STALE_GEN (take a new snapshot), so all parts of a list belong together. The snapshot itself stays
// what it was, a scrolled window of 24 / 48 lines, for hosts that know nothing of this. Saving: N3PG_CLOSE is the moment to save.
typedef struct N3PageLine {
    N3PageRow row;
    uint32_t value_color;  // 0 = row.color
    uint32_t reserved;     // 0
} N3PageLine;

// pages v5 (append): menu_notes(out, cap, bytes, n) = lines the mod wants under the list on EVERY page of the host's own while something
// of its runs (a save being switched, with its progress). bytes = sizeof(N3PageLine) the host knows; *n = lines written (<= cap, 0 =
// nothing to say, the normal case). No session needed. Not shown on hosted pages. Never blocks: short copy of a ready text.
#define N3PAGES_MAX_NOTES 4u

typedef struct N3PageProvider {
    N3SvcHeader hdr;          // N3_SVC_HDR(N3PageProvider, N3PAGES_VERSION)
    const char* mod;          // owner: the mod's [Mod] Name ("Training"); must equal the <Mod> in the service name
    const char* title;        // tab title ("Training")
    uint32_t caps;            // N3PG_CAP_*; the host needs N3PAGES_REQUIRED_CAPS
    uint32_t reserved;        // 0
    int (*attach)(uint64_t host_token, uint64_t* session);
    int (*detach)(uint64_t session);
    int (*post)(uint64_t session, uint64_t generation, uint32_t action);
    int (*copy_snapshot)(uint64_t session, N3PageSnapshot* out, uint32_t bytes);
    int (*present_cover)(uint64_t session, uint64_t token);  // NULL unless N3PG_CAP_COVER
    const char* (*goto_tab)(uint64_t session);  // service name to open after N3PG_F_GOTO, or NULL; may be NULL itself
    int (*copy_lines)(uint64_t session, uint64_t generation, uint32_t first, uint32_t count, N3PageLine* out, uint32_t bytes,
                      uint32_t* total);         // pages v4: NULL unless N3PG_CAP_LIST; read through N3PAGES_HAS
    int (*menu_notes)(N3PageLine* out, uint32_t cap, uint32_t bytes, uint32_t* n);  // pages v5: may be NULL; read through N3PAGES_HAS
    // ---- append new fields below, bump N3PAGES_VERSION ----
} N3PageProvider;

// 1 when provider t carries field f (a newer-than-v1 field: check before use). Same as N3_SVC_HAS.
#define N3PAGES_HAS(t, f) N3_SVC_HAS(t, N3PageProvider, f)
N3_SVC_ASSERT_HDR(N3PageProvider);

#if defined(__cplusplus)
#define N3PAGES_SA static_assert
#else
#define N3PAGES_SA _Static_assert
#endif
N3PAGES_SA(sizeof(N3PageRow) == 120 && sizeof(N3PageLine) == 128, "N3PageRow layout");
N3PAGES_SA(offsetof(N3PageSnapshot, rows) == 40, "N3PageSnapshot rows offset");
N3PAGES_SA(offsetof(N3PageSnapshot, footer) == 40 + 24 * 120, "N3PageSnapshot footer offset");
N3PAGES_SA(sizeof(N3PageSnapshot) == 3504, "N3PageSnapshot size (= rematch_menu_bridge::Snapshot v2)");
N3PAGES_SA(offsetof(N3PageSnapshotV3, value_color) == 3504 && sizeof(N3PageSnapshotV3) == 3504 + 24 * 4, "N3PageSnapshotV3 layout");
N3PAGES_SA(offsetof(N3PageSnapshotV4, more_rows) == 3600 && offsetof(N3PageSnapshotV4, more_value_color) == 3600 + 24 * 120 &&
           offsetof(N3PageSnapshotV4, row_count) == 3600 + 24 * 124 && sizeof(N3PageSnapshotV4) == 3600 + 24 * 124 + 8, "N3PageSnapshotV4 layout");
#if INTPTR_MAX == INT64_MAX
N3PAGES_SA(offsetof(N3PageProvider, mod) == 8 && offsetof(N3PageProvider, title) == 16 && offsetof(N3PageProvider, caps) == 24, "N3PageProvider head");
N3PAGES_SA(offsetof(N3PageProvider, attach) == 32 && offsetof(N3PageProvider, present_cover) == 64, "N3PageProvider v1 fns");
N3PAGES_SA(offsetof(N3PageProvider, goto_tab) == 72 && offsetof(N3PageProvider, copy_lines) == 80 &&
           offsetof(N3PageProvider, menu_notes) == 88 && sizeof(N3PageProvider) == 96, "N3PageProvider size");
#endif
#undef N3PAGES_SA

// Service name for a mod: "page." + mod (out: at least 6 + strlen(mod) + 1 bytes). Returns 0 when it does not fit.
static inline int N3PagesSvcName(const char* mod, char* out, size_t cap) {
    size_t n = 0;
    const char* p = N3PAGES_SVC_PREFIX;
    if (!mod || !mod[0] || !out || cap == 0) return 0;
    while (*p && n + 1 < cap) out[n++] = *p++;
    while (*mod && n + 1 < cap) out[n++] = *mod++;
    out[n] = 0;
    return *mod == 0 && *p == 0;
}

// "page." + mod + "." + tab ("page.Training.Player"). Returns 0 when it does not fit or an argument is empty.
static inline int N3PagesSvcNameTab(const char* mod, const char* tab, char* out, size_t cap) {
    size_t n;
    if (!tab || !tab[0] || !N3PagesSvcName(mod, out, cap)) return 0;
    n = 0;
    while (out[n]) ++n;
    if (n + 1 >= cap) return 0;
    out[n++] = '.';
    while (*tab && n + 1 < cap) out[n++] = *tab++;
    out[n] = 0;
    return *tab == 0;
}

#endif  // N3_PAGES_ABI_H
