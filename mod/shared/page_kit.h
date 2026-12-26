// page_kit.h - a small Page Provider (shared/abi/pages_abi.h) for a mod that draws simple settings pages in its own tab. C and C++,
// header-only, no hooks, no threads, no game calls. The host (the mod menu) calls these callbacks from its render thread; every
// callback is try-only (a held lock answers BUSY). The mod describes its pages with two functions:
//   rows(kit, page, sink): emit the page's title, section headers and rows (n3pk_title / n3pk_section / n3pk_row);
//   act(kit, page, id, action): LEFT / RIGHT / ACCEPT on row id (n3pk_push / n3pk_pop / n3pk_toast / n3pk_close_menu inside).
// The kit owns the session, generation, page stack, selection, scrolling window (a v2 / v3 snapshot shows N3PAGES_MAX_ROWS lines, v4 N3PAGES_MAX_ROWS_TALL), toast
// and footer. Pure logic apart from GetTickCount64 / SRW locks: tests/page_kit_test.c drives it through the provider table.
//
// Usage (one kit per provider table):
//   static N3Pk g_kit;  static const N3PkDef kDef = {Rows, Act, Help, ROOT_PAGE};
//   N3PK_PROVIDER(Sm, g_kit, "StyleMeter", "Best scores")   -> static const N3PageProvider Sm_provider (+ its 5 callbacks)
//   init: n3pk_init(&g_kit, &kDef); core->svc_publish("page.StyleMeter", N3PAGES_VERSION, &Sm_provider, sizeof Sm_provider, "StyleMeter");
#ifndef N3_PAGE_KIT_H
#define N3_PAGE_KIT_H
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include "../common/reset_client.h"
#include "abi/pages_abi.h"

#define N3PK_DEPTH 6
#define N3PK_MAXROWS 512  // = N3PAGES_MAX_LINES
#define N3PK_RESET N3_RESET_ROW  // row ids from here: reset to defaults (n3pk_reset_row), the kit runs them itself

struct N3Pk;
typedef struct N3PkLine { int id; uint32_t color; char text[112]; uint32_t vcolor; } N3PkLine;  // vcolor: the value column (0 = color)  // id < 0 = not selectable (title / section / note)
typedef struct N3PkSink { N3PkLine* line; int n, cap; } N3PkSink;
typedef struct N3PkDef {
    void (*rows)(struct N3Pk* k, int page, N3PkSink* out);
    void (*act)(struct N3Pk* k, int page, int id, uint32_t action);  // N3PG_LEFT / N3PG_RIGHT / N3PG_ACCEPT
    const char* (*help)(struct N3Pk* k, int page, int id);         // footer for the selected row (may be NULL)
    int root;                                                       // first page
} N3PkDef;
typedef struct N3Pk {
    const N3PkDef* def;
    SRWLOCK lock;
    uint64_t session, gen, owner;
    int open, closeReq, depth;
    int page[N3PK_DEPTH], sel[N3PK_DEPTH];  // sel = selected row id per level (-1 = first selectable)
    char toast[160];
    uint32_t toastColor;
    ULONGLONG toastUntil;
    N3PkLine scratch[N3PK_MAXROWS];
    N3Reset reset;  // N3ResetStart(&kit.reset, core, &owner) after n3pk_init: the mod has reset rows (n3pk_reset_row)
} N3Pk;

static inline void n3pk_init(N3Pk* k, const N3PkDef* def) {
    memset(k, 0, sizeof *k);
    k->def = def;
    InitializeSRWLock(&k->lock);
    k->gen = 1;
}

