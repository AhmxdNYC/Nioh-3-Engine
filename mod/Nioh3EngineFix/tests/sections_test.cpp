// sections_test.cpp - EngineFix's page-section host, pure part (src/menu/sections_calc.h) and the ABI (shared/abi/sections_abi.h).
// Not a game test. Fake providers: rows by key, BUSY keeps the last rows, off = no rows, a short v1-less table is refused.
#include <cstdio>
#include <cstring>
#include "../src/menu/sections_calc.h"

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
}  // namespace

int main() {
    // ids
    CHECK(seccalc::RowId(1000, 0, 0) == 1000 && seccalc::RowId(1000, 2, 5) == 1000 + 2 * 48 + 5);
    CHECK(seccalc::RowId(1000, 8, 0) == -1 && seccalc::RowId(1000, 0, 48) == -1 && seccalc::RowId(1000, -1, 0) == -1);
    int s = -1, i = -1;
    CHECK(seccalc::Decode(1000, 1000 + 3 * 48 + 7, s, i) && s == 3 && i == 7);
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
    CHECK(c.n == 3 && c.rows[0].key == 10 && !std::strcmp(c.rows[2].label, "Gamma") && !std::strcmp(c.rows[2].value, "< 3 >"));
    CHECK(seccalc::FindAnchor(c, "Patches", "RC") == 1 && seccalc::FindAnchor(c, "Patches", "R") == -1 &&
          seccalc::FindAnchor(c, "Patch", "es.RC") == -1 && seccalc::FindAnchor(c, nullptr, "RC") == -1);
    CHECK(!seccalc::InBlock(c.rows[1]) && seccalc::InBlock(c.rows[0]));
    CHECK(seccalc::FindKey(c, 20) == 1 && seccalc::FindKey(c, 99) == -1 && seccalc::FindKey(c, 0) == -1);
    // headers: first row always (page had none), a repeat does not draw again, a new one does
    CHECK(seccalc::HeaderAbove(c, 0, nullptr) && seccalc::HeaderAbove(c, 1, nullptr) && !seccalc::HeaderAbove(c, 2, nullptr));
    CHECK(!seccalc::HeaderAbove(c, 0, "Pacing"));  // the host's own row above already drew "Pacing"
    // BUSY keeps the old rows whole
    g_busyCount = 1;
    seccalc::Refresh(&kProv, true, c);
    CHECK(c.n == 3);
    g_busyCount = 0;
    g_busyRow = 1;
    g_hideB = 1;
    seccalc::Refresh(&kProv, true, c);
    CHECK(c.n == 3 && c.rows[1].key == 20);  // half-done refresh not shown
    g_busyRow = -1;
    seccalc::Refresh(&kProv, true, c);
    CHECK(c.n == 2 && c.rows[1].key == 30 && seccalc::FindKey(c, 20) == -1);  // B hid: the cursor's key 20 is gone
    // off / missing = no rows (rule 13: no placeholder)
    seccalc::Refresh(&kProv, false, c);
    CHECK(c.n == 0);
    g_hideB = 0;
    seccalc::Refresh(&kProv, true, c);
    CHECK(c.n == 3);
    seccalc::Refresh(nullptr, true, c);
    CHECK(c.n == 0);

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
    CHECK(seccalc::Selectable(c.rows[0]));
    N3SectionRow info{};
    info.flags = N3SEC_ROW_INFO;
    CHECK(!seccalc::Selectable(info));

    std::printf(g_fail ? "sections_test: %d FAILED\n" : "sections_test: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
