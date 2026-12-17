// Weapon moveset swap: pure logic (src/moveset_swap.h). No game.
#include <stdio.h>
#include "../src/moveset_swap.h"
static int g_fail, g_n;
static void expect(int cond, const char* msg) {
    ++g_n;
    if (!cond) { ++g_fail; printf("FAIL: %s\n", msg); }
}
int main(void) {
    // type whitelist
    expect(MsTypeAllowed(0x1909) && MsTypeAllowed(0x72B1) && MsTypeAllowed(0x6E73) && MsTypeAllowed(0x5095), "katana / odachi / dual / spear allowed");
    expect(!MsTypeAllowed(0) && !MsTypeAllowed(MS_UNARMED) && !MsTypeAllowed(0x1234) && !MsTypeAllowed(0xFFFFFFFFu), "0 / unarmed / junk refused");
    { int dup = 0; for (int i = 0; i < MS_NTYPES; ++i) for (int j = 0; j < i; ++j) dup |= kMsTypes[i].type == kMsTypes[j].type || kMsTypes[i].pack == kMsTypes[j].pack; expect(!dup, "types and packs unique"); }
    expect(MsPackKey(0x72B1) == 0x60000010Full && MsPackKey(0x1909) == 0x600000184ull && MsPackKey(0x1302) == 0x60000000Dull, "pack keys = 0x600000000 + map");
    expect(MsPackKey(0x3C2E) == 0 && MsPackKey(7) == 0, "no key for non-weapon types");
    expect(!strcmp(MsTypeName(0x72B1), "Odachi") && !strcmp(MsTypeName(0x3C2E), "Unarmed") && !strcmp(MsTypeName(5), "?"), "names");
    // stepping
    expect(MsTypeStep(0, 1, 0) == 0x1909, "step from none -> first");
    expect(MsTypeStep(0, -1, 0) == 0x33C9, "step back from none -> last");
    expect(MsTypeStep(0x1909, 1, 0x6E73) == 0x5095, "step skips own type");
    expect(MsTypeStep(0x33C9, 1, 0) == 0x1909, "step wraps");
    { uint32_t t = 0x1909; for (int i = 0; i < MS_NTYPES - 1; ++i) t = MsTypeStep(t, 1, 0x1909); expect(MsTypeAllowed(t) && t != 0x1909, "never lands on skip"); }
    // text
    expect(MsTypeFromText("odachi") == 0x72B1 && MsTypeFromText("Odachi") == 0x72B1, "name");
    expect(MsTypeFromText("dualkatana") == 0x6E73 && MsTypeFromText("dual_katana") == 0x6E73 && MsTypeFromText("dual-katana") == 0x6E73, "name with separators");
    expect(MsTypeFromText("72B1") == 0x72B1 && MsTypeFromText("0x72b1") == 0x72B1, "hex");
    expect(MsTypeFromText("hoko&shield") == 0x1302, "ampersand");
    expect(!MsTypeFromText("3C2E") && !MsTypeFromText("banana") && !MsTypeFromText("") && !MsTypeFromText(0) && !MsTypeFromText("odachix"), "refused text");
    // ini parse / format
    { uint16_t it = 0; uint32_t ty = 0;
      expect(MsParse("1A2B,72B1", &it, &ty) && it == 0x1A2B && ty == 0x72B1, "parse");
      expect(MsParse("1a2b,72b1 \r\n", &it, &ty) && it == 0x1A2B, "parse lower + trailing space");
      expect(!MsParse("", &it, &ty) && !MsParse("1A2B", &it, &ty) && !MsParse("1A2B,", &it, &ty) && !MsParse(",72B1", &it, &ty), "parse refuses partial");
      expect(!MsParse("1A2B,3C2E", &it, &ty) && !MsParse("0,72B1", &it, &ty) && !MsParse("FFFF,72B1", &it, &ty) && !MsParse("1A2B,72B1x", &it, &ty), "parse refuses bad values");
      MsEntry e = {0x1A2B, 0x72B1, 0x1909, 1}; char b[32]; MsFormat(&e, b, sizeof b); expect(!strcmp(b, "1A2B,72B1"), "format");
      expect(MsParse(b, &it, &ty) && it == 0x1A2B && ty == 0x72B1, "round trip");
      MsEntry z = {0}; MsFormat(&z, b, sizeof b); expect(!b[0], "format empty"); }
    // table
    { MsTable t; memset(&t, 0, sizeof t);
      expect(MsSet(&t, 0x100, 0x72B1) == 0 && MsSet(&t, 0x200, 0x5095) == 1 && MsCount(&t) == 2, "set two");
      expect(MsSet(&t, 0x100, 0x5095) == 0 && t.e[0].target == 0x5095, "set again changes target");
      expect(MsSet(&t, 0x300, 0x3C2E) < 0 && MsSet(&t, 0, 0x72B1) < 0 && MsSet(&t, 0xFFFF, 0x72B1) < 0, "set refuses bad");
      for (int i = 0; i < MS_MAX; ++i) MsSet(&t, (uint16_t)(0x400 + i), 0x72B1);
      expect(MsCount(&t) == MS_MAX && MsSet(&t, 0x999, 0x72B1) < 0, "table full");
      expect(MsFind(&t, 0x200) == 1 && MsFind(&t, 0x999) < 0 && MsFind(&t, 0) < 0, "find"); }
    // restore bookkeeping
    { MsEntry e = {0x100, 0x72B1, 0, 0};
      expect(MsPlanRestore(&e, 0x1909) == 0, "nothing to restore before apply");
      expect(MsPlanApply(&e, 0x1909) == 0x72B1, "apply writes target");
      MsNoteApplied(&e, 0x1909);
      expect(e.applied && e.orig == 0x1909, "orig recorded");
      expect(MsPlanApply(&e, 0x72B1) == 0, "applied: nothing more");
      expect(MsPlanRestore(&e, 0x72B1) == 0x1909, "restore writes orig");
      expect(MsPlanRestore(&e, 0x5095) == 0, "row changed by someone else: not touched");
      MsNoteRestored(&e); expect(!e.applied && MsPlanRestore(&e, 0x72B1) == 0, "restored once");
      // re-apply keeps the first orig
      expect(MsPlanApply(&e, 0x1909) == 0x72B1, "reapply"); MsNoteApplied(&e, 0x1909); MsNoteApplied(&e, 0x72B1);
      expect(e.orig == 0x1909, "second note keeps orig");
      // table reloaded (row back to its own type while applied)
      expect(MsPlanApply(&e, 0x1909) == 0x72B1 && !e.applied, "reload: applied cleared, write again");
      MsNoteApplied(&e, 0x1909); expect(e.orig == 0x1909, "reload orig");
      // a row reloaded to something else is taken as the new orig
      expect(MsPlanApply(&e, 0x5095) == 0x72B1, "reload other"); MsNoteApplied(&e, 0x5095); expect(e.orig == 0x5095, "orig follows row");
      MsEntry f = {0x200, 0x72B1, 0, 0};
      expect(MsPlanApply(&f, 0x72B1) == 0 && !f.applied && MsPlanRestore(&f, 0x72B1) == 0, "already that type: never restored");
      expect(MsPlanApply(&f, 0) == 0 && MsPlanApply(&f, 0x3C2E) == 0, "non-weapon row never touched");
      MsEntry g = {0x300, 0x72B1, 0x3C2E, 1}; expect(MsPlanRestore(&g, 0x72B1) == 0, "bad orig never written");
      MsClear(&g); expect(!g.item && !g.applied, "clear");
      // a failed put-back cleared applied while the row still shows the target
      MsEntry h = {0x100, 0x72B1, 0x1909, 0};
      expect(MsPlanApply(&h, 0x72B1) == 0 && h.orig == 0x1909 && h.applied, "failed put-back does not store the foreign type");
      expect(MsPlanRestore(&h, 0x72B1) == 0x1909, "reset still writes the own type");
      expect(!MsFinishRestore(&h, 0) && h.applied && h.orig == 0x1909, "failed write keeps the entry");
      expect(MsFinishRestore(&h, 1) && !h.applied && h.orig == 0x1909, "write that stuck clears applied only"); }
    expect(MsTickPlan(1, 0, 1, 1) == 2, "online puts an applied swap back");
    expect(MsTickPlan(1, 0, 0, 0) == 1, "online does not write a new swap");
    expect(MsTickPlan(0, 1, 0, 0) == 1, "give-up does not write the target again");
    expect(MsTickPlan(0, 0, 1, 1) == 1, "already applied stays");
    expect(MsTickPlan(0, 0, 0, 0) == 0 && MsTickPlan(0, 0, 0, 1) == 0, "an idle entry is written");
    // refusals
    expect(MsWhy(1, 0, 0x1909, 0x72B1, 1) != 0, "online refused");
    expect(MsWhy(0, "busy", 0x1909, 0x72B1, 1) != 0, "busy refused");
    expect(MsWhy(0, 0, 0x3C2E, 0x72B1, 1) != 0, "non-weapon row refused");
    expect(MsWhy(0, 0, 0x1909, 0x3C2E, 1) != 0, "bad target refused");
    expect(MsWhy(0, 0, 0x1909, 0x72B1, 0) != 0 && MsWhy(0, 0, 0x1909, 0x72B1, -1) != 0, "pack not loaded / unknown refused");
    expect(MsWhy(0, 0, 0x1909, 0x72B1, 1) == 0, "go");
    printf("moveset_swap_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}