// ---- row emitters (inside rows()) ----
static inline N3PkLine* n3pk__add(N3PkSink* s, int id, uint32_t color) {
    if (s->n >= s->cap) return NULL;
    N3PkLine* l = &s->line[s->n++];
    l->id = id; l->color = color; l->text[0] = 0; l->vcolor = 0;
    return l;
}
static inline void n3pk_title(N3PkSink* s, const char* fmt, ...) {  // first line only
    va_list a;
    N3PkLine* l = s->n == 0 ? n3pk__add(s, -1, 0x00DEE9EF) : NULL;
    if (!l) return;
    va_start(a, fmt); vsnprintf(l->text, sizeof l->text, fmt, a); va_end(a);
}
static inline void n3pk_section(N3PkSink* s, const char* text) {
    N3PkLine* l = n3pk__add(s, -1, 0x0098A3AA);
    if (l) snprintf(l->text, sizeof l->text, "-- %s --", text ? text : "");
}
static inline void n3pk_note(N3PkSink* s, uint32_t color, const char* fmt, ...) {  // a line that cannot be selected
    va_list a;
    N3PkLine* l = n3pk__add(s, -1, color);
    if (!l) return;
    va_start(a, fmt); vsnprintf(l->text, sizeof l->text, fmt, a); va_end(a);
}
// label + right column value (the host draws "label ... value"); value NULL = label only. id >= 0.
static inline void n3pk_row(N3PkSink* s, int id, uint32_t color, const char* label, const char* value) {
    N3PkLine* l = n3pk__add(s, id < 0 ? 0 : id, color);
    if (!l) return;
    if (value && value[0]) snprintf(l->text, sizeof l->text, "%s\t%s", label ? label : "", value);
    else snprintf(l->text, sizeof l->text, "%s", label ? label : "");
}

// the same with its own value color (pages v2 snapshot v3; a v2 host shows the value in the row's color)
static inline void n3pk_row_vc(N3PkSink* s, int id, uint32_t color, const char* label, const char* value, uint32_t vcolor) {
    n3pk_row(s, id, color, label, value);
    if (s->n > 0 && s->line[s->n - 1].id == (id < 0 ? 0 : id)) s->line[s->n - 1].vcolor = vcolor;
}

// "Reset this page" (page = the owner's number of it, > 0) or "Reset this mod" (0), before the page's Back row. Nothing when the service or the page has none.
// Inside rows(). The press and the help are the kit's: act() and help() never see the id.
static inline void n3pk_reset_row(N3PkSink* s, const N3Pk* k, int page) {
    if (N3ResetHas(&k->reset, page)) n3pk_row_vc(s, N3PK_RESET + page, 0x00DEE9EF, N3ResetLabel(&k->reset, page), N3ResetValue(&k->reset, page), 0x00B8C4CE);
}

// ---- navigation (inside act()) ----
static inline int n3pk_page(const N3Pk* k) { return k->depth > 0 ? k->page[k->depth - 1] : k->def->root; }
static inline void n3pk_push(N3Pk* k, int page) {
    if (k->depth >= N3PK_DEPTH) return;
    k->page[k->depth] = page; k->sel[k->depth] = -1; ++k->depth;
}
static inline void n3pk_pop(N3Pk* k) {
    if (k->depth > 1) --k->depth;
    else k->open = 0;
}
static inline void n3pk_toast(N3Pk* k, uint32_t color, const char* fmt, ...) {
    va_list a;
    va_start(a, fmt); vsnprintf(k->toast, sizeof k->toast, fmt, a); va_end(a);
    k->toastColor = color; k->toastUntil = GetTickCount64() + 4000;
}
static inline void n3pk_close_menu(N3Pk* k) { k->open = 0; k->closeReq = 1; }  // e.g. a result card is shown: the menu goes away

