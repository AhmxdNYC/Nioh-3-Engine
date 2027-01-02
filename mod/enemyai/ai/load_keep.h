// load_keep.h - a load does not always take the new bosses, their company and the groups on empty ground away (user 2027-01-02: two Tsuchigumo at Matsuo-taisha). A warp on the same map is so short that the game can leave them
// standing, while the summon tool gives its list up ("the load frees every dynamic actor") and field_boss.h / empty_ground.h forget who they had: the next one came beside the old one. elite.h ElLoadKeep has done this since
// 2026-12-28 for the enemies of groups and ambushes, but knows nobody from here (no ElLast).
// Written down in the first frame of a load, before FbTick and EgTick forget them; in its last frame, before they call anybody, who is still there goes. Only the same actor with the same handle and the same character (ElSame):
// never somebody of the game or of another mod. Part pure: tests/ai/load_keep_test.c.
#pragma once
#include <stdint.h>
#define LK_MAX 96
typedef struct { uint64_t c; uint32_t h, chr; uint8_t boss; } LkOne;
typedef struct { LkOne e[LK_MAX]; int n; } LkList;
// may he outlive this load? He stood there, was just being built, or the tool has already given him up because of this load. A dead one, or one taken away on purpose, is not ours to remove
static int LkMay(int state, int why, uint32_t handle, int loading, int alive, int gone, int byLoad) { return handle && (state == alive || state == loading || (state == gone && why == byLoad)); }
static int LkAdd(LkList* l, uint64_t c, uint32_t h, uint32_t chr, int boss) {
    if (!c || !h || !chr || l->n >= LK_MAX) return 0; for (int i = 0; i < l->n; ++i) if (l->e[i].c == c || l->e[i].h == h) return 0;
    LkOne* e = &l->e[l->n++]; e->c = c; e->h = h; e->chr = chr; e->boss = (uint8_t)(boss != 0); return 1; }
static const LkOne* LkFind(const LkList* l, uint64_t c) { for (int i = 0; i < l->n; ++i) if (l->e[i].c == c) return &l->e[i]; return 0; }
#ifndef RX_PURE_ONLY
static LkList g_lk;
static void LkNote(int id, int boss, const uint64_t* l, int n) {
    const N3SummonApi* s = AiSummon(); N3EnemyInfo in; if (!s || !id) return; memset(&in, 0, sizeof in); in.size = sizeof in;
    if (!s->enemy_info(id, &in) || !LkMay(in.state, in.why, in.handle, N3_BS_LOADING, N3_BS_ALIVE, N3_BS_GONE, N3_EW_LOAD)) return;
    const struct ElLast* e = ElLastOf(in.handle); if (e && e->chr == in.chr) return;   // ElLoadKeep has him
    for (int i = 0; i < n; ++i) if (ElSame(l[i], in.handle, in.chr)) { LkAdd(&g_lk, l[i], in.handle, in.chr, boss); return; } }
static void LkTick(void) {   // right before FbTick
    static int was; const int ld = AiLoading(); if (ld == was) return; was = ld; uint64_t l[RX_LIST_GUARD]; const int n = RxList(l, RX_LIST_GUARD);
    if (ld) { g_lk.n = 0;
        for (int i = 0; i < FB_ALL; ++i) for (int k = 0; k < 4; ++k) LkNote(g_fb[i].id[k], !k, l, n);
        for (int i = 0; i < FB_NWITH; ++i) for (int k = 0; k < 4; ++k) LkNote(g_fw[i].id[k], 0, l, n);
        for (int i = 0; i < EG_N; ++i) for (int k = 0; k < EG_MAX; ++k) LkNote(g_eg[i].id[k], 0, l, n);
        return; }
    int b = 0, o = 0; for (int i = 0; i < n; ++i) { const LkOne* e = LkFind(&g_lk, l[i]); if (!e || !ElSame(l[i], e->h, e->chr)) continue; ((void (*)(uint64_t))GrFn(0x681E9C))(l[i]); if (e->boss) ++b; else ++o; }
    if (b || o) Log("LOAD: %d new boss(es) and %d of their company or of the empty ground had outlived the load (of %d who were there when it began): removed", b, o, g_lk.n);
    g_lk.n = 0; }
#endif
