// ap_fx_walk_test.c - the game side of the ki colour (ap_fx_game.h) on a made-up effect with the game's layout: only the effect with our id
// gets our painter, every particle group of it is found, off gives the game's own bytes, on tints, the log sees the start.  build.bat runs it.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static uintptr_t B;
static int g_lines, g_mod_on = 1, g_bad;
static char g_last[1024];
static void Log(const char* f, ...) { va_list a; va_start(a, f); vsnprintf(g_last, sizeof g_last, f, a); va_end(a); ++g_lines; }
static uint32_t Grva(uint32_t r) { (void)r; return 0; }
static uint64_t g_ap_on;
static uint64_t ApNone(uint64_t c, uint32_t i) { (void)c; (void)i; return g_ap_on; }
#define GrFn(r) ((uintptr_t)ApNone)
static int Rd64(uintptr_t a, uint64_t* o) { *o = *(uint64_t*)a; return 1; }
static int HookChainIf(void** s, uint32_t r, const uint8_t* st, int n, int h, void* d, int* c, int* rc) { (void)s; (void)r; (void)st; (void)n; (void)h; (void)d; (void)c; (void)rc; return 0; }
static uint64_t g_me;
static uint64_t PlayerChar(void) { return g_me; }
static int MtModOn(void) { return g_mod_on; }
static int ApCodeOk(void) { return 1; }
static char g_cc_ini[MAX_PATH];
static uint32_t g_preview;
static void ApFxPreviewShow(uint32_t c) { g_preview = c; }
#include "../../shared/abi/combat_abi.h"
typedef struct { int (*svc_acquire)(const char*, const char*); } FakeCore; static const FakeCore* g_mt_core;
static int g_asked; static const void* MtSvc(const char* n, uint32_t v) { (void)n; (void)v; ++g_asked; return 0; }
static uint64_t g_hudOut[4]; static int g_hudN;
static int KbCollectHud(uint64_t* out, int max, uint32_t* who) { (void)who; int n = 0; for (; n < g_hudN && n < max; ++n) out[n] = g_hudOut[n]; return n; }
typedef struct { int n; } GrPat; static int GrParse(const char* t, GrPat* p) { (void)t; (void)p; return 0; } static int GrScan(const GrPat* p, const uint8_t** at) { (void)p; (void)at; return 0; }  // the search itself: an_patterns_test.py
static uint64_t g_actors[8]; static int g_actorN; static int Actors(uint64_t* out, int max) { int n = 0; for (; n < g_actorN && n < max; ++n) out[n] = g_actors[n]; return n; }  // game_readers.h
static uint64_t g_ctrlOf, g_ctrl; static uint64_t ActorCtrl(uintptr_t a) { return a && a == g_ctrlOf ? g_ctrl : 0; }
#include "../ap_fx_game.h"
#include "../../shared/tests/game_aligned.h"
static DWORD g_tnow; static uint32_t RbRgbT(int rank) { return rank >= 4 ? ColorTurn(g_tnow) : 0; }  // Style Meter's colour, here one that follows the test's clock
#define RbTick(m, on, t) (g_tnow = (t), RbTick((m), (on), (t)))
#define CHECK(c) do { if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static uint32_t g_status; static uint64_t HasStatus(uint64_t c, uint32_t s) { return c && c == g_me && s == g_status ? 1 : 0; }  // the game's own question
static uint8_t g_mem[0x100000] __attribute__((aligned(16)));
static uint32_t g_at;
static uint8_t* New(uint32_t n) { uint8_t* p = g_mem + g_at; g_at += (n + 15) & ~15u; return p; }
static void P(uint8_t* at, const void* v) { memcpy(at, &v, 8); }
static void I(uint8_t* at, int32_t v) { memcpy(at, &v, 4); }
static void Rel(uint8_t* table, int i, uint8_t* to) { uint8_t* s = table + *(int32_t*)table + 4 * i; I(s, (int32_t)(to - s)); }
static void F(uint8_t* at, float v) { memcpy(at, &v, 4); }
static uint32_t Count28(uint64_t c) { return *(uint32_t*)(c + 0x28); }  // the game's list: its own length getter, the array at +30
static void* g_listVt[4] = {0, 0, 0, (void*)Count28};
static void List(uint8_t* at, void* a, uint32_t n) { P(at, g_listVt); I(at + 0x28, (int32_t)n); P(at + 0x30, a); }
typedef struct { uint8_t head[0x48]; float key[2][9]; } Curve;
static void Keys(Curve* c, float t0, float v0, float t1, float v1) { List(c->head + 0x10, c->key, 2); c->key[0][0] = t0; c->key[1][0] = t1; c->key[0][5] = c->key[0][6] = v0; c->key[1][5] = c->key[1][6] = v1; }
static void Channel(uint8_t* node, uint8_t* ch, Curve* c, int what) { List(node + 0x50, ch, 1); P(ch, c); I(ch + 12, what); }
static uint8_t *g_leaf[3], *g_mat;
static const void* Mat(uint64_t node, int i) { (void)node; (void)i; return g_mat; }
static uint8_t *g_list, *g_cpu, *g_card, *g_smp; static int g_loose, g_switched;
static void GameFade(uint8_t* g, uint8_t* p) { (void)g; p[0x33] = 9; }
static uint8_t* GameColour(uint8_t* g, uint8_t* p) { (void)g; return p + 0x30; }
static uint8_t* GameNoColour(uint8_t* g, uint8_t* p) { (void)g; (void)p; return 0; }
static int g_setup_fades;
static void GameSetup(uint8_t* r) { g_setup_fades = *(float*)(r + 0x88) > 0.f || *(float*)(r + 0x8C) > 0.f; if (!g_setup_fades) return; for (int i = 0; i < 3; ++i) { P(g_leaf[i] + 0x180, (void*)GameFade); P(g_leaf[i] + 0x188, r); } P(g_leaf[1] + 0x180, 0); P(g_leaf[1] + 0x188, 0); }
static uint8_t* Record(uint32_t id) {  // list(leaf 0, list(leaf 2), leaf 1): leaf 1 is a kind the game gives no fade
    uint8_t *r = New(0x240), *a = New(0x40), *b = New(0x100), *e = New(0x400), *items = New(16), *it = New(0x100), *set = New(0x40), *list = New(0x260), *sub = New(0x260);
    if (g_loose) { g_cpu = New(0x260); g_card = New(0x260); }
    P(r + 8, (void*)g_me); P(r, a); P(a + 0x28, b); P(b + 0xA0, e); I(r + 0x60, (int32_t)id); I(r + 0x64, 77); *(float*)(r + 0x88) = 30.f;
    I(e + 0xC8, 1); P(e + 0x148, items); I(e + 0x150, 1); P(items, it); I(it + 0x80, 1); P(it + 0x90, set);
    I(set, (int32_t)(g_mem + sizeof g_mem - set)); I(set + 0x10, g_loose ? 3 : 1); I(set + 0x20, 4); Rel(set + 0x20, 0, list);
    for (int i = 0; i < 3; ++i) { g_leaf[i] = New(0x240); I(g_leaf[i] + 0xB0, -1); I(g_leaf[i] + 0xB4, -1); I(g_leaf[i] + 0xB8, -1); }
    I(g_leaf[2] + 4, 13); I(g_leaf[2] + 0xB0, 0x60);
    I(list + 4, 3); I(list + 0x220, 3); I(list + 0x230, 4); Rel(list + 0x230, 0, g_leaf[0]); Rel(list + 0x230, 1, sub); Rel(list + 0x230, 2, g_leaf[1]);
    I(sub + 4, 8); I(sub + 0x220, 1); I(sub + 0x230, 4); Rel(sub + 0x230, 0, g_leaf[2]);
    if (g_loose) {  // two groups outside of the list: one the CPU moves, one of the graphics card
        uint8_t* smp = New(0x40); Rel(set + 0x20, 1, g_cpu); Rel(set + 0x20, 2, g_card); I(g_cpu + 4, 7); I(g_cpu + 8, 0x172); I(g_cpu + 0x204, 0x20); I(g_card + 4, 0); I(g_card + 8, 0x372); I(g_card + 0x14, (int32_t)(smp - (g_card + 0x14))); memset(smp + 0x30, 200, 4); g_smp = smp;
    }
    g_list = list;
    return r;
}
static void Switch(uint8_t* g) { if (*(void**)(g + 0x180)) { ++g_switched; P(g + 0x20 + 0x20C, (void*)GameFade); } }  // slot 0 of the type table
static uint8_t* g_stopped; static void Stop(uint8_t* a) { g_stopped = a; }
static void* Cb(int i) { return *(void**)(g_leaf[i] + 0x180); }
static uint8_t g_air[0x3C]; static int g_ai_asked; static uint64_t g_ai_got;
static uint8_t* AiRow(uint64_t t, int k) { (void)t; g_ai_asked = k; return k == 25 ? g_air : 0; }
static void AiCopy(uint64_t c, float x, float y, float z, uint64_t a, uint64_t k, uint64_t s, uint64_t g, uint64_t m) { (void)c; g_ai_got = k; g_ai_asked = (int)(x + y + z) + (int)(a + s + g + m); }
// 660E00: a new effect, its second one first (a call of itself), the setup last. kind of the card group: 0 sparks, 10 a light
static uint8_t* g_olRec[8]; static float* g_olSize[8]; static int g_olN, g_olKid, g_olKind; static uint32_t g_olH;
static uint8_t g_olCode[CCOL_CODE] = {0x48, 0x8B, 0xC4, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xA8, 0x88, 0xFC, 0xFF, 0xFF, 0x48, 0x81, 0xEC, 0x38, 0x04, 0, 0};
static const float* g_olMatrix; static void* g_olJoint; static int g_olFar;
static void OlCall(uint64_t m, uint32_t* h, uint32_t id, const float* x, void* j, uint64_t o, uint64_t cb, int byItself) {
    uint32_t kid[4] = {0}; const int k = g_olKid; if (k) { g_olKid = 0; OlCall(m, kid, 5555, x, j, o, 0, 1); g_olKid = k; }
    uint8_t stack[8 + 0x478 + 0x40]; memset(stack, 0xCC, sizeof stack); uint8_t* const top = stack + 8 + 0x478;  // as 660E00 has it when it calls the setup
    P(stack, g_olFar ? (uint8_t*)stack : g_olCode + 0xB93); P(stack + 8 + 0x50, x); P(top, byItself ? g_olCode + 0xA35 : (uint8_t*)&g_olN); P(top + 0x28, j); P(top + 0x30, (void*)o);
    uint8_t* r = Record(id); P(r + 8, (void*)o); I(r + 0x64, (int32_t)++g_olH); I(r + 0x9C, (int32_t)kid[0]); I(g_card + 4, g_olKind); I(g_card + 0x20 + 4 * 33, 0x10); F(g_smp + 0x10, 10.f); if (g_olKind == 10) for (int i = 0; i < 3; ++i) F(g_smp + 0x30 + 4 * i, 1.f);
    g_olRec[g_olN] = r; g_olSize[g_olN++] = (float*)(g_smp + 0x10); g_olMatrix = x; g_olJoint = j; const uint32_t mine = g_olH; ApFxSetupAt(r, stack); *h = mine; (void)cb;
}
static void OlGame(uint64_t m, uint32_t* h, uint32_t id, const float* x, void* j, uint64_t o, uint64_t cb) { OlCall(m, h, id, x, j, o, cb, 0); }
// the list of running effects: g_live[handle] = 0 gone, 1 runs. An end by handle takes the chain along, the update of the game (OlGone) does not
static uint8_t g_live[256][0x240], g_liveOn[256]; static int g_liveEnds, g_liveLocks;
static void LiveFind(uint64_t m, uint8_t** node, const uint32_t* h) { *node = *h < 256 && g_liveOn[*h] ? (uint8_t*)((uintptr_t)g_live[*h] - 0x30) : *(uint8_t**)m; }
static void LiveLock(void* s) { (void)s; ++g_liveLocks; } static void LiveFree(void* s) { (void)s; --g_liveLocks; }
static void LiveEnd(uint64_t m, uint32_t h) { (void)m; if (h >= 256 || !g_liveOn[h]) return; ++g_liveEnds; LiveEnd(m, *(uint32_t*)(g_live[h] + 0x9C)); g_live[h][0x76] = 1; }
static void LiveTake(void) { memset(g_liveOn, 0, sizeof g_liveOn); g_liveEnds = 0; for (int i = 0; i < g_olN; ++i) { const uint32_t h = *(uint32_t*)(g_olRec[i] + 0x64); memcpy(g_live[h], g_olRec[i], 0x240); g_live[h][0x76] = 0; g_liveOn[h] = 1; } }
static void HgLive(void) { for (int i = 0; i < g_olN; ++i) { const uint32_t h = *(uint32_t*)(g_olRec[i] + 0x64); if (h >= 256) return; memcpy(g_live[h], g_olRec[i], 0x240); g_live[h][0x76] = 0; g_liveOn[h] = 1; } }
// the rainbow glow: the game's side
static int g_rk = -1, g_shines, g_starts, g_stops; static uint8_t* g_rbHand;
static int g_bare;  // effects of ours that asked for their colour before there was one
static int RbRankT(void) { return g_rk; }
static void RbShineT(uint64_t c, int on) { (void)c; ++g_shines; if (on && *(uint32_t*)(g_rbHand + 0x358) != 0xED39) { *(uint32_t*)(g_rbHand + 0x354) = *(uint32_t*)(g_rbHand + 0x358); *(uint32_t*)(g_rbHand + 0x358) = 0xED39; } }
static void RbStartT(uint64_t f, uint32_t s, uint32_t a) { if (f && s == 0x184E7 && a == 0x11) { ++g_starts; g_bare += !g_rb_color; } }
static struct { uint64_t owner; uint32_t id; int joint; } g_sp[64]; static int g_nsp; static uint64_t g_mgrT = 77;
static uint32_t g_hT, g_hEnd[256]; static int g_runs;  // handles count up; g_hEnd[h] = 1 runs, 2 was ended
static void RbEndT(uint64_t m, uint32_t h) { if (m == 77 && h < 256 && g_hEnd[h] == 1) { g_hEnd[h] = 2; --g_runs; } else if (!h || h >= 256 || !g_hEnd[h]) g_runs += 1000; }
static void RbJointT(void* j) { memset(j, 0xEE, 0x51); }
static void RbSpawnT(uint64_t m, uint32_t* h, uint32_t id, const float* x, void* j, uint64_t o, uint64_t z) { GAME_ALIGNED(j, 16); if (m == 77 && h && x[0] == 1.f && x[5] == 1.f && !x[1] && ((uint8_t*)j)[4] == 0xEE && !z && g_nsp < 64) { g_sp[g_nsp].owner = o; g_sp[g_nsp].id = id; memcpy(&g_sp[g_nsp++].joint, j, 4); *h = ++g_hT; if (g_hT < 256) g_hEnd[g_hT] = 1; ++g_runs; g_bare += !g_rb_color; } }
static int Spawned(uint64_t o, uint32_t id, int joint) { int n = 0; for (int i = 0; i < g_nsp; ++i) n += g_sp[i].owner == o && g_sp[i].id == id && g_sp[i].joint == joint; return n; }
static void RbStopT(uint64_t f, uint32_t s, uint32_t a, uint32_t z) { if (f && s == 0x184E7 && a == 0xFFFFFFFFu && !z) ++g_stops; }
// The game's own part of glow and aura, and every order in which S and all that ends it can come. One step = one thing happens, then our tick.
enum { O_S, O_BELOW, O_AP, O_MOVE_END, O_AP_END, O_FULL, O_EMPTY, O_WEAPON, O_NINJA, O_ROW, O_LOAD, O_N };  // O_MOVE_END: motion event 14A ends, AP goes on
static uint8_t g_oc[0xB000], g_ow[4][0x400], g_ofx[0x200], g_ofxl[8], g_ost[0x5000]; static int g_oSets, g_oMode, g_oHand, g_oGame, g_oRow;
#define OID(k) (*(uint32_t*)(g_ow[k] + 0x358))
static int OHand(void) { return g_oMode * 2 + g_oHand; }
static void OShine(uint64_t c, int on) { (void)c; const int h = OHand(); const uint32_t id = on ? 0xED39 : 0; if (OID(h) != id) { *(uint32_t*)(g_ow[h] + 0x354) = OID(h); OID(h) = id; } }
static void OStart(uint64_t f, uint32_t s, uint32_t a) { (void)s; (void)a; if (f) ++g_oSets; }
static void OStop(uint64_t f, uint32_t s, uint32_t a, uint32_t z) { (void)s; (void)a; (void)z; if (f) g_oSets = 0; }
static void OReset(void) {
    memset(g_oc, 0, sizeof g_oc); memset(g_ow, 0, sizeof g_ow); memset(g_ost, 0, sizeof g_ost); g_oSets = g_oMode = g_oHand = g_oGame = 0; g_oRow = 1; g_rk = 0; g_fx_ap = 0; g_rb_me = 0; g_rb_lit = g_rb_aura = 0;
    P(g_oc + 0x3A0, g_ost); P(g_oc + 0x70, g_ofx); P(g_ofx + 0xA8, g_ofxl);
    for (int k = 0; k < 4; ++k) P(g_oc + 0xA20 + 0x340 * k + 0x10, g_ow[k]);
}
static void ODo(int e) {
    uint8_t* note = g_ost + 0x3908 + 0x44; const uint64_t m = (uint64_t)g_oc;
    if ((e == O_WEAPON || e == O_NINJA || e == O_LOAD) && g_oGame) { OShine(m, 0); g_oGame = 0; }  // the move is over: its event ends
    if (e == O_S || e == O_BELOW) g_rk = e == O_S ? 4 : 3;
    else if (e == O_AP) { g_fx_ap = (LONG64)m; OShine(m, 1); g_oGame = 1; }
    else if (e == O_MOVE_END) { if (g_oGame) OShine(m, 0); g_oGame = 0; }
    else if (e == O_AP_END) { if (g_oGame) OShine(m, 0); g_oGame = 0; g_fx_ap = 0; if (*note) { g_oSets = 0; *note = 0; } }
    else if (e == O_FULL) { if (!*note) { ++g_oSets; *note = 1; } }
    else if (e == O_EMPTY) { if (*note) { g_oSets = 0; *note = 0; } }
    else if (e == O_WEAPON) { g_oHand ^= 1; g_ost[0x14F8] = (uint8_t)g_oHand; }
    else if (e == O_NINJA) { g_oMode ^= 1; I(g_oc + 0x3C0, g_oMode); }
    else if (e == O_ROW) g_oRow ^= 1;
    else if (e == O_LOAD) { RbTick(0, g_oRow, 0); RbTick(0, g_oRow, 0); }
}
static int OBad(void) {  // after our tick; 0 = as it has to be
    const int note = g_ost[0x3908 + 0x44], s = g_oRow && g_rk >= 4; int lit = 0; for (int k = 0; k < 4; ++k) lit += OID(k) == 0xED39;
    if (s) return lit != 1 || OID(OHand()) != 0xED39 || g_oSets != 1;
    if (g_oSets != note) return 2;                   // the aura: the game's, once, or none
    if (!g_fx_ap && lit) return 3;                   // the shine outlives AP
    if (g_oGame && OID(OHand()) != 0xED39) return 4;  // the game's own was taken away
    return lit > 1 ? 5 : 0;
}
static int Orders(int len, int* first) {  // how many of all the sequences of this length go wrong
    int bad = 0, all = 1; for (int i = 0; i < len; ++i) all *= O_N;
    for (int n = 0; n < all; ++n) {
        OReset(); RbTick((uint64_t)g_oc, 1, 0);
        for (int i = 0, k = n; i < len; ++i, k /= O_N) { ODo(k % O_N); RbTick((uint64_t)g_oc, g_oRow, 0); if (OBad()) { if (!bad++) *first = n; break; } }
    }
    return bad;
}
static uint8_t g_boC[3][0xB000], g_boO[3][3][0x400], g_boX[3][4][0x200]; static uint64_t g_boHand[2];  // characters, their objects (weapon, second weapon, armour), model holders (the last: the body)
static uint64_t BoHand(uint64_t table, uint32_t i) { return table == (uint64_t)(g_boC[0] + 0xA00) && i < 2 ? g_boHand[i] : 0; }
#define BOB(c) (g_boX[c][3] + 0xA0)
#define BOO(c, o) (g_boX[c][o] + 0xA0)
#define BOID(r) (*(uint32_t*)(r))
static void BoGame(void) {  // what 6E66E8 does with every object: its own id, else the one of its character, and the table's colour with it
    for (int c = 0; c < 3; ++c) for (int o = 0; o < 3; ++o) {
        const uint8_t* w = g_boO[c][o]; uint8_t* r = BOO(c, o); uint32_t id = 0; const int from[3] = {0x358, 0x35C, 0x360};
        for (int k = 0; k < 3 && !id; ++k) id = *(const uint32_t*)(w + from[k]);
        if (!id) id = BOID(BOB(c));
        if (id != BOID(r)) { memset(r, 0, 0x44); BOID(r) = id; if (id) F(r + 0x30, 9.f); }
    }
}
static void BodyOutline(void) {
    const uint64_t y = (uint64_t)g_boC[0]; float* v; static uint8_t before[sizeof g_boC], obj[sizeof g_boO], hold[sizeof g_boX];
    for (int c = 0; c < 3; ++c) { P(g_boC[c] + 0x20, g_boX[c][3]); for (int o = 0; o < 3; ++o) { P(g_boO[c][o] + 0x20, g_boX[c][o]); P(g_boC[c] + 0xA20 + 0x340 * o + 0x10, g_boO[c][o]); } }
    g_gl_bound = 1; g_gl_table = 0xA00; g_gl_rec = 0xA0; g_bo_bound = 1; g_bo_id = 0x10DB; g_bo_first = 0x35C; g_bo_own = 0x360; g_bo_hand = BoHand; g_boHand[0] = (uint64_t)g_boO[0][0]; g_boHand[1] = (uint64_t)g_boO[0][1];
    g_hudN = 1; g_hudOut[0] = (uint64_t)g_boC[1]; g_bo_color[0] = ColorPack(0, 100, 100); g_bo_color[1] = ColorPack(240, 100, 50); g_bo_sharp = 4.f; memcpy(before, g_boC, sizeof before); memcpy(obj, g_boO, sizeof obj); memcpy(hold, g_boX, sizeof hold);
    #define BOSAME() (!memcmp(before, g_boC, sizeof before) && !memcmp(obj, g_boO, sizeof obj))
    #define BODARK() (!BOID(BOB(0)) && !BOID(BOB(1)) && !BOID(BOB(2)) && !BOID(BOO(0, 0)) && !BOID(BOO(0, 1)) && !BOID(BOO(0, 2)) && !BOID(BOO(1, 0)) && !BOID(BOO(2, 0)))
    #define BO(w) (g_bo_want = (w), CcBoTick(y, 1), BoGame(), CcBoTick(y, 1))
    BO(0); CHECK(BOSAME() && !memcmp(hold, g_boX, sizeof hold));  // off: nothing touched
    BO(CCBO_YOU); v = (float*)(BOB(0) + 0x10); CHECK(BOID(BOB(0)) == 0x10DB && v[0] == 2.f && !v[1] && !v[2] && v[3] == 4.f && v[8] == 2.f && BOB(0)[0x40] == 1 && !BOB(0)[0x41] && BOID(BOO(0, 2)) == 0x10DB && *(float*)(BOO(0, 2) + 0x30) == 2.f && !BOID(BOB(1)) && !BOID(BOB(2)) && BOSAME());
    BO(CCBO_WEAPON | CCBO_BOSS); CHECK(!BOID(BOB(0)) && BOID(BOO(0, 0)) == 0x10DB && BOID(BOO(0, 1)) == 0x10DB && !BOID(BOO(0, 2)) && *(float*)(BOO(0, 0) + 0x30) == 2.f && BOID(BOB(1)) == 0x10DB && *(float*)(BOB(1) + 0x18) == 1.f && !*(float*)(BOB(1) + 0x10) && BOID(BOO(1, 2)) == 0x10DB && !BOID(BOB(2)));
    g_boHand[0] = g_boHand[1]; BO(CCBO_WEAPON | CCBO_BOSS); CHECK(!BOID(g_boO[0][0] + 0x360) && BOID(g_boO[0][1] + 0x360) == 0x10DB && !BOID(BOO(0, 0))); g_boHand[0] = (uint64_t)g_boO[0][0];  // out of the hand
    g_hudN = 0; BO(CCBO_WEAPON | CCBO_BOSS); CHECK(!BOID(BOB(1)) && !BOID(BOO(1, 2))); g_hudN = 1; BO(CCBO_BOSS); CHECK(BOSAME() && BOID(BOB(1)) == 0x10DB);  // its bar gone, and there again
    BO(0); CHECK(BOSAME() && BODARK() && !g_bo_was);
    BOID(BOB(0)) = 0x777; F(BOB(0) + 0x30, 5.f); I(g_boO[0][1] + 0x35C, 0x55); I(g_boO[0][0] + 0x358, 0xED39); BO(CCBO_YOU | CCBO_BOSS); CHECK(BOID(BOB(0)) == 0x777 && *(float*)(BOB(0) + 0x30) == 5.f && BOID(BOO(0, 1)) == 0x55 && *(float*)(BOO(0, 1) + 0x30) == 9.f && BOID(BOO(0, 0)) == 0xED39);  // the game's own glows go first
    BOID(BOB(0)) = 0; BO(CCBO_WEAPON); CHECK(!BOID(g_boO[0][1] + 0x360) && BOID(BOO(0, 1)) == 0x55 && BOID(BOO(0, 0)) == 0xED39 && *(float*)(BOO(0, 0) + 0x30) == 9.f); I(g_boO[0][1] + 0x35C, 0); I(g_boO[0][0] + 0x358, 0);
    BO(CCBO_YOU | CCBO_BOSS); CHECK(BOID(BOB(0)) == 0x10DB); CcBoTick(0, 1); CHECK(g_bo_was); CcBoTick(y, 0); BoGame(); CHECK(BOSAME() && BODARK() && !g_bo_was);  // mod off
    { uint8_t* const h = *(uint8_t**)(g_boC[1] + 0x20); BO(CCBO_BOSS); P(g_boC[1] + 0x20, (void*)8); CcBoTick(y, 1); P(g_boC[1] + 0x20, h); BO(0); CHECK(BOSAME() && BODARK()); }  // a bad pointer between two areas
    g_bo_want = CCBO_YOU; g_bo_bound = 0; g_bo_was = 0; CcBoTick(y, 1); CHECK(g_bo_bound == 2 && BODARK()); g_bo_want = 0; g_gl_bound = 2; g_hudN = 0;  // not on this game version
}
int main(void) { setvbuf(stdout, 0, _IONBF, 0); g_rb_rgb = RbRgbT;
    static uint8_t table[APFX_TYPES * 0x170 + 0x28]; uint8_t* const types = table + 0x28;
    for (int i = 0; i < APFX_TYPES; ++i) P(types + 0x170 * i, i == 13 ? (void*)GameNoColour : (void*)GameColour);
    g_fx_fade = GameFade; g_fx_setup = GameSetup; g_fx_types = types; g_fx_ids[0] = 500; g_fx_nids = 1;
    static uint8_t me[0x400], st[0x40]; g_me = (uint64_t)me; P(me + 0x3A0, st); g_fx_gauge = 0x20; g_fx_color = 1;
    ApFxSetup(Record(501));
    CHECK(Cb(0) == (void*)GameFade && Cb(2) == (void*)GameFade && !Cb(1) && !g_fx_painted && g_fx_head == 0);
    ApFxSetup(Record(500));
    CHECK(Cb(0) == (void*)ApFxPaint && Cb(2) == (void*)ApFxPaint && !Cb(1) && !g_fx_painted);
    g_fx_color = 0;
    uint8_t p[0x80], q[0x80]; memset(p, 0, sizeof p); p[0x30] = 200; p[0x31] = 100; p[0x32] = 50; memcpy(q, p, sizeof p); q[0x33] = 9;
    ApFxPaint(g_leaf[0], p); CHECK(!memcmp(p, q, sizeof p));  // off: only what the game wrote
    g_fx_color = (LONG)ColorPack(0, 100, 100); g_mod_on = 0;
    ApFxPaint(g_leaf[0], p); CHECK(!memcmp(p, q, sizeof p));  // mod off
    g_hud_bound = 2; g_gl_bound = 2;  // the HUD and the weapon's own glow have their tests below
    ApFxTick(1); CHECK(!g_fx_painted && g_lines == 1);  // only what the first of our effects is made of
    g_mod_on = 1;
    g_mod_on = 1; ApFxPaint(g_leaf[0], p); q[0x30] = q[0x31] = 0; q[0x32] = 200; CHECK(!memcmp(p, q, sizeof p) && g_fx_painted == 1);
    ApFxTick(2); CHECK(g_fx_painted == 2 && g_lines == 2);
    ApFxPaint(g_leaf[0], p); CHECK(!memcmp(p, q, sizeof p));
    ApFxSetup(Record(500)); ApFxTick(3); CHECK(g_fx_painted == 2 && g_lines == 2);  // said once
    *(float*)(p + 0x60) = .5f; memcpy(q, p, sizeof p); ApFxPaint(g_leaf[2], p); CHECK(!memcmp(p, q, sizeof p));  // no colour bytes, a red field
    g_fx_log = 1; { uint8_t* r = Record(501); ApFxSetup(r); }
    CHECK(Cb(0) == (void*)GameFade && g_fx_head == 1 && g_fx_ring[0].seq == 1 && g_fx_ring[0].id == 501 && g_fx_ring[0].handle == 77);
    CHECK(g_fx_ring[0].groups == 4 && g_fx_ring[0].hooked == 2 && g_fx_ring[0].owner == g_me);
    ApFxLogTick(5000);
    CHECK(g_fx_read == 1 && g_fx_stats.n == 1 && g_fx_stats.s[0].off == 1 && g_lines > 2);
    { uint8_t* r = Record(500); *(float*)(r + 0x88) = 0.f; ApFxSetup(r); }
    CHECK(g_fx_head == 2 && g_fx_ring[1].groups == 4 && g_fx_ring[1].fade[0] == 0.f && g_fx_ring[1].fade[1] == 0.f);
    // an effect without a fade: the game's setup sees one only when the effect is ours, and the record is as before afterwards
    g_fx_log = 0;
    { uint8_t* r = Record(500); *(float*)(r + 0x88) = 0.f; ApFxSetup(r); CHECK(g_setup_fades && Cb(0) == (void*)ApFxPaint && *(float*)(r + 0x88) == 0.f && *(float*)(r + 0x8C) == 0.f); }
    { uint8_t* r = Record(501); *(float*)(r + 0x88) = 0.f; ApFxSetup(r); CHECK(!g_setup_fades && !Cb(0)); }
    { uint8_t* r = Record(500); *(float*)(r + 0x88) = 0.f; g_mod_on = 0; ApFxSetup(r); g_mod_on = 1; CHECK(!g_setup_fades && !Cb(0)); }
    { uint8_t* r = Record(500); g_fx_color = 0; ApFxSetup(r); g_fx_color = 1; CHECK(Cb(0) == (void*)GameFade); }  // colour off: the game's own effect
    // whose effect: the player's weapon in every form, not another character, not another character's weapon
    static uint8_t foe[0x400], weapon[0x300], ctl[0x300], holder[0x700];
    #define OWNED(w) ({ uint8_t* r = Record(500); P(r + 8, (w)); ApFxSetup(r); Cb(0) == (void*)ApFxPaint; })
    CHECK(!OWNED(foe) && !OWNED((void*)0));
    weapon[0] = 0x14; P(weapon + 0x260, me); CHECK(OWNED(weapon));
    P(weapon + 0x260, foe); CHECK(!OWNED(weapon));
    ctl[0] = 3; P(ctl + 0x1E0, me); CHECK(OWNED(ctl)); P(weapon + 0x260, ctl); CHECK(OWNED(weapon));
    weapon[0] = 2; P(weapon + 0x240, holder); P(holder + 0x690, me); CHECK(OWNED(weapon)); P(holder + 0x690, foe); CHECK(!OWNED(weapon));
    // an object that leads to nobody: only while the player's gauge is full
    weapon[0] = 5; CHECK(!OWNED(weapon)); ((float*)(st + 0x20))[1] = 1000.f; CHECK(!OWNED(weapon)); ((float*)(st + 0x20))[0] = 1000.f; CHECK(OWNED(weapon) && !OWNED(foe));
    // an unknown effect of the same group keeps its colour and is said once
    const int before = g_lines; ApFxSetup(Record(11822)); CHECK(Cb(0) == (void*)GameFade); ApFxSetup(Record(11822)); ApFxTick(9); ApFxTick(10); CHECK(g_lines == before + 1);
    // effects that also exist without AP: ours while the player's AP is on, never another one's, and the painter stops with AP
    #define TRAIL(id, w) ({ uint8_t* r = Record(id); P(r + 8, (w)); ApFxSetup(r); Cb(0); })
    g_fx_color = (LONG)ColorPack(0, 100, 100);
    CHECK(TRAIL(10060, me) == (void*)GameFade && TRAIL(11822, me) == (void*)GameFade);
    g_ap_on = 1; ApFxTick(20); CHECK((uint64_t)g_fx_ap == g_me);
    CHECK(TRAIL(10243, me) == (void*)ApFxPaintAp && TRAIL(11822, me) == (void*)ApFxPaintAp && TRAIL(500, me) == (void*)ApFxPaint);
    CHECK(TRAIL(10060, foe) == (void*)GameFade && TRAIL(1200, me) == (void*)GameFade && TRAIL(1000, me) == (void*)GameFade && TRAIL(1850, me) == (void*)GameFade);
    TRAIL(10140, me); memset(p, 0, sizeof p); p[0x30] = 200; ApFxPaintAp(g_leaf[0], p); CHECK(p[0x30] == 0 && p[0x32] == 200);
    g_ap_on = 0; ApFxTick(21); p[0x30] = 200; p[0x32] = 0; ApFxPaintAp(g_leaf[0], p); CHECK(p[0x30] == 200 && p[0x32] == 0 && p[0x33] == 9);
    // a glow that already runs: ended once through the game's own function, only for the player's own AP object
    g_fx_glowStop = Stop; ApFxGlowAgain(); CHECK(!g_stopped); P(st + 0x20 - 0x10 + 0x28, me); ApFxGlowAgain(); CHECK(g_stopped == st + 0x10);
    g_me = 0; g_stopped = 0; ApFxGlowAgain(); CHECK(!g_stopped); CHECK(!OWNED(me) && !OWNED(weapon));  // no player (loading)
    // the HUD: only quads whose node is, or lies below, a part that LIGHTS UP in the game's own full / AP animations of group 8, only while the
    // gauge is full or AP is on.  The display is far larger than 32 parts and is drawn by four kinds of writer (the first version: 0 matches).
    static uint8_t w[0x800], other[0x200], gauge[0x200], root[0x200], mid[0x200], leaf[0x200], alien[0x200], still[0x200], lamp[0x200], pic[0x100], many[40][0x200], ent[0x30], quad[0xB0];
    static uint8_t wr1[0x80], wr2[0x80], wr3[0x80], wr4[0x80], wr5[0x80], wr6[0x80], code[6][0x140], full[0x100], start[0x100], idle[0x100], part[0x100], part2[0x100];
    static void* vt[6][1]; static uint64_t po, pg, map[4], anims[0x22], parts[1], parts2[1], nodes[44], nodes2[1]; static Curve cv[4]; static uint8_t ch[4][16];
    po = (uint64_t)other; pg = (uint64_t)gauge; map[3] = (uint64_t)&po; map[0] = (uint64_t)&pg;   // first = 3: wraps
    P(w + 0x140 + 0x1D0, map); I(w + 0x140 + 0x1D8, 4); I(w + 0x140 + 0x1E0, 3); I(w + 0x140 + 0x1E8, 2); I(other + 0x138, 13); I(gauge + 0x138, 8);
    P(gauge + 0x80, anims); P(gauge + 0x88, anims + 0x22); anims[0x15] = (uint64_t)full; anims[0x20] = (uint64_t)start; anims[0xF] = (uint64_t)idle;
    List(full + 0x50, parts, 1); List(start + 0x50, parts2, 1); List(idle + 0x50, parts, 1); parts[0] = (uint64_t)part; parts2[0] = (uint64_t)part2;
    F(full + 0x3C, 100); F(full + 0x40, 130); F(start + 0x3C, 200); F(start + 0x40, 230); F(idle + 0x40, 50);
    nodes[0] = (uint64_t)root; nodes[1] = (uint64_t)still;
    for (int k = 0; k < 40; ++k) { nodes[2 + k] = (uint64_t)many[k]; P(many[k] + 0xD0, root); Channel(many[k], ch[0], &cv[0], 1); }   // 40 parts that only move
    nodes[42] = (uint64_t)mid; nodes[43] = (uint64_t)lamp; List(part + 0x48, nodes, 44); List(part2 + 0x48, nodes2, 1); nodes2[0] = (uint64_t)lamp;
    P(leaf + 0xD0, mid); P(mid + 0xD0, root); P(still + 0xD0, root); P(lamp + 0xD0, root); P(alien + 0xD0, root);
    Keys(&cv[0], 100, 0, 130, 1); Keys(&cv[1], 100, 0, 130, 1); Keys(&cv[2], 0, 0, 100, 1); Keys(&cv[3], 200, 0, 230, 1);
    Channel(root, ch[1], &cv[1], 0x1A); Channel(mid, ch[1], &cv[1], 0x1A); Channel(still, ch[2], &cv[2], 0x1A); Channel(lamp, ch[3], &cv[3], 0x36);
    ApHudSet* hs = &g_hud_set[0]; g_hud_cur = 0;
    CHECK(ApHudLookup((uint64_t)w, 0x140, hs) == 2 && ApHudHas(hs, (uint64_t)mid) && ApHudHas(hs, (uint64_t)lamp));   // lit at full, shown at AP start
    CHECK(!ApHudHas(hs, (uint64_t)root) && !ApHudHas(hs, (uint64_t)still) && !ApHudHas(hs, (uint64_t)many[39]) && hs->anims == 2);  // still: lights up only in the idle animation
    memcpy(code[0] + 0x64, "\xF6\x46\x38\x01", 4); memcpy(code[1] + 0xD4, "\xF6\x46\x78\x01", 4);
    memcpy(code[3] + 0x44, "\xBF\x0C\0\0\0", 5); memcpy(code[3] + 0x73, "\xF6\x46\x18\x01", 4);                // 46D9AC
    memcpy(code[4] + 0x1F, "\xBF\x0C\0\0\0", 5); memcpy(code[4] + 0xAE, "\x41\xF6\x45\x18\x01", 5);            // 46E688
    memcpy(code[5] + 0x54, "\x41\xF6\x45\x18\x01", 5);                                                      // 343377C: no node
    for (int k = 0; k < 6; ++k) vt[k][0] = code[k];
    P(wr1, vt[0]); P(wr1 + 0x28, leaf); P(wr2, vt[1]); P(wr2 + 0x68, mid); P(wr3, vt[2]); P(wr3 + 0x28, leaf);
    P(wr4, vt[3]); P(wr4 + 8, pic); P(pic + 0x78, lamp); P(wr5, vt[4]); P(wr5 + 8, leaf); P(wr6, vt[5]); P(wr6 + 8, leaf);
    #define DRAW(x) (P(ent + 0x18, (x)), quad[0x24] = 10, quad[0x25] = 200, quad[0x26] = 0, quad[0x27] = 77, ApHudQuad(0, quad, (uint64_t)ent, 0))
    g_fx_color = (LONG)ColorPack(0, 100, 100); g_fx_log = 0; g_hud_state = 1;
    CHECK(DRAW(wr1) && quad[0x24] == 200 && quad[0x25] == 0 && quad[0x27] == 77 && DRAW(wr2));
    CHECK(DRAW(wr4) && quad[0x24] == 200); CHECK(DRAW(wr5) && quad[0x24] == 200); CHECK(!DRAW(wr6) && quad[0x24] == 10);
    P(pic + 0x78, still); CHECK(!DRAW(wr4) && quad[0x24] == 10); P(wr5 + 8, root); CHECK(!DRAW(wr5));   // the rest of the display keeps its look
    CHECK(!DRAW(wr3) && quad[0x24] == 10 && !DRAW(0)); P(wr1 + 0x28, alien); CHECK(!DRAW(wr1) && quad[0x24] == 10); P(wr1 + 0x28, leaf);
    g_hud_state = 0; CHECK(!DRAW(wr1) && quad[0x24] == 10); g_hud_state = 2; CHECK(DRAW(wr1)); g_fx_color = 0; CHECK(!DRAW(wr1)); g_rb_color = (LONG)ColorPack(120, 100, 100); CHECK(DRAW(wr1) && !quad[0x24] && quad[0x25] && !quad[0x26]); g_rb_color = 0; CHECK(!DRAW(wr1));
    Keys(&cv[1], 100, 1, 130, 1); Keys(&cv[3], 200, 1, 230, 1); CHECK(ApHudLookup((uint64_t)w, 0x140, hs) == 43 && !ApHudHas(hs, (uint64_t)root));   // no light change: all their parts
    // the gauge fills: what grows with it (only itself), what lights up in 11, and a running picture; what only moves in 11 keeps its look
    Keys(&cv[1], 100, 0, 130, 1); Keys(&cv[3], 200, 0, 230, 1);
    { static uint8_t fill[0x100], loop[0x100], pf[0x100], pl2[0x100], bar[0x200], icon[0x200], run[0x200], frame[0x200], under[0x200]; static uint64_t f1[1], f2[1], nf[1], nl2[3]; static Curve cf[2]; static uint8_t cc[4][16];
      Keys(&cf[0], 0, 0, 60, 1); Keys(&cf[1], 60, 0, 90, 1); P(bar + 0xD0, root); P(icon + 0xD0, root); P(run + 0xD0, root); P(frame + 0xD0, root); P(under + 0xD0, bar);
      List(fill + 0x50, f1, 1); f1[0] = (uint64_t)pf; List(pf + 0x48, nf, 1); nf[0] = (uint64_t)bar; F(fill + 0x40, 60); Channel(bar, cc[0], &cf[0], 3); anims[0x10] = (uint64_t)fill;
      List(loop + 0x50, f2, 1); f2[0] = (uint64_t)pl2; List(pl2 + 0x48, nl2, 3); nl2[0] = (uint64_t)icon; nl2[1] = (uint64_t)run; nl2[2] = (uint64_t)frame; F(loop + 0x3C, 60); F(loop + 0x40, 90);
      Channel(icon, cc[1], &cf[1], 0xD); Channel(run, cc[2], &cf[1], 0x30); Channel(frame, cc[3], &cf[1], 3); anims[0x11] = (uint64_t)loop;
      CHECK(ApHudLookup((uint64_t)w, 0x140, hs) == 5 && ApHudHas(hs, (uint64_t)bar) == 2 && ApHudHas(hs, (uint64_t)icon) == 1 && ApHudHas(hs, (uint64_t)run) == 2 && !ApHudHas(hs, (uint64_t)frame) && ApHudHas(hs, (uint64_t)mid) == 1 && !ApHudHas(hs, (uint64_t)many[3]));
      g_fx_color = (LONG)ColorPack(0, 100, 100); g_hud_state = 3; P(wr1 + 0x28, bar); CHECK(DRAW(wr1)); P(wr1 + 0x28, under); CHECK(!DRAW(wr1)); P(wr1 + 0x28, icon); CHECK(DRAW(wr1)); g_hud_state = 0; CHECK(!DRAW(wr1));
      static uint64_t none; const uintptr_t b0 = B; B = (uintptr_t)&none; g_hud_bound = 1; const uint64_t c = (uint64_t)me;  // from the first gain until a moment after it is empty
      ApHudTick(c, 0, 0, 5000); CHECK(!g_hud_state); ApHudTick(c, 0, 1, 5010); CHECK(g_hud_state == 3); ApHudTick(c, 1, 1, 5020); CHECK(g_hud_state == 1);
      ApHudTick(c, 0, 0, 6000); CHECK(g_hud_state == 4); ApHudTick(c, 0, 0, 6600); CHECK(!g_hud_state); ApHudTick(0, 0, 1, 6610); CHECK(!g_hud_state);
      // the rainbow (rank S) goes on when the gauge runs empty: the stance icon keeps its colour as long as the blade and the slashes have theirs
      {   const LONG row = g_fx_color; const uint32_t green = ColorPack(120, 100, 100); g_fx_log = 0; P(wr1 + 0x28, icon);
          #define ICON(t, filled) (ApHudTick(c, 0, (filled), (t)), g_hud_cur = 0, hs = &g_hud_set[0], hs->n || ApHudPut(hs, (uint64_t)icon, 0), g_hud_gate = 1, ApHudWant(0) == N3CB_WALK_HUD && DRAW(wr1))
          for (int own = 0; own < 2; ++own) {
              g_fx_color = own ? row : 0; g_rb_color = (LONG)green; const DWORD t = 20000 + 20000 * (DWORD)own;
              CHECK(ICON(t, 1) && ICON(t + 10, 0) && ICON(t + 1600, 0) && g_hud_state == 5 && !quad[0x24] && quad[0x25] && !quad[0x26] && ICON(t + 9000, 0));
              g_rb_color = 0; CHECK(!ICON(t + 9010, 0) && !g_hud_state);  // S is over: the game's own look, with a row of the player's as before
              CHECK(ICON(t + 9020, 1) == own); }
          g_rb_color = (LONG)green; CHECK(ICON(70000, 0)); g_mod_on = 0; CHECK(!ApHudWant(0)); g_mod_on = 1; ApHudTick(0, 0, 0, 70010); CHECK(!g_hud_state);  // mod off; loading
          g_rb_color = 0; g_fx_color = row; g_hud_gate = 0; }
      // run144: the white icon is drawn by a part of its own, which only the stance's animations (1 / 3 / 5, 2 / 4 / 6) light: the one of the stance in use takes the colour, the dimmed ones do not
      {   typedef struct { uint8_t head[0x48]; float key[3][9], pad; } Curve3;
          static uint8_t st[7][0x100], sp[0x100], ic[5][0x200], below[0x200], cs[5][16]; static uint64_t s1[1], sn[5], mgr[11]; static Curve3 k3[5];
          static const float V[5][3] = {{1, .4f, .4f}, {.4f, 1, .4f}, {.4f, .4f, 1}, {.7f, .7f, .7f}, {1, 1, 0}}; static const int W[5] = {0x13, 0x13, 0x13, 0x13, 3};   // three icons, the ring, a part that only moves
          for (int i = 0; i < 5; ++i) {
              for (int j = 0; j < 3; ++j) { k3[i].key[j][0] = 110.f + 10.f * (float)j; k3[i].key[j][5] = k3[i].key[j][6] = V[i][j]; }
              List(k3[i].head + 0x10, k3[i].key, 3); P(ic[i] + 0xD0, root); List(ic[i] + 0x50, cs[i], 1); P(cs[i], &k3[i]); I(cs[i] + 12, W[i]); sn[i] = (uint64_t)ic[i]; }
          P(below + 0xD0, ic[2]); s1[0] = (uint64_t)sp; List(sp + 0x48, sn, 5);
          for (int a = 1; a <= 6; ++a) { List(st[a] + 0x50, s1, 1); const float end = 110.f + 10.f * (float)((a - 1) / 2); F(st[a] + 0x3C, end - 10); F(st[a] + 0x40, end); anims[a] = (uint64_t)st[a]; }
          none = (uint64_t)mgr; mgr[10] = (uint64_t)w; g_hud_layout = 0x140; g_hud_stanceAt = 0x3C0; g_fx_color = 0;
          #define DRAWN(part) (P(wr1 + 0x28, (part)), ApHudWant(0) == N3CB_WALK_HUD && DRAW(wr1) && !quad[0x24] && quad[0x25])
          for (int s = 0; s < 3; ++s) {
              I(w + 0x3C0, s); g_rb_color = (LONG)ColorPack(120, 100, 100); ApHudTick(c, 0, 0, 80000 + (DWORD)s); CHECK(g_hud_state == 5);
              for (int i = 0; i < 5; ++i) CHECK(DRAWN(ic[i]) == (i == s));
              CHECK(!DRAWN(below) && !DRAWN(root)); }  // the icon's own picture only
          ApHudTick(c, 0, 1, 80010); CHECK(DRAWN(ic[2])); I(w + 0x3C0, 3); ApHudTick(c, 0, 0, 90000); CHECK(!DRAWN(ic[0]) && !DRAWN(ic[1]) && !DRAWN(ic[2]));      // the gauge fills: still; no samurai stance
          I(w + 0x3C0, 1); ApHudTick(c, 0, 0, 90010); CHECK(DRAWN(ic[1])); g_fx_color = (LONG)ColorPack(0, 100, 100); g_rb_color = 0; ApHudTick(c, 0, 1, 90020); CHECK(!DRAWN(ic[1]));      // rank S is over: white, also with a colour of the player's
          g_rb_color = (LONG)ColorPack(120, 100, 100); g_hud_stanceAt = 0; ApHudTick(c, 0, 0, 99000); CHECK(!DRAWN(ic[1])); g_hud_stanceAt = 0x3C0;                 // not found on this version
          anims[1] = anims[5] = 0; k3[1].key[0][5] = k3[1].key[0][6] = 0; ApHudTick(c, 0, 0, 99010); CHECK(DRAWN(ic[1]) && !DRAWN(ic[3]));                             // even family gone for one: compared with what is left
          // run148 at rank S, the parts of its log (the last five digits are the game's own addresses): each icon is a bright and a dimmed part, both white, and an animation shows
          // one of the two. High tinted the dimmed ones too; mid stayed white with a green low, because the two sets have the same sum of addresses.
          {   typedef struct { uint8_t head[0x48]; float key[4][9]; } Curve4;
              enum { DIM_LOW = 0xF170, LOW = 0xF430, DIM_MID = 0x12A30, MID = 0x12CF0, DIM_HIGH = 0x16510, HIGH = 0x167D0, FLASH = 0x16020, FOURTH = 0x19DB0 };
              static const uint32_t A[8] = {DIM_LOW, LOW, DIM_MID, MID, DIM_HIGH, HIGH, FLASH, FOURTH}; static const uint8_t SHOWN[8][3] = {{1, 1, 0}, {0, 0, 1}, {1, 0, 1}, {0, 1, 0}, {0, 1, 1}, {1, 0, 0}, {0, 0, 0}, {1, 1, 1}};
              static Curve4 k4[8]; static uint64_t s8[8]; static uint8_t c8[8][16]; static const int BRIGHT[3] = {HIGH, MID, LOW}, WHAT[3] = {0x36, 0xA, 0x13};
              uint8_t* const at = VirtualAlloc(0, 0x20000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); CHECK(at);  // on a 64 KB border as there
              CHECK(DIM_MID + HIGH == MID + DIM_HIGH);
              List(sp + 0x48, s8, 8);
              for (int a = 1; a <= 6; ++a) { static const float END[3] = {110, 120, 128}; F(st[a] + 0x3C, END[(a - 1) / 2] - 8); F(st[a] + 0x40, END[(a - 1) / 2]); anims[a] = (uint64_t)st[a]; }
              for (int way = 0; at && way < 3; ++way) {  // shown or not, its alpha, its light colour's alpha
                  for (int i = 0; i < 8; ++i) {
                      static const float T[4] = {110, 120, 125, 132};  // low's animation ends between two keys: the value holds, the key at 132 is another animation's
                      uint8_t* node = at + A[i]; s8[i] = (uint64_t)node; P(node + 0xD0, root); List(node + 0x50, c8[i], 1); P(c8[i], &k4[i]); I(c8[i] + 12, WHAT[way]); List(k4[i].head + 0x10, k4[i].key, 4);
                      for (int j = 0; j < 4; ++j) { k4[i].key[j][0] = T[j]; k4[i].key[j][5] = k4[i].key[j][6] = j < 3 ? (float)SHOWN[i][j] : 1.f; I((uint8_t*)&k4[i].key[j][7], 1); } }
                  static const int ORDER[7] = {0, 1, 0, 2, 1, 2, 0};  // every change of stance, high to mid first
                  g_rb_color = (LONG)ColorPack(120, 100, 100); g_fx_color = 0;
                  for (int k = 0; k < 7; ++k) {
                      I(w + 0x3C0, ORDER[k]); ApHudTick(c, 0, 0, 120000 + (DWORD)k); CHECK(g_hud_state == 5);
                      for (int i = 0; i < 8; ++i) if (DRAWN(at + A[i]) != ((int)A[i] == BRIGHT[ORDER[k]])) { ++g_bad; printf("FAIL run148: way %d stance %d part %X\n", way, ORDER[k], A[i]); } }
                  g_rb_color = 0; g_fx_color = (LONG)ColorPack(0, 100, 100);  // below S, the gauge filling or empty, with a colour of the player's: all white and grey
                  for (int k = 0; k < 6; ++k) { I(w + 0x3C0, k % 3); ApHudTick(c, 0, k > 2, 125000 + (DWORD)k); for (int i = 0; i < 8; ++i) CHECK(!DRAWN(at + A[i])); }
              }
              // the log for the next game start: every part of the display once per stance, also below S
              static const void* nv[32]; static uint8_t mat[16]; nv[0x68 / 8] = nv[0x78 / 8] = (void*)Mat; g_mat = mat; mat[6] = 255; static uint8_t xf[0x40];
              for (int i = 0; at && i < 8; ++i) { P(at + A[i], nv); P(at + A[i] + 0xE8, xf); }
              g_fx_log = 1; g_hud_top = (uint64_t)root; g_hud_stance = 1; g_hud_stanceMs = (LONG)GetTickCount() - 5000; const LONG faults = g_hud_faults; const int had = g_lines;
              for (int twice = 0; at && twice < 2; ++twice) for (int i = 0; i < 8; ++i) ApHudSayDrawn((uint64_t)(at + A[i]), quad, 0);
              CHECK(g_lines == had + 8 && g_hud_faults == faults && strstr(g_last, "alpha 255") && strstr(g_last, "shown 1") && strstr(g_last, "stance 1, NOT coloured: part"));
              ApHudSayStances((uint64_t)gauge); CHECK(g_lines > had + 8 + 6 && strstr(g_last, "stance 2 (animation 6): 1 icon parts")); g_fx_log = 0; g_hud_top = 0; g_hud_stance = -1;
              if (at) VirtualFree(at, 0, MEM_RELEASE); }
          for (int a = 1; a <= 6; ++a) anims[a] = 0;
          none = 0; g_rb_color = 0; g_fx_color = (LONG)ColorPack(0, 100, 100); g_hud_gate = 0; }
      B = b0; g_hud_bound = 2; g_hud_cur = 0; hs = &g_hud_set[0]; g_hud_state = 1; g_fx_color = 0; }
    anims[0x10] = anims[0x11] = 0;
    P(gauge + 0x88, anims + 0x10); CHECK(!ApHudLookup((uint64_t)w, 0x140, hs));                          // fewer animations than we ask for
    ApHudPut(hs, (uint64_t)mid, 0);
    g_hud_gate = 1; CHECK(!ApHudWant(0)); g_fx_color = 1; CHECK(ApHudWant(0) == N3CB_WALK_HUD); g_hud_state = 0; CHECK(!ApHudWant(0)); g_hud_state = 1; g_mod_on = 0; CHECK(!ApHudWant(0)); g_mod_on = 1;
    // the Ki Pulse log: the game's own pulse effect or the timer opens a window, the starts before and after it are in it, another one's pulse is not
    static uint8_t body[0x200]; g_me = (uint64_t)me; P(me + 0x3A0, body); g_fx_gauge = 0; g_fx_color = 0; g_fx_log = 1; g_kpl_seen = g_fx_head;
    { uint8_t* r = Record(10510); P(r + 8, foe); ApFxSetup(r); } KplTick(GetTickCount()); CHECK(!g_kpl.n);
    ApFxSetup(Record(501)); ApFxSetup(Record(10510));
    KplTick(GetTickCount()); CHECK(g_kpl.on && g_kpl.n == 1 && g_kpl.lines >= 3);
    ApFxSetup(Record(501)); { const int had = g_kpl.lines; KplTick(GetTickCount()); CHECK(g_kpl.lines == had + 1); }
    KplTick(g_kpl.until + 1); CHECK(!g_kpl.on);
    #define SAMPLE(t, k) (*(float*)(body + 0x10C) = (t), *(float*)(body + 0xAC) = (k), KplTick(g_kpl.until + 2000))
    SAMPLE(15.f, 100.f); SAMPLE(14.f, 100.f); CHECK(g_kpl.n == 1); SAMPLE(-1.f, 130.f); CHECK(g_kpl.n == 2 && g_kpl.on);  // closed early, Ki up
    g_fx_log = 0; P(me + 0x3A0, st); g_fx_gauge = 0x20;
    // the Ki Pulse colours: each only with its own switch, only the player's, 10490 and the second 10500 go with the pulse they follow
    #define PULSE(id, w) TRAIL(id, w)
    g_fx_color = 0; g_ap_on = 0; ApFxTick(30); g_kpc_perfectSeen = 0; CHECK(PULSE(10500, me) == (void*)GameFade && PULSE(10510, me) == (void*)GameFade); g_kpc_perfectSeen = 0;
    g_kpc_color[0] = (LONG)ColorPack(120, 100, 100);
    CHECK(PULSE(10500, me) == (void*)KpcPaintNormal && PULSE(10490, me) == (void*)KpcPaintNormal && PULSE(65300, me) == (void*)KpcPaintNormal && PULSE(10510, me) == (void*)GameFade);
    CHECK(PULSE(10500, me) == (void*)GameFade);  // right after a perfect one, and that colour is off
    g_kpc_perfectAt -= 1000; CHECK(PULSE(10500, me) == (void*)KpcPaintNormal && PULSE(10500, foe) == (void*)GameFade && PULSE(501, me) == (void*)GameFade);
    g_kpc_color[1] = (LONG)ColorPack(0, 100, 100); PULSE(10510, foe); CHECK(PULSE(10500, me) == (void*)KpcPaintNormal);  // another one's perfect pulse does not count
    CHECK(PULSE(10510, me) == (void*)KpcPaintPerfect && PULSE(10490, me) == (void*)KpcPaintPerfect && PULSE(10500, me) == (void*)KpcPaintPerfect && PULSE(65300, me) == (void*)KpcPaintNormal);
    PULSE(10510, me); memset(p, 0, sizeof p); p[0x30] = 200; ((void (*)(uint8_t*, uint8_t*))Cb(0))(g_leaf[0], p); CHECK(p[0x30] == 0 && p[0x32] == 200 && p[0x33] == 9 && g_kpc_painted[1] == 1);
    // groups outside of a list: the CPU one gets the painter through the type's own function and no fade of the game, the card one a new sample
    g_loose = 1; ((void**)(void*)(table + 7 * 0x170))[0] = 0; memset(g_rp, 0, sizeof g_rp); g_kpc_perfectSeen = 0; PULSE(10500, me);
    CHECK(!g_switched && !*(void**)(g_cpu + 0x180) && g_smp[0x31] == 200 && g_smp[0x30] == 0 && g_rp[0].id == 10500 && g_rp[0].fresh && g_rp[0].s.missed == 2 && g_rp[0].s.missTypes == (1u << 7 | 1));   // unknown function: said, not called
    { uint8_t* fn = VirtualAlloc(0, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); static const uint8_t code[] = {0xF6, 0x41, 0x08, 0x10, 0x48, 0xB8}; memcpy(fn, code, 6); void* to = (void*)Switch; memcpy(fn + 6, &to, 8); fn[14] = 0xFF; fn[15] = 0xE0; P(table + 7 * 0x170, fn); }
    PULSE(10500, me); CHECK(g_switched == 1 && *(void**)(g_cpu + 0x180) == (void*)KpcPaintNormal && g_rp[0].s.missed == 1 && g_rp[0].s.each == 3 && g_rp[0].s.card == 1 && g_smp[0x33] == 200);
    memset(p, 0, sizeof p); p[0x30] = 200; ((void (*)(uint8_t*, uint8_t*))*(void**)(g_cpu + 0x180))(g_cpu, p); CHECK(p[0x31] == 200 && !p[0x30] && !p[0x33]);
    { const int had = g_lines; ApFxReportTick(); CHECK(g_lines == had + 1); PULSE(10500, me); ApFxReportTick(); CHECK(g_lines == had + 1); }   // one line, once
    PULSE(10500, foe); CHECK(!*(void**)(g_cpu + 0x180) && g_smp[0x30] == 200); { const LONG had = g_kpc_color[0]; g_kpc_color[0] = 0; PULSE(10500, me); CHECK(!*(void**)(g_cpu + 0x180) && g_smp[0x30] == 200); g_kpc_color[0] = had; }
    g_loose = 0; g_kpc_perfectSeen = 0; PULSE(10510, me);
    I(g_leaf[0] + 4, 1); p[0x30] = 200; p[0x32] = 0; KpcPaintPerfect(g_leaf[0], p); CHECK(p[0x30] == 0 && p[0x32] == 200);  // particle type 1, only the perfect pulse has it
    g_kpc_color[1] = 0; p[0x30] = 200; p[0x32] = 0; KpcPaintPerfect(g_leaf[0], p); CHECK(p[0x30] == 200 && p[0x32] == 0);  // turned off while it runs
    g_kpc_color[1] = 1; CHECK(TRAIL(10060, me) == (void*)GameFade);
    { uint8_t* r = Record(65300); *(float*)(r + 0x88) = 0.f; ApFxSetup(r); CHECK(g_setup_fades && Cb(0) == (void*)KpcPaintNormal && *(float*)(r + 0x8C) == 0.f); }
    g_fx_color = (LONG)ColorPack(0, 100, 100); g_ap_on = 1; ApFxTick(31); CHECK(PULSE(65300, me) == (void*)ApFxPaintAp); g_kpc_perfectSeen = 0; CHECK(PULSE(10500, me) == (void*)KpcPaintNormal);
    g_fx_color = 0; CHECK(PULSE(65300, me) == (void*)KpcPaintNormal);  // the AP colour is off: the cue is the pulse's
    // the shockwave: the row wins over FxIds, without the row FxIds works as before; nobody else's, no neighbour ids
    {   const LONG c0 = g_fx_color, n0 = g_fx_nids; g_fx_color = (LONG)ColorPack(0, 100, 100); g_fx_ids[g_fx_nids] = 601; g_fx_nids = n0 + 1;
        CHECK(PULSE(601, me) == (void*)ApFxPaint && PULSE(602, me) == (void*)GameFade);
        g_kpc_color[KPC_WAVE] = (LONG)ColorPack(275, 85, 100);
        for (uint32_t i = 600; i <= 605; ++i) CHECK(PULSE(i, me) == (void*)KpcPaintWave && PULSE(i, foe) == (void*)GameFade);
        CHECK(PULSE(615, me) == (void*)GameFade && PULSE(599, me) == (void*)GameFade); g_fx_color = 0; CHECK(PULSE(601, me) == (void*)KpcPaintWave);
        g_kpc_color[KPC_WAVE] = 0; g_fx_nids = n0; g_fx_color = c0; }
    g_kpc_color[0] = g_kpc_color[1] = 0; g_ap_on = 0; ApFxTick(32);
    // the settings: two sections, both off without them
    { char tp[MAX_PATH]; GetTempPathA(sizeof tp, tp); GetTempFileNameA(tp, "kpc", 0, g_cc_ini); g_fx_state = 1;
      KpcLoad(g_cc_ini, 1); CHECK(!KpcWant(g_cc_ini) && !KpcOn());
      WritePrivateProfileStringA("KiPulse", "Preset", "4", g_cc_ini);  // only the Ki Pulse colour picked: the perfect one takes it too
       KpcLoad(g_cc_ini, 0); CHECK((uint32_t)g_kpc_color[0] == ColorPack(120, 85, 100) && g_kpc_color[1] == g_kpc_color[0]);
       WritePrivateProfileStringA("PerfectKiPulse", "Color", "1", g_cc_ini); KpcLoad(g_cc_ini, 0); CHECK(g_kpc_color[0] && !g_kpc_color[1]);  // its own Off
       WritePrivateProfileStringA("PerfectKiPulse", "Color", "11", g_cc_ini); KpcLoad(g_cc_ini, 0); CHECK((uint32_t)g_kpc_color[1] == ColorPack(45, 80, 100));  // its own sliders
       WritePrivateProfileStringA("KiPulse", "Preset", "0", g_cc_ini); WritePrivateProfileStringA("PerfectKiPulse", "Color", "0", g_cc_ini); KpcLoad(g_cc_ini, 0); CHECK(!KpcOn());
       WritePrivateProfileStringA("PerfectKiPulse", "Color", "2", g_cc_ini);
      KpcLoad(g_cc_ini, 0); CHECK(KpcWant(g_cc_ini) && !g_kpc_color[0] && (uint32_t)g_kpc_color[1] == ColorPack(0, 100, 100) && g_preview == ColorPack(0, 100, 100));
      WritePrivateProfileStringA("KiPulse", "On", "1", g_cc_ini); WritePrivateProfileStringA("KiPulse", "Hue", "120", g_cc_ini); KpcLoad(g_cc_ini, 0); CHECK(!g_kpc_color[0]);  // On= says nothing
      WritePrivateProfileStringA("KiPulse", "Preset", "10", g_cc_ini);
      KpcLoad(g_cc_ini, 0); CHECK((uint32_t)g_kpc_color[0] == ColorPack(120, 80, 100)); WritePrivateProfileStringA("Shockwave", "Preset", "7", g_cc_ini); KpcLoad(g_cc_ini, 0); CHECK((uint32_t)g_kpc_color[KPC_WAVE] == ColorPack(275, 85, 100)); g_fx_state = 2; KpcLoad(g_cc_ini, 0); CHECK(!KpcOn());
      // a number that is no choice: the game's own colour. The rainbow of rank S goes over every row
      g_fx_state = 1; WritePrivateProfileStringA("KiPulse", "Preset", "12", g_cc_ini); WritePrivateProfileStringA("PerfectKiPulse", "Color", "0", g_cc_ini); KpcLoad(g_cc_ini, 0);
      CHECK(!KpcC(0) && !KpcC(1) && KpcC(KPC_WAVE) == ColorPack(275, 85, 100));
      { const LONG r = g_rb_color; g_rb_color = (LONG)ColorPack(120, 100, 100); CHECK(KpcC(0) == ColorPack(120, 100, 100)); g_rb_color = r; }
      DeleteFileA(g_cc_ini); g_cc_ini[0] = 0; g_fx_state = 0; }
    g_fx_color = 0; g_hud_bound = 0; g_asked = 0; ApHudTick((uint64_t)me, 1, 0, 1); CHECK(!g_hud_bound && !g_asked && !g_hud_gate && !g_hud_state);  // off: nobody asks the Combat tool
    // the log says which groups the game never hands to a painter (no colour step) and which parts of an effect are no particles
    {   uint8_t *r = Record(777), *it = New(0x100), *items = *(uint8_t**)(*(uint8_t**)(*(uint8_t**)(*(uint8_t**)r + 0x28) + 0xA0) + 0x148);
        P(items + 8, it); P(it, (void*)0x1234560ull); I(it + 0x80, 2); I(*(uint8_t**)(*(uint8_t**)(*(uint8_t**)r + 0x28) + 0xA0) + 0x150, 2);
        I(g_leaf[0] + 0x204, 0x10); I(g_leaf[2] + 0x200, 0x10); g_me = (uint64_t)me; P(r + 8, me); g_fx_log = 1; const LONG at = g_fx_head; ApFxSetup(r);
        const ApFxStart* e = &g_fx_ring[at % APFX_RING];
        CHECK(g_fx_head == at + 1 && e->groups == 4 && e->still == 3 && e->solid == 1 && e->solidType == 2 && e->solidClass == 0x1234560);
        g_fx_calls[0] = 0; ApFxTint(g_leaf[0], p); CHECK(g_fx_calls[0] == 1); g_fx_log = 0; }
    // the weapon log: a value that differs only during AP is named with its way, one that just keeps moving is counted, a bad address is no fault
    static uint8_t chr[0xB000], wobj[0x400], model[0x400], mat[0x400], extra[0x100]; DWORD now = 1000; g_fx_log = 1; g_lines = 0; g_wl_me = 0;
    P(chr + 0xA00 + 0x20 + 0x340 + 0x10, wobj); P(wobj + 0x40, model); P(model + 0x128, mat); P(model + 0x130, (void*)0x123456789000ull); F(mat + 0x20, 1.f);
    #define FRAMES(n, full, ap) for (int k = 0; k < (n); ++k) ApWlTick((uint64_t)chr, full, ap, now += 16)
    FRAMES(100, 0, 0); CHECK(!g_wl_step && !g_lines); FRAMES(60, 1, 0); CHECK(g_wl_step == 2 && g_lines == 1);
    F(mat + 0x20, 5.f); F(mat + 0x40, 7.f); P(mat + 0x80, extra); FRAMES(100, 1, 1); CHECK(g_wl_step == 4);
    F(mat + 0x20, 1.f); F(mat + 0x40, 8.f); P(mat + 0x80, 0); g_lines = 0; FRAMES(100, 0, 0);
    CHECK(!g_wl_step && g_wl_back == 1 && g_wl_moved == 1 && g_lines == 3);   // the value, the new object, "done"
    char way[160]; ApWlName((int)g_wl_n - 1, way, sizeof way); CHECK(strstr(way, "slot 1 > +40 > +1") != 0);
    FRAMES(20, 1, 0); FRAMES(3, 1, 1); g_fx_log = 0;
    // the glow of the weapon itself: only a record with the game's AP glow id, only the player's weapons, the game's colour kept and put back
    static uint8_t pl[0xB000], held[0x400], away[0x400], mx[0x200], my[0x200], fx[0x200], fobj[0x400]; uint8_t *rx = mx + 0xA0, *ry = my + 0xA0, *rf = fx + 0xA0;
    static const float lit[3] = {1.5f, 1.8f, 2.55f}; const uint32_t red = ColorPack(0, 100, 100), blue = ColorPack(240, 100, 100); float* hi = (float*)(rx + 0x30);
    #define LIGHT(r, id) (memset(r, 0, 0x50), I(r, id), memcpy((r) + 0x30, lit, 12), (r)[0x40] = 1)
    #define GAME(r) (!memcmp((r) + 0x30, lit, 12))
    P(held + 0x20, mx); P(away + 0x20, my); P(fobj + 0x20, fx); P(pl + 0xA20 + 6 * 0x340 + 0x10, held); P(pl + 0xA20 + 7 * 0x340 + 0x10, away);
    const uint64_t pc = (uint64_t)pl; LIGHT(rx, 0xED39); LIGHT(ry, 0x1229); LIGHT(rf, 0xED39);
    g_gl_bound = 0; g_lines = 0; ApGlowTick(pc, 0); CHECK(!g_gl_bound && !g_lines); ApGlowTick(pc, red); ApGlowTick(pc, red); CHECK(g_gl_bound == 2 && g_lines == 1 && GAME(rx));  // not found: one line
    g_gl_bound = 1; g_gl_id = 0xED39; g_gl_table = 0xA00; g_gl_rec = 0xA0;
    ApGlowTick(pc, 0); CHECK(GAME(rx)); ApGlowTick(pc, red); CHECK(hi[0] == 2.55f && hi[1] == 0.f && hi[2] == 0.f && GAME(ry) && GAME(rf) && *(float*)(rx + 0x20) == 0.f);
    ApGlowTick(pc, red); CHECK(hi[0] == 2.55f && hi[2] == 0.f); ApGlowTick(pc, blue); CHECK(hi[0] == 0.f && hi[2] == 2.55f);  // no second tint on the first
    ApGlowTick(pc, 0); CHECK(GAME(rx) && !g_gl[0].rec);                                    // turned off
    ApGlowTick(pc, red); LIGHT(rx, 0xED39); ApGlowTick(pc, red); CHECK(hi[0] == 2.55f && hi[1] == 0.f);  // AP again, filled anew
    P(pl + 0xA20 + 6 * 0x340 + 0x10, 0); ApGlowTick(pc, red); CHECK(GAME(rx));             // the weapon left the player
    P(pl + 0xA20 + 6 * 0x340 + 0x10, held); ApGlowTick(pc, red); ApGlowTick(0, red); CHECK(GAME(rx));    // no player (loading)
    ApGlowTick(pc, red); rx[0x41] = 1; hi[0] = 1.f; ApGlowTick(pc, blue); CHECK(hi[0] == 1.f && hi[2] == 0.f); ApGlowTick(pc, 0); CHECK(hi[0] == 1.f);  // fading out: as it is
    ApGlowTick(pc, red); memset(rx, 0, 0x50); ApGlowTick(pc, red); ApGlowTick(pc, 0); for (int i = 0; i < 0x50; ++i) CHECK(!rx[i]);  // AP over: nothing written
    P(pl + 0xA00 + 0x9F60, pl + 0x100); I(pl + 0xA00 + 0x9F6C, 1); P(pl + 0x100 + 0x340 + 0x10, away); LIGHT(ry, 0xED39); ApGlowTick(pc, red); CHECK(((float*)(ry + 0x30))[0] == 2.55f && !((float*)(ry + 0x30))[1]);  // the other place of the table
    ApGlowTick(pc, 0); g_gl_bound = 2;
    // the slash: every weapon's ids, only the player's, one row per mode; while AP is on the Arts colour goes first, in the middle of a slash too
    {   const LONG n0 = g_fx_nids; g_me = (uint64_t)me; g_fx_state = 1; g_fx_gauge = 0x20; g_fx_color = 0; g_ap_on = 0; g_fx_ap = 0; g_kpc_color[0] = g_kpc_color[1] = g_kpc_color[2] = 0; g_loose = 0;
        const uint32_t green = ColorPack(120, 100, 100), red = ColorPack(0, 100, 100), blue = ColorPack(240, 100, 100);
        #define SLASHED(q0) (I(g_leaf[0] + 4, 1), memset(p, 0, 0x40), p[0x30] = 200, (q0)(g_leaf[0], p), p[0x30] ? 'b' : p[0x31] ? 'g' : p[0x32] ? 'r' : '0')
        static const uint32_t yes[] = {10060, 10068, 10100, 10123, 10133, 10140, 10233, 10243, 10290, 10300, 10383, 10393, 10427, 11050, 11060, 11280, 11712, 11900, 11927, 100100, 100102, 100276}, no[] = {1000, 1010, 1850, 250, 10059, 10428, 10500, 11049, 11061, 11125, 11700, 11890, 11928, 80205, 100362};
        g_cc_mode = 0; CHECK(CcMode(g_me) == -1); g_kpc_color[KPC_SLASH] = (LONG)green; CHECK(PULSE(10060, me) == (void*)GameFade);  // mode not found: the game's
        g_cc_mode = 0x3C0; I(me + 0x3C0, 0); CHECK(CcMode(g_me) == CC_SAMURAI && CcMode(0) == -1 && KpcOn());
        for (int i = 0; i < (int)(sizeof yes / sizeof *yes); ++i) { g_at = 0; CHECK(PULSE(yes[i], me) == (void*)KpcPaintSamurai); CHECK(PULSE(yes[i], foe) == (void*)GameFade); }
        for (int i = 0; i < (int)(sizeof no / sizeof *no); ++i) { g_at = 0; CHECK(PULSE(no[i], me) == (void*)GameFade); }
        I(me + 0x3C0, 1); CHECK(CcMode(g_me) == CC_NINJA && PULSE(10060, me) == (void*)GameFade);  // Ninja is off
        g_kpc_color[KPC_SLASH_NINJA] = (LONG)blue; CHECK(PULSE(10140, me) == (void*)KpcPaintNinja && PULSE(10060, me) == (void*)KpcPaintNinja && PULSE(10140, foe) == (void*)GameFade);
        g_kpc_color[KPC_SLASH] = 0; CHECK(KpcOn()); I(me + 0x3C0, 0); CHECK(PULSE(10060, me) == (void*)GameFade);
        I(me + 0x3C0, 7); CHECK(CcMode(g_me) == -1 && PULSE(10060, me) == (void*)GameFade); I(me + 0x3C0, 1); g_kpc_color[KPC_SLASH] = (LONG)green;
        CHECK(SLASHED(KpcPaintSamurai) == 'g' && SLASHED(KpcPaintNinja) == 'b');  // a slash that runs keeps its mode's colour
        CHECK(ApFxShade((void*)KpcPaintSamurai) == green && ApFxShade((void*)KpcPaintNinja) == blue && ApFxIsPaint((void*)KpcPaintSamurai) && ApFxIsPaint((void*)KpcPaintNinja));
        g_fx_color = (LONG)red; CHECK(SLASHED(KpcPaintSamurai) == 'g' && SLASHED(KpcPaintNinja) == 'b');  // Arts colour picked, AP off
        g_fx_ap = (LONG64)g_me; CHECK(SLASHED(KpcPaintSamurai) == 'r' && SLASHED(KpcPaintNinja) == 'r' && ApFxShade((void*)KpcPaintSamurai) == red && ApFxShade((void*)KpcPaintNinja) == red);
        g_kpc_color[KPC_SLASH] = g_kpc_color[KPC_SLASH_NINJA] = 0; CHECK(PULSE(10060, me) == (void*)ApFxPaintAp);  // no slash colour: Arts still has it while AP is on
        g_fx_ap = 0; g_fx_color = 0; g_fx_nids = n0; }
    // the after image: only the player's copies get a number of ours, one per kind and mode; the row of the game is never written, off = the game's row
    {   const float own[3] = {0.2f, 0.2f, 0.3f}; float* v = (float*)(g_air + 0x30); I(g_air, 25); F(g_air + 0x28, 0.5f); memcpy(v, own, 12); g_ai_find = AiRow; g_ai_copy = AiCopy; g_ai_state = 1; g_me = (uint64_t)me;
        #define COPY(c, kind) (g_ai_got = 0, CcAiCopy((uint64_t)(c), 1.f, 2.f, 3.f, 4, (kind), 5, 6, 7), g_ai_got)
        #define RGB(r, x, y, z) (((float*)((r) + 0x30))[0] == (x) && ((float*)((r) + 0x30))[1] == (y) && ((float*)((r) + 0x30))[2] == (z))
        I(me + 0x3C0, 0); CHECK(COPY(me, 25) == 25 && g_ai_asked == 28);  // off
        g_ai_color[CC_SAMURAI] = (LONG)ColorPack(120, 100, 50); const uint64_t sam = COPY(me, 25); CHECK(sam == 0x80); const int s = (int8_t)sam;
        CHECK(COPY(foe, 25) == 25 && COPY(me, 0xFF) == 0xFF && COPY(me, 0xAB00000019ull) == 0xAB00000080ull);
        I(me + 0x3C0, 1); CHECK(COPY(me, 25) == 25);  // Ninja is off
        g_ai_color[CC_NINJA] = (LONG)ColorPack(240, 100, 100); CHECK(COPY(me, 25) == 0x81 && COPY(me, 11) == 0x83 && COPY(me, 25) == 0x81); const int n = (int8_t)0x81;
        I(me + 0x3C0, 7); CHECK(COPY(me, 25) == 25); I(me + 0x3C0, 1);
        uint8_t *a = CcAiFind(1, s), *b = CcAiFind(1, n);  // both stand at once, each with the colour of its mode
        CHECK(a != g_air && b != g_air && a != b && g_ai_asked == 25 && !memcmp(a, g_air, 0x30) && !memcmp(b, g_air, 0x30) && RGB(a, 0.f, .5f, 0.f) && RGB(b, 0.f, 0.f, 1.f) && !memcmp(v, own, 12) && g_ai_seen[0] == 1 && g_ai_seen[1] == 1);
        CHECK(CcAiFind(1, 25) == g_air && !CcAiFind(1, 26) && !CcAiFind(1, (int8_t)0x83) && g_ai_asked == 11 && !CcAiFind(1, -1) && g_ai_asked == -1 && !CcAiFind(1, -20) && g_ai_asked == -20);
        g_ai_color[CC_SAMURAI] = 0; CHECK(CcAiFind(1, s) == g_air && CcAiFind(1, n) == b);  // one off: its copies get the game's row
        g_mod_on = 0; CHECK(CcAiFind(1, n) == g_air && COPY(me, 25) == 25); g_mod_on = 1;
        for (int i = 0; i < 128; ++i) { const int8_t k = (int8_t)COPY(me, i); CHECK(k == i || (k < -2 && g_ai_kind[(k + 128) / 2] == i + 1 && (k & 1))); }  // more kinds than places: the rest stays the game's
        g_ai_color[CC_NINJA] = 0; CHECK(CcAiFind(1, n) == g_air && COPY(me, 25) == 25); g_cc_mode = 0; }
    // the rainbow glow: its numbers out of the game's instructions, in the form of 3.00 and in the one of 2.02; any other form is refused
    {   static uint8_t sh[64], se[32], a[80], as[2][4] = {{0x40, 0x38, 0x6B, 0x56}, {0x80, 0x7B, 0x56, 0}}, z[2][48];
        I(sh + 22, 0x3A0); I(sh + 34, 0x3738); I(se + 2, 0x358); I(se + 12, 0x354);
        a[3] = 0x70; I(a + 10, 0x184E7); I(a + 16, 0x11); a[20] = 0xE8; I(a + 21, 0x100); a[31] = 0x44; I(a + 41, 0x3A0); I(a + 53, 0x2470); I(a + 60, 0xF70); I(a + 67, 0x14F8);
        for (int k = 0; k < 2; ++k) { uint8_t* q = z[k]; const int late = 4 * k; q[3] = 0x70; q[7] = k ? 0x0F : 0x74; if (k) q[8] = 0x84; I(q + late + 12, 0xA8); I(q + late + 24, 0x184E7); q[late + 28] = 0xE8; I(q + late + 29, 0x200); }
        for (int k = 0; k < 2; ++k) {
            memset(&g_rb, 0, sizeof g_rb); CHECK(RbRead(sh, se, as[k], a, z[k]));
            CHECK(g_rb.asked == 0x56 && g_rb.fxStop == 0xA8 && g_rb.fx == 0x70 && g_rb.gauge == 0x3738 && g_rb.note == 0x44 && g_rb.set == 0x184E7 && g_rb.setArg == 0x11 && g_rb.now == 0x358 && g_rb.was == 0x354 && g_rb.hand == 0x14F8);
            CHECK((uintptr_t)g_rb_stop == (uintptr_t)z[k] + 4 * (uintptr_t)k + 33 + 0x200 && (uintptr_t)g_rb_start == (uintptr_t)a + 25 + 0x100 && (uintptr_t)g_rb_shine == (uintptr_t)sh);
        }
        z[0][7] = 0x75; CHECK(!RbRead(sh, se, as[0], a, z[0])); z[0][7] = 0x74; as[1][1] = 0x7D; CHECK(!RbRead(sh, se, as[1], a, z[1])); z[1][3] = 0x78; as[1][1] = 0x7B; CHECK(!RbRead(sh, se, as[1], a, z[1])); }
    // the rainbow glow: only from rank S on, over the game's own aura and AP, and the weapon as the game wants it afterwards
    {   static uint8_t c[0xB000], w1[0x400], w2[0x400], fxm[0x200], fxl[8], *rst; rst = New(0x5000); memset(rst, 0, 0x5000); const uint64_t m = (uint64_t)c; uint8_t* ap = rst + 0x3908; DWORD t = 0;
        #define ID(o) (*(uint32_t*)((o) + 0x358))
        #define RB(n, st, sp) (g_starts == (st) && g_stops == (sp) && g_rb_aura == (n))
        P(c + 0x3A0, rst); P(c + 0x70, fxm); P(fxm + 0xA8, fxl); P(c + 0xA20 + 0x10, w1); P(c + 0xA20 + 0x340 + 0x10, w2); g_rbHand = w1; g_fx_ap = 0; g_cc_mode = 0x3C0;
        g_gl_bound = 1; g_gl_id = 0xED39; g_gl_table = 0xA00; g_rb_bound = 1; g_rb_shine = RbShineT; g_rb_start = RbStartT; g_rb_stop = RbStopT;
        g_rb.st = 0x3A0; g_rb.gauge = 0x3908; g_rb.asked = 0x56; g_rb.note = 0x44; g_rb.fx = 0x70; g_rb.fxStop = 0xA8; g_rb.index = 0x2470; g_rb.stride = 0xF70; g_rb.hand = 0x14F8; g_rb.now = 0x358; g_rb.was = 0x354; g_rb.set = 0x184E7; g_rb.setArg = 0x11;
        g_rb_rank = 0; CHECK(!RbTick(m, 1, t)); g_rb_rank = RbRankT; CHECK(!RbTick(m, 1, t)); g_rk = 3; CHECK(!RbTick(m, 1, t) && !g_shines && RB(RB_NONE, 0, 0));  // no Style Meter, no rank, A
        g_rk = 4; CHECK(!RbTick(m, 0, t) && !g_shines);                                                    // the row is off
        CHECK(RbTick(m, 1, 0) == ColorPack(0, 100, 100) && ID(w1) == 0xED39 && RB(RB_OURS, 1, 0)); g_rk = 6;
        CHECK(RbTick(m, 1, 2000) == ColorPack(120, 100, 100) && RbTick(m, 1, 4000) == ColorPack(240, 100, 100) && RbTick(m, 1, 6000) == ColorPack(0, 100, 100) && RB(RB_OURS, 1, 0));  // one start, the colour turns
        { int step = 1; for (DWORD k = 0; k < 12000; k += 16) { const uint32_t a = ColorTurn(k), b = ColorTurn(k + 16); for (int h = 0; h < 24; h += 8) { const int d = (int)(a >> h & 255) - (int)(b >> h & 255); if (d > 9 || d < -9) step = 0; } } CHECK(step); }  // no jumps, not at the end of a turn either
        rst[0x14F8] = 1; g_rbHand = w2; RbTick(m, 1, t); CHECK(ID(w2) == 0xED39 && RB(RB_OURS, 2, 1)); I(c + 0x3C0, 1); RbTick(m, 1, t); CHECK(RB(RB_OURS, 3, 2));  // another weapon, another mode
        { const int n = g_shines; ap[0x56] = 1; RbTick(m, 1, t); CHECK(g_shines == n); ap[0x56] = 0; RbTick(m, 1, t); CHECK(g_shines == n + 1); }  // AP was asked for: that call would start it
        ap[0x44] = 1; RbTick(m, 1, t); RbTick(m, 1, t); CHECK(RB(RB_GAMES, 4, 3)); ap[0x44] = 0; RbTick(m, 1, t); CHECK(RB(RB_OURS, 5, 3) && !ap[0x44]);   // the game's own aura comes and goes
        ID(w2) = 0; RbTick(m, 1, t); CHECK(ID(w2) == 0xED39);                                               // the end of AP turned it off
        g_rk = 3; CHECK(!RbTick(m, 1, t) && !ID(w1) && !ID(w2) && *(uint32_t*)(w2 + 0x354) == 0xED39 && RB(RB_NONE, 5, 4)); { const int n = g_shines; RbTick(m, 1, t); CHECK(g_shines == n && RB(RB_NONE, 5, 4)); }  // below S: off, once
        g_rk = 5; RbTick(m, 1, t); g_fx_ap = (LONG64)m; ap[0x44] = 1; RbTick(m, 1, t); g_rk = 0; { const int z = g_stops; RbTick(m, 1, t); CHECK(ID(w2) == 0xED39 && g_stops == z); } g_fx_ap = 0; ap[0x44] = 0; RbTick(m, 1, t); CHECK(!ID(w2) && !g_rb_lit);  // AP is on: its glow stays, until AP ends
        ID(w2) = 0; g_rk = 4; RbTick(m, 1, t); { const int z = g_stops; RbTick(0, 1, t); RbTick(0, 0, t); CHECK(g_stops == z && ID(w2) == 0xED39); g_rk = 0; RbTick(m, 1, t); CHECK(g_stops == z + 1 && !ID(w2) && !g_rb_lit && !g_rb_aura); g_rk = 4; }   // loading: nothing is touched; the same character back below S: all gone
        g_me = m; RbTick(m, 1, t); g_rb_color = 5; ApFxOff(); CHECK(!ID(w2) && !g_rb_lit && !g_rb_color && g_rb_aura == RB_NONE);             // the mod is turned off
        // the flashes of AP: the burst once as S is reached, the others with each slash, none while the real AP runs. The gauge and all else of the character stay
        static uint8_t c0[0xB000], st0[0x5000]; g_rk = 0; RbTick(m, 1, 0); g_rb_mgr = (uintptr_t)&g_mgrT; g_rb_joint = RbJointT; g_rb_spawn = RbSpawnT; g_rb_endFx = RbEndT; g_nsp = 0; g_rb_swing = 0; memcpy(c0, c, sizeof c0); memcpy(st0, rst, sizeof st0);
        g_rk = 4; RbTick(m, 1, 10000); CHECK(g_nsp == 6 && Spawned(m, 11800, 15) == 1 && Spawned(m, 11800, 16) == 1 && Spawned(m, 11802, 17) == 1 && Spawned(m, 11802, 18) == 1 && Spawned(m, 11804, 19) == 1 && Spawned(m, 11804, 20) == 1);
        RbTick(m, 1, 10300); CHECK(g_nsp == 6); g_nsp = 0; g_rb_swing = 1; RbTick(m, 1, 10400); RbTick(m, 1, 10700);
        CHECK(g_nsp == 8 && Spawned(m, 11801, 15) == 1 && Spawned(m, 11801, 16) == 1 && Spawned(m, 11803, 17) == 1 && Spawned(m, 11803, 18) == 1 && Spawned(m, 11805, 19) == 1 && Spawned(m, 11805, 20) == 1 && Spawned((uint64_t)w2, 11810, 1) == 1 && Spawned((uint64_t)w2, 11890, 100) == 1);
        g_nsp = 0; g_rb_swing = 1; RbTick(m, 1, 10800); CHECK(g_nsp == 8); g_nsp = 0; g_rb_swing = 1; RbTick(m, 1, 10900); CHECK(!g_nsp);   // not twice in one move
        g_fx_ap = (LONG64)m; g_rb_swing = 1; RbTick(m, 1, 12000); CHECK(!g_nsp && !g_rb_swing); g_fx_ap = 0;                                  // the real AP
        g_rk = 3; g_rb_swing = 1; RbTick(m, 1, 13000); CHECK(!g_nsp); g_rk = 4; RbTick(m, 1, 14000); CHECK(Spawned(m, 11800, 15) == 1 && g_nsp == 6);
        g_rk = 0; RbTick(m, 1, 15000); CHECK(!memcmp(c, c0, sizeof c0) && !memcmp(rst, st0, sizeof st0));                                     // nothing of the character or the gauge was written
        // every flash is ended: by the next one, after its time, and at once on every way out of S. An effect left running keeps the last hue
        CHECK(!g_runs && !g_bare); g_nsp = 0;
        #define FLASH(at) (g_rk = 4, RbTick(m, 1, (at)), g_rb_swing = 1, RbTick(m, 1, (at) + 300))
        FLASH(20000); CHECK(g_nsp == 14 && g_runs == 8); RbTick(m, 1, 21200); CHECK(g_runs == 8); RbTick(m, 1, 21300); CHECK(!g_runs); g_nsp = 0;   // the burst by the slash, the slash by the time
        FLASH(30000); CHECK(g_runs == 8); g_rk = 3; RbTick(m, 1, 30310); CHECK(!g_runs && !g_rb_color); g_nsp = 0;                                  // the rank falls
        FLASH(31000); CHECK(g_runs == 8); g_rk = -1; RbTick(m, 1, 31310); CHECK(!g_runs && !g_rb_color); g_nsp = 0;                                 // the fight ends: no rank
        FLASH(32000); CHECK(g_runs == 8); RbTick(m, 0, 32310); CHECK(!g_runs && !g_rb_color); g_nsp = 0;                                            // the row is switched off
        FLASH(33000); CHECK(g_runs == 8); RbTick(0, 1, 33310); CHECK(!g_runs && !g_rb_color); g_nsp = 0;                                            // loading: no character
        FLASH(34000); CHECK(g_runs == 8); { static uint8_t c2[0xB000]; g_rb_burst = 1; RbTick((uint64_t)c2, 1, 34310); CHECK(g_runs <= 6); RbTick((uint64_t)c2, 0, 34320); CHECK(!g_runs); } g_nsp = 0;  // another character at once
        g_me = m; FLASH(35000); CHECK(g_runs == 8); g_mod_on = 0; ApFxOff(); g_mod_on = 1; CHECK(!g_runs && !g_rb_color); g_nsp = 0;                // the mod is switched off
        FLASH(36000); g_rb_bound = 2; g_rk = 3; RbTick(m, 1, 36310); CHECK(!g_runs); g_rb_bound = 1; g_nsp = 0;                                     // also after the glow was given up
        g_rb_endFx = 0; FLASH(37000); CHECK(!g_nsp); g_rb_endFx = RbEndT; g_rk = 0; RbTick(m, 1, 37400);                                            // no end function: none is started
        CHECK(!g_bare);                                                                                                                             // burst and aura start with their colour
        // the whole tick: the game's own aura (gauge full) starts anew when the rainbow comes and goes, not when a row of the player's colours it anyway
        {   const int hud = g_hud_bound; const uint32_t gg = g_fx_gauge; void (*const gs)(uint8_t*) = g_fx_glowStop; g_hud_bound = 2; g_gl_bound = 2; g_fx_color = 0; g_fx_log = 0; g_ap_on = 0; g_rb_on = 1; g_fx_gauge = 0x3918; g_fx_glowStop = Stop; P(ap - 0 + 0x28, c); ap[0x44] = 1; g_kpc_color[KPC_SLASH] = 0;
            #define TICK(rank, at) (g_rk = (rank), g_stopped = 0, ApFxTick(at), g_stopped)
            TICK(0, 40000); CHECK(TICK(4, 40016) == ap && g_runs == 6 && FxC() && KpcC(KPC_SLASH)); CHECK(!TICK(4, 40032)); CHECK(TICK(3, 40048) == ap && !g_runs && !FxC() && !KpcC(KPC_SLASH)); CHECK(!TICK(3, 40064));
            TICK(4, 41000); g_rb_on = 0; CHECK(TICK(4, 41016) == ap && !g_runs && !FxC());                                                          // row off
            g_rb_on = 1; TICK(4, 42000); g_mod_on = 0; g_stopped = 0; ApFxOff(); g_mod_on = 1; CHECK(g_stopped == ap && !g_runs && !FxC());           // mod off
            const uint32_t own = ColorPack(120, 100, 100); TICK(0, 43000); g_fx_color = g_kpc_color[KPC_SLASH] = (LONG)own;
            CHECK(!TICK(4, 43016) && FxC() != own && KpcC(KPC_SLASH) != own); CHECK(!TICK(3, 43032) && !g_runs && FxC() == own && KpcC(KPC_SLASH) == own);  // the player's rows are back
            g_fx_color = g_kpc_color[KPC_SLASH] = 0; g_fx_gauge = gg; g_fx_glowStop = gs; g_hud_bound = hud; P(ap + 0x28, 0); ap[0x44] = 0; g_rb_on = 0; g_fx_ap = 0; }
        g_rb_spawn = 0; g_gl_bound = 1;
        // glow and aura are the game's again after S, in every order of S, AP, its moves, the gauge, weapon, samurai / ninja, the row and loading
        {   g_rb_start = OStart; g_rb_stop = OStop; g_rb_shine = OShine; int first = -1; const int bad = Orders(4, &first); if (bad) { printf("orders: %d wrong, the first:", bad); for (int i = 0, k = first; i < 4; ++i, k /= O_N) printf(" %d", k % O_N); printf("\n"); } CHECK(!bad);
            static const int seen[] = {O_S, O_FULL, O_AP, O_MOVE_END, O_BELOW, O_AP_END};  // the user's fight of 12-23, 23:57
            OReset(); for (int i = 0; i < 6; ++i) { ODo(seen[i]); RbTick((uint64_t)g_oc, 1, 0); CHECK(!OBad()); }
            OReset(); ODo(O_S); RbTick((uint64_t)g_oc, 1, 0); ODo(O_AP); RbTick((uint64_t)g_oc, 1, 0); g_me = (uint64_t)g_oc; g_mod_on = 0; ApFxOff(); CHECK(OID(0) == 0xED39 && !g_oSets);  // the mod goes off during AP
            g_oGame = 0; g_ap_on = 0; ApFxRest(); CHECK(!OID(0) && !g_rb_lit); g_mod_on = 1; g_rk = 0; g_me = m; RbTick(m, 1, 0); }
        g_rb_bound = 2; g_rk = 4; CHECK(RbTick(m, 1, 2000) == ColorPack(120, 100, 100)); g_gl_bound = 2; }  // the glow not found: the colours turn all the same
    // the rainbow on everything: over the rows and where they are off, one hue, it moves in what already runs, and below S each row is as it was
    {   const uint32_t green = ColorPack(120, 100, 100), blue = ColorPack(240, 100, 100); g_me = (uint64_t)me; g_fx_state = 1; g_loose = 0; g_ap_on = 0; g_fx_ap = 0; g_fx_color = 0; g_rb_color = 0; g_rb_on = 1; g_cc_mode = 0x3C0; I(me + 0x3C0, 0); g_kpc_perfectSeen = 0;
        for (int i = 0; i < 11; ++i) g_fx_ids[i] = k_apfx_known[i]; g_fx_nids = 11;
        static const uint32_t all[] = {11820, 11810, 10500, 10490, 10530, 65300, 10510, 600, 605, 10060, 11050, 100226}; const int n = (int)(sizeof all / sizeof *all);
        #define TURNS() (I(g_leaf[0] + 4, 1), memset(p, 0, 0x40), p[0x30] = p[0x31] = 200, ((void (*)(uint8_t*, uint8_t*))Cb(0))(g_leaf[0], p), p[0x30] && p[0x31] ? '=' : p[0x30] ? 'b' : p[0x31] ? 'g' : 'r')
        for (int k = 0; k < KPC_N; ++k) CHECK(!g_kpc_color[k]);
        for (int i = 2; i < n; ++i) { g_at = 0; g_kpc_perfectSeen = 0; CHECK(PULSE(all[i], me) == (void*)GameFade); }   // below S, all rows off
        for (int i = 0; i < n; ++i) {
            g_at = 0; g_kpc_perfectSeen = 0; g_rb_color = (LONG)green; CHECK(PULSE(all[i], foe) == (void*)GameFade); g_kpc_perfectSeen = 0;
            CHECK(ApFxIsPaint(PULSE(all[i], me)) && TURNS() == 'g'); g_rb_color = (LONG)blue; CHECK(TURNS() == 'b'); g_rb_color = 0; CHECK(TURNS() == '=');
        }
        g_rb_swing = 0; PULSE(10060, me); CHECK(!g_rb_swing); g_rb_color = (LONG)green; PULSE(10060, foe); PULSE(10500, me); CHECK(!g_rb_swing); PULSE(10060, me); CHECK(g_rb_swing == 1); g_rb_swing = 0; g_kpc_perfectSeen = 0;
        I(me + 0x3C0, 1); g_rb_color = (LONG)green; CHECK(PULSE(10140, me) == (void*)KpcPaintNinja && TURNS() == 'g'); CHECK(PULSE(1000, me) == (void*)GameFade);
        for (int k = 0; k < KPC_N; ++k) g_kpc_color[k] = (LONG)ColorPack(0, 100, 100);  // the player's rows: red, under the rainbow and again after it
        g_fx_color = (LONG)ColorPack(0, 100, 100); for (int i = 0; i < n; ++i) { g_at = 0; g_rb_color = (LONG)blue; PULSE(all[i], me); CHECK(TURNS() == 'b'); g_rb_color = 0; CHECK(TURNS() == 'r'); }
        for (int k = 0; k < KPC_N; ++k) g_kpc_color[k] = 0;
        g_fx_color = 0; g_mod_on = 0; g_rb_color = (LONG)blue; CHECK(TURNS() == '='); g_mod_on = 1;
        g_ai_state = 1; g_ai_color[0] = g_ai_color[1] = 0; memset((void*)g_ai_kind, 0, sizeof g_ai_kind); I(me + 0x3C0, 0); const int s = (int8_t)COPY(me, 25); I(me + 0x3C0, 1); const int q0 = (int8_t)COPY(me, 25); CHECK(s == -128 && q0 == -127 && COPY(foe, 25) == 25);
        CHECK(RGB(CcAiFind(1, s), 0.f, 0.f, 1.f) && RGB(CcAiFind(1, q0), 0.f, 0.f, 1.f)); g_rb_color = (LONG)green; CHECK(RGB(CcAiFind(1, s), 0.f, 1.f, 0.f));  // a copy that stands turns too
        g_rb_color = 0; g_ai_color[1] = (LONG)ColorPack(0, 100, 100); CHECK(CcAiFind(1, s) == g_air && RGB(CcAiFind(1, q0), 1.f, 0.f, 0.f) && COPY(me, 25) == 0x81); g_ai_color[1] = 0; CHECK(COPY(me, 25) == 25);
        g_ai_state = 2; g_rb_color = (LONG)blue; CHECK(COPY(me, 25) == 25); g_ai_state = 0;                                   // not possible here: nothing is marked
        g_hud_gate = 1; g_hud_set[g_hud_cur].n = 1; g_hud_state = 1; g_fx_log = 0; CHECK(ApHudWant(0) == N3CB_WALK_HUD); g_rb_color = 0; CHECK(!ApHudWant(0)); g_hud_gate = 0; g_hud_state = 0; g_hud_set[g_hud_cur].n = 0;
        g_rb_on = 0; g_cc_mode = 0; }
    {   // lasts and size without any colour (cc_look_game.h): the player's effect only, no painter of ours, 100 percent and Use=0 change nothing
        char dir[MAX_PATH]; GetTempPathA(MAX_PATH, dir); snprintf(g_cc_ini, sizeof g_cc_ini, "%scc_look_%lu.ini", dir, GetCurrentProcessId()); DeleteFileA(g_cc_ini);
        for (int k = 0; k < KPC_N; ++k) g_kpc_color[k] = 0;
        g_fx_color = g_fx_log = g_rb_on = 0; g_rb_color = 0; g_loose = 1; g_fx_state = 1; I(me + 0x3C0, 0); const uint32_t mode = g_cc_mode; g_cc_mode = 0x3C0;
        #define SIZED(id, who) (memset(g_mem, 0, sizeof g_mem), g_at = 0, rec = Record(id), P(rec + 8, (void*)(who)), I(g_card + 0x20 + 4 * 33, 0x10), F(g_smp + 0x10, 10.f), ApFxSetup(rec), *(float*)(g_smp + 0x10))
        #define SET(sec, key, v) (WritePrivateProfileStringA(sec, key, v, g_cc_ini), KpcLoad(g_cc_ini, 0), CcLookLoad(g_cc_ini, 0, 1))
        uint8_t* rec; static uint8_t foe2[0x400]; g_kpc_perfectSeen = 0;
        SET("KiPulse", "Size", "100"); CHECK(!g_lk_any && !CcLookWant(g_cc_ini) && !CcAiWant(g_cc_ini) && SIZED(10500, me) == 10.f);
        SET("KiPulse", "Size", "150"); CHECK(g_lk_any && CcLookWant(g_cc_ini) && SIZED(10500, me) == 15.f && Cb(0) == (void*)GameFade && SIZED(10500, foe2) == 10.f && SIZED(600, me) == 10.f && SIZED(10510, me) == 10.f && SIZED(9999, me) == 10.f);
        SET("SlashSamurai", "Size", "200"); CHECK(SIZED(10060, me) == 20.f); I(me + 0x3C0, 1); CHECK(SIZED(10060, me) == 10.f); I(me + 0x3C0, 0);
        g_mod_on = 0; CHECK(SIZED(10060, me) == 10.f); g_mod_on = 1;
        SET("Slash", "Use", "0"); SET("SlashSamurai", "Preset", "3"); CHECK(SIZED(10060, me) == 10.f && !g_kpc_color[KPC_SLASH]); SET("Slash", "Use", "1"); CHECK(SIZED(10060, me) == 20.f && g_kpc_color[KPC_SLASH] && Cb(0) == (void*)KpcPaintSamurai);
        SET("KiPulse", "Size", "9000"); CHECK(CcLookOf(KPC_NORMAL).size == 200);  // a number of the file out of the range
        g_ai_state = 1; g_ai_color[0] = g_ai_color[1] = 0; g_ai_copy = AiCopy; SET("AfterImageSamurai", "Lasts", "200"); CHECK(CcAiWant(g_cc_ini));
        CHECK(COPY(me, 25) == 25 && g_ai_asked == 30 && COPY(foe2, 25) == 25 && g_ai_asked == 28); I(me + 0x3C0, 1); CHECK(COPY(me, 25) == 25 && g_ai_asked == 28);  // life 2 -> 4, the game's colour
        // the outline of the after image: the edge sharper, the game's colour as it is; the row itself is not written
        #define OSET(sec, key, v) (WritePrivateProfileStringA(sec, key, v, g_cc_ini), CcLookLoad(g_cc_ini, 0, 1), CcOlLoad(g_cc_ini, 0))
        memset((void*)g_ai_kind, 0, sizeof g_ai_kind); g_ai_find = AiRow; I(g_air, 25); F(g_air + 0x2C, 2.f); F(g_air + 0x30, .7f); g_ai_edge = 100; const int8_t mk = (int8_t)COPY(me, 25); uint8_t* const er = CcAiFind(1, mk);
        CHECK(mk == -127 && er != g_air && *(float*)(er + 0x2C) == 20.f && *(float*)(er + 0x30) == .7f && *(float*)(g_air + 0x2C) == 2.f && COPY(foe2, 25) == 25); g_ai_edge = 0; CHECK(COPY(me, 25) == 25 && CcAiFind(1, mk) == g_air);
        // the outline of an effect: the same one once more, bigger, in its own colour, tied to the end of the chain of the first one
        uint32_t h[4]; const float one[16] = {1}; int joint[24] = {0}; memcpy(g_olCode + 0x82, "\x4C\x89\x4C\x24\x50", 5); CHECK(CcOlFrame(g_olCode, &g_ol_frame, &g_ol_matrix) && g_ol_frame == 0x478 && g_ol_matrix == 0x50); g_olCode[23] = 0; CHECK(!CcOlFrame(g_olCode, &g_ol_frame, &g_ol_matrix)); g_ol_code = g_olCode;
        uint64_t mgr = 1; void (*const spawn0)(uint64_t, uint32_t*, uint32_t, const float*, void*, uint64_t, uint64_t) = g_rb_spawn; const uintptr_t mgr0 = g_rb_mgr; g_rb_mgr = (uintptr_t)&mgr; g_rb_spawn = OlGame; g_ol_state = 1; g_ol_child = 0x9C; I(me + 0x3C0, 0); g_fx_color = 0; for (int k = 0; k < KPC_N; ++k) g_kpc_color[k] = 0;
        #define START(id, who) (memset((void*)g_ol_tie, 0, sizeof g_ol_tie), g_ol_ties = 0, memset(g_mem, 0, sizeof g_mem), g_at = 0, g_olN = 0, g_olH = 100, memset(g_ol_run, 0, sizeof g_ol_run), h[0] = 0, OlGame(1, h, id, one, joint, (uint64_t)(who), 0), h[0])
        #define CHILD(i) (*(uint32_t*)(g_olRec[i] + 0x9C))
        OSET("SlashSamurai", "Size", "100"); CHECK(!g_ol_any && !CcOlWant(g_cc_ini) && START(10060, me) == 101 && g_olN == 1 && !CHILD(0));
        OSET("Slash", "Outline", "20"); WritePrivateProfileStringA("Slash", "OutlineColor", "3", g_cc_ini); OSET("Slash", "OutlineStrength", "50"); CHECK(CcOlWant(g_cc_ini) && g_ol_size[CCOL_SLASH] == 20 && (CcOlC(CCOL_SLASH) >> 24 & 127) == 50);
        CHECK(START(10060, me) == 101 && g_olN == 2 && CHILD(0) == 102 && !CHILD(1) && *g_olSize[0] == 10.f && *g_olSize[1] > 11.99f && *g_olSize[1] < 12.01f && Cb(0) == (void*)k_olPaint[CCOL_SLASH] && g_olMatrix == one && g_olJoint == joint);
        g_olFar = 1; CHECK(START(10060, me) == 101 && g_olN == 1); g_olFar = 0; START(10060, me);  // the setup called from elsewhere: no outline
        { uint8_t* const late = g_olRec[1]; ApFxSetup(late); CHECK(Cb(0) == (void*)k_olPaint[CCOL_SLASH] && *g_olSize[1] < 12.01f); }  // the game sets it up once more: still the outline
        CHECK(START(10060, foe2) == 101 && g_olN == 1 && START(600, me) == 101 && g_olN == 1 && START(9999, me) == 101 && g_olN == 1);
        memset(g_ol_until, 0, sizeof g_ol_until); g_olKid = 1; CHECK(START(10060, me) == 102 && g_olN == 4 && CHILD(1) == 101 && CHILD(0) == 104 && CHILD(3) == 103 && !CHILD(2)); g_olKid = 0;  // with a second effect of the game's
        g_olKind = 10; CHECK(START(10060, me) == 101 && g_olN == 2 && !*(float*)(g_smp + 0x30) && !*(float*)(g_smp + 0x34) && !*(float*)(g_smp + 0x38)); g_olKind = 0;  // its light is out
        OSET("SlashSamurai", "Lasts", "200"); OSET("SlashSamurai", "Size", "150"); CHECK(START(10060, me) && g_olN == 2 && *g_olSize[0] == 15.f && *g_olSize[1] > 17.99f && *g_olSize[1] < 18.01f);  // on top of the player's size
        memset(g_ol_until, 0, sizeof g_ol_until); { int n = 0; for (int i = 0; i < 40; ++i) { START(10060, me); n += g_olN == 2; } CHECK(n == CCOL_MOST); } memset(g_ol_until, 0, sizeof g_ol_until);
        {   // the hand glow of 12-24: the game takes a finished effect out of its list and leaves our outline of it running, for good
            void (*const end0)(uint64_t, uint32_t) = g_rb_endFx; static struct { uint8_t* head; uint8_t pad[0x98]; uint8_t* sect; } list; list.head = (uint8_t*)&list; list.sect = (uint8_t*)&list; mgr = (uint64_t)&list; g_rb_endFx = LiveEnd;
            g_fxr.find = LiveFind; g_fxr.enter = LiveLock; g_fxr.leave = LiveFree; g_fxr.rec = 0x30; g_fxr.lock = 0xA0; g_fxr.section = 0x10; g_fxr.ending = 0x76; const uint64_t who = (uint64_t)me; CcOlKeep(who, 0);
            #define PAIR() (memset(g_ol_until, 0, sizeof g_ol_until), START(10060, me), LiveTake(), g_olN == 2 && g_ol_ties == 1 && g_ol_tie[0].of == 101 && g_ol_tie[0].child == 102)
            #define PAIR_OK do { const int ok = PAIR(); CHECK(ok); } while (0)
            PAIR_OK; for (int i = 0; i < 5; ++i) CcOlKeep(who, 0); CHECK(!g_liveEnds && g_ol_ties == 1);                       // both run: nothing is touched
            g_liveOn[101] = 0; CcOlKeep(who, 0); CHECK(g_liveEnds == 1 && g_live[102][0x76] && !g_ol_ties && !g_ol_tie[0].state); CcOlKeep(who, 0); CHECK(g_liveEnds == 1);  // the lost handle
            PAIR_OK; g_live[101][0x76] = 1; CcOlKeep(who, 0); CHECK(g_liveEnds == 1 && !g_ol_ties);                             // the first one ends, ours was not told
            PAIR_OK; LiveEnd(0, 101); CHECK(g_liveEnds == 2); CcOlKeep(who, 0); CHECK(g_liveEnds == 2); g_liveOn[101] = g_liveOn[102] = 0; CcOlKeep(who, 0); CHECK(g_liveEnds == 2 && !g_ol_ties);  // as the game ends both
            PAIR_OK; CcOlKeep(who, 1); CHECK(g_liveEnds == 1 && !g_ol_ties);                                                      // the mod goes off
            CcOlKeep(who, 0); PAIR_OK; CcOlKeep((uint64_t)foe2, 0); CHECK(g_liveEnds == 1 && !g_ol_ties); CcOlKeep(who, 0);      // another character
            PAIR_OK; CcOlKeep(0, 0); CHECK(g_liveEnds == 1 && !g_ol_ties); CcOlKeep(who, 0);                                       // loading, death
            PAIR_OK; OSET("Slash", "Outline", "0"); CcOlKeep(who, 0); CHECK(g_liveEnds == 1 && !g_ol_ties); OSET("Slash", "Outline", "20");
            PAIR_OK; OSET("Slash", "Use", "0"); CcOlKeep(who, 0); CHECK(g_liveEnds == 1 && !g_ol_ties); OSET("Slash", "Use", "1");
            PAIR_OK; mgr = 0; CcOlKeep(who, 0); CHECK(!g_liveEnds && !g_ol_ties); mgr = (uint64_t)&list;                        // no list of effects any more
            for (int i = 0; i < CCOL_TIES; ++i) g_ol_tie[i].state = 1; memset(g_ol_until, 0, sizeof g_ol_until); g_at = g_olN = 0; memset(g_mem, 0, sizeof g_mem); g_olH = 100; OlGame(1, h, 10060, one, joint, (uint64_t)me, 0); CHECK(g_olN == 1);  // no room to remember it: none is started
            memset((void*)g_ol_tie, 0, sizeof g_ol_tie); g_ol_ties = 0;
            // a flash of ours: what it brought along is ended by its own handle, also when the flash itself is gone
            memset(g_liveOn, 0, sizeof g_liveOn); g_liveEnds = 0; g_rb_flashes = 0; g_rb_joint = RbJointT; memset(g_mem, 0, sizeof g_mem); g_at = g_olN = 0; g_olH = 200; g_live[201][0x76] = 0; g_liveOn[201] = g_liveOn[202] = 1; *(uint32_t*)(g_live[201] + 0x9C) = 202; memset(g_live[202], 0, 0x240);
            RbSpawn(who, 11803, 17); CHECK(g_rb_flashes == 2 && g_rb_flash[0] == 201 && g_rb_flash[1] == 202); g_liveOn[201] = 0; RbFlashEnd(); CHECK(g_live[202][0x76] && !g_rb_flashes && !g_liveLocks);
            // the hand glow: one per hand, ended on every way out, back by itself when the game took it away
            {   const int st = g_fx_state; g_fx_state = 1; g_olN = 0; g_hg_run[0] = g_hg_run[1] = 0; g_hg_at[0] = g_hg_at[1] = 0; g_liveEnds = 0; memset(g_liveOn, 0, sizeof g_liveOn); uint32_t a, b; DWORD at = 100000;
                #define HG(on, who_, adds) (g_olN = 0, g_at = 0, memset(g_mem, 0, sizeof g_mem), at += (adds), CcHgTick((who_), (on), at), HgLive(), g_olN)
                CcHgLoad(g_cc_ini, 1); CHECK(!g_hg_want && !HG(1, who, 0));                                                      // off by default
                OSET("HandGlow", "Hand", "3"); CcHgLoad(g_cc_ini, 0); g_kpc_color[KPC_HAND] = 0; CHECK(g_hg_want == 3 && HG(1, who, 600) == 2 && g_hg_run[0] && g_hg_run[1] && Cb(0) == (void*)GameFade); a = (uint32_t)g_hg_run[0]; b = (uint32_t)g_hg_run[1];
                CHECK(!HG(1, who, 600) && !g_liveEnds && (uint32_t)g_hg_run[0] == a);                                               // it runs: nothing to do
                g_liveOn[a] = 0; CHECK(HG(1, who, 600) == 1 && g_hg_run[0] && (uint32_t)g_hg_run[0] != a && (uint32_t)g_hg_run[1] == b && !g_liveEnds);  // the game cleared one
                g_kpc_color[KPC_HAND] = (LONG)ColorPack(120, 100, 100); CHECK(HG(1, who, 600) == 2 && g_liveEnds == 2 && Cb(0) == (void*)KpcPaintHand && ApFxIsPaint(Cb(0)) && ApFxShade(Cb(0)) == ColorPack(120, 100, 100));  // a colour: anew, painted
                g_kpc_color[KPC_HAND] = (LONG)ColorPack(240, 100, 100); g_liveEnds = 0; CHECK(!HG(1, who, 600) && !g_liveEnds);        // another colour: it changes in what runs
                CHECK(!HG(1, 0, 600) && g_liveEnds == 2 && !g_hg_run[0] && !g_hg_run[1]); CHECK(HG(1, who, 600) == 2);                 // loading, and back
                g_liveEnds = 0; CHECK(HG(1, (uint64_t)foe2, 600) == 2 && g_liveEnds == 2); CHECK(HG(1, who, 600) == 2 && g_liveEnds == 4);  // another character object
                OSET("HandGlow", "Hand", "1"); CcHgLoad(g_cc_ini, 0); g_liveEnds = 0; CHECK(!HG(1, who, 600) && g_liveEnds == 1 && g_hg_run[0] && !g_hg_run[1]);
                g_liveEnds = 0; CHECK(!HG(0, who, 600) && g_liveEnds == 1 && !g_hg_run[0]); CHECK(HG(1, who, 600) == 1);                // the mod goes off and on
                memset(g_ol_until, 0, sizeof g_ol_until); OSET("HandGlow", "Outline", "20"); g_liveEnds = 0; CHECK(HG(1, who, 600) == 2 && g_liveEnds == 1 && g_ol_ties == 1 && Cb(0) == (void*)k_olPaint[CCOL_HAND]);  // with its outline
                OSET("HandGlow", "Use", "0"); CcHgLoad(g_cc_ini, 0); g_liveEnds = 0; CHECK(!g_hg_want && !HG(1, who, 600) && !g_hg_run[0]); CcOlKeep(who, 0); CHECK(!g_ol_ties && !g_liveLocks); for (int i = 0; i < 256; ++i) CHECK(!g_liveOn[i] || g_live[i][0x76]);  // all of it gone
                OSET("HandGlow", "Outline", "0"); g_kpc_color[KPC_HAND] = 0; g_fx_state = st; }
            // the look-up out of the game's own code
            static uint8_t code[0x400]; memset(code, 0x90, sizeof code); uint8_t *const e = code + 0x40, *const f = code + 0x200; const int32_t to = 0x100; memcpy(e - 19, "\xE8", 1); memcpy(e - 18, &to, 4); memcpy(e, "\x48\x8D\x7B\x30", 4); memcpy(e + 0xE5, "\xC6\x47\x76\x01", 4);
            memcpy(f + 0x14, "\x48\x8B\xB9\xA0\0\0\0", 7); memcpy(f + 0x20, "\x48\x8D\x4F\x10\xFF\x15", 6); memcpy(f + 0x39, "\x48\x8D\x4F\x10\xFF\x15", 6); static void (*imp[2])(void*); imp[0] = LiveLock; imp[1] = LiveFree; uint8_t* const im = code + 0x3E0; memcpy(im, imp, sizeof imp);
            int32_t d = (int32_t)(im - (f + 0x2A)); memcpy(f + 0x26, &d, 4); d = (int32_t)(im + 8 - (f + 0x43)); memcpy(f + 0x3F, &d, 4); memset(&g_fxr, 0, sizeof g_fxr);
            CHECK(CcFxRead(e, f) && (uint8_t*)(uintptr_t)g_fxr.find == e - 14 + 0x100 && g_fxr.enter == LiveLock && g_fxr.leave == LiveFree && g_fxr.rec == 0x30 && g_fxr.lock == 0xA0 && g_fxr.section == 0x10 && g_fxr.ending == 0x76); e[0xE8] = 0; CHECK(!CcFxRead(e, f));
            memset(&g_fxr, 0, sizeof g_fxr); g_rb_endFx = end0; mgr = 1; }
        g_mod_on = 0; CHECK(START(10060, me) == 101 && g_olN == 1); g_mod_on = 1; OSET("Slash", "Use", "0"); CHECK(START(10060, me) == 101 && g_olN == 1 && !g_ol_any && !t_ol.ours); g_rb_spawn = spawn0; g_rb_mgr = mgr0;
        g_ai_state = 0; g_cc_mode = mode; DeleteFileA(g_cc_ini); g_cc_ini[0] = 0; }
    BodyOutline();
    CHECK(!g_rb_bound || g_rb_bound == 2); { const int b = g_rb_bound; g_rb_bound = 2; g_rb_rank = RbRankT; g_rk = 5; g_rb_rgb = 0; CHECK(!RbTick((uint64_t)me, 1, 10) && !g_rb_color); g_rb_rgb = RbRgbT; CHECK(RbTick((uint64_t)me, 1, 10)); g_rk = 3; CHECK(!RbTick((uint64_t)me, 1, 10) && !g_rb_color); g_rb_bound = b; }  // an old Style Meter says no colour: no style glow
    {   // martial arts: by the skill word of the move that runs, for whatever effect; what belongs to other rows and to every move stays
        char dir[MAX_PATH]; GetTempPathA(MAX_PATH, dir); snprintf(g_cc_ini, sizeof g_cc_ini, "%scc_art_%lu.ini", dir, GetCurrentProcessId()); DeleteFileA(g_cc_ini);
        #define MSET(sec, key, v) (WritePrivateProfileStringA(sec, key, v, g_cc_ini), KpcLoad(g_cc_ini, 0), CcLookLoad(g_cc_ini, 0, 1), CcOlLoad(g_cc_ini, 0), g_ma_on = KpcRead(g_cc_ini, KPC_MARTIAL) || CcLookRead(g_cc_ini, KPC_MARTIAL) || CcOlSize(g_cc_ini, CCOL_MARTIAL))
        #define MOVE(w) (I(mrow + 0xDC, (int32_t)(w)), g_ma_at = 0, g_ma_seen = 0, g_ma_other = 0, memset(g_ma_run, 0, sizeof g_ma_run))
        #define GOT(id, who) (g_at = 0, PULSE(id, who))
        uint8_t* rec; static uint8_t foe4[0x400], mctrl[0x200], mact[0x40], mrow[0x150]; const uint32_t mode = g_cc_mode; const int st = g_fx_state, ol = g_ol_state, loose = g_loose; g_fx_state = g_ol_state = 1; g_loose = 0; g_ap_on = 0; g_fx_ap = 0; g_fx_color = 0; g_rb_color = 0; g_rb_on = 0; g_kpc_perfectSeen = 0; g_mod_on = 1; g_me = (uint64_t)me; g_cc_mode = 0x3C0; I(me + 0x3C0, 0);
        const AoOffs offs = {0xE8, 0x20, 0xDC, 0x2}; g_ma_offs = offs; g_ma_state = 1; g_ctrlOf = g_me; g_ctrl = (uint64_t)mctrl; P(mctrl + 0xE8, mact); P(mact + 0x20, mrow);
        static const uint32_t arts[] = {402788, 402791, 601, 10060, 10140, 100226, 130397, 11150, 9999999u}, no[] = {1000, 2050, 420, 10500, 10510, 10530, 65300, 11820, 40060, 50004, 140090, 100362, 206482, 170003, 600030, 800020};
        const uint32_t SPIN = 0xAC06, FLUX = 0x7603, NONE = 0x80000000u; uint32_t kick = 0, grapple = 0, variant = 0; for (int i = 0; i < AO_SKILLS_N; ++i) { if (!strcmp(k_ao_skills[i].name, "Kick")) kick = k_ao_skills[i].id; if (!strcmp(k_ao_skills[i].name, "Grapple")) grapple = k_ao_skills[i].id; if (k_ao_skills[i].kind == AO_K_TA) variant = k_ao_skills[i].id; }
        CHECK(CcMaIs(SPIN) && !strcmp(CcMaIs(SPIN)->name, "Severing Spin") && CcMaIs(variant) && kick && grapple && !CcMaIs(kick) && !CcMaIs(grapple) && !CcMaIs(FLUX) && !CcMaIs(NONE) && !CcMaIs(0xFFFF) && !CcMaIs(0xFFFFFFFFu));
        MOVE(SPIN); MSET("KiPulse", "Preset", "0"); CHECK(!g_ma_on && GOT(402788, me) == (void*)GameFade);  // the row is off
        MSET("MartialArts", "Preset", "7"); const uint32_t purple = ColorPack(275, 85, 100); CHECK(g_ma_on && KpcOn() && KpcWant(g_cc_ini) && KpcC(KPC_MARTIAL) == purple);
        MSET("SlashSamurai", "Preset", "4"); MSET("Shockwave", "Preset", "4"); g_rb_color = (LONG)ColorPack(120, 100, 100);  // over slash and shockwave; from rank S on the rank colour is over the row, and gone with the rank
        const uint32_t rank = ColorPack(120, 100, 100);
        for (int i = 0; i < 8; ++i) { MOVE(SPIN); g_rb_color = (LONG)rank; CHECK(GOT(arts[i], me) == (void*)KpcPaintMartial && ApFxShade(Cb(0)) == rank && ApFxIsPaint(Cb(0))); g_rb_color = 0; CHECK(ApFxShade(Cb(0)) == purple); MOVE(SPIN); CHECK(GOT(arts[i], foe4) == (void*)GameFade); }
        g_rb_color = 0; for (int i = 0; i < 16; ++i) { MOVE(SPIN); CHECK(GOT(no[i], me) != (void*)KpcPaintMartial); }
        g_kpc_perfectSeen = 0; const uint32_t others[] = {NONE, FLUX, kick, grapple, 0xFFFF}; for (int i = 0; i < 5; ++i) { MOVE(others[i]); CHECK(GOT(402791, me) == (void*)GameFade); CHECK(GOT(10060, me) == (void*)KpcPaintSamurai); CHECK(GOT(601, me) == (void*)KpcPaintWave); }
        P(mctrl + 0xE8, 0); MOVE(SPIN); CHECK(GOT(402791, me) == (void*)GameFade); P(mctrl + 0xE8, (void*)0x20000); CHECK(GOT(402791, me) == (void*)GameFade); P(mctrl + 0xE8, mact); g_ma_state = 2; CHECK(GOT(402791, me) == (void*)GameFade); g_ma_state = 1;  // not readable, not found
        // late ones: for a moment, a thrown thing for longer, no slash or shockwave of the next attack, nothing once another skill began
        MOVE(SPIN); CcMaTick(g_me, 5000); I(mrow + 0xDC, (int32_t)NONE); CHECK(CcMaOf(402791, 1, g_me, 0, 5300) && !CcMaOf(402791, 2, g_me, 0, 5500) && CcMaOf(402791, 3, g_me, 1, 7900) && !CcMaOf(402791, 4, g_me, 1, 8100) && !CcMaOf(10060, 5, g_me, 0, 5100) && !CcMaOf(601, 6, g_me, 0, 5100) && !CcMaOf(1000, 7, g_me, 0, 5100));
        CHECK(CcMaOf(402791, 1, g_me, 0, 90000)); I(mrow + 0xDC, (int32_t)FLUX); CcMaTick(g_me, 5150); I(mrow + 0xDC, (int32_t)NONE); CHECK(!CcMaOf(402791, 8, g_me, 0, 5200) && !CcMaOf(402791, 9, g_me, 1, 5200));  // the same effect set up again stays one
        MOVE(SPIN); CcMaTick(g_me, 5000); CcMaTick(0, 5010); I(mrow + 0xDC, (int32_t)NONE); CHECK(!CcMaOf(402791, 10, g_me, 1, 5020));  // loading
        // its size and length instead of those of slash and shockwave, also without a colour
        g_loose = 1; MSET("SlashSamurai", "Size", "200"); MOVE(NONE); CHECK(SIZED(10060, me) == 20.f); MOVE(SPIN); CHECK(SIZED(10060, me) == 10.f && Cb(0) == (void*)KpcPaintMartial);
        MSET("MartialArts", "Size", "150"); MOVE(SPIN); CHECK(SIZED(402791, me) == 15.f && SIZED(10060, me) == 15.f && SIZED(1000, me) == 10.f); MSET("MartialArts", "Preset", "0"); MOVE(SPIN); CHECK(SIZED(402791, me) == 15.f && Cb(0) == (void*)GameFade); MOVE(SPIN); CHECK(SIZED(10060, me) == 15.f && Cb(0) == (void*)KpcPaintSamurai);
        MSET("MartialArts", "Use", "0"); CHECK(!g_ma_on); MOVE(SPIN); CHECK(SIZED(10060, me) == 20.f && SIZED(402791, me) == 10.f); MSET("MartialArts", "Use", "1"); MSET("MartialArts", "Size", "100"); g_loose = 0;
        MSET("MartialArts", "Preset", "11"); MSET("MartialArts", "Outline", "20"); MSET("MartialArts", "OutlineColor", "11"); g_rb_color = 0; MOVE(SPIN); CHECK(g_ma_on && GOT(402791, me) == (void*)KpcPaintMartial && ColorIsTurn((uint32_t)g_kpc_color[KPC_MARTIAL]) && CcOlOf(KPC_MARTIAL) == CCOL_MARTIAL && CcOlIs((void*)CcOlPaint4) == CCOL_MARTIAL + 1);
        { const DWORD t = GetTickCount(); uint32_t a, o; do { a = KpcC(KPC_MARTIAL); o = CcOlC(CCOL_MARTIAL); } while (0); int near1 = 0, near2 = 0; for (uint32_t d = 0; d < 200; ++d) { near1 |= a == ColorTurn(t + d); near2 |= o == ColorTurn(t + d + 3000); } CHECK(near1 && near2); }
        g_rb_color = 0; g_ma_on = 0; g_ma_state = 0; g_ctrlOf = 0; g_loose = loose; g_cc_mode = mode; g_fx_state = st; g_ol_state = ol; for (int k = 0; k < KPC_N; ++k) g_kpc_color[k] = 0;
        DeleteFileA(g_cc_ini); g_cc_ini[0] = 0; CcLookLoad("", 0, 1); CcOlLoad("", 0); (void)rec; }
    {   // the Guardian Spirit attack: by the move too; the player's own effects, what the attack sends out, the spirit itself, and nobody else's
        char dir[MAX_PATH]; GetTempPathA(MAX_PATH, dir); snprintf(g_cc_ini, sizeof g_cc_ini, "%scc_spirit_%lu.ini", dir, GetCurrentProcessId()); DeleteFileA(g_cc_ini);
        #define SSET(sec, key, v) (WritePrivateProfileStringA(sec, key, v, g_cc_ini), KpcLoad(g_cc_ini, 0), CcLookLoad(g_cc_ini, 0, 1), CcOlLoad(g_cc_ini, 0), g_sp_on = KpcRead(g_cc_ini, KPC_SPIRIT) || CcLookRead(g_cc_ini, KPC_SPIRIT) || CcOlSize(g_cc_ini, CCOL_SPIRIT))
        #define SMOVE(w) (I(mrow + 0xDC, (int32_t)(w)), g_sp_at = 0, g_sp_seen = 0, g_sp_other = 0, g_sp_running = 0, g_sp_wasN = -1, memset(g_sp_run, 0, sizeof g_sp_run), memset(g_sp_out, 0, sizeof g_sp_out))
        #define SOF(id, h, who, kind, t) CcSpOf(id, h, g_me, (uint64_t)(who), kind, (kind) == 0 ? (uint64_t)(who) : g_me, (kind) != 0 || (uint64_t)(who) == g_me, t)
        uint8_t* rec; static uint8_t mctrl[0x200], mact[0x40], mrow[0x150], teams[3][0x40], mate[0x400], spirit[0x400], foe5[0x400], ball[0x40], ball2[0x40], meTeam[0x40]; uint64_t hadTeam; memcpy(&hadTeam, me + 0xB0, 8);
        const int st = g_fx_state, ol = g_ol_state, loose = g_loose; g_fx_state = g_ol_state = 1; g_loose = 0; g_ap_on = 0; g_fx_ap = 0; g_fx_color = 0; g_rb_color = 0; g_rb_on = 0; g_mod_on = 1; g_me = (uint64_t)me;
        const AoOffs offs = {0xE8, 0x20, 0xDC, 0x2}; g_ma_offs = offs; g_ma_state = 1; g_ma_on = 0; g_ctrlOf = g_me; g_ctrl = (uint64_t)mctrl; P(mctrl + 0xE8, mact); P(mact + 0x20, mrow);
        const uint32_t BLADE = 0x4DA8, FIRE = 0x4F42, SPIN = 0xAC06, KUNAI = 0x5D92, NONE = 0x80000000u; P(me + 0xB0, meTeam); P(mate + 0xB0, teams[0]); P(spirit + 0xB0, teams[1]); P(foe5 + 0xB0, teams[2]); I(teams[2] + 0x10, 1); I(mate + 4, 11); I(spirit + 4, 12); I(ball + 4, 13); I(ball2 + 4, 14);
        const int nWords = (int)(sizeof k_sp_words / sizeof k_sp_words[0]); CHECK(nWords == 56); for (int i = 0; i < nWords; ++i) CHECK(CcSpIs(k_sp_words[i]) && (!i || k_sp_words[i - 1] < k_sp_words[i]) && AoSkill(k_sp_words[i]) && !CcMaIs(k_sp_words[i]));
        CHECK(CcSpIs(BLADE) && CcSpIs(FIRE) && !CcSpIs(SPIN) && !CcSpIs(KUNAI) && !CcSpIs(NONE) && !CcSpIs(0x956C) && !CcSpIs(0xFFFFFFFFu));  // 956C: the burst counter
        SMOVE(BLADE); SSET("KiPulse", "Preset", "0"); CHECK(!g_sp_on && GOT(180805, me) == (void*)GameFade);
        SSET("GuardianSpirit", "Preset", "7"); const uint32_t purple = ColorPack(275, 85, 100); CHECK(g_sp_on && KpcOn() && KpcWant(g_cc_ini) && KpcC(KPC_SPIRIT) == purple); SSET("SlashSamurai", "Preset", "4");
        static const uint32_t own[] = {180805, 180815, 180817, 170003, 170107, 170082, 10064, 601, 402775}, no[] = {251, 420, 1000, 2050, 10500, 10530, 65300, 11820, 10560, 10740, 50004, 65914, 80304, 140090, 206482, 600904};
        for (int i = 0; i < 9; ++i) { SMOVE(BLADE); CHECK(GOT(own[i], me) == (void*)KpcPaintSpirit && ApFxShade(Cb(0)) == purple && ApFxIsPaint(Cb(0))); g_rb_color = (LONG)ColorPack(120, 100, 100); CHECK(ApFxShade(Cb(0)) == ColorPack(120, 100, 100)); g_rb_color = 0; SMOVE(BLADE); CHECK(GOT(own[i], foe5) != (void*)KpcPaintSpirit); SMOVE(SPIN); CHECK(GOT(own[i], me) != (void*)KpcPaintSpirit); }
        for (int i = 0; i < 16; ++i) { SMOVE(BLADE); CHECK(GOT(no[i], me) != (void*)KpcPaintSpirit); }
        // late ones: the player's own for a moment, no slash; a thing the attack sent out stays its own, also while the next skill runs
        SMOVE(FIRE); g_actorN = 0; CcSpTick(g_me, 5000); CHECK(SOF(180805, 1, ball, 4, 5000)); I(mrow + 0xDC, (int32_t)NONE); CHECK(SOF(180805, 2, me, 0, 5300) && !SOF(180805, 3, me, 0, 5500) && !SOF(10060, 4, me, 0, 5100) && SOF(180999, 5, ball2, 4, 7900));
        I(mrow + 0xDC, (int32_t)KUNAI); CcSpTick(g_me, 8000); CHECK(SOF(180999, 6, ball, 4, 9000) && SOF(180999, 7, ball2, 2, 9000) && !SOF(180999, 8, foe5 + 8, 4, 9000) && !SOF(180999, 9, ball, 4, 30000)); I(ball + 4, 99); CHECK(!SOF(180999, 10, ball, 4, 9000)); I(ball + 4, 13);
        // the spirit itself: a new character on the player's side; not a companion who was there, no enemy, nobody once another skill began, and not for ever
        g_actors[0] = g_me; g_actors[1] = (uint64_t)mate; g_actors[2] = (uint64_t)foe5; g_actorN = 3; SMOVE(FIRE); CHECK(!SOF(180999, 20, spirit, 0, 19000)); CcSpTick(g_me, 20000); CHECK(g_sp_wasN == 1 && SOF(180999, 21, spirit, 0, 20500) && SOF(80100, 22, spirit, 0, 20500) && !SOF(420, 23, spirit, 0, 20500) && !SOF(180999, 24, mate, 0, 20500) && !SOF(180999, 25, foe5, 0, 20500));
        I(mrow + 0xDC, (int32_t)SPIN); CcSpTick(g_me, 21000); CHECK(SOF(180999, 26, spirit, 0, 28400) && !SOF(180999, 27, spirit, 0, 28600)); g_actors[3] = (uint64_t)spirit; g_actorN = 4; I(mrow + 0xDC, (int32_t)FIRE); CcSpTick(g_me, 30000); CHECK(g_sp_wasN == 2 && SOF(180999, 28, spirit, 0, 30500) && !SOF(180999, 29, mate, 0, 30500));  // the same one again
        SMOVE(FIRE); g_actorN = 3; CcSpTick(g_me, 40000); I(mrow + 0xDC, (int32_t)KUNAI); CcSpTick(g_me, 40100); CHECK(!SOF(180999, 30, spirit, 0, 40200)); SMOVE(FIRE); g_actorN = 0; CcSpTick(g_me, 50000); CHECK(!SOF(180999, 31, spirit, 0, 50100)); CcSpTick(0, 50200); CHECK(!g_sp_seen);
        // size, RGB and outline of its own; off = the game's own, with the slash's colour where it had it; not found on a game version = nothing
        g_loose = 1; SSET("GuardianSpirit", "Size", "150"); SMOVE(BLADE); CHECK(SIZED(180805, me) == 15.f && SIZED(1000, me) == 10.f); SSET("GuardianSpirit", "Preset", "0"); SMOVE(BLADE); CHECK(SIZED(180805, me) == 15.f && Cb(0) == (void*)GameFade); SSET("GuardianSpirit", "Use", "0"); CHECK(!g_sp_on); SMOVE(BLADE); CHECK(SIZED(180805, me) == 10.f); g_loose = 0;
        SSET("GuardianSpirit", "Use", "1"); SSET("GuardianSpirit", "Size", "100"); SSET("GuardianSpirit", "Preset", "11"); SSET("GuardianSpirit", "Outline", "20"); CHECK(g_sp_on && ColorIsTurn((uint32_t)g_kpc_color[KPC_SPIRIT]) && CcOlOf(KPC_SPIRIT) == CCOL_SPIRIT && CcOlIs((void*)CcOlPaint6) == CCOL_SPIRIT + 1 && g_ol_size[CCOL_SPIRIT] == 20 && CcSpBody(170003) && !CcSpBody(180805));
        SMOVE(BLADE); g_ma_state = 2; CHECK(GOT(180805, me) == (void*)GameFade); g_ma_state = 1;
        P(me + 0xB0, (void*)(uintptr_t)hadTeam); g_sp_on = 0; g_sp_seen = 0; g_ma_state = 0; g_ctrlOf = 0; g_actorN = 0; g_loose = loose; g_fx_state = st; g_ol_state = ol; for (int k = 0; k < KPC_N; ++k) g_kpc_color[k] = 0;
        DeleteFileA(g_cc_ini); g_cc_ini[0] = 0; CcLookLoad("", 0, 1); CcOlLoad("", 0); }
    {   // the talismans: the weapon while one is on it, and what one throws or puts down; the player's own only
        char dir[MAX_PATH]; GetTempPathA(MAX_PATH, dir); snprintf(g_cc_ini, sizeof g_cc_ini, "%scc_talisman_%lu.ini", dir, GetCurrentProcessId()); DeleteFileA(g_cc_ini);
        #define YSET(sec, key, v) (WritePrivateProfileStringA(sec, key, v, g_cc_ini), KpcLoad(g_cc_ini, 0), CcLookLoad(g_cc_ini, 0, 1), CcOlLoad(g_cc_ini, 0), g_ta_on = KpcRead(g_cc_ini, KPC_TALISMAN) || CcLookRead(g_cc_ini, KPC_TALISMAN) || CcOlSize(g_cc_ini, CCOL_TALISMAN))
        #define THING(o, row, by) (I(o, (int32_t)((row) << 4 | 4)), P((o) + 0x260, (by)))
        uint8_t* rec; static uint8_t blade[0x270], foeBlade[0x270], shot[0x270], burst[0x270], foeShot[0x270], bomb[0x270], yctrl[0x200], yact[0x40], yrow[0x150]; void* const paint = (void*)KpcPaintTalisman; const uint32_t meWord = *(uint32_t*)me, foeWord = *(uint32_t*)foe, mode = g_cc_mode; g_cc_mode = 0x3C0; I(me + 0x3C0, 0); I(me, 0); I(foe, 0);
        const int st = g_fx_state, ol = g_ol_state, loose = g_loose; g_fx_state = g_ol_state = 1; g_loose = 0; g_ap_on = 0; g_fx_ap = 0; g_fx_color = 0; g_rb_color = 0; g_rb_on = 0; g_mod_on = 1; g_me = (uint64_t)me; g_ma_on = g_sp_on = 0; g_ma_state = 0;
        I(blade, 3); P(blade + 0x1E0, me); I(foeBlade, 3); P(foeBlade + 0x1E0, foe); THING(shot, 442012, blade); THING(burst, 1, shot); THING(foeShot, 442012, foe); THING(bomb, 2, me);
        const int nRows = (int)(sizeof k_ta_rows / sizeof k_ta_rows[0]); CHECK(nRows == 93); for (int i = 0; i < nRows; ++i) CHECK(CcTaRow(k_ta_rows[i]) && (!i || k_ta_rows[i - 1] < k_ta_rows[i])); CHECK(!CcTaRow(0) && !CcTaRow(1) && !CcTaRow(996964) && !CcTaRow(0xFFFFFFFu));
        g_ta_has = HasStatus; g_ta_state = 1; g_status = 0x38D3;
        YSET("KiPulse", "Preset", "0"); CHECK(!g_ta_on && GOT(80104, blade) == (void*)GameFade && GOT(180999, shot) == (void*)GameFade && GOT(10064, me) == (void*)GameFade);
        YSET("SlashSamurai", "Preset", "4"); CHECK(!g_ta_on); YSET("Talisman", "Preset", "7"); const uint32_t purple = ColorPack(275, 85, 100); CHECK(g_ta_on && KpcOn() && KpcWant(g_cc_ini) && KpcC(KPC_TALISMAN) == purple);
        g_rb_color = (LONG)ColorPack(120, 100, 100); const LONG was = g_ol_color[CCOL_TALISMAN]; g_ol_color[CCOL_TALISMAN] = 0; CHECK(KpcC(KPC_TALISMAN) == ColorPack(120, 100, 100)); CHECK(!CcOlC(CCOL_TALISMAN)); g_ol_color[CCOL_TALISMAN] = (LONG)purple; CHECK(CcOlC(CCOL_TALISMAN) == ColorPack(120, 100, 100)); g_rb_color = 0; CHECK(CcOlC(CCOL_TALISMAN) == purple); g_ol_color[CCOL_TALISMAN] = was;
        // the weapon: each of the four, only while it is on, only the element's glow and slash
        static const uint16_t four[] = {0x38D3, 0x00AF, 0x4CEB, 0x41AE};
        for (int i = 0; i < 4; ++i) { g_status = four[i]; CHECK(CcTaElement(g_me) == i + 1 && GOT(80104, blade) == paint && ApFxShade(Cb(0)) == purple && ApFxIsPaint(Cb(0)) && GOT(81903, blade) == paint && GOT(10064, me) == paint && GOT(10133, blade) == paint); }
        CHECK(GOT(10060, me) == (void*)KpcPaintSamurai && GOT(10061, me) == (void*)KpcPaintSamurai && GOT(80104, foeBlade) != paint && GOT(80104, me) != paint && GOT(10064, foe) != paint && GOT(82000, blade) != paint && GOT(79999, blade) != paint && GOT(1000, me) != paint && GOT(10500, me) != paint);
        g_status = 0x1234; CHECK(!CcTaElement(g_me) && GOT(80104, blade) == (void*)GameFade && GOT(10064, me) == (void*)KpcPaintSamurai); g_status = 0; CHECK(GOT(80104, blade) == (void*)GameFade);
        // thrown and shot: also what a shot starts itself, with no talisman on the weapon; no ninjutsu, no enemy's, nothing for ever in a ring
        static const uint32_t any[] = {180999, 601, 1000, 206482, 10740};
        for (int i = 0; i < 5; ++i) CHECK(GOT(any[i], shot) == paint && GOT(any[i], burst) == paint && GOT(any[i], foeShot) != paint && GOT(any[i], bomb) != paint && GOT(any[i], me) != paint);
        for (int i = 0; i < nRows; ++i) { THING(shot, k_ta_rows[i], me); CHECK(CcTaThing((uint64_t)shot, g_me)); } P(burst + 0x260, burst); CHECK(!CcTaThing((uint64_t)burst, g_me)); THING(burst, 442012, 0); CHECK(!CcTaThing((uint64_t)burst, g_me)); THING(burst, 1, shot);
        // a Martial Art keeps its colour on the slash, the shot keeps the talisman's; Arts Proficiency keeps the slash
        { const AoOffs offs = {0xE8, 0x20, 0xDC, 0x2}; g_ma_offs = offs; g_ma_state = 1; g_ctrlOf = g_me; g_ctrl = (uint64_t)yctrl; P(yctrl + 0xE8, yact); P(yact + 0x20, yrow); I(yrow + 0xDC, 0xAC06); g_ma_at = 0; g_ma_seen = 0; g_ma_other = 0; g_status = 0x41AE;
          YSET("MartialArts", "Preset", "1"); g_ma_on = 1; CHECK(GOT(10064, me) == (void*)KpcPaintMartial && GOT(180999, shot) == paint && GOT(80104, blade) == paint); I(yrow + 0xDC, (int32_t)0x80000000u); g_ma_at = 0; g_ma_seen = 0; memset(g_ma_run, 0, sizeof g_ma_run); CHECK(GOT(10064, me) == paint);
          YSET("MartialArts", "Preset", "0"); g_ma_on = 0; g_ma_state = 0; g_ctrlOf = 0; }
        g_fx_color = (LONG)ColorPack(0, 80, 100); g_fx_ap = (LONG64)g_me; CHECK(GOT(10064, me) != paint && GOT(80104, blade) == paint); g_fx_ap = 0; CHECK(GOT(10064, me) == paint); g_fx_color = 0;
        // size, outline and RGB of its own; off = the game's own; not found on a game version = the weapon stays as it is, a shot has its colour
        g_loose = 1; YSET("Talisman", "Size", "150"); CHECK(SIZED(180999, shot) == 15.f && SIZED(80104, blade) == 15.f && SIZED(1000, me) == 10.f); YSET("Talisman", "Preset", "0"); CHECK(g_ta_on && SIZED(180999, shot) == 15.f && Cb(0) == (void*)GameFade); YSET("Talisman", "Use", "0"); CHECK(!g_ta_on && SIZED(180999, shot) == 10.f && SIZED(80104, blade) == 10.f); g_loose = 0;
        YSET("Talisman", "Use", "1"); YSET("Talisman", "Size", "100"); CHECK(!g_ta_on); YSET("Talisman", "Preset", "11"); YSET("Talisman", "Outline", "20"); CHECK(g_ta_on && ColorIsTurn((uint32_t)g_kpc_color[KPC_TALISMAN]) && CcOlOf(KPC_TALISMAN) == CCOL_TALISMAN && CcOlIs((void*)CcOlPaint7) == CCOL_TALISMAN + 1 && g_ol_size[CCOL_TALISMAN] == 20);
        g_ta_state = 2; CHECK(GOT(80104, blade) == (void*)GameFade && GOT(10064, me) == (void*)KpcPaintSamurai && GOT(180999, shot) == paint);
        g_ta_has = 0; g_ta_state = 0; g_ta_on = 0; g_ta_seen = 0; g_status = 0; I(me, (int32_t)meWord); I(foe, (int32_t)foeWord); g_cc_mode = mode; g_loose = loose; g_fx_state = st; g_ol_state = ol; for (int k = 0; k < KPC_N; ++k) g_kpc_color[k] = 0;
        DeleteFileA(g_cc_ini); g_cc_ini[0] = 0; CcLookLoad("", 0, 1); CcOlLoad("", 0); (void)rec; }
    {   // RGB of a row and of its outline: the row turns in what already runs, its outline half a turn away, no other row, no glow, no preview
        char dir[MAX_PATH]; GetTempPathA(MAX_PATH, dir); snprintf(g_cc_ini, sizeof g_cc_ini, "%scc_turn_%lu.ini", dir, GetCurrentProcessId()); DeleteFileA(g_cc_ini);
        #define TSET(sec, key, v) (WritePrivateProfileStringA(sec, key, v, g_cc_ini), KpcLoad(g_cc_ini, 0), CcOlLoad(g_cc_ini, 0))
        const int st = g_fx_state, ol = g_ol_state; g_fx_state = g_ol_state = 1; g_rb_color = 0; g_rb_on = 0; g_loose = 0; g_ap_on = 0; g_fx_ap = 0; g_fx_color = 0; g_me = (uint64_t)me; g_kpc_perfectSeen = 0; g_mod_on = 1;
        for (uint32_t t = 0; t < 2 * COLOR_TURN_MS; t += 37) { CHECK(ColorNow(ColorTurnWord(100, 0), t) == ColorTurn(t) && ColorNow(ColorTurnWord(40, 1), t) == ((ColorTurn(t + COLOR_TURN_MS / 2) & 0x80FFFFFFu) | 40u << 24)); }
        for (int h = 0; h < 360; h += 5) for (int b = 1; b <= 100; b += 33) { const uint32_t c = ColorPack(h, 85, b); CHECK(!ColorIsTurn(c) && ColorNow(c, 1234) == c); }
        TSET("Shockwave", "Preset", "7"); TSET("Shockwave", "Outline", "20"); g_preview = 0; TSET("Shockwave", "Preset", "11"); TSET("Shockwave", "OutlineColor", "11");
        CHECK(!g_preview && !g_rb_color && !g_rb_lit && !g_runs && KpcOn() && ColorIsTurn((uint32_t)g_kpc_color[KPC_WAVE]) && !g_kpc_color[KPC_NORMAL] && !g_kpc_color[KPC_SLASH] && !ColorIsTurn((uint32_t)g_ol_color[CCOL_KI]));
        g_at = 0; CHECK(PULSE(601, me) == (void*)KpcPaintWave); I(g_leaf[0] + 4, 1); int moved = 0; uint32_t last = 0;
        for (int i = 0; i < 12; ++i) { memset(p, 0, 0x40); p[0x30] = p[0x31] = 200; KpcPaintWave(g_leaf[0], p); uint32_t c; memcpy(&c, p + 0x30, 4); moved += i && c != last; last = c; const uint32_t a = KpcC(KPC_WAVE), o = CcOlC(CCOL_WAVE); CHECK(!ColorIsTurn(a) && !ColorIsTurn(o) && (a & 0xFFFFFF) != (o & 0xFFFFFF)); Sleep(40); }
        CHECK(moved >= 10); g_at = 0; CHECK(PULSE(601, foe) == (void*)GameFade); g_at = 0; CHECK(PULSE(10500, me) == (void*)GameFade);
        TSET("Shockwave", "Use", "0"); CHECK(!KpcOn()); TSET("Shockwave", "Use", "1"); TSET("Shockwave", "Preset", "7"); CHECK(KpcC(KPC_WAVE) == ColorPack(275, 85, 100)); TSET("Shockwave", "Preset", "0"); TSET("Shockwave", "Outline", "0"); CHECK(!KpcOn() && !g_ol_any);
        WritePrivateProfileStringA("KiColor", "Preset", "11", g_cc_ini); CHECK(ColorIsTurn(CcRead(g_cc_ini, "KiColor")) && !CcRead(g_cc_ini, "KiPulse"));
        // RGB is a choice of every colour row
        { static const char* const rows[] = {"KiPulse", "Shockwave", "SlashSamurai", "SlashNinja", "MartialArts", "HandGlow", "AfterImageSamurai", "AfterImageNinja"}; for (int i = 0; i < 8; ++i) { WritePrivateProfileStringA(rows[i], "Preset", "11", g_cc_ini); CHECK(ColorIsTurn(CcRead(g_cc_ini, rows[i]))); }
          CHECK(ColorIsTurn(KpcRead(g_cc_ini, KPC_PERFECT))); WritePrivateProfileStringA("PerfectKiPulse", "Color", "12", g_cc_ini); CHECK(ColorIsTurn(KpcRead(g_cc_ini, KPC_PERFECT)));
          for (int k = 0; k < CCOL_N; ++k) { WritePrivateProfileStringA(k_ol[k].section, "OutlineColor", "11", g_cc_ini); WritePrivateProfileStringA(k_ol[k].section, "OutlineStrength", "40", g_cc_ini); CHECK(CcOlColor(g_cc_ini, k) == ColorTurnWord(40, 1)); }
          WritePrivateProfileStringA("Body", "YourColor", "11", g_cc_ini); WritePrivateProfileStringA("Body", "BossColor", "11", g_cc_ini); CcBoLoad(g_cc_ini); CHECK(ColorIsTurn(g_bo_color[0]) && ColorIsTurn(g_bo_color[1])); }
        g_fx_state = st; g_ol_state = ol; DeleteFileA(g_cc_ini); g_cc_ini[0] = 0; }
    printf(g_bad ? "ap_fx_walk_test: %d FAILED\n" : "ap_fx_walk_test: PASS\n", g_bad);
    return g_bad != 0;
}
