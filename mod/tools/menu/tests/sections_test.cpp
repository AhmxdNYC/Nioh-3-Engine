// sections_test.cpp - the menu's page-section host, pure part (mod/tools/menu/menu/sections_calc.h) and the ABI (shared/abi/sections_abi.h).
// Not a game test. Fake providers: rows by key, BUSY keeps the last rows, off = no rows, a short v1-less table is refused; a large
// v3 provider, a v2 one; the row order with owners missing (mod/tools/menu/menu/row_order_calc.h); pages of any length (pagelines_calc.h).
#include <cstdio>
#include <cstring>
#include <string>
#include "../menu/pagelines_calc.h"
#include "../menu/row_order_calc.h"
#include "../menu/sections_calc.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

namespace {
int g_busyCount = 0, g_busyRow = -1, g_hideB = 0, g_lastKey = 0, g_lastDir = 99;
int Count(uint32_t* n) {
    if (g_busyCount) return N3SEC_BUSY;
    *n = g_hideB ? 2 : 3;
    return N3SEC_OK;
}
int Row(uint32_t i, N3SectionRow* o, uint32_t bytes) {
    if (bytes < sizeof(N3SectionRow)) return N3SEC_BAD_ARG;
    if ((int)i == g_busyRow) return N3SEC_BUSY;
    static const uint32_t kKeys[3] = {10, 20, 30};
    static const char* kLab[3] = {"Alpha", "Beta", "Gamma"};
    const uint32_t k = g_hideB && i >= 1 ? kKeys[i + 1] : kKeys[i];
    std::memset(o, 0, sizeof *o);
    o->key = k;
    std::snprintf(o->label, sizeof o->label, "%s", kLab[k / 10 - 1]);
    std::snprintf(o->value, sizeof o->value, "%s", k == 30 ? "< 3 >" : "ON");
    std::snprintf(o->header, sizeof o->header, "%s", k == 10 ? "Pacing" : "Timers");
    o->flags = k == 30 ? N3SEC_ROW_STEPPER : 0;
    if (k == 20 && bytes >= sizeof(N3SectionRow)) std::snprintf(o->anchor, sizeof o->anchor, "Patches.RC");
    return N3SEC_OK;
}
int Change(uint32_t key, int32_t dir, char* note, uint32_t cap) {
    g_lastKey = (int)key;
    g_lastDir = dir;
    if (key == 20 && g_hideB) return N3SEC_NO_ROW;
    std::snprintf(note, cap, "changed %u by %d and a long tail that must be cut at the cap", key, dir);
    return N3SEC_OK;
}
const N3SectionProvider kProv = {N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION), "FramePacing", "EngineFix.Game", 0, 0,
                                 Count, Row, Change, nullptr};
// a v3 provider with 300 rows: key = 1000 + index, anchors "Big.<i>" except every 100th; g_skip rows are gone from the start
int g_bigRev = 1, g_bigReads = 0, g_skip = 0, g_commits = 0, g_commitBusy = 0;
int BigCount(uint32_t* n) { *n = 300u - (uint32_t)g_skip; return N3SEC_OK; }
int BigRow(uint32_t i, N3SectionRow* o, uint32_t bytes) {
    if (bytes != sizeof(N3SectionRowV3)) return N3SEC_BAD_ARG;
    ++g_bigReads;
    i += (uint32_t)g_skip;
    o->key = 1000u + i;
    std::snprintf(o->label, sizeof o->label, "row %u", i);
    if (i % 100) std::snprintf(o->anchor, sizeof o->anchor, "Big.%u", i);
    N3SectionRowV3* w = reinterpret_cast<N3SectionRowV3*>(o);
    w->kind = N3SEC_KIND_NUMBER;
    w->hi = 10;
    std::snprintf(w->raw, sizeof w->raw, "%u", i);
    return N3SEC_OK;
}
int BigRev(uint64_t* r) { *r = (uint64_t)g_bigRev; return N3SEC_OK; }
int BigHelp(uint32_t key, N3SectionHelp* o, uint32_t) {
    if (key != 1005) return N3SEC_NO_ROW;
    std::memset(o->what, 'w', sizeof o->what);  // not terminated: the host does it
    std::snprintf(o->note, sizeof o->note, "a warning");
    return N3SEC_OK;
}
std::string g_setTo;
int BigSet(uint32_t, const char* raw, char*, uint32_t) { g_setTo = raw; return N3SEC_OK; }
int BigCommit() { ++g_commits; return g_commitBusy-- > 0 ? N3SEC_BUSY : N3SEC_OK; }
uint32_t g_saveIs = N3SEC_SAVE_OK;
int g_statusBusy = 0;
int BigStatus(N3SectionStatus* o, uint32_t) { if (g_statusBusy) return N3SEC_BUSY; o->save = g_saveIs; o->line_n = 99; std::snprintf(o->line[0].text, sizeof o->line[0].text, "GPU: ok"); return N3SEC_OK; }
const N3SectionProvider kBig = {N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION), "BigMod", "EngineFix.Cpu", N3SEC_CAP_LARGE, 0, BigCount, BigRow,
                                Change, nullptr, BigRev, BigHelp, nullptr, BigSet, BigCommit, BigStatus, "Big mod"};
