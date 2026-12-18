// outfits_test.cpp - Outfits tab logic (src/outfits_core.h): list parsing, state site decode on the real 3.00.02 bytes,
// wear / switch / original look on the appearance-state words, the saved record round trip, and the safety gate.
#include "../src/outfits_core.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

using namespace outfits;

static int g_fail = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
            ++g_fail;                                               \
        }                                                           \
    } while (0)

static void TestParse() {
    const char* tsv =
        "# shrine-outfits v1\n"
        "outfit\talice\tAlice\tF\tHead, Body\tb140:2b2f,f687:07b7,c91f:403b,b7e5:09a9\r\n"
        "outfit\tbad\tNo picks\tFM\tx\t0:2b2f,12:1234,zz:0df9\n"         // id 0, not an armor key, bad hex: all dropped
        "outfit\tdup\tDup\tFM\t\t1:0df9,2:0df9,3:2b2f\n"                // second head pick dropped
        "outfit\tutf\tCaf\xC3\xA9 \xE2\x80\x94 x\tM\tr\tabcd:09a9\n"      // UTF-8 -> '?', ASCII kept
        "other\tline\n"
        "outfit\t\tNoSlug\tF\t\t1:0df9\n";
    Outfit o[8];
    const int n = ParseList(tsv, o, 8);
    CHECK(n == 3);
    CHECK(!strcmp(o[0].slug, "alice") && !strcmp(o[0].name, "Alice") && o[0].female && !o[0].male);
    CHECK(!strcmp(o[0].replaces, "Head, Body"));
    CHECK(o[0].n == 4 && o[0].p[0].id == 0xB140 && o[0].p[0].slot == 0x2B2F && o[0].p[3].id == 0xB7E5 && o[0].p[3].slot == 0x09A9);
    CHECK(!strcmp(o[1].slug, "dup") && o[1].n == 2 && o[1].p[0].id == 1 && o[1].p[1].slot == 0x2B2F && o[1].female && o[1].male);
    CHECK(!strcmp(o[2].name, "Caf? ? x") && o[2].male && !o[2].female);
    CHECK(ParseList(tsv, o, 1) == 1);
    CHECK(ParseList(nullptr, o, 8) == 0 && ParseList("", o, 8) == 0);
}

static void TestDecode() {
    // 3.00.02 bytes at 25CB668 (tests/test_outfit_patterns.py checks the same site in both dumps)
    const uint8_t b[39] = {0x48, 0x8b, 0x0d, 0x31, 0x97, 0x8e, 0x02, 0x45, 0x33, 0xc9, 0x8b, 0x97, 0xb4, 0x14, 0x00, 0x00,
                           0x44, 0x8b, 0xc0, 0x48, 0x8b, 0x09, 0x48, 0x81, 0xc1, 0xf0, 0xf9, 0x23, 0x00, 0xe8, 0xba, 0xe4,
                           0xb7, 0xfe, 0xe8, 0xe1, 0xeb, 0x00, 0x00};
    StateSite s;
    CHECK(DecodeStateSite(b, 0x25CB668, s));
    CHECK(s.global == 0x4EB4DA0 && s.off == 0x23F9F0 && s.setWord == 0x1149B44 && s.refresh == 0x25DA270);
    uint8_t c[39];
    memcpy(c, b, sizeof c);
    c[34] = 0x90;
    CHECK(!DecodeStateSite(c, 0x25CB668, s));
    memcpy(c, b, sizeof c);
    c[25] = 0x10; c[26] = 0; c[27] = 0; c[28] = 0;  // tiny offset: not a data field
    CHECK(!DecodeStateSite(c, 0x25CB668, s));
}

static Outfit Make(const char* slug, std::initializer_list<Pick> picks) {
    Outfit o;
    snprintf(o.slug, sizeof o.slug, "%s", slug);
    snprintf(o.name, sizeof o.name, "%s", slug);
    for (const Pick& p : picks) o.p[o.n++] = p;
    return o;
}

