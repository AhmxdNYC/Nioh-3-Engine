// outfits_test.cpp - Outfits tab logic (outfits_core.h): list parsing, state site decode on the real 3.00.02 bytes,
// wear / switch / original look on the appearance-state words, the saved record round trip, and the safety gate.
#include "../outfits_core.h"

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

static void TestShown() {  // made-up overlay-status.txt files
    struct Case { const char* text; bool outfits, bodies; const char* why; };
    static const Case k[] = {
        {"active\tpackage\t5\tdinput8.dll 10.1.4\nactive\tmasks\t3\tdinput8.dll 10.1.4\n", true, true, ""},
        {"active\tpackage\t5\tdinput8.dll 10.1.4\n", true, true, ""},                      // outfits without body masks
        {"active\tpackage\t5\tx\r\noff\tmasks\tstale\ty changed\r\n", true, false, "game update"},
        {"off\tpackage\tstale\tpackage\\root.rdb changed. Open Mod Forge once\nactive\tmasks\t3\tx\n", false, false, "game update"},
        {"off\tpackage\tloader\tno ASI loader with virtual files", false, false, "mod loader"},
        {"off\tmasks\tstale\tx\noff\tpackage\tloader\ty\n", false, false, "mod loader"},  // the outfits' own reason counts, in any order
        {"off\t*\tlist\tline 3\n", false, false, "file list"},
        {"active\tmasks\t3\tx\n", false, false, "says nothing"},
        {"empty\n", false, false, "not built"},
        {"", false, false, "not built"},
        {nullptr, false, false, "not built"},
        {"active\t*\nactive\nactivepackage\npackage\tactive\n\x01\xff\n\t\t\t", false, false, "says nothing"},
        {"ACTIVE\tpackage\nactive\tpackages\nactive\tpackage-with-a-very-long-name\n", false, false, "says nothing"},
    };
    for (const Case& c : k) {
        const Shown s = ParseShown(c.text);
        CHECK(s.stale == (strstr(c.why, "game update") != nullptr));
        CHECK(s.outfits == c.outfits && s.bodies == c.bodies && (c.why[0] ? strstr(s.why, c.why) != nullptr : !s.why[0]));
        if (g_fail) std::printf("  case %d: %d %d \"%s\"\n", (int)(&c - k), s.outfits, s.bodies, s.why);
    }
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

// Outfits tab grouped by piece: one piece changes only its slot, pieces of different outfits mix, Original per slot.
static void TestPieces() {
    uint16_t w[kSets][kWords] = {};
    w[0][0x20] = 0x0042;  // the player's own appearance change on the head
    w[0][0x05] = 0x7777;
    Saved sv;
    CHECK(WearPiece(w, sv, 0x20, 0x0DF9, 0xA001, "alice") == 2);
    CHECK(WearPiece(w, sv, 0x21, 0x2B2F, 0xB001, "yorha") == 2);  // body from another outfit: the head stays
    CHECK(w[0][0x20] == 0xA001 && w[1][0x20] == 0xA001 && w[0][0x21] == 0xB001 && w[1][0x21] == 0xB001);
    CHECK(!strcmp(sv.piece[0], "alice") && !strcmp(sv.piece[1], "yorha") && sv.worn[0] == 0);  // mixed: no single outfit
    CHECK(WearPiece(w, sv, 0x20, 0x0DF9, 0xA002, "yorha") == 2 && sv.orig[0][0x20] == 0x0042);  // original stays the player's
    CHECK(!strcmp(sv.worn, "yorha"));
    CHECK(RestorePiece(w, sv, 0x21, 0x2B2F) == 2 && w[0][0x21] == 0 && sv.piece[1][0] == 0 && w[0][0x20] == 0xA002);
    CHECK(RestorePiece(w, sv, 0x21, 0x2B2F) == 0);
    // bad index / not an armor slot / id 0: nothing changes
    CHECK(WearPiece(w, sv, 0x05, 0x0DF9, 1, "x") == 0 && WearPiece(w, sv, 0x22, 0x1234, 1, "x") == 0 &&
          WearPiece(w, sv, 0x22, 0x07B7, 0, "x") == 0 && WearPiece(w, sv, -1, 0x07B7, 1, "x") == 0 && w[0][0x05] == 0x7777);
    // the record keeps the pieces; an old build's record (worn only) still parses
    char buf[4096];
    CHECK(FormatSaved(sv, buf, sizeof buf) > 0 && strstr(buf, "piece=0df9:yorha\n"));
    Saved back;
    ParseSaved(buf, back);
    CHECK(!strcmp(back.piece[0], "yorha") && back.piece[1][0] == 0 && !strcmp(back.worn, "yorha"));
    ParseSaved("v=2\nworn=a\npiece=1234:x\npiece=zz\npiece=09a9:legs\r\n", back);
    CHECK(!strcmp(back.worn, "a") && !strcmp(back.piece[4], "legs") && back.piece[0][0] == 0);
    CHECK(Restore(w, sv) == 2 && w[0][0x20] == 0x0042 && sv.piece[0][0] == 0 && sv.worn[0] == 0);
}

static void TestQueue() {
    Queue q;
    Step a, b, c, r, h;
    a.kind = kStepWear, a.slot = 0x0DF9, a.id = 1;
    b.kind = kStepWear, b.slot = 0x2B2F, b.id = 2;
    c.kind = kStepWear, c.slot = 0x0DF9, c.id = 3;  // a newer head pick replaces the queued one
    r.kind = kStepRestoreAll;
    h.kind = kStepRestoreSlot, h.slot = 0x2B2F;
    q.Push(a), q.Push(b), q.Push(c);
    CHECK(q.n == 2 && q.s[0].id == 2 && q.s[1].id == 3);
    q.Push(h);
    CHECK(q.n == 2 && q.s[0].id == 3 && q.s[1].kind == kStepRestoreSlot);
    q.Push(r);  // Original look drops what was queued
    CHECK(q.n == 1 && q.s[0].kind == kStepRestoreAll);
    q.Push(a);
    Step out;
    CHECK(q.Pop(out) && out.kind == kStepRestoreAll && q.Pop(out) && out.id == 1 && !q.Pop(out) && q.n == 0);
    for (int i = 0; i < 20; ++i) {  // never overflows
        Step s;
        s.kind = kStepWear, s.slot = (uint16_t)(0x100 + i), s.id = 1;
        q.Push(s);
    }
    CHECK(q.n == kMaxSteps && q.s[kMaxSteps - 1].slot == 0x100 + 19);
}

// "Full sets", then Head .. Legs, then Other for lines with no slot (an old tsv).
static void TestLayout() {
    const char* tsv =
        "outfit\talice\tAlice\tF\tr\t1:0df9\t0df9:11111111,2b2f:22222222,2b2f:33333333\tlooks-checked\t\n"
        "outfit\tyorha\tYoRHa\tFM\tr\t2:09a9\t09a9:44444444,07b7:55555555\tlooks-checked\t\n"
        "outfit\told\tOld (test6 file)\tF\tr\t3:2b2f\n"                                        // no look column: Other
        "outfit\tnote\tNothing\tF\t\t\t\tlooks-checked\tshown by Alice\n"                      // nothing wearable: Other
        "outfit\tunchk\tUnchecked\tF\tr\t4:403b\t403b:66666666\tunchecked\t\n";               // a piece, not wearable
    Outfit l[8];
    const int n = ParseList(tsv, l, 8);
    CHECK(n == 5);
    CHECK(PieceMask(l[0]) == 0x3 && PieceMask(l[1]) == 0x14 && PieceMask(l[2]) == 0 && PieceMask(l[3]) == 0 && PieceMask(l[4]) == 0x8);
    CHECK(PieceWearable(l[0], 1) && !PieceWearable(l[0], 2) && !PieceWearable(l[4], 3) && !PieceWearable(l[2], 1));
    Entry e[64];
    const int k = BuildLayout(l, n, nullptr, e, 64);
    // Full sets: header, alice, yorha, unchk | 5 x (header, pieces...) | Other: header, old, note
    int at = 0;
    auto is = [&](int kind, int sec, int outfit) {
        const bool ok = at < k && e[at].kind == kind && e[at].sec == sec && e[at].outfit == outfit;
        ++at;
        return ok;
    };
    CHECK(is(kEntHeader, 0, -1) && is(kEntSet, 0, 0) && is(kEntSet, 0, 1) && is(kEntSet, 0, 4));
    CHECK(is(kEntHeader, 1, -1) && is(kEntPiece, 1, 0));                          // head
    CHECK(is(kEntHeader, 2, -1) && is(kEntPiece, 2, 0));                          // body (2 looks, 1 row)
    CHECK(is(kEntHeader, 3, -1) && is(kEntPiece, 3, 1));                          // arms
    CHECK(is(kEntHeader, 4, -1) && is(kEntPiece, 4, 4));                          // waist
    CHECK(is(kEntHeader, 5, -1) && is(kEntPiece, 5, 1));                          // legs
    CHECK(is(kEntHeader, 6, -1) && is(kEntOther, 6, 2) && is(kEntOther, 6, 3) && at == k);
    // folded sections show only their header
    bool fold[kSections] = {};
    fold[0] = fold[2] = true;
    const int k2 = BuildLayout(l, n, fold, e, 64);
    CHECK(k2 == k - 3 - 1 && e[0].kind == kEntHeader && e[1].kind == kEntHeader && e[1].sec == 1);
    // an old file with no look column at all: everything in Other, never a crash; empty / null lists
    Outfit o2[4];
    const int n2 = ParseList("outfit\ta\tA\tF\tr\t1:0df9\noutfit\tb\tB\tM\tr\t2:2b2f\n", o2, 4);
    const int k3 = BuildLayout(o2, n2, nullptr, e, 64);
    CHECK(n2 == 2 && k3 == 1 + 5 + 1 + 2 && e[k3 - 2].kind == kEntOther && e[k3 - 1].outfit == 1);
    CHECK(BuildLayout(o2, 0, nullptr, e, 64) == 6 && BuildLayout(nullptr, 0, nullptr, e, 64) == 6);
    CHECK(BuildLayout(l, n, nullptr, e, 3) == 3);  // capped
    // 24 outfits with all five pieces
    std::string big;
    for (int i = 0; i < kMaxOutfits; ++i)
        big += "outfit\ts" + std::to_string(i) + "\tS\tF\tr\t\t0df9:1,2b2f:2,07b7:3,403b:4,09a9:5\tlooks-checked\t\n";
    Outfit lb[kMaxOutfits];
    const int nb = ParseList(big.c_str(), lb, kMaxOutfits);
    Entry eb[256];
    CHECK(nb == kMaxOutfits && BuildLayout(lb, nb, nullptr, eb, 256) == 6 * 25);
}

// On / Off: a slot holds one outfit, so the newest one on turns the other off there, and only there.
static void TestKeepShown() {
    uint16_t w[kSets][kWords] = {};
    int idx[5];
    for (int g = 0; g < 5; ++g) idx[g] = kArmorLo + g;
    Saved sv;
    WearPiece(w, sv, idx[0], kArmorKeys[0], 0x100, "alice");
    WearPiece(w, sv, idx[1], kArmorKeys[1], 0x101, "alice");
    Saved a = sv;
    KeepShown(a, w, idx);
    CHECK(!strcmp(a.piece[0], "alice") && !strcmp(a.piece[1], "alice") && !strcmp(a.worn, "alice"));
    w[1][idx[0]] = 0x55;  // the player changed the head in one style
    a = sv;
    KeepShown(a, w, idx);
    CHECK(!a.piece[0][0] && !strcmp(a.piece[1], "alice") && !strcmp(a.worn, "alice"));
    const uint16_t other[kSets][kWords] = {};  // another save, or the game was left without saving
    a = sv;
    KeepShown(a, other, idx);
    CHECK(!a.piece[0][0] && !a.piece[1][0] && !a.worn[0] && a.touched[0][idx[0]]);
    Outfit l = {};
    snprintf(l.slug, sizeof l.slug, "alice");
    l.look[l.nl++] = {kArmorKeys[0], 1};
    CHECK(!Planned(a, Queue{}, &l, 1).Mask("alice"));  // and the old one-name record does not bring it back
    const int none[5] = {-1, -1, -1, -1, -1};
    a = sv;
    KeepShown(a, other, none);
    CHECK(!strcmp(a.piece[0], "alice"));
}
static void TestPlan() {
    Outfit l[2];
    CHECK(ParseList("outfit\talice\tAlice\tF\tr\t\t0df9:1,2b2f:2\tlooks-checked\t\noutfit\tyorha\tYoRHa\tF\tr\t\t2b2f:3,09a9:4\tlooks-checked\t\n", l, 2) == 2);
    Saved sv;
    Queue q;
    auto wear = [&](const char* slug, int g) { Step st; st.kind = kStepWear; st.slot = kArmorKeys[g]; st.id = 1; snprintf(st.slug, sizeof st.slug, "%s", slug); q.Push(st); };
    CHECK(!Planned(sv, q, l, 2).Mask("alice") && !Planned(sv, q, l, 2).Mask(""));
    wear("alice", 0); wear("alice", 1);
    CHECK(Planned(sv, q, l, 2).Mask("alice") == 3);
    wear("yorha", 1); wear("yorha", 4);  // same body slot
    CHECK(Planned(sv, q, l, 2).Mask("yorha") == 0x12 && Planned(sv, q, l, 2).Mask("alice") == 1);
    Step off; off.kind = kStepRestoreSlot; off.slot = kArmorKeys[1];
    q.Push(off);  // off = the game's look, not the outfit that was there before
    CHECK(Planned(sv, q, l, 2).Mask("yorha") == 0x10 && Planned(sv, q, l, 2).Mask("alice") == 1);
    Step all; all.kind = kStepRestoreAll;
    q.Push(all);
    CHECK(!Planned(sv, q, l, 2).Mask("yorha") && !Planned(sv, q, l, 2).Mask("alice"));
    // an old record without pieces: each piece can go off alone
    q.n = 0;
    snprintf(sv.worn, sizeof sv.worn, "alice");
    CHECK(Planned(sv, q, l, 2).Mask("alice") == 3 && !sv.piece[0][0]);
    q.Push(off);
    CHECK(Planned(sv, q, l, 2).Mask("alice") == 1);
}

int main() {
    TestParse();
    TestShown();
    TestDecode();
    TestWear();
    TestSaved();
    TestPieces();
    TestQueue();
    TestLayout();
    TestKeepShown();
    TestPlan();
    TestBlock();
    TestBusyAndRefresh();
    TestPace();
    TestTablesSite();
    TestGate();
    std::printf("outfits_test: %s\n", g_fail ? "FAIL" : "ok");
    return g_fail ? 1 : 0;
}