// ---- internals ----
static inline void n3pk__act(N3Pk* k, int id, uint32_t action) {
    char say[sizeof k->toast];
    if (id < N3PK_RESET) { k->def->act(k, n3pk_page(k), id, action); return; }
    if (action != N3PG_ACCEPT) return;
    N3ResetPress(&k->reset, id - N3PK_RESET, say, (int32_t)sizeof say);
    n3pk_toast(k, 0x00DEE9EF, "%s", say);
    k->toastUntil += 4000;  // a question: time to read it
}
static inline int n3pk__build(N3Pk* k, int page) {
    N3PkSink s;
    s.line = k->scratch; s.n = 0; s.cap = N3PK_MAXROWS;
    if (k->def && k->def->rows) k->def->rows(k, page, &s);
    return s.n;
}
static inline int n3pk__selidx(const N3Pk* k, int n, int want) {  // index of row id want, else the first selectable row, else -1
    int i, first = -1;
    for (i = 0; i < n; ++i) {
        if (k->scratch[i].id < 0) continue;
        if (first < 0) first = i;
        if (k->scratch[i].id == want) return i;
    }
    return first;
}
static inline void n3pk__move(N3Pk* k, int steps) {
    const int n = n3pk__build(k, n3pk_page(k));
    int idx = n3pk__selidx(k, n, k->sel[k->depth - 1]), dir = steps < 0 ? -1 : 1, left = steps < 0 ? -steps : steps;
    if (idx < 0) return;
    while (left-- > 0) {
        int j = idx, guard = n;
        do { j = (j + dir + n) % n; } while (k->scratch[j].id < 0 && --guard > 0);
        if (k->scratch[j].id < 0) break;
        if ((dir > 0 && j < idx) || (dir < 0 && j > idx)) { if (steps != dir) break; }  // paging stops at the ends; single steps wrap
        idx = j;
    }
    k->sel[k->depth - 1] = k->scratch[idx].id;
}

