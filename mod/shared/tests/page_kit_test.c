// page_kit_test.c - shared/page_kit.h through its provider table, the way EngineFix drives it: attach, open, move, act, back,
// stale generation / session, busy, windowing of a long list, toast, close-menu request.
#include <stdio.h>
#include "../page_kit.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

enum { PROOT = 1, PLIST = 2 };
static int g_val = 5, g_closed;
static void Rows(N3Pk* k, int page, N3PkSink* s) {
    char v[16];
    (void)k;
    if (page == PROOT) {
        n3pk_title(s, "Root");
        n3pk_section(s, "Settings");
        snprintf(v, sizeof v, "< %d >", g_val);
        n3pk_row(s, 10, 0xFFFFFF, "Value", v);
        n3pk_row(s, 11, 0xFFFFFF, "List", "A: open");
        n3pk_note(s, 0x808080, "a note");
        n3pk_row(s, 12, 0xFFFFFF, "Show card", NULL);
        n3pk_row_vc(s, 13, 0x808080, "Colored", "ON", 0x00FF00);
    } else {
        int i;
        n3pk_title(s, "List");
        for (i = 0; i < 60; ++i) { snprintf(v, sizeof v, "Item %d", i); n3pk_row(s, 100 + i, 0xFFFFFF, v, NULL); }
    }
}
static void Act(N3Pk* k, int page, int id, uint32_t a) {
    if (page == PROOT && id == 10) g_val += a == N3PG_LEFT ? -1 : a == N3PG_RIGHT ? 1 : 0;
    if (page == PROOT && id == 11 && a == N3PG_ACCEPT) n3pk_push(k, PLIST);
    if (page == PROOT && id == 12 && a == N3PG_ACCEPT) { g_closed = 1; n3pk_close_menu(k); }
    if (page == PLIST && a == N3PG_ACCEPT) n3pk_toast(k, 0x00FF00, "picked %d", id - 100);
}
static const char* Help(N3Pk* k, int page, int id) { (void)k; return page == PROOT && id == 10 ? "Left / Right" : NULL; }
static N3Pk g_kit;
static const N3PkDef kDef = {Rows, Act, Help, PROOT};
N3PK_PROVIDER(T, g_kit, "Test", "Test tab")

static N3PageSnapshot snap(uint64_t s) {
    N3PageSnapshot o;
    memset(&o, 0, sizeof o); o.size = sizeof o; o.version = N3PAGES_SNAPSHOT_VERSION;
    CHECK(T_provider.copy_snapshot(s, &o, sizeof o) == N3PG_OK);
    return o;
}
static void snapv(uint64_t s, N3PageSnapshotV4* o, uint32_t ver) {  // a v3 / v4 request
    const uint32_t bytes = ver == N3PAGES_SNAPSHOT_VERSION_TALL ? (uint32_t)sizeof *o : (uint32_t)sizeof(N3PageSnapshotV3);
    memset(o, 0x5A, sizeof *o); o->v3.v2.size = bytes; o->v3.v2.version = ver;
    CHECK(T_provider.copy_snapshot(s, &o->v3.v2, bytes) == N3PG_OK);
}
static int selrow(const N3PageSnapshot* o) { uint32_t i; for (i = 0; i < o->row_count; ++i) if (o->rows[i].selected) return (int)i; return -1; }
static int post(uint64_t s, uint32_t a) { N3PageSnapshot o = snap(s); return T_provider.post(s, o.generation, a); }

