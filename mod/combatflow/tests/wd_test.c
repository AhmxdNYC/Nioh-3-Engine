// wd_test.c - the third diamond in the game's weapon display (wd_calc.h, wd_game.h), without the game: which diamond stands in which row, and
// one frame on a made-up display with the layout, groups, parts and places in memory of the real one.
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int bad, n;
#define CHECK(c) do { ++n; if (!(c)) { ++bad; if (bad < 20) printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
// what the mod has around it
static uintptr_t B; static int g_on = 1, g_claimed;
static int MtModOn(void) { return g_on; }
static void Log(const char* f, ...) { (void)f; }
static const uint8_t* CnOne(const char* p) { (void)p; return 0; }
enum { HC_OK = 0 };
static int HcSwap(uint8_t* at, const uint8_t* old, const uint8_t* to, int len) { CHECK(!memcmp(at, old, (size_t)len)); memcpy(at, to, (size_t)len); return HC_OK; }
static const IMAGE_NT_HEADERS64* GrNt(void) { return (const IMAGE_NT_HEADERS64*)(B + (uintptr_t)((const IMAGE_DOS_HEADER*)B)->e_lfanew); }
typedef struct { int (*hook_claim)(uintptr_t, uint32_t, const char*); } Core;
static int Claim(uintptr_t a, uint32_t len, const char* who) { (void)a; (void)who; ++g_claimed; return len == 8; }
static const Core g_core = {Claim}; static const Core* const g_mt_core = &g_core;
#include "../wd_game.h"