static void TestWear() {
    uint16_t w[kSets][kWords] = {};
    w[0][0x21] = 0x1111;  // the player already uses the game's own appearance change on the body
    w[1][0x21] = 0x2222;
    w[0][0x05] = 0x7777;  // a weapon row: never touched
    Saved sv;
    const Outfit a = Make("a", {{0xA001, 0x2B2F}, {0xA002, 0x07B7}});
    const int ia[2] = {0x21, 0x22};
    CHECK(Wear(w, sv, a, ia) == 4);
    CHECK(w[0][0x21] == 0xA001 && w[1][0x21] == 0xA001 && w[0][0x22] == 0xA002 && w[1][0x22] == 0xA002);
    CHECK(!strcmp(sv.worn, "a") && sv.orig[0][0x21] == 0x1111 && sv.orig[1][0x21] == 0x2222 && sv.orig[0][0x22] == 0);
    // switch to b (legs only): a's slots go back first
    const Outfit b = Make("b", {{0xB001, 0x09A9}});
    const int ib[1] = {0x24};
    CHECK(Wear(w, sv, b, ib) == 2);
    CHECK(w[0][0x21] == 0x1111 && w[1][0x21] == 0x2222 && w[0][0x22] == 0 && w[0][0x24] == 0xB001 && !strcmp(sv.worn, "b"));
    // wear b again: the original stays the player's, not our own value
    CHECK(Wear(w, sv, b, ib) == 2 && sv.orig[0][0x24] == 0);
    // the player changes legs in the game's own menu meanwhile: Original look leaves that alone
    w[1][0x24] = 0x3333;
    CHECK(Restore(w, sv) == 1);
    CHECK(w[0][0x24] == 0 && w[1][0x24] == 0x3333 && sv.worn[0] == 0 && w[0][0x05] == 0x7777);
    CHECK(Restore(w, sv) == 0);
    // slot index outside the armor rows (or -1: unknown key on this build) -> nothing wearable, nothing changed
    const int bad[2] = {-1, 0x05};
    Saved sv2;
    CHECK(Wear(w, sv2, a, bad) == 0 && sv2.worn[0] == 0 && w[0][0x05] == 0x7777);
}

static void TestSaved() {
    uint16_t w[kSets][kWords] = {};
    w[0][0x20] = 0x0042;
    Saved sv;
    const Outfit a = Make("alice", {{0xB140, 0x0DF9}, {0xF687, 0x2B2F}});
    const int ia[2] = {0x20, 0x21};
    Wear(w, sv, a, ia);
    char buf[4096];
    CHECK(FormatSaved(sv, buf, sizeof buf) > 0);
    Saved back;
    ParseSaved(buf, back);
    CHECK(!strcmp(back.worn, "alice"));
    CHECK(memcmp(back.touched, sv.touched, sizeof sv.touched) == 0 && memcmp(back.orig, sv.orig, sizeof sv.orig) == 0 &&
          memcmp(back.wrote, sv.wrote, sizeof sv.wrote) == 0);
    CHECK(Restore(w, back) == 4 && w[0][0x20] == 0x0042 && w[1][0x21] == 0);
    // junk / out-of-range lines are ignored
    ParseSaved("worn=x\r\n0:5=1:2\n2:20=1:2\n0:20=1:0\nzz\n1:27=ffff:ab\n", back);
    int touched = 0;
    for (auto& s : back.touched)
        for (bool t : s) touched += t;
    CHECK(!strcmp(back.worn, "x") && touched == 1 && back.orig[1][0x27] == 0xFFFF && back.wrote[1][0x27] == 0xAB);
    ParseSaved(nullptr, back);
    CHECK(back.worn[0] == 0);
}

