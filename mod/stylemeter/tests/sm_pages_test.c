// sm_pages_test.c - the Style Meter's Best scores Page Provider (style_meter/sm_pages.h) on a fake score table, driven the way
// the mod menu drives it: open, a boss, view a card (closes the menu), two-press delete, delete all, empty table.
#include <stdio.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../style_meter/sm_pages.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static int n[2] = {2, 1}, shown = -1, deleted = -9;
static const char* const names[2] = {"Yamagata Masakage", "Ippon-Datara"};
static int Bosses(void) { return (n[0] > 0) + (n[1] > 0); }
static int Boss(int i, char* name, int cap) { if (i < 0 || i > 1) return 0; snprintf(name, (size_t)cap, "%s", names[i]); return n[i]; }
static int Text(int i, int j, char* out, int cap) { if (i < 0 || i > 1 || j >= n[i]) return 0; return snprintf(out, (size_t)cap, "SS      %d.0/7  1:2%d  hits %d", 6 - j, j, j); }
static int Show(int i, int j) { shown = i * 10 + j; return j == 1 ? 0 : 1; }
static int Del(int i, int j) { if (i < 0 || i > 1) return 0; deleted = i * 10 + j; n[i] = j < 0 ? 0 : n[i] - 1; return 1; }
static void Lg(const char* f, ...) { (void)f; }
// a fake Core v4 that only records the publish
static const void* g_pub; static char g_pubName[64];
static int Pub(const char* name, uint32_t v, const void* t, uint32_t sz, const char* owner) {
    (void)owner; snprintf(g_pubName, sizeof g_pubName, "%s", name); g_pub = t;
    return v == N3PAGES_VERSION && sz == sizeof(N3PageProvider);
}

static uint64_t S;
static N3PageSnapshot Snap(void) { N3PageSnapshot o; memset(&o, 0, sizeof o); o.size = sizeof o; o.version = N3PAGES_SNAPSHOT_VERSION; CHECK(SmPages_provider.copy_snapshot(S, &o, sizeof o) == N3PG_OK); return o; }
static void Post(uint32_t a) { N3PageSnapshot o = Snap(); CHECK(SmPages_provider.post(S, o.generation, a) == N3PG_OK); }
static int Sel(const N3PageSnapshot* o) { uint32_t i; for (i = 0; i < o->row_count; ++i) if (o->rows[i].selected) return (int)i; return -1; }

int main(void) {
    Nioh3CoreApi core; N3PageSnapshot o; char b[160];
    const SmPagesData d = {Bosses, Boss, Text, Show, Del, Lg};
    SmpScoreBossText("Yamagata Masakage", "SS      6.0/7  1:20", 2, b, sizeof b); CHECK(!strcmp(b, "Yamagata Masakage   best SS         2 scores"));
    SmpScoreBossText("", NULL, 1, b, sizeof b); CHECK(!strcmp(b, "?   best    1 score"));
    memset(&core, 0, sizeof core); core.size = sizeof core; core.version = 4; core.svc_publish = Pub; core.ctx_get = (int64_t (*)(const char*, int64_t))1;
    CHECK(SmPagesPublish(NULL, &d) == 0);                                            // no Core v4: not published
    CHECK(SmPagesPublish(&core, &d) == 1 && g_pub == &SmPages_provider && !strcmp(g_pubName, "page.StyleMeter"));
    CHECK(!strcmp(SmPages_provider.mod, "StyleMeter") && !strcmp(SmPages_provider.title, "Best scores"));
    CHECK(SmPages_provider.attach(7, &S) == N3PG_OK);
    Post(N3PG_OPEN); o = Snap();
    CHECK((o.flags & N3PG_F_OPEN) && !strcmp(o.rows[0].text, "Best scores (style meter result cards)") && o.row_count == 3);
    CHECK(!strcmp(o.rows[1].text, "Yamagata Masakage   best SS         2 scores\tA: open") && Sel(&o) == 1 && o.footer[0]);
    Post(N3PG_ACCEPT); o = Snap();
    CHECK(!strcmp(o.rows[0].text, "Best scores - Yamagata Masakage") && o.row_count == 4 && strstr(o.rows[1].text, "1. SS      6.0/7") && strstr(o.rows[3].text, "Delete all"));
    Post(N3PG_DOWN); Post(N3PG_LEFT); o = Snap(); CHECK(deleted == -9 && strstr(o.toast, "Press Left again to delete score 2"));  // first Left only asks
    Post(N3PG_RIGHT); Post(N3PG_LEFT); o = Snap(); CHECK(deleted == -9 && strstr(o.toast, "Press Left again"));                  // Right cancelled it
    Post(N3PG_LEFT); o = Snap(); CHECK(deleted == 1 && strstr(o.toast, "Score deleted") && o.row_count == 3);
    Post(N3PG_ACCEPT); o = Snap(); CHECK(shown == 0 && !(o.flags & N3PG_F_OPEN) && (o.flags & N3PG_F_CLOSE_REQ));  // card shown: menu closes
    Post(N3PG_RESUME); o = Snap(); CHECK((o.flags & N3PG_F_OPEN) && strstr(o.rows[0].text, "Yamagata"));
    Post(N3PG_DOWN); Post(N3PG_ACCEPT); o = Snap(); CHECK(deleted == 1 && strstr(o.toast, "Press A again"));
    Post(N3PG_ACCEPT); o = Snap(); CHECK(deleted == -1 && !strcmp(o.rows[0].text, "Best scores (style meter result cards)") && o.row_count == 2);  // back to the list
    Post(N3PG_BACK); o = Snap(); CHECK(!(o.flags & N3PG_F_OPEN));
    n[1] = 0; Post(N3PG_OPEN); o = Snap(); CHECK(o.row_count == 2 && strstr(o.rows[1].text, "No best scores yet") && Sel(&o) < 0);
    printf(g_fail ? "sm_pages_test: %d FAILED\n" : "sm_pages_test: ok\n", g_fail);
    return g_fail != 0;
}