int main(void) {
    uint64_t s = 0, s2 = 0;
    N3PageSnapshot o;
    n3pk_init(&g_kit, &kDef);
    CHECK(T_provider.hdr.size == sizeof(N3PageProvider) && !strcmp(T_provider.mod, "Test") && T_provider.goto_tab == NULL);
    CHECK(T_provider.attach(0x111, &s) == N3PG_OK && s);
    CHECK(T_provider.attach(0x111, &s2) == N3PG_OK && s2 == s);       // same host token: same session
    CHECK(T_provider.attach(0x222, &s2) == N3PG_BUSY);                 // another host: busy
    o = snap(s);
    CHECK((o.flags & N3PG_F_READY) && !(o.flags & N3PG_F_OPEN) && o.row_count == 0 && o.generation && o.worker_tick_ms);
    CHECK(T_provider.post(s, o.generation + 7, N3PG_OPEN) == N3PG_STALE_GEN);
    CHECK(T_provider.post(s + 1, o.generation, N3PG_OPEN) == N3PG_STALE_SESSION);
    CHECK(T_provider.post(s, o.generation, 99) == N3PG_BAD_ARG);
    CHECK(T_provider.post(s, o.generation, N3PG_OPEN) == N3PG_OK);
    o = snap(s);
    CHECK((o.flags & N3PG_F_OPEN) && o.row_count == 7 && !strcmp(o.rows[0].text, "Root") && !strcmp(o.rows[1].text, "-- Settings --"));
    CHECK(selrow(&o) == 2 && !strcmp(o.rows[2].text, "Value\t< 5 >") && !strcmp(o.footer, "Left / Right"));
    CHECK(post(s, N3PG_RIGHT) == N3PG_OK); o = snap(s); CHECK(!strcmp(o.rows[2].text, "Value\t< 6 >"));
    CHECK(post(s, N3PG_DOWN) == N3PG_OK); o = snap(s); CHECK(selrow(&o) == 3 && o.footer[0] == 0);
    CHECK(post(s, N3PG_DOWN) == N3PG_OK); o = snap(s); CHECK(selrow(&o) == 5);  // the note line is skipped
    CHECK(post(s, N3PG_DOWN) == N3PG_OK); o = snap(s); CHECK(selrow(&o) == 6);
    {N3PageSnapshotV4 v; snapv(s, &v, N3PAGES_SNAPSHOT_VERSION_VC);  // v3: the value colors (0 = the row's color), the v2 part unchanged
     CHECK(v.v3.v2.row_count == 7 && !strcmp(v.v3.v2.rows[6].text, "Colored\tON") && v.v3.v2.rows[6].color == 0x808080 && v.v3.value_color[6] == 0x00FF00);
     CHECK(v.v3.value_color[2] == 0 && v.v3.value_color[0] == 0 && v.v3.value_color[7] == 0 && v.v3.v2.rows[6].selected);
     CHECK(((const unsigned char*)&v)[sizeof(N3PageSnapshotV3)] == 0x5A);}  // a v3 copy writes nothing past v3
    {N3PageSnapshotV4 v; snapv(s, &v, N3PAGES_SNAPSHOT_VERSION_TALL);  // v4 on a short page: the same lines, row_count = v2's
     CHECK(v.v3.v2.row_count == 7 && v.row_count == 7 && v.reserved == 0 && v.v3.value_color[6] == 0x00FF00 && v.more_rows[0].text[0] == 0);}
    CHECK((T_provider.caps & (N3PG_CAP_VALUE_COLOR | N3PG_CAP_TALL)) == (N3PG_CAP_VALUE_COLOR | N3PG_CAP_TALL));
    CHECK(post(s, N3PG_DOWN) == N3PG_OK); o = snap(s); CHECK(selrow(&o) == 2);  // wraps
    CHECK(post(s, N3PG_UP) == N3PG_OK); o = snap(s); CHECK(selrow(&o) == 6);
    CHECK(post(s, N3PG_UP) == N3PG_OK); o = snap(s); CHECK(selrow(&o) == 5);
    CHECK(post(s, N3PG_UP) == N3PG_OK && post(s, N3PG_ACCEPT) == N3PG_OK);      // List: A opens the list page
    o = snap(s); CHECK(!strcmp(o.rows[0].text, "List") && o.row_count == N3PAGES_MAX_ROWS && selrow(&o) == 1);
    {N3PageSnapshotV4 v; snapv(s, &v, N3PAGES_SNAPSHOT_VERSION_TALL);  // v4: 48 lines at once (title + Item 0..46), no 24-line window
     CHECK(v.v3.v2.row_count == N3PAGES_MAX_ROWS && v.row_count == N3PAGES_MAX_ROWS_TALL && !strcmp(v.v3.v2.rows[23].text, "Item 22"));
     CHECK(!strcmp(v.more_rows[0].text, "Item 23") && !strcmp(v.more_rows[23].text, "Item 46") && v.v3.v2.rows[1].selected && !v.more_rows[0].selected);}
    {int i; for (i = 0; i < 40; ++i) CHECK(post(s, N3PG_DOWN) == N3PG_OK);}
    {N3PageSnapshotV4 v; snapv(s, &v, N3PAGES_SNAPSHOT_VERSION_TALL);  // Item 40 selected: the 48-line window still ends at Item 59
     int i, sel = -1; for (i = 0; i < 24; ++i) if (v.more_rows[i].selected) sel = i;
     CHECK(v.row_count == N3PAGES_MAX_ROWS_TALL && sel >= 0 && !strcmp(v.more_rows[sel].text, "Item 40") && !strcmp(v.more_rows[23].text, "Item 59"));}
    o = snap(s); CHECK(!strcmp(o.rows[0].text, "List") && selrow(&o) > 1 && !strcmp(o.rows[selrow(&o)].text, "Item 40"));  // scrolled window
    {static N3PageLine l[80]; uint32_t t = 0; int i, sel = -1, n = 0;  // pages v4: the whole page, in parts, of the snapshot's generation
     CHECK((T_provider.caps & N3PG_CAP_LIST) && N3PAGES_HAS(&T_provider, copy_lines));
     memset(l, 0x5A, sizeof l);
     CHECK(T_provider.copy_lines(s, o.generation, 0, 40, l, sizeof l[0], &t) == N3PG_OK && t == 61 && l[40].reserved == 0x5A5A5A5A);
     CHECK(T_provider.copy_lines(s, o.generation, 40, 40, l + 40, sizeof l[0], &t) == N3PG_OK && t == 61 && l[61].reserved == 0x5A5A5A5A);
     for (i = 0; i < 61; ++i) if (l[i].row.selected) { sel = i; ++n; }
     CHECK(n == 1 && sel == 41 && !strcmp(l[0].row.text, "List") && !strcmp(l[60].row.text, "Item 59") && l[60].reserved == 0);
     CHECK(T_provider.copy_lines(s, o.generation, 61, 5, l, sizeof l[0], &t) == N3PG_OK && T_provider.copy_lines(s, o.generation, 4000000000u, 5, l, sizeof l[0], &t) == N3PG_OK && t == 61);
     CHECK(T_provider.copy_lines(s, o.generation + 1, 0, 5, l, sizeof l[0], &t) == N3PG_STALE_GEN && T_provider.copy_lines(s + 1, o.generation, 0, 5, l, sizeof l[0], &t) == N3PG_STALE_SESSION);
     CHECK(T_provider.copy_lines(s, o.generation, 0, 5, l, 8, &t) == N3PG_BAD_ARG && T_provider.copy_lines(s, o.generation, 0, 5, NULL, sizeof l[0], &t) == N3PG_BAD_ARG);}
    CHECK(post(s, N3PG_PAGE_DOWN) == N3PG_OK && post(s, N3PG_PAGE_DOWN) == N3PG_OK && post(s, N3PG_PAGE_DOWN) == N3PG_OK);
    o = snap(s); CHECK(!strcmp(o.rows[selrow(&o)].text, "Item 59") && !strcmp(o.rows[N3PAGES_MAX_ROWS - 1].text, "Item 59"));  // paging stops at the end
    CHECK(post(s, N3PG_ACCEPT) == N3PG_OK); o = snap(s); CHECK(!strcmp(o.toast, "picked 59") && o.toast_color == 0x00FF00);
    CHECK(post(s, N3PG_BACK) == N3PG_OK); o = snap(s); CHECK((o.flags & N3PG_F_OPEN) && !strcmp(o.rows[0].text, "Root") && selrow(&o) == 3);  // selection kept
    CHECK(post(s, N3PG_DOWN) == N3PG_OK && post(s, N3PG_ACCEPT) == N3PG_OK);
    o = snap(s); CHECK(g_closed && !(o.flags & N3PG_F_OPEN) && (o.flags & N3PG_F_CLOSE_REQ));
    CHECK(post(s, N3PG_RESUME) == N3PG_OK); o = snap(s); CHECK((o.flags & N3PG_F_OPEN) && !(o.flags & N3PG_F_CLOSE_REQ) && !strcmp(o.rows[0].text, "Root"));
    CHECK(post(s, N3PG_BACK) == N3PG_OK); o = snap(s); CHECK(!(o.flags & N3PG_F_OPEN));  // Back at the first page closes the tab
    CHECK(T_provider.post(s, 12345, N3PG_CLOSE) == N3PG_OK);  // CLOSE ignores the generation
    AcquireSRWLockShared(&g_kit.lock);
    {N3PageSnapshot b; memset(&b, 0x5A, sizeof b); b.size = sizeof b; b.version = N3PAGES_SNAPSHOT_VERSION;
     CHECK(T_provider.copy_snapshot(s, &b, sizeof b) == N3PG_BUSY && b.footer[0] == 0x5A);  // busy keeps the caller's buffer
     CHECK(T_provider.post(s, 1, N3PG_UP) == N3PG_BUSY);}
    ReleaseSRWLockShared(&g_kit.lock);
    {N3PageSnapshot b; memset(&b, 0, sizeof b); b.size = sizeof b; b.version = 1; CHECK(T_provider.copy_snapshot(s, &b, sizeof b) == N3PG_BAD_VERSION);}
    {N3PageSnapshotV4 v; memset(&v, 0, sizeof v); v.v3.v2.size = sizeof v; v.v3.v2.version = N3PAGES_SNAPSHOT_VERSION_VC;  // size / version mismatch
     CHECK(T_provider.copy_snapshot(s, &v.v3.v2, sizeof v) == N3PG_BAD_VERSION);
     v.v3.v2.size = sizeof(N3PageSnapshotV3); v.v3.v2.version = N3PAGES_SNAPSHOT_VERSION_TALL; CHECK(T_provider.copy_snapshot(s, &v.v3.v2, sizeof(N3PageSnapshotV3)) == N3PG_BAD_VERSION);}
    CHECK(T_provider.detach(s) == N3PG_OK && T_provider.attach(0x222, &s2) == N3PG_OK && s2);  // after detach another host may attach
    printf(g_fail ? "page_kit_test: %d FAILED\n" : "page_kit_test: ok\n", g_fail);
    return g_fail != 0;
}