static inline int n3pk_attach(N3Pk* k, uint64_t host, uint64_t* session) {
    int r = N3PG_OK;
    if (!session || !host) return N3PG_BAD_ARG;
    if (!TryAcquireSRWLockExclusive(&k->lock)) return N3PG_BUSY;
    if (k->owner && k->owner != host) r = N3PG_BUSY;
    else {
        if (!k->owner) { k->owner = host; k->session = (GetTickCount64() << 16) ^ (uint64_t)(uintptr_t)k ^ 0x5D3Bull; if (!k->session) k->session = 1; }
        *session = k->session;
    }
    ReleaseSRWLockExclusive(&k->lock);
    return r;
}
static inline int n3pk_detach(N3Pk* k, uint64_t session) {
    AcquireSRWLockExclusive(&k->lock);  // never starved: detach waits for the short critical section
    if (session && session == k->session) { k->owner = 0; k->session = 0; k->open = 0; ++k->gen; }
    ReleaseSRWLockExclusive(&k->lock);
    return N3PG_OK;
}
static inline int n3pk_post(N3Pk* k, uint64_t session, uint64_t generation, uint32_t action) {
    if (action > N3PG_ACTION_LAST) return N3PG_BAD_ARG;
    if (!TryAcquireSRWLockExclusive(&k->lock)) return N3PG_BUSY;
    if (!session || session != k->session) { ReleaseSRWLockExclusive(&k->lock); return N3PG_STALE_SESSION; }
    if (action != N3PG_CLOSE && generation != k->gen) { ReleaseSRWLockExclusive(&k->lock); return N3PG_STALE_GEN; }
    switch (action) {
        case N3PG_OPEN: k->open = 1; k->closeReq = 0; k->depth = 1; k->page[0] = k->def->root; k->sel[0] = -1; break;
        case N3PG_RESUME: k->open = 1; k->closeReq = 0; if (k->depth < 1) { k->depth = 1; k->page[0] = k->def->root; k->sel[0] = -1; } break;
        case N3PG_CLOSE: k->open = 0; break;
        case N3PG_UP: if (k->open) n3pk__move(k, -1); break;
        case N3PG_DOWN: if (k->open) n3pk__move(k, 1); break;
        case N3PG_PAGE_UP: if (k->open) n3pk__move(k, -8); break;
        case N3PG_PAGE_DOWN: if (k->open) n3pk__move(k, 8); break;
        case N3PG_BACK: if (k->open) n3pk_pop(k); break;
        default:
            if (k->open && k->def->act) {
                const int n = n3pk__build(k, n3pk_page(k)), idx = n3pk__selidx(k, n, k->sel[k->depth - 1]);
                if (idx >= 0) { k->sel[k->depth - 1] = k->scratch[idx].id; n3pk__act(k, k->scratch[idx].id, action); }
            }
            break;
    }
    ++k->gen;
    ReleaseSRWLockExclusive(&k->lock);
    return N3PG_OK;
}
static inline int n3pk_copy(N3Pk* k, uint64_t session, N3PageSnapshot* out, uint32_t bytes) {
    int n, idx, first, i, r, cap;
    const char* help;
    const ULONGLONG now = GetTickCount64();
    // which snapshot the host asked for: v2, v3 (+ value colors) or v4 (+ lines 24..47); the v2 part is the same in all three
    const int tall = out && bytes == sizeof(N3PageSnapshotV4) && out->size == sizeof(N3PageSnapshotV4) && out->version == N3PAGES_SNAPSHOT_VERSION_TALL;
    const int vc = tall || (out && bytes == sizeof(N3PageSnapshotV3) && out->size == sizeof(N3PageSnapshotV3) && out->version == N3PAGES_SNAPSHOT_VERSION_VC);
    N3PageSnapshotV4* v4 = tall ? (N3PageSnapshotV4*)out : NULL;
    uint32_t* vcol = vc ? ((N3PageSnapshotV3*)out)->value_color : NULL;
    if (!out || (!vc && (bytes != sizeof *out || out->size != sizeof *out || out->version != N3PAGES_SNAPSHOT_VERSION))) return N3PG_BAD_VERSION;
    if (!TryAcquireSRWLockShared(&k->lock)) return N3PG_BUSY;
    if (!session || session != k->session) { ReleaseSRWLockShared(&k->lock); return N3PG_STALE_SESSION; }
    ReleaseSRWLockShared(&k->lock);
    if (!TryAcquireSRWLockExclusive(&k->lock)) return N3PG_BUSY;  // building rows writes the scratch buffer
    memset(out->rows, 0, sizeof out->rows);
    if (vcol) memset(vcol, 0, sizeof(uint32_t) * N3PAGES_MAX_ROWS);
    if (v4) { memset(v4->more_rows, 0, sizeof v4->more_rows); memset(v4->more_value_color, 0, sizeof v4->more_value_color); v4->row_count = 0; v4->reserved = 0; }
    out->footer[0] = out->toast[0] = out->cover_reason[0] = 0;
    out->generation = k->gen; out->session = k->session; out->worker_tick_ms = now;
    out->flags = N3PG_F_READY | (k->open ? N3PG_F_OPEN : 0) | (k->closeReq ? N3PG_F_CLOSE_REQ : 0);
    out->toast_color = 0; out->cover_phase = 0; out->cover_token = out->cover_deadline = 0; out->row_count = 0;
    if (k->open && k->depth > 0) {
        cap = v4 ? (int)N3PAGES_MAX_ROWS_TALL : (int)N3PAGES_MAX_ROWS;
        n = n3pk__build(k, n3pk_page(k));
        idx = n3pk__selidx(k, n, k->sel[k->depth - 1]);
        if (idx >= 0) k->sel[k->depth - 1] = k->scratch[idx].id;
        // window: the title (line 0, never selectable) stays; the rest scrolls so the selected row is visible
        r = 0;
        if (n > 0 && k->scratch[0].id < 0) { memcpy(out->rows[0].text, k->scratch[0].text, sizeof out->rows[0].text); out->rows[0].color = k->scratch[0].color; r = 1; }
        first = r;
        if (idx >= 0 && n - r > cap - r) {
            const int vis = cap - r;
            first = idx - vis / 2;
            if (first < r) first = r;
            if (first > n - vis) first = n - vis;
        }
        for (i = first; i < n && r < cap; ++i, ++r) {
            N3PageRow* row = r < (int)N3PAGES_MAX_ROWS ? &out->rows[r] : &v4->more_rows[r - (int)N3PAGES_MAX_ROWS];
            memcpy(row->text, k->scratch[i].text, sizeof row->text);
            row->text[sizeof row->text - 1] = 0;
            row->color = k->scratch[i].color;
            row->selected = i == idx ? 1u : 0u;
            if (r < (int)N3PAGES_MAX_ROWS) { if (vcol) vcol[r] = k->scratch[i].vcolor; }
            else v4->more_value_color[r - (int)N3PAGES_MAX_ROWS] = k->scratch[i].vcolor;
        }
        out->row_count = (uint32_t)(r < (int)N3PAGES_MAX_ROWS ? r : (int)N3PAGES_MAX_ROWS);
        if (v4) v4->row_count = (uint32_t)r;
        help = idx >= 0 && k->scratch[idx].id >= N3PK_RESET ? N3ResetHelp(&k->reset, k->scratch[idx].id - N3PK_RESET) : idx >= 0 && k->def->help ? k->def->help(k, n3pk_page(k), k->scratch[idx].id) : NULL;
        if (help) snprintf(out->footer, sizeof out->footer, "%s", help);
    }
    if (k->toast[0] && now < k->toastUntil) { snprintf(out->toast, sizeof out->toast, "%s", k->toast); out->toast_color = k->toastColor; }
    ReleaseSRWLockExclusive(&k->lock);
    return N3PG_OK;
}