static void TestBlock() {
    // live 3.00.02 values: [G] = image + 4EB4D50, [[G]] = heap. The block is the heap one; test3 used [G] + off.
    const uintptr_t lo = 0x7FF71A260000, hi = lo + 0x5800000, inner = lo + 0x4EB4D50, heap = 0x186DAFE5A70;
    CHECK(StateBlockAddr(inner, heap, 0x23F9F0, lo, hi) == heap + 0x23F9F0);
    CHECK(StateBlockAddr(inner, 0, 0x23F9F0, lo, hi) == 0);          // no save data yet
    CHECK(StateBlockAddr(0, heap, 0x23F9F0, lo, hi) == 0);
    CHECK(StateBlockAddr(inner, lo + 0x100, 0x23F9F0, lo, hi) == 0);  // a pointer into the image is not the heap block
    CHECK(OldBlockAddr(inner, 0x23F9F0, lo, hi) == lo + 0x50F4740);  // where test3 wrote
    CHECK(OldBlockAddr(heap, 0x23F9F0, lo, hi) == 0 && OldBlockAddr(0, 0x23F9F0, lo, hi) == 0);
    // record versions: test3's file has no "v=" line
    Saved sv;
    ParseSaved("worn=\n0:23=0:f31d\n", sv);
    CHECK(sv.version == 1 && sv.touched[0][0x23]);
    char buf[256];
    FormatSaved(sv, buf, sizeof buf);
    ParseSaved(buf, sv);
    CHECK(sv.version == kSavedVersion && sv.touched[0][0x23] && sv.wrote[0][0x23] == 0xF31D);
}

static void TestBusyAndRefresh() {
    // 3.00.02 / 3.00.01 bytes at 25865A (inside the look rebuild 258568)
    const uint8_t b[35] = {0xf6, 0x07, 0x0f, 0x75, 0x1e, 0x48, 0x8d, 0x8f, 0x00, 0x0a, 0x00, 0x00, 0x33, 0xd2, 0xe8, 0x5f, 0xc3, 0x53,
                           0x00, 0x83, 0xbf, 0x94, 0xab, 0x00, 0x00, 0x00, 0x75, 0x07, 0xc6, 0x87, 0x68, 0xa9, 0x00, 0x00, 0x01};
    BusySite bs;
    CHECK(DecodeBusySite(b, bs) && bs.state == 0xAB94 && bs.pending == 0xA968);
    uint8_t c[35];
    memcpy(c, b, sizeof c);
    c[34] = 0;
    CHECK(!DecodeBusySite(c, bs));
    // 3.00.02 refresh head at 25DA270
    const uint8_t r[28] = {0x40, 0x53, 0x48, 0x81, 0xec, 0xb0, 0x00, 0x00, 0x00, 0x33, 0xc9, 0xe8, 0xb4, 0x7f,
                           0xbc, 0xfd, 0x48, 0x85, 0xc0, 0x74, 0x3d, 0x48, 0x8b, 0x98, 0xa0, 0x03, 0x00, 0x00};
    RefreshSite rs;
    CHECK(DecodeRefresh(r, 0x25DA270, rs) && rs.getPlayer == 0x1A2234 && rs.comp == 0x3A0);
    uint8_t q[28];
    memcpy(q, r, sizeof q);
    q[0] = 0x48;
    CHECK(!DecodeRefresh(q, 0x25DA270, rs));
}