// a provider built with the v2 header: a 64-byte table, 752-byte rows and nothing else
int V2Count(uint32_t* n) { *n = 60; return N3SEC_OK; }
int V2Row(uint32_t i, N3SectionRow* o, uint32_t bytes) {
    if (bytes != 752) return N3SEC_BAD_ARG;
    o->key = i + 1;
    std::snprintf(o->label, sizeof o->label, "old %u", i);
    return N3SEC_OK;
}
struct V2Table {
    N3SvcHeader hdr;
    const char *mod, *host;
    uint32_t caps, reserved;
    int (*count)(uint32_t*);
    int (*row)(uint32_t, N3SectionRow*, uint32_t);
    int (*change)(uint32_t, int32_t, char*, uint32_t);
    int (*reset)(char*, uint32_t);
};
const V2Table kV2 = {{64, 2}, "OldMod", "EngineFix.Gpu", N3SEC_CAP_LARGE /* means nothing in a v2 table */, 0, V2Count, V2Row, Change, nullptr};

// ---- row order ----
void AddRow(seccalc::Cache& c, uint32_t key, const char* anchor, const char* header = "", uint32_t flags = 0) {
    seccalc::Item it{};
    it.r.v2.key = key;
    it.r.v2.flags = flags;
    std::snprintf(it.r.v2.anchor, sizeof it.r.v2.anchor, "%s", anchor);
    std::snprintf(it.r.v2.header, sizeof it.r.v2.header, "%s", header);
    it.anchor = seccalc::Hash(anchor);
    c.rows.push_back(it);
}
const roworder::Place kCpuPlaces[] = {{"Patches.W3", "Fixes"}, {"Patches.TR", "Fixes"}, {"Patches.WK", "Fixes"}, {"Patches.RC", nullptr}, {"Patches.LW", nullptr}};
const roworder::Place kGamePlaces[] = {{"Patches.VRR", "Pacing"}, {"General.FullRate120", nullptr}};
const roworder::Page kOrderPages[] = {{"EngineFix.Cpu", kCpuPlaces, 5}, {"EngineFix.Game", kGamePlaces, 2}, {nullptr, nullptr, 0}};
std::string Page(const roworder::Order& o, int page, const std::vector<roworder::Section>& s, bool selectable = false) {
    std::string out;
    o.Compose(page, s.data(), (int)s.size(), selectable, [&](int si, const seccalc::Item& it, const char* header) {
        if (header) out += std::string("[") + header + "]";
        out += (char)('a' + si) + std::to_string(it.r.v2.key) + " ";
    });
    return out;
}
void RowOrder() {
    seccalc::Cache ef, fp, st, neu;
    AddRow(ef, 1, "Patches.W3");
    AddRow(ef, 2, "Patches.WK");
    AddRow(ef, 3, "Patches.VRR");
    AddRow(fp, 1, "Patches.TR");
    AddRow(fp, 2, "General.FullRate120");
    AddRow(st, 1, "Patches.RC");
    AddRow(st, 2, "Patches.LW");
    AddRow(st, 3, "", "Files", N3SEC_ROW_INFO);
    AddRow(neu, 1, "NewMod.Speed");   // no list knows it
    AddRow(neu, 2, "Patches.VRR");    // stands at a place of another page
    AddRow(neu, 3, "NewMod.Size", "Sizes");
    AddRow(neu, 4, "");
    const roworder::Order o(kOrderPages, 3, 2);
    const roworder::Section a{"EngineFix.Cpu", "Engine Fix", &ef}, b{"EngineFix.Game", "Frame Pacing", &fp}, c{"EngineFix.Cpu", "Streaming", &st},
        d{"SomeMod.Page", "New mod", &neu};
    CHECK(Page(o, 0, {a, b, c}) == "[Fixes]a1 b1 a2 c1 c2 [Files]c3 ");
    CHECK(Page(o, 0, {a, b, c}, true) == "[Fixes]a1 b1 a2 c1 c2 ");
    CHECK(Page(o, 1, {a, b, c}) == "[Pacing]a3 b2 ");
    // Engine Fix off or missing: the others keep their places and titles
    CHECK(Page(o, 0, {b, c}) == "[Fixes]a1 b1 b2 [Files]b3 " && Page(o, 1, {b, c}) == "a2 ");
    // one of the others missing: nothing else moves
    CHECK(Page(o, 0, {a, c}) == "[Fixes]a1 a2 b1 b2 [Files]b3 " && Page(o, 0, {}) == "" && Page(o, 1, {}) == "");
    // a mod for a page the menu does not have, with anchors nobody lists: its own block on the fallback page, once
    CHECK(Page(o, 2, {a, d}) == "[New mod]b1 [Sizes]b3 b4 " && Page(o, 0, {a, d}) == "[Fixes]a1 a2 ");
    CHECK(Page(o, 1, {a, d}) == "[Pacing]a3 b2 ");  // two owners of one place: both are shown there
}