// pages v4: lines first .. first+count-1 of the whole page, unscrolled (pages_abi.h copy_lines)
static inline int n3pk_lines(N3Pk* k, uint64_t session, uint64_t generation, uint32_t first, uint32_t count, N3PageLine* out, uint32_t bytes, uint32_t* total) {
    uint32_t i;
    int n = 0, idx = -1;
    if (!out || !total || bytes < (uint32_t)sizeof(N3PageLine)) return N3PG_BAD_ARG;
    if (!TryAcquireSRWLockExclusive(&k->lock)) return N3PG_BUSY;
    if (!session || session != k->session) { ReleaseSRWLockExclusive(&k->lock); return N3PG_STALE_SESSION; }
    if (generation != k->gen) { ReleaseSRWLockExclusive(&k->lock); return N3PG_STALE_GEN; }
    if (k->open && k->depth > 0) {
        n = n3pk__build(k, n3pk_page(k));
        idx = n3pk__selidx(k, n, k->sel[k->depth - 1]);
    }
    for (i = 0; i < count && first < (uint32_t)n && i < (uint32_t)n - first; ++i) {
        const N3PkLine* l = &k->scratch[first + i];
        N3PageLine* o = (N3PageLine*)((char*)out + (size_t)i * bytes);
        memcpy(o->row.text, l->text, sizeof o->row.text);
        o->row.text[sizeof o->row.text - 1] = 0;
        o->row.color = l->color;
        o->row.selected = (int)(first + i) == idx ? 1u : 0u;
        o->value_color = l->vcolor;
        o->reserved = 0;
    }
    *total = (uint32_t)n;
    ReleaseSRWLockExclusive(&k->lock);
    return N3PG_OK;
}

// Defines <P>_attach/_detach/_post/_copy and the const table <P>_provider for kit KIT.
#define N3PK_PROVIDER(P, KIT, MOD, TITLE)                                                                                         \
    static int P##_attach(uint64_t h, uint64_t* s) { return n3pk_attach(&KIT, h, s); }                                           \
    static int P##_detach(uint64_t s) { return n3pk_detach(&KIT, s); }                                                           \
    static int P##_post(uint64_t s, uint64_t g, uint32_t a) { return n3pk_post(&KIT, s, g, a); }                                 \
    static int P##_copy(uint64_t s, N3PageSnapshot* o, uint32_t b) { return n3pk_copy(&KIT, s, o, b); }                          \
    static int P##_lines(uint64_t s, uint64_t g, uint32_t f, uint32_t c, N3PageLine* o, uint32_t b, uint32_t* t) { return n3pk_lines(&KIT, s, g, f, c, o, b, t); } \
    static const N3PageProvider P##_provider = {N3_SVC_HDR(N3PageProvider, N3PAGES_VERSION), MOD, TITLE, N3PAGES_REQUIRED_CAPS | N3PG_CAP_VALUE_COLOR | N3PG_CAP_TALL | N3PG_CAP_LIST, 0, \
                                                P##_attach, P##_detach, P##_post, P##_copy, NULL, NULL, P##_lines};

#endif