static void TestTablesSite() {
    // 3.00.02 / 3.00.01 bytes at 5375AE: mov rcx,[rip+A] / movzx edx,word [rax+9B0h] / mov rcx,[rcx+68h] / call 303384
    const uint8_t b[23] = {0x48, 0x8b, 0x0d, 0x8b, 0x50, 0x3b, 0x04, 0x0f, 0xb7, 0x90, 0xb0, 0x09,
                           0x00, 0x00, 0x48, 0x8b, 0x49, 0x68, 0xe8, 0xbf, 0xbd, 0xdc, 0xff};
    TablesSite s;
    CHECK(DecodeTablesSite(b, 0x5375AE, s) && s.dir == 0x48EC640 && s.itemOff == 0x68);
    uint8_t c[23];
    memcpy(c, b, sizeof c);
    c[17] = 0x58;  // the equip slot is not the item table
    CHECK(!DecodeTablesSite(c, 0x5375AE, s));
    // looks column parsing
    Outfit o[2];
    CHECK(ParseList("outfit\ty\tY\tF\tr\t\t07b7:ded945f9,09a9:695ad2cf,zz:1,0df9:0,1234:5\n", o, 2) == 1);
    CHECK(o[0].n == 0 && o[0].nl == 2 && o[0].look[0].slot == 0x07B7 && o[0].look[0].key == 0xDED945F9 && o[0].look[1].key == 0x695AD2CF);
    // no tables: nothing resolves
    Tables none;
    CHECK(!o[0].checked && ResolveOutfit(none, o[0]).n == 0);  // no looks-checked mark: nothing worn
    o[0].checked = true;
    const Resolved r = ResolveOutfit(none, o[0]);
    CHECK(r.n == 0 && r.nMiss == 2);
    // test8 columns: looks-checked mark + note; "unsafe" lines (any count of lines, bad hex ignored)
    Unsafe u;
    CHECK(ParseList("outfit\ty\tY\tF\tr\t1cf2:403b\t403b:a65dd56b\tlooks-checked\tArms: 1 file(s) the game doesn't have\n"
                    "unsafe\t695ad2cf,DED945F9,zz\nunsafe\t0,12345678\n"
                    "outfit\tn\tN\tF\tr\t\t\tlooks-checkd\t\n"
                    "outfit\tq\tQ\tF\tr\t\t\tlooks-checked\tall shown by others\n", o, 2, &u) == 2);
    CHECK(o[0].checked && o[0].nl == 1 && !strcmp(o[0].note, "Arms: 1 file(s) the game doesn't have"));
    CHECK(!strcmp(o[1].slug, "q") && o[1].checked && o[1].nl == 0 && !strcmp(o[1].note, "all shown by others"));  // listed: the tab says why
    CHECK(u.n == 3 && u.Has(0x695AD2CF) && u.Has(0xDED945F9) && u.Has(0x12345678) && !u.Has(0) && !u.all);
    std::string many = "unsafe\t";
    for (int i = 1; i <= kMaxUnsafe + 5; ++i) { char b[12]; snprintf(b, sizeof b, "%s%x", i > 1 ? "," : "", i); many += b; }
    CHECK(ParseList(many.c_str(), o, 2, &u) == 0 && u.all && u.Has(0xABCDEF));  // overflow: everything unsafe
    CHECK(CheckItem(none, 0xF36F, 0x07B7)[0] != 0);
}

static void TestPace() {
    Pace p;
    CHECK(!PaceOk(p, 1000, true));             // loading
    CHECK(!PaceOk(p, 1100, false));            // idle starts now
    CHECK(!PaceOk(p, 1100 + kQuietMs - 1, false));
    CHECK(PaceOk(p, 1100 + kQuietMs, false));  // idle long enough, nothing applied yet
    p.lastApply = 2000;
    p.quietSince = 0;
    CHECK(!PaceOk(p, 2100, true));             // the rebuild we asked for is loading
    CHECK(!PaceOk(p, 2200, false));
    CHECK(!PaceOk(p, 2000 + kGapMs - 1, false));  // quiet, but too soon after the last change
    CHECK(PaceOk(p, 2200 + kQuietMs + kGapMs, false));
    CHECK(!PaceOk(p, 9000, true) && !PaceOk(p, 9001, false));  // busy again resets the quiet time
}

static void TestGate() {
    Gate g;
    CHECK(!strcmp(Blocked(g), "not available on this game version"));
    g.sitesOk = true;
    CHECK(!strcmp(Blocked(g), "load your save first"));
    g.haveState = g.player = true;
    CHECK(!strcmp(Blocked(g), ""));
    g.controlOff = true;
    CHECK(!strcmp(Blocked(g), "wait until you have control"));
    g.gameMenu = true;
    CHECK(!strcmp(Blocked(g), "close the game's menu first"));
    g.soulCoreForm = true;
    CHECK(!strcmp(Blocked(g), "not during a Soul Core transformation"));
    g.online = true;
    CHECK(!strcmp(Blocked(g), "not while playing online"));
    Gate h;
    h.sitesOk = h.haveState = true;  // a loaded save but no player (title screen): wait
    CHECK(Blocked(h)[0] != 0);
}

int main() {
    TestParse();
    TestDecode();
    TestWear();
    TestSaved();
    TestBlock();
    TestBusyAndRefresh();
    TestPace();
    TestTablesSite();
    TestGate();
    std::printf("outfits_test: %s\n", g_fail ? "FAIL" : "ok");
    return g_fail ? 1 : 0;
}