// ---- pages of any length ----
int g_lineTotal = 110;
uint64_t g_lineGen = 7;
int Lines(uint64_t session, uint64_t gen, uint32_t first, uint32_t count, N3PageLine* out, uint32_t bytes, uint32_t* total) {
    if (session != 5 || bytes != sizeof(N3PageLine)) return N3PG_BAD_ARG;
    if (gen != g_lineGen) return N3PG_STALE_GEN;
    *total = (uint32_t)g_lineTotal;
    for (uint32_t i = 0; i < count && first + i < (uint32_t)g_lineTotal; ++i) std::snprintf(out[i].row.text, sizeof out[i].row.text, "line %u", first + i);
    return N3PG_OK;
}
void LongPages() {
    N3PageProvider p = {N3_SVC_HDR(N3PageProvider, N3PAGES_VERSION), "Outfits", "Outfits", N3PAGES_REQUIRED_CAPS | N3PG_CAP_LIST, 0,
                        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, Lines};
    std::vector<N3PageLine> v;
    CHECK(pagelines::Read(&p, 5, 7, v) && v.size() == 110 && !std::strcmp(v[0].row.text, "line 0") && !std::strcmp(v[109].row.text, "line 109"));
    CHECK(!pagelines::Read(&p, 5, 6, v) && v.size() == 110);  // the page changed since the snapshot: what was drawn stays
    g_lineTotal = 0;
    CHECK(pagelines::Read(&p, 5, 7, v) && v.empty());
    g_lineTotal = 513;
    CHECK(!pagelines::Read(&p, 5, 7, v));
    g_lineTotal = 128;  // exactly two parts
    CHECK(pagelines::Read(&p, 5, 7, v) && v.size() == 128);
    N3PageProvider old = p;  // a provider built before v4, whatever its caps say
    old.hdr.size = (uint32_t)offsetof(N3PageProvider, copy_lines);
    CHECK(!pagelines::Read(&old, 5, 7, v) && !pagelines::Has(&old));
    old = p;
    old.caps = N3PAGES_REQUIRED_CAPS;
    CHECK(!pagelines::Has(&old));
    // pages v5: the notes come after the last line that is just " "
    const char* const rows[] = {"Saves", " ", "A slot", " \t", "a note", " x"};
    auto text = [&](uint32_t i) { return rows[i]; };
    CHECK(pagelines::NotesAt(&p, 6, text) == 6);  // a page that did not ask for it
    p.caps |= N3PG_CAP_NOTES;
    CHECK(pagelines::NotesAt(&p, 6, text) == 3 && pagelines::NotesAt(&p, 3, text) == 1 && pagelines::NotesAt(&p, 1, text) == 1 && pagelines::NotesAt(&p, 0, text) == 0);
    CHECK(pagelines::NotesAt(nullptr, 6, text) == 6);
    char what[8];
    CHECK(!std::strcmp(pagelines::FooterApplies("all gray", what, sizeof what), "all gray") && !what[0]);
    CHECK(!std::strcmp(pagelines::FooterApplies("what\nhow", what, sizeof what), "how") && !std::strcmp(what, "what"));
    CHECK(!std::strcmp(pagelines::FooterApplies("longer than that\nhow", what, sizeof what), "how") && !std::strcmp(what, "longer "));
    CHECK(!std::strcmp(pagelines::FooterApplies("\nhow", what, sizeof what), "how") && !what[0]);
}

