// Custom weapon: pure logic (src/custom_weapon.h). No game.
#include <stdio.h>
#include "../src/custom_weapon.h"
static int g_fail, g_n;
static void expect(int cond, const char* msg) {
    ++g_n;
    if (!cond) { ++g_fail; printf("FAIL: %s\n", msg); }
}
static void mkrow(uint8_t* r, uint16_t id, uint32_t type, uint8_t kind, uint32_t name, uint32_t f84, uint32_t bc) {
    memset(r, 0, CW_ROW);
    for (unsigned i = 0; i < CW_ROW; ++i) r[i] = (uint8_t)(i * 7 + id);
    CwPut32(r, 0x150, (uint32_t)id << 16); CwPut32(r, 0x58, type); r[0x182] = kind; CwPut32(r, 0x68, name); CwPut32(r, 0x6C, name + 1);
    CwPut32(r, 0x74, 0x55); CwPut32(r, 0x84, f84); CwPut32(r, 0xBC, bc);
}
int main(void) {
    uint8_t van[CW_ROW], don[CW_ROW], out[CW_ROW], bad[CW_ROW];
    mkrow(van, 0x4585, CW_KATANA, 1, CW_DUMMY_NAME1, 0x40, 0x1A6DDD);
    mkrow(don, 0x9F24, CW_KATANA, 1, 20979551, 0x380, 0x104FFE);
    // CwRowPlan
    expect(!CwRowPlan(van, don, 0x4585, 1, out), "plan ok");
    expect(!memcmp(out + 0x150, van + 0x150, 4), "key +0x150..+0x153 kept");
    expect(CwU16(out, 0x152) == 0x4585, "id kept");
    expect(CwU32(out, 0xBC) == 0x104FFE && CwU32(out, 0x84) == 0x380 && CwU32(out, 0x58) == CW_KATANA, "donor model / flags / type copied");
    expect(CwU32(out, 0x68) == CW_TXT_NAME && CwU32(out, 0x6C) == CW_TXT_DESC && CwU32(out, 0x74) == 0, "own text ids, alt name cleared");
    { int same = 1; for (unsigned i = 0; i < CW_ROW; ++i) if ((i < 0x150 || i >= 0x154) && i != 0x68 && i != 0x69 && i != 0x6A && i != 0x6B && !(i >= 0x6C && i < 0x70) && !(i >= 0x74 && i < 0x78) && out[i] != don[i]) same = 0;
      expect(same, "every other byte is the donor's"); }
    expect(!CwRowPlan(van, don, 0x4585, 0, out) && CwU32(out, 0x68) == 20979551 && CwU32(out, 0x74) == 0x55, "M1a: donor text ids kept");
    expect(CwRowPlan(van, don, 0x4586, 1, out) != 0, "refuses another id");
    memcpy(bad, van, CW_ROW); CwPut32(bad, 0x68, 12345); expect(CwRowPlan(bad, don, 0x4585, 1, out) != 0, "refuses a non-DUMMY row");
    memcpy(bad, van, CW_ROW); CwPut32(bad, 0x58, 0x72B1); expect(CwRowPlan(bad, don, 0x4585, 1, out) != 0, "refuses a wrong-class row");
    memcpy(bad, van, CW_ROW); CwPut32(bad, 0x58, 0); expect(CwRowPlan(bad, don, 0x4585, 1, out) != 0, "refuses +0x58 == 0");
    memcpy(bad, van, CW_ROW); bad[0x182] = 2; expect(CwRowPlan(bad, don, 0x4585, 1, out) != 0, "refuses non-weapon kind");
    memcpy(bad, don, CW_ROW); CwPut32(bad, 0x84, 0x40); expect(CwRowPlan(van, bad, 0x4585, 1, out) != 0, "refuses a donor without real-weapon flags");
    memcpy(bad, don, CW_ROW); CwPut32(bad, 0x58, 0x5095); expect(CwRowPlan(van, bad, 0x4585, 1, out) != 0, "refuses a donor of another type");
    memcpy(bad, don, CW_ROW); CwPut32(bad, 0x68, CW_DUMMY_NAME2); expect(CwRowPlan(van, bad, 0x4585, 1, out) != 0, "refuses a DUMMY donor");
    memcpy(bad, don, CW_ROW); CwPut32(bad, 0xBC, 0); expect(CwRowPlan(van, bad, 0x4585, 1, out) != 0, "refuses a donor without a model");
    expect(CwRowPlan(van, van, 0x4585, 1, out) != 0, "refuses donor == item");
    expect(CwRowPlan(0, don, 0x4585, 1, out) != 0 && CwRowPlan(van, don, 0xFFFF, 1, out) != 0, "refuses null / 0xFFFF");
    // state / restore
    CwRowPlan(van, don, 0x4585, 1, out);
    expect(CwRowState(out, out, van) == CW_ROW_OURS && CwRowState(van, out, van) == CW_ROW_ORIG, "row state ours / orig");
    memcpy(bad, out, CW_ROW); bad[3] ^= 1; expect(CwRowState(bad, out, van) == CW_ROW_OTHER, "row state other");
    expect(CwRestorePlan(out, out, 1) == 1, "restore while ours");
    expect(CwRestorePlan(bad, out, 1) == 0 && CwRestorePlan(van, out, 1) == 0, "no restore over a reloaded / vanilla row");
    expect(CwRestorePlan(out, out, 0) == 0, "no restore when not patched");
    // text
    uint16_t nm[CW_NAME_MAX], ds[CW_DESC_MAX];
    expect(CwUtf8ToU16("Custom Katana", nm, CW_NAME_MAX) == 13 && nm[0] == 'C' && nm[13] == 0, "ascii name");
    CwUtf8ToU16("x", ds, CW_DESC_MAX);
    expect(CwTextFor(CW_TXT_NAME, 1, nm, ds) == nm && CwTextFor(CW_TXT_DESC, 1, nm, ds) == ds, "our ids served");
    expect(!CwTextFor(CW_TXT_NAME, 0, nm, ds) && !CwTextFor(CW_DUMMY_NAME1, 1, nm, ds) && !CwTextFor(0, 1, nm, ds), "other ids / off -> game");
    expect((CW_TXT_NAME >> 22) == 5 && (CW_TXT_DESC >> 22) == 5, "text ids in group 5");
    expect(CwUtf8ToU16("\xE5\x88\x80", nm, CW_NAME_MAX) == 1 && nm[0] == 0x5200, "utf-8 3-byte");
    expect(CwUtf8ToU16("\xC3\xA9t\xC3\xA9", nm, CW_NAME_MAX) == 3 && nm[0] == 0xE9 && nm[1] == 't', "utf-8 2-byte");
    expect(CwUtf8ToU16("\xF0\x9F\x97\xA1", nm, CW_NAME_MAX) == 2 && nm[0] == 0xD83D && nm[1] == 0xDDE1, "utf-8 4-byte -> surrogates");
    expect(CwUtf8ToU16("a\xFF" "b", nm, CW_NAME_MAX) == 3 && nm[1] == '?', "bad byte -> ?");
    expect(CwUtf8ToU16("\xC0\x80", nm, CW_NAME_MAX) == 1 && nm[0] == '?', "overlong -> ?");
    expect(CwUtf8ToU16("abcdef", nm, 4) == 3 && nm[3] == 0, "capped + terminated");
    { char a[16]; CwUtf8ToU16("A\xC3\xA9" "B", nm, CW_NAME_MAX); CwU16ToAscii(nm, a, sizeof a); expect(!strcmp(a, "A?B"), "ascii copy"); }
    // ini
    expect(CwParseId("4585") == 0x4585 && CwParseId("0x9F24") == 0x9F24 && CwParseId(" 4585 \r\n") == 0x4585, "ids parse");
    expect(!CwParseId("") && !CwParseId("0") && !CwParseId("FFFF") && !CwParseId("x12") && !CwParseId("12 3") && !CwParseId(0) && !CwParseId("10000"), "bad ids refused");
    { char b[8]; CwFormatId(0x4585, b, sizeof b); expect(!strcmp(b, "4585"), "id format"); }
    // give
    expect(!CwGiveWhy(0, 0, 1, 100, 5, 0, 0), "give ok");
    expect(CwGiveWhy(1, 0, 1, 100, 5, 0, 0) != 0, "give refused online");
    expect(CwGiveWhy(0, "loading", 1, 100, 5, 0, 0) != 0, "give refused busy");
    expect(CwGiveWhy(0, 0, 0, 100, 5, 0, 0) != 0, "give refused not patched");
    expect(CwGiveWhy(0, 0, 1, 2000, 5, 0, 0) != 0, "give refused at 2000 items");
    expect(CwGiveWhy(0, 0, 1, 100, EW_NONE, 0, 0) != 0, "give refused bag full");
    expect(CwGiveWhy(0, 0, 1, 100, 5, 1, 0) != 0 && !CwGiveWhy(0, 0, 1, 100, 5, 1, 1), "owned: only when confirmed");
    {   uint8_t rec[EW_REC], desc[EW_DUP_DESC];
        for (unsigned i = 0; i < EW_REC; ++i) rec[i] = (uint8_t)(i + 3);
        CwPut16(rec, 0, 0x9F24); CwPut16(rec, 2, 0x9F24); CwPut32(rec, 0xE8, 0x11); CwPut32(rec, 0xEC, 0x11);
        CwDescFromDonor(desc, rec, 0x4585, 7, 0x1234ull);
        uint64_t s; memcpy(&s, desc + 0x28, 8);
        expect(CwU16(desc, 0) == 0x4585 && CwU16(desc, 2) == 0x4585 && s == 0x1234 && desc[0x30] == 7, "desc (b): id, base id, serial, +0x30");
        expect(desc[0x10] == rec[0x10] && desc[0xE7] == rec[0xE7] && desc[0xE8] == 0, "desc (b): donor bytes 0..0xE7, rest 0");
        CwDescFromDonor(desc, rec, 0x4585, 0x0A, 1); expect(desc[0x30] == rec[0x30], "desc (b): +0x184 0x0A keeps the record's +0x30");
        uint8_t nr[EW_REC]; memcpy(nr, desc, EW_REC); CwPut32(nr, 0xE8, 0x11); CwPut32(nr, 0xEC, 0x11);
        expect(!CwGiveResultWhy(7, nr, 0x4585, 1), "result ok");
        expect(CwGiveResultWhy(-1, nr, 0x4585, 1) != 0 && CwGiveResultWhy(7, 0, 0x4585, 1) != 0 && CwGiveResultWhy(2500, nr, 0x4585, 1) != 0, "result: refused / unreadable / range");
        expect(CwGiveResultWhy(7, nr, 0x4586, 1) != 0 && CwGiveResultWhy(7, nr, 0x4585, 2) != 0, "result: id / serial");
        CwPut32(nr, 0xE8, 0); expect(CwGiveResultWhy(7, nr, 0x4585, 1) != 0, "result: equipped marker");
    }
    // M2: form row clone
    {   uint8_t kat[CW_FORM_ROW], row[CW_FORM_ROW];
        CwPut32(kat, 0, CW_KATANA); CwPut32(kat, 4, 0x67BE); CwPut32(kat, 8, 0x7069); CwPut32(kat, 0xC, 0x96B8); CwPut32(kat, 0x10, 0); CwPut32(kat, 0x14, 0x89035586u);
        CwPut16(kat, 0x18, CW_PACK_KATANA); CwPut16(kat, 0x1A, 0x8000);
        expect(!CwRowClone(kat, 0, row), "clone ok");
        expect(CwU32(row, 0) == CW_KATANA && CwU32(row, 4) == 0x67BE && CwU32(row, 8) == 0x7069 && CwU32(row, 0xC) == 0x96B8 && CwU32(row, 0x10) == 0 && CwU32(row, 0x14) == 0x89035586u, "clone keeps form / files / kit");
        expect(CwU16(row, 0x18) == CW_PACK && CwU16(row, 0x1A) == 0, "clone: our pack, no preload flag");
        expect(CwRowCloneOk(row, kat, 0), "static test: == katana except pack / flags");
        row[0xC] ^= 1; expect(!CwRowCloneOk(row, kat, 0), "static test catches a changed field");
        expect(!CwRowClone(kat, 0xABCD, row) && CwU32(row, 8) == 0xABCD && CwRowCloneOk(row, kat, 0xABCD), "M2b act override");
        uint8_t k2[CW_FORM_ROW]; memcpy(k2, kat, sizeof k2); CwPut16(k2, 0x18, 0x10F); expect(CwRowClone(k2, 0, row) != 0, "refuses another pack row");
        memcpy(k2, kat, sizeof k2); CwPut32(k2, 0, 0x72B1); expect(CwRowClone(k2, 0, row) != 0, "refuses another form");
        memcpy(k2, kat, sizeof k2); CwPut32(k2, 8, 0); expect(CwRowClone(k2, 0, row) != 0, "refuses an empty action file");
    }
    // M2: pack pick / A68 / routing / refresh
    expect(CwPickPack(1, CW_KATANA) == CW_PACK && CwPickPack(0, CW_KATANA) == CW_PACK_KATANA, "pick: custom vs vanilla katana");
    expect(CwPickPack(1, 0x72B1) == 0x10F && CwPickPack(1, MS_UNARMED) == 0, "pick: other types never custom");
    expect(CwA68Clear(CW_PACK, CW_PACK_KATANA, CW_KATANA, CW_KATANA), "clear A68: vanilla -> custom on the same type");
    expect(CwA68Clear(CW_PACK_KATANA, CW_PACK, CW_KATANA, CW_KATANA), "clear A68: custom -> vanilla");
    expect(!CwA68Clear(CW_PACK, CW_PACK, CW_KATANA, CW_KATANA), "no clear: same pack");
    expect(!CwA68Clear(CW_PACK, CW_PACK_KATANA, 0x72B1, CW_KATANA), "no clear: another type installed (SetForm reinstalls anyway)");
    expect(!CwA68Clear(CW_PACK, 0, 0x12345, CW_KATANA) && !CwA68Clear(0, CW_PACK, 0, 0), "no clear: spirit form / nothing");
    expect(CwLastPackAfter(CW_KATANA, CW_KATANA, CW_PACK) == CW_PACK && CwLastPackAfter(0x12345, CW_KATANA, CW_PACK) == 0, "last pack after");
    expect(CwRouteOn(1, 1, 1, 1, 0) && !CwRouteOn(1, 1, 1, 1, 1) && !CwRouteOn(1, 0, 1, 1, 0) && !CwRouteOn(1, 1, 1, 0, 0) && !CwRouteOn(0, 1, 1, 1, 0) && !CwRouteOn(1, 1, 0, 1, 0), "routing gates");
    expect(CwRefreshPlan(1, CW_PACK_KATANA, CW_PACK, 0, 0) == 1, "refresh now");
    expect(CwRefreshPlan(1, CW_PACK_KATANA, CW_PACK, 1, 0) == 2, "refresh waits while busy");
    expect(CwRefreshPlan(1, CW_PACK_KATANA, CW_PACK, 0, 3) == 3, "refresh gives up after 3");
    expect(CwRefreshPlan(1, CW_PACK, CW_PACK, 0, 0) == 0 && CwRefreshPlan(0, CW_PACK_KATANA, CW_PACK, 0, 0) == 0, "no refresh needed");
    expect(!CwRefreshReady(1, 0, 2), "no refresh while pack 1F0 is still loading");
    expect(CwRefreshReady(1, 1, 0) && CwRefreshReady(1, 0, 0) && CwRefreshReady(1, 0, -1), "refresh once the pack is ready, failed, or routing is on");
    expect(CwRefreshReady(0, 0, 2), "Moves off may still refresh");
    expect(sizeof(CwInfo) % 4 == 0 && CW_PACK != CW_PACK_KATANA, "info size / pack ids");
    { int clash = 0; for (int i = 0; i < MS_NTYPES; ++i) clash |= kMsTypes[i].pack == CW_PACK; expect(!clash, "pack 1F0 is no vanilla pack"); }
    // M2b: custom action file pick
    { const char* why = 0;
      expect(CwPickAct(1, CW_ACT_CUSTOM_PATH, &why) == CW_ACT_CUSTOM && !why, "act: archive_20 path -> custom file");
      expect(CwPickAct(1, 0, &why) == 0 && why, "act: id unknown (layer missing) -> katana file");
      expect(CwPickAct(1, "C3/6664C00FC78C5F48F0E94CD2CB86FB2B06E570B8C9BD94ACF4CC3D5E326459", &why) == 0 && why, "act: other path -> katana file");
      expect(CwPickAct(1, "E5/BACBD3E27B01D264C1A78E5C267F1ADFA4E058B871F0CDFDDC87C3BE2E00B", &why) == 0, "act: truncated path refused");
      expect(CwPickAct(0, CW_ACT_CUSTOM_PATH, &why) == 0 && why, "act: Moves off -> katana file");
      expect(CwPickAct(1, CW_ACT_CUSTOM_PATH, 0) == CW_ACT_CUSTOM, "act: why may be NULL");
      expect(strlen(CW_ACT_CUSTOM_PATH) == 65 && CW_ACT_CUSTOM != CW_ACT_FILE, "act: path shape / id differs from the katana file");
      uint8_t kat[CW_FORM_ROW], row[CW_FORM_ROW]; memset(kat, 0, sizeof kat);
      CwPut32(kat, 0, CW_KATANA); CwPut32(kat, 4, 0x67BE); CwPut32(kat, 8, CW_ACT_FILE); CwPut32(kat, 0xC, 0x96B8); CwPut32(kat, 0x14, 0x89035586); CwPut16(kat, 0x18, CW_PACK_KATANA); CwPut16(kat, 0x1A, (uint16_t)0x8000);
      const uint32_t act = CwPickAct(1, CW_ACT_CUSTOM_PATH, 0);
      expect(!CwRowClone(kat, act, row) && CwU32(row, 8) == CW_ACT_CUSTOM && CwU16(row, 0x18) == CW_PACK && CwRowCloneOk(row, kat, act), "row with the custom file");
      expect(!CwRowClone(kat, CwPickAct(1, 0, 0), row) && CwU32(row, 8) == CW_ACT_FILE, "fallback row keeps the katana file"); }
    printf("%d/%d passed\n", g_n - g_fail, g_n);
    return g_fail != 0;
}