typedef struct { uint64_t table; uint8_t raw[0x200]; float mat[16]; uint8_t colour[8]; int lit; } Node;
typedef struct { uint8_t raw[0x200]; Node node[WD_PARTS]; uint64_t part[WD_PARTS * 3], anim[WD_ANIMS]; int32_t anims[WD_ANIMS][8]; } Group;
typedef struct { uint8_t raw[0x800]; Group* own[4]; uint64_t at[4], map[4]; int groups; } Widget;
#define Q(p, o) (*(uint64_t*)((uint8_t*)(p) + (o)))
#define D(p, o) (*(int32_t*)((uint8_t*)(p) + (o)))
static uint8_t* Colour(uint64_t node, int i) { (void)i; return ((Node*)(uintptr_t)node)->colour; }
static uint64_t g_nodeTable[32], g_groupTable[32]; static int g_second;  // g_second: this kind of group has a second file to wait for
static uint8_t Busy(uint64_t g) { return ((uint8_t*)(uintptr_t)g)[0x56]; }
static uint8_t Second(uint64_t g) { (void)g; return (uint8_t)g_second; }
static float Y(Group* g, int i) { return g->node[i].mat[13]; }
static int Hidden(Group* g, int i) { return !!(D(&g->node[i], 0x104) & 0x40); }
static void Add(uint64_t layout, int number) {
    Widget* w = (Widget*)(uintptr_t)(layout - WD_LAYOUT); Group* g = (Group*)calloc(1, sizeof *g);
    CHECK(number == 7 && w->groups < 4);
    Q(g, 0) = (uint64_t)(uintptr_t)g_groupTable; D(g, 8) = -1; D(g, 0x138) = number;
    for (int i = 0; i < WD_PARTS; ++i) {
        Node* const k = &g->node[i];
        g->part[i * 3] = (uint64_t)(uintptr_t)k; k->table = (uint64_t)(uintptr_t)g_nodeTable;
        Q(k, 0xE8) = (uint64_t)(uintptr_t)k->mat; k->colour[6] = 255;
        const int up = i == 0 ? -1 : i < 3 ? 0 : i > 3 && i < 9 ? 3 : i == 10 || i == 12 ? 9 : i == 11 || i == 13 ? i - 1 : 2;
        if (up >= 0) Q(k, 0xD0) = (uint64_t)(uintptr_t)&g->node[up];
    }
    g->node[10].mat[13] = 20.f; g->node[12].mat[13] = -20.f; D(&g->node[11], 0x104) = D(&g->node[13], 0x104) = 0x40;
    for (int i = 0; i < WD_ANIMS; ++i) { g->anims[i][2] = 1; g->anim[i] = (uint64_t)(uintptr_t)g->anims[i]; }
    Q(g, 0xB0) = (uint64_t)(uintptr_t)g->part; Q(g, 0xB8) = Q(g, 0xB0) + sizeof g->part;
    Q(g, 0x80) = (uint64_t)(uintptr_t)g->anim; Q(g, 0x88) = Q(g, 0x80) + sizeof g->anim;
    w->own[w->groups] = g; w->at[w->groups] = (uint64_t)(uintptr_t)g;
    const int slot = (w->groups + 3) & 3;  // the list begins at the end of its ring
    w->map[slot] = (uint64_t)(uintptr_t)&w->at[w->groups]; ++w->groups;
    uint8_t* const l = w->raw + WD_LAYOUT + 0x1C8;
    Q(l, 8) = (uint64_t)(uintptr_t)w->map; Q(l, 0x10) = 4; Q(l, 0x18) = 3; Q(l, 0x20) = (uint64_t)w->groups;
}
static int g_plays;
static void PlayEnd(uint64_t* where, uint64_t* which) {  // the game's: gives the reference back
    Widget* w = (Widget*)(uintptr_t)(where[0] - WD_LAYOUT);
    ++g_plays;
    for (int i = 0; i < w->groups; ++i) for (int a = 9; a < 11; ++a) if (w->own[i]->anim[a] == which[3]) {
        CHECK(--w->own[i]->anims[a][2] == 1);
        w->own[i]->node[10].lit = a == 9; w->own[i]->node[12].lit = a == 10;
        return;
    }
    CHECK(!"an animation of this display");
}
static uint8_t Setup(uint64_t w) { Add(w + WD_LAYOUT, 7); return 1; }
static int Layer(uint64_t w) { (void)w; return 17; }
static Widget* New(int hooked) { Widget* w = (Widget*)calloc(1, sizeof *w); if (hooked) CHECK(WdSetupHook((uint64_t)(uintptr_t)w) == 1); else Setup((uint64_t)(uintptr_t)w); return w; }
static void Free(Widget* w) { for (int i = 0; i < w->groups; ++i) free(w->own[i]); free(w); }
static int Frame(Widget* w) { CHECK(WdLayerHook((uint64_t)(uintptr_t)w) == 17 && !g_wd_faults); return (int)g_wd_state; }
static void Hand(Widget* w, int slot) {  // what the game does at a switch
    D(w, WD_HAND) = slot; Group* g = w->own[0]; g->node[10].lit = !slot; g->node[12].lit = slot;
}
static void Stock(Widget* w) { CHECK(Y(w->own[0], 10) == 20.f && Y(w->own[0], 12) == -20.f && (w->groups < 2 || Hidden(w->own[1], 0))); }
static void Three(Widget* w, int lit) {  // one diamond in each row, the lit one in row `lit` and only that
    Group *a = w->own[0], *b = w->own[1]; const float y[3] = {Y(a, 10), Y(a, 12), Y(b, 12)}; const int on[3] = {a->node[10].lit, a->node[12].lit, b->node[12].lit};
    int seen = 0;
    for (int i = 0; i < 3; ++i) { const int row = (int)((40.f - y[i]) / 40.f); CHECK(row >= 0 && row < 3 && y[i] == 40.f - 40.f * (float)row); seen |= 1 << row; CHECK(on[i] == (row == lit)); }
    CHECK(seen == 7 && !Hidden(b, 0) && !Hidden(b, 12) && !Hidden(b, 9) && !Hidden(b, 2));
    for (int i = 1; i < WD_PARTS; ++i) if (i != 2 && i != 9 && i != 12) CHECK(Hidden(b, i));
    CHECK(b->node[0].colour[6] == a->node[0].colour[6]);
}