void V3() {
    // 300 rows, read once, then only when the revision moves
    seccalc::Cache c;
    CHECK(seccalc::Refresh(&kBig, true, c) && c.n() == 300 && g_bigReads == 300 && !std::strcmp(c.rows[299].r.raw, "299"));
    CHECK(!seccalc::Refresh(&kBig, true, c) && g_bigReads == 300);
    // a row that leaves takes its seat along: the ids of the rows after it stay
    const int seat7 = c.rows[7].seat;
    g_skip = 5;
    ++g_bigRev;
    CHECK(seccalc::Refresh(&kBig, true, c) && c.n() == 295 && c.rows[2].r.v2.key == 1007 && c.rows[2].seat == seat7);
    CHECK(!seccalc::AtSeat(c, 0) && seccalc::AtSeat(c, seat7)->r.v2.key == 1007);
    g_skip = 0;
    ++g_bigRev;
    seccalc::Refresh(&kBig, true, c);
    CHECK(c.rows[0].seat == 0 && c.rows[7].seat == seat7 && c.seatKey.size() == 300);
    CHECK(seccalc::Refresh(&kBig, false, c) && c.n() == 0 && !seccalc::AtSeat(c, 0));  // off, and back on without a new revision
    CHECK(seccalc::Refresh(&kBig, true, c) && c.n() == 300);
    // places: the host has one for odd rows only; the others go to the block under the mod's name, none is lost
    seccalc::Place(c, seccalc::Title(&kBig), [](const char* a) { return std::atoi(a + 4) % 2 == 1; });
    int placed = 0, titled = 0;
    for (const auto& it : c.rows) placed += it.placed, titled += !std::strcmp(it.r.v2.header, "Big mod");
    CHECK(placed == 150 && titled == 147 && !c.rows[0].placed && c.rows[1].placed && !c.rows[1].r.v2.header[0]);
    CHECK(seccalc::HeaderAbove(c, 2, nullptr) && !seccalc::HeaderAbove(c, 4, nullptr) && !seccalc::HeaderAbove(c, 0, nullptr));
    // two rows with one anchor: the first has the place
    seccalc::Cache two;
    AddRow(two, 1, "A.B");
    AddRow(two, 2, "A.B");
    seccalc::Place(two, "T", [](const char*) { return true; });
    CHECK(two.rows[0].placed && !two.rows[1].placed && !std::strcmp(two.rows[1].r.v2.header, "T"));

    // help, set, status
    static N3SectionHelp h;
    seccalc::Help(&kBig, c.rows[5].r.v2, h);
    CHECK(std::strlen(h.what) == sizeof h.what - 1 && !std::strcmp(h.note, "a warning"));
    std::snprintf(c.rows[6].r.v2.what, sizeof c.rows[6].r.v2.what, "short");
    seccalc::Help(&kBig, c.rows[6].r.v2, h);  // it has none for this row: the row's own
    CHECK(!std::strcmp(h.what, "short") && !h.note[0]);
    char note[16];
    CHECK(seccalc::SetRaw(&kBig, 1001, "5", note, sizeof note) == N3SEC_OK && g_setTo == "5");
    N3SectionStatus s;
    CHECK(seccalc::Status(&kBig, s) && s.line_n == N3SECTIONS_STATUS_LINES && !std::strcmp(s.line[0].text, "GPU: ok"));

    // the save on close: once per close, again while BUSY, never while nothing was opened
    seccalc::Commit k;
    k.Frame(&kBig, false);
    k.Frame(&kBig, true);
    k.Frame(&kBig, true);
    CHECK(g_commits == 0);
    g_commitBusy = 2;
    k.Frame(&kBig, false);
    CHECK(g_commits == 1 && k.due);
    k.Frame(&kBig, true);  // opened again meanwhile: still owed
    CHECK(g_commits == 2 && k.due);
    k.Frame(&kBig, true);
    CHECK(g_commits == 3 && !k.due);
    k.Frame(&kBig, false);
    k.Frame(&kBig, false);
    CHECK(g_commits == 4 && !k.due);
    // what the menu says about saving: a provider that is busy for a moment keeps its last answer, a save just asked for is running
    g_statusBusy = 1;
    CHECK(k.Save(&kBig) == N3SEC_SAVE_RUNNING);
    g_statusBusy = 0;
    g_saveIs = N3SEC_SAVE_UNSAVED;
    CHECK(k.Save(&kBig) == N3SEC_SAVE_UNSAVED);
    g_statusBusy = 1;
    CHECK(k.Save(&kBig) == N3SEC_SAVE_UNSAVED);
    g_statusBusy = 0;
    g_saveIs = N3SEC_SAVE_OK;
    CHECK(k.Save(&kBig) == N3SEC_SAVE_OK && k.Save(nullptr) == N3SEC_SAVE_IDLE);

    // a provider from before v3: its 752-byte rows, 48 at most, and none of the new questions
    const auto* old = reinterpret_cast<const N3SectionProvider*>(&kV2);
    seccalc::Cache o;
    CHECK(seccalc::ValidTable(old) && seccalc::Refresh(old, true, o) && o.n() == 48 && !std::strcmp(o.rows[47].r.v2.label, "old 47") && o.rows[0].r.kind == N3SEC_KIND_NONE);
    CHECK(seccalc::SetRaw(old, 1, "5", note, sizeof note) == N3SEC_UNAVAILABLE && !seccalc::Status(old, s) && !std::strcmp(seccalc::Title(old), "OldMod"));
    seccalc::Help(old, o.rows[0].r.v2, h);
    k.Frame(old, true);
    k.Frame(old, false);
    CHECK(!k.due);
}
}  // namespace

int main() {
    V3();
    RowOrder();
    LongPages();
    // ids
    CHECK(seccalc::RowId(1000, 0, 0) == 1000 && seccalc::RowId(1000, 2, 5) == 1000 + 2 * 48 + 5);
    CHECK(seccalc::RowId(1000, 32, 0) == -1 && seccalc::RowId(1000, 0, 512) == -1 && seccalc::RowId(1000, -1, 0) == -1);
    int s = -1, i = -1;
    CHECK(seccalc::Decode(1000, 1000 + 3 * 48 + 7, s, i) && s == 3 && i == 7);
    for (int slot = 0; slot < seccalc::kSlotCap; ++slot)
        for (int seat = 0; seat < seccalc::kRowsLarge; ++seat) {
            const int id = seccalc::RowId(1000, slot, seat);
            if (!(seccalc::Decode(1000, id, s, i) && s == slot && i == seat && (id < 1000 + seccalc::kIdSpan || id >= seccalc::kBigFirst))) CHECK(!"id round trip");
        }
    CHECK(!seccalc::Decode(1000, 999, s, i) && !seccalc::Decode(1000, 1000 + seccalc::kIdSpan, s, i));

    // table checks
    CHECK(seccalc::ValidTable(&kProv));
    N3SectionProvider shortT = kProv;
    shortT.hdr.size = (uint32_t)offsetof(N3SectionProvider, change);  // stops before change: refused
    CHECK(!seccalc::ValidTable(&shortT));
    N3SectionProvider noRow = kProv;
    noRow.row = nullptr;
    CHECK(!seccalc::ValidTable(&noRow) && !seccalc::ValidTable(nullptr));
    CHECK(N3_SECTIONS_HAS(&kProv, reset) && kProv.reset == nullptr);

    // refresh
    seccalc::Cache c;
    seccalc::Refresh(&kProv, true, c);
    CHECK(c.n() == 3 && c.rows[0].r.v2.key == 10 && !std::strcmp(c.rows[2].r.v2.label, "Gamma") && !std::strcmp(c.rows[2].r.v2.value, "< 3 >"));
    CHECK(seccalc::FindAnchor(c, "Patches", "RC") == 1 && seccalc::FindAnchor(c, "Patches", "R") == -1 &&
          seccalc::FindAnchor(c, "Patch", "es.RC") == -1 && seccalc::FindAnchor(c, nullptr, "RC") == -1);
    CHECK(c.rows[1].placed && !c.rows[0].placed);
    CHECK(seccalc::FindKey(c, 20) == 1 && seccalc::FindKey(c, 99) == -1 && seccalc::FindKey(c, 0) == -1);
    // headers: first row always (page had none), a repeat does not draw again, a new one does
    CHECK(seccalc::HeaderAbove(c, 0, nullptr) && seccalc::HeaderAbove(c, 2, nullptr));
    CHECK(!seccalc::HeaderAbove(c, 0, "Pacing"));  // the host's own row above already drew "Pacing"
    // BUSY keeps the old rows whole
    g_busyCount = 1;
    seccalc::Refresh(&kProv, true, c);
    CHECK(c.n() == 3);
    g_busyCount = 0;
    g_busyRow = 1;
    g_hideB = 1;
    seccalc::Refresh(&kProv, true, c);
    CHECK(c.n() == 3 && c.rows[1].r.v2.key == 20);  // half-done refresh not shown
    g_busyRow = -1;
    seccalc::Refresh(&kProv, true, c);
    CHECK(c.n() == 2 && c.rows[1].r.v2.key == 30 && seccalc::FindKey(c, 20) == -1);  // B hid: the cursor's key 20 is gone
    // off / missing = no rows (rule 13: no placeholder)
    seccalc::Refresh(&kProv, false, c);
    CHECK(c.n() == 0);
    g_hideB = 0;
    seccalc::Refresh(&kProv, true, c);
    CHECK(c.n() == 3);
    seccalc::Refresh(nullptr, true, c);
    CHECK(c.n() == 0);

    // press goes by key, dir clamped, note cut at the cap and terminated
    char note[16];
    CHECK(seccalc::Press(&kProv, 30, 5, note, sizeof note) == N3SEC_OK && g_lastKey == 30 && g_lastDir == 1);
    CHECK(std::strlen(note) == sizeof note - 1);
    CHECK(seccalc::Press(&kProv, 10, 0, note, sizeof note) == N3SEC_OK && g_lastDir == 0);
    CHECK(seccalc::Press(&kProv, 10, -3, note, sizeof note) == N3SEC_OK && g_lastDir == -1);
    CHECK(seccalc::Press(&kProv, 10, N3SEC_DIR_RESET, note, sizeof note) == N3SEC_OK && g_lastDir == N3SEC_DIR_RESET);
    g_hideB = 1;
    CHECK(seccalc::Press(&kProv, 20, 1, note, sizeof note) == N3SEC_NO_ROW);
    CHECK(seccalc::Press(&kProv, 0, 1, note, sizeof note) == N3SEC_UNAVAILABLE && note[0] == 0);
    CHECK(seccalc::Press(nullptr, 10, 1, note, sizeof note) == N3SEC_UNAVAILABLE);
    CHECK(seccalc::Selectable(c.rows[0].r.v2));
    N3SectionRow info{};
    info.flags = N3SEC_ROW_INFO;
    CHECK(!seccalc::Selectable(info));

    std::printf(g_fail ? "sections_test: %d FAILED\n" : "sections_test: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