int main(void) {
    // the rows: every state
    for (int third = 0; third < 2; ++third) for (int slot = 0; slot < 2; ++slot) for (int place = -3; place < 5; ++place) {
        const WdRows r = WdPlace(third, slot, place);
        CHECK(r.show == third);
        if (!third) { CHECK(r.upper == 1 && r.lower == -1); continue; }
        const int lit = slot ? r.lower : r.upper;
        CHECK(lit == WdRowY(place >= 0 && place < 3 ? place : slot));
        CHECK(r.upper + r.lower + r.third == 0 && r.upper != r.lower && r.lower != r.third && abs(r.upper) <= 2 && abs(r.lower) <= 2 && !(r.upper & 1) && !(r.lower & 1));
    }
    g_groupTable[0x58 / 8] = (uint64_t)(uintptr_t)Busy; g_groupTable[0x40 / 8] = (uint64_t)(uintptr_t)Second;
    g_nodeTable[0x78 / 8] = (uint64_t)(uintptr_t)Colour;
    g_wd_setup = Setup; g_wd_layer = Layer; g_wd_add = Add; g_wd_playEnd = PlayEnd;

    // no third weapon: the game's own, nothing of it lit or moved by us
    Widget* w = New(1); Group* a = w->own[0]; static Group before;
    CHECK(w->groups == 2); memcpy(&before, a, sizeof before);
    WdSet(0, 0, 1); CHECK(Frame(w) == 2 && Frame(w) == 2); Stock(w); CHECK(!memcmp(&before, a, sizeof before));
    // every weapon in either slot, and back to two at any time
    for (int slot = 0; slot < 2; ++slot) for (int p = 0; p < 3; ++p) for (int q = 0; q < 3; ++q) {
        if (p == q) continue;
        Hand(w, slot); WdSet(1, slot ? q : p, slot ? p : q);
        CHECK(Frame(w) == 1); Three(w, p); CHECK(D(&a->node[10], 0x104) == 0x10 || Y(a, 10) == 20.f);
        a->node[0].colour[6] = (uint8_t)(40 * p + q); CHECK(Frame(w) == 1); Three(w, p);  // fades with the display
        D(&a->node[0], 0x104) |= 0x40; Frame(w); CHECK(Hidden(w->own[1], 0)); D(&a->node[0], 0x104) &= ~0x40;  // hidden with it
        if (p == 1) { WdSet(0, 0, 1); CHECK(Frame(w) == 2); Stock(w); }
        if (p == 2) { g_on = 0; CHECK(Frame(w) == 2); Stock(w); g_on = 1; }
    }
    CHECK(w->own[1]->node[10].mat[13] == 20.f);
    Free(w);
    // built anew with the second slot in hand: the game does not light it again, we do, once
    w = New(1); D(w, WD_HAND) = 1; WdSet(1, 0, 2); g_plays = 0; CHECK(Frame(w) == 1); Three(w, 2); CHECK(Frame(w) == 1 && g_plays == 2);
    Free(w);
    // built before this mod was there: untouched
    w = New(0); memcpy(&before, w->own[0], sizeof before); CHECK(Frame(w) == 3 && !memcmp(&before, w->own[0], sizeof before)); Free(w);
    // still loading, another number of parts, another parent: untouched
    for (int k = 0; k < 4; ++k) {
        w = New(1); a = w->own[0];
        if (k == 0) D(a, 8) = 0; else if (k == 1) Q(a, 0xB8) -= 24; else if (k == 2) Q(&a->node[12], 0xD0) = (uint64_t)(uintptr_t)&a->node[1]; else Q(a, 0x88) += 8;
        memcpy(&before, a, sizeof before); CHECK(Frame(w) == (k ? -1 : 0) && !memcmp(&before, a, sizeof before)); Free(w);
    }
    for (int k = 0; k < 3; ++k) {  // the game's own question: is it loaded
        w = New(1); a = w->own[0]; if (k == 0) ((uint8_t*)a)[0x56] = 1; else g_second = 1;
        if (k == 2) D(a, 0xC) = D(w->own[1], 0xC) = -1;
        CHECK(Frame(w) == (k == 2)); g_second = 0; Free(w);
    }
    // the second one not loaded yet, then loaded
    w = New(1); D(w->own[1], 8) = 0; CHECK(Frame(w) == 0); CHECK(Y(w->own[0], 10) == 20.f); D(w->own[1], 8) = -1; D(w, WD_HAND) = 0; CHECK(Frame(w) == 1); Three(w, 0);
    Free(w);
    // an empty display, and a broken one: three faults, then it is left alone, the game's own step always runs
    w = (Widget*)calloc(1, sizeof *w); CHECK(Frame(w) == 0); Free(w);
    w = New(1); Q(w->own[0], 0xB0) = 0x10; Q(w->own[0], 0xB8) = 0x10 + 24 * WD_PARTS;
    for (int i = 0; i < 9; ++i) CHECK(WdLayerHook((uint64_t)(uintptr_t)w) == 17);
    CHECK(g_wd_faults == 3); Free(w); w = New(1); CHECK(w->groups == 1); Free(w);
    // both places in the table, claimed first
    static uint64_t table[64]; g_wd_table = table; table[1] = (uint64_t)(uintptr_t)Setup; table[WD_SLOT_LAYER / 8] = (uint64_t)(uintptr_t)Layer; 
    CHECK(WdHook("CombatFlow") == 1 && g_claimed == 2 && table[1] == (uint64_t)(uintptr_t)WdSetupHook && table[WD_SLOT_LAYER / 8] == (uint64_t)(uintptr_t)WdLayerHook);
    WdTick(); CHECK(g_claimed == 2 && g_wd_setup == Setup && g_wd_layer == Layer);
    printf("wd_test: %d checks, %d failed\n", n, bad);
    return bad != 0;
}
