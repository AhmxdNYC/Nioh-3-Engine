// red_moves.h - [Spawns] NewRedAttacks: other attacks are the burst attacks (user 2026-12-28: "previous red attacks become normal and new attacks get the burst counter property", like Nioh 2).
// 0 (default) = as in the game. Which attacks: red_moves_gen.h, made by fixed rules, the same for everybody
// (user 2026-12-29: "moves that aren't multi-hit combos ... a quick punish here and there but not interrupting long strings"): ONE swing that stands alone, melee, first hit from frame 40, can be guarded, no grab, no projectile.
//   1 to 3 of them each, by how many attacks the enemy has (bosses at least 2 where they have them), besides grabs and attacks that cannot be guarded, which stay red. The game's red strings are normal now, also where nothing takes their place, as long as one good red one is left; nobody is left without any.
//   A swing the AI can go on from (Takeda's two swipes) counts as alone: the counter comes before what follows. Where an enemy has no such swing: a light one, else the shortest there is, else he keeps his own.
// How the game does it (exe 6B2D0427): a move file in memory is one "set": [set+1E8] = its attacks, [set+1F0] = how many. An attack: +0 id, +20 row, +30 set, +50 {list, start, count} of its transitions.
//   red        bit 0x2000 of row +4, copied to controller +1060 bit 0x0B when the attack begins (6B7855); or an event of type F1 in one of the 16 event slots of the row (+40: id, frame, length)
//   glow       events 10254 / 10255 (effect 99117) or 10544 / 10546, in the slots too. They are read out of the row in every frame (3DBEE8).
//              A few (One-eyed Oni, Yoki, Karasu Tengu, Enki) have it in the effect of the animation instead: row +34 (32 bits), -1 on the normal twin of the same attack
//   countered  transitions "in the red state" (3D7) + "hit by a burst counter" (407 / 408) lead to his stagger. Many files have them on every attack, others on the red ones only: those attacks get them here (5D278 reads the list).
//              A few humans (Masakage, human Takeda) send every hit through one shared act that holds them: nothing to add there. Some files (Kunimatsu, a Skeleton Warrior, a Bakegani)
//              have no such stagger at all, on no attack: there only the red state and the glow move (nrx 0), and what a burst counter does is what it did before
//   second swing only (red 2, user 2027-01-01 about Yoritomo's two dashes: "The second swing of that can be red instead"): no bit 0x2000, but event 10545 (type F1, red on) and 10249 (type F2, red off) with the
//              glow beside them, after the first hit window ends and after the second one ends. The stagger asks for the red state, so the first swing cannot be countered. The game does the same itself (4E44 of 28900D68, 4E30 of 30B3D498).
// So nothing is hooked: these few values change in memory, all of one file at once, and go back when the row is off, in co-op, or when the mod is off. No file, no save, no HP, Ki or damage.
// A file is only touched if every one of its attacks here looks exactly as the game ships it (hash). Its transition lists may hold more than the game's own: another mod's additions stay where they are. Whoever reads the row (Style Meter, move lists) sees the new state. Test: tests/ai/red_moves_test.c.
#pragma once
#include "red_moves_gen.h"
enum { RM_BIT = 0x2000, RM_RED = 0x3D7, RM_HIT = 0x26, RM_MAXLIST = 400, RM_NBLK = 4096, RM_EXTRA = 32 };
#define RM_NOFX 0xFFFFFFFFu   // row +34: no effect with the animation
enum { RM_NOT = -1, RM_GAME = 0, RM_OURS = 1, RM_MIXED = 2 };
static uint32_t RmHash(const uint8_t* b, int n) { uint32_t h = 2166136261u; while (n--) h = (h ^ *b++) * 16777619u; return h; }
static uint16_t RmU16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
static void RmPut(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
// One attack: v = its flags (row +4) and its 16 slots (row +40), 98 bytes. RM_GAME, RM_OURS, RM_MIXED (some of it), RM_NOT = something else stands there
static uint16_t RmFlags(const RmRow* r) { return (uint16_t)(r->red == 1 ? r->flags | RM_BIT : r->flags & ~RM_BIT); }   // his flags with the change on
static int RmForm(const RmRow* r, const uint8_t* v) {
    uint8_t t[98]; memcpy(t, v, sizeof t); int ours = 0, all = 0; const uint16_t fl = RmU16(t), want = RmFlags(r);
    if (want != r->flags) { ++all; if (fl == want) ++ours; else if (fl != r->flags) return RM_NOT; RmPut(t, r->flags); } else if (fl != r->flags) return RM_NOT;
    for (int s = 0, k = 0; s < 16; ++s) if (r->mask >> s & 1) { uint8_t* e = t + 2 + 6 * s; const uint16_t ev = r->red == 2 ? 0 : kRmEv[r->ev + k], id = RmU16(e); ++k; ++all;
        if (r->red == 2) { const RmPart* q = &kRmPart[r->ev + k - 1]; if (!memcmp(e, q->now, 6)) ++ours; else if (memcmp(e, q->was, 6)) return RM_NOT; memcpy(e, q->was, 6); }   // id, frame and length all have to be known
        else if (r->red) { if (id == ev) ++ours; else if (id != 0xFFFF) return RM_NOT; RmPut(e, 0xFFFF); RmPut(e + 2, 0); RmPut(e + 4, 0xFFFF); }
        else { if (id == 0xFFFF) ++ours; else if (id != ev) return RM_NOT; RmPut(e, ev); } }
    return RmHash(t, 98) != r->hash ? RM_NOT : !ours ? RM_GAME : ours == all ? RM_OURS : RM_MIXED;
}
#ifndef RX_PURE_ONLY
static int g_rm_bad; static volatile LONG g_rm_nset, g_rm_nctr;
// our transition lists, by attack: mem = what he had (n0 of them) + the new list (n1); p, start = where the old one stood
static struct { uint64_t obj, *mem, p; uint16_t start, n0, n1; } g_rm_blk[RM_NBLK]; static int g_rm_nblk, g_rm_next;
static uint64_t RmObj(uint64_t set, const RmRow* r) {   // the attack in this set, checked: 0 = no
    uint64_t a = *(uint64_t*)(set + 0x1E8), o = a ? *(uint64_t*)(a + 8ull * r->idx) : 0, w = o ? *(uint64_t*)(o + 0x20) : 0;
    return w && *(uint32_t*)o == r->act && *(uint64_t*)(o + 0x30) == set && *(uint16_t*)(w + 0xC) == r->act ? o : 0;
}
static int RmCond(uint64_t t, uint16_t c) { for (int i = 0; i < 5; ++i) if (*(uint16_t*)(t + 0x20 + 2 * i) == c) return 1; return 0; }
// Has it the stagger? RM_*. Told by what is IN the list, not by where it stands: another mod may have moved it and put attacks of its own in, before us or after us (the Skill Mod does that to many
// enemies when they load; until 2026-12-28 all of those were left alone). All transitions of the game must be there, in order. at = where ours belong
static int RmList(uint64_t set, const RmFile* f, const RmRow* r, uint64_t o, int* at) {
    const uint64_t all = *(uint64_t*)(set + 0xB0), p = *(uint64_t*)(o + 0x50), tr = *(uint64_t*)(set + 0x110); const int n = *(uint16_t*)(o + 0x5A); if (!all || !p || n < r->ntr || n > r->ntr + f->nrx + RM_EXTRA) return RM_NOT;
    const uint64_t *raw = (const uint64_t*)(all + 8ull * r->start), *cur = (const uint64_t*)(p + 8ull * *(uint16_t*)(o + 0x58)); if (r->ins >= r->ntr || !RmCond(raw[r->ins], RM_HIT)) return RM_NOT;
    int k = 0, cnt = 0, pos = -1;
    for (int i = 0; i < n; ++i) { int x = 0; while (x < f->nrx && cur[i] != *(uint64_t*)(tr + 8ull * f->rx[x])) ++x;
        if (x < f->nrx) { if (x != cnt++) return RM_NOT; continue; }
        if (k < r->ntr && cur[i] == raw[k]) { if (k++ == r->ins) pos = i; } }
    if (k != r->ntr || (cnt && cnt != f->nrx)) return RM_NOT;
    *at = pos; return cnt ? RM_OURS : RM_GAME;
}
static int RmFileForm(uint64_t set, const RmFile* f, int* same, uint32_t* odd) {   // the whole file: RM_*. same = how many of its attacks look right, odd = the first that does not
    int g = 0, u = 0, bad = 0; const uint64_t tr = *(uint64_t*)(set + 0x110); *same = 0; *odd = 0; if (!tr) return RM_NOT;
    for (int i = 0; i < f->n; ++i) { const RmRow* r = &kRmRow[f->first + i]; const uint64_t o = RmObj(set, r); int s = RM_NOT;
        if (o) { const uint64_t w = *(uint64_t*)(o + 0x20); uint8_t v[98]; memcpy(v, (void*)(w + 4), 2); memcpy(v + 2, (void*)(w + 0x40), 96); s = RmForm(r, v);
            if (s != RM_NOT) { g += s != RM_OURS; u += s != RM_GAME; if (r->fx != RM_NOFX) { const uint32_t x = *(uint32_t*)(w + 0x34); if (x != r->fx && x != RM_NOFX) s = RM_NOT; g += x == r->fx; u += x != r->fx; } } }
        if (s == RM_NOT) { if (!bad++) *odd = r->act; } else ++*same; }
    if (bad) return RM_NOT;
    // only now: another file with as many attacks may have fewer transitions
    for (int i = 0; i < f->nrx; ++i) { const uint64_t t = *(uint64_t*)(tr + 8ull * f->rx[i]); if (!t || *(uint16_t*)t != f->to[i] || !RmCond(t, RM_RED)) return RM_NOT; }
    for (int i = 0; i < f->n; ++i) { const RmRow* r = &kRmRow[f->first + i]; int at; if (r->ins == 0xFFFF) continue; const int s = RmList(set, f, r, RmObj(set, r), &at); if (s == RM_NOT) { *odd = r->act; return s; } g += s == RM_GAME; u += s == RM_OURS; }
    return g && u ? RM_MIXED : u ? RM_OURS : RM_GAME;
}
static const RmFile* RmFind(uint64_t set, int* form) {
    const uint32_t n = *(uint32_t*)(set + 0x1F0); int s; uint32_t a; for (int i = 0; i < RM_NFILE; ++i) if (kRmFile[i].rows == n && (*form = RmFileForm(set, &kRmFile[i], &s, &a)) != RM_NOT) return &kRmFile[i];
    return 0;
}
static const RmFile* RmMissed(uint64_t set, uint32_t* odd) {   // one of ours that something else has changed: half of its attacks still look right. Any other file with as many attacks is none of ours: 0
    const uint32_t n = *(uint32_t*)(set + 0x1F0); int s; for (int i = 0; i < RM_NFILE; ++i) if (kRmFile[i].rows == n) { RmFileForm(set, &kRmFile[i], &s, odd); if (2 * s >= kRmFile[i].n) return &kRmFile[i]; }
    return 0;
}
// The list is read by the game while we change it: the new block holds the old list first, so any mix of old and new place and length reads right
static int RmListSet(uint64_t set, const RmFile* f, const RmRow* r, uint64_t o, int on) {
    int at = -1; const int st = RmList(set, f, r, o, &at); if (st == (on ? RM_OURS : RM_GAME)) return 1; if (st == RM_NOT || at < 0) return 0;
    const uint64_t p = *(uint64_t*)(o + 0x50); const int start = *(uint16_t*)(o + 0x58), n = *(uint16_t*)(o + 0x5A), n1 = on ? n + f->nrx : n - f->nrx; int k = 0; while (k < g_rm_nblk && g_rm_blk[k].obj != o) ++k;
    if (!on && k < g_rm_nblk && p == (uint64_t)g_rm_blk[k].mem - 8ull * g_rm_blk[k].start && start == g_rm_blk[k].start + g_rm_blk[k].n0 && n == g_rm_blk[k].n1) {   // still as we left it: back to exactly what was there
        *(volatile uint32_t*)(o + 0x58) = (uint32_t)g_rm_blk[k].start | (uint32_t)g_rm_blk[k].n0 << 16; MemoryBarrier(); *(volatile uint64_t*)(o + 0x50) = g_rm_blk[k].p; return 1; }
    if (start + n > 0xFFFF || n > RM_MAXLIST) return 0;
    uint64_t m0[2 * RM_MAXLIST + 8]; const uint64_t *cur = (const uint64_t*)(p + 8ull * start), tr = *(uint64_t*)(set + 0x110); int w = n; memcpy(m0, cur, 8u * n);
    for (int i = 0; i < n; ++i) { int mine = 0; if (on && i == at) for (int j = 0; j < f->nrx; ++j) m0[w++] = *(uint64_t*)(tr + 8ull * f->rx[j]); if (!on) for (int j = 0; j < f->nrx; ++j) mine |= cur[i] == *(uint64_t*)(tr + 8ull * f->rx[j]); if (!mine) m0[w++] = cur[i]; }
    if (k == g_rm_nblk) { if (g_rm_nblk < RM_NBLK) ++g_rm_nblk; else k = g_rm_next++ % RM_NBLK; g_rm_blk[k].obj = o; g_rm_blk[k].mem = 0; }   // full: the oldest is forgotten, its list stays where it is
    uint64_t* m = g_rm_blk[k].mem;   // written once and never again or given back, the game or the other mod may still read it. A few KB; the same enemy loaded at the same place finds his old one
    if (!m || g_rm_blk[k].n0 != n || g_rm_blk[k].n1 != n1 || memcmp(m, m0, 8u * w)) { m = (uint64_t*)HeapAlloc(GetProcessHeap(), 0, 8u * w); if (!m) return 0; memcpy(m, m0, 8u * w); }
    g_rm_blk[k].mem = m; g_rm_blk[k].p = p; g_rm_blk[k].start = (uint16_t)start; g_rm_blk[k].n0 = (uint16_t)n; g_rm_blk[k].n1 = (uint16_t)n1; MemoryBarrier();
    *(volatile uint64_t*)(o + 0x50) = (uint64_t)m - 8ull * start; MemoryBarrier(); *(volatile uint32_t*)(o + 0x58) = (uint32_t)(start + n) | (uint32_t)n1 << 16; return 1;
}
static int RmApply(uint64_t set, const RmFile* f, int on) {   // the file was checked just before. 1 = everything stands as wanted
    int ok = 1;
    for (int i = 0; i < f->n; ++i) { const RmRow* r = &kRmRow[f->first + i]; const uint64_t o = RmObj(set, r), w = *(uint64_t*)(o + 0x20);
        if (r->ins != 0xFFFF) ok &= RmListSet(set, f, r, o, on);
        for (int s = 0, k = 0; s < 16; ++s) if (r->mask >> s & 1) { volatile uint16_t* e = (volatile uint16_t*)(w + 0x40 + 6 * s); if (r->red == 2) { const RmPart* q = &kRmPart[r->ev + k++]; const uint16_t* z = on ? q->now : q->was; e[0] = 0xFFFF; MemoryBarrier(); e[1] = z[1]; e[2] = z[2]; MemoryBarrier(); e[0] = z[0]; continue; }
            const uint16_t ev = kRmEv[r->ev + k]; if (r->red && on) { e[1] = k ? r->off : r->on; e[2] = 0xFFFF; MemoryBarrier(); e[0] = ev; } else if (r->red) { e[0] = 0xFFFF; MemoryBarrier(); e[1] = 0; e[2] = 0xFFFF; } else e[0] = on ? 0xFFFF : ev; ++k; }
        if (r->fx != RM_NOFX) *(volatile uint32_t*)(w + 0x34) = on ? RM_NOFX : r->fx;
        *(volatile uint16_t*)(w + 4) = on ? RmFlags(r) : r->flags; }
    return ok;
}
// Is this act of his a burst attack now, whether he is in it or not? Out of the row itself, so it is right with the row on and off. 1 / 0, -1 = not known. For everything that asks "is it a red one"
static __attribute__((noinline, unused)) int RmRedAct(uint64_t ctrl, uint32_t act) {
    __try { const uint64_t cur = *(uint64_t*)(ctrl + 0xE8), set = cur ? *(uint64_t*)(cur + 0x30) : 0, a = set ? *(uint64_t*)(set + 0x1E8) : 0; if (!a) return -1; const uint32_t n = *(uint32_t*)(set + 0x1F0); if (n > 4096) return -1;
        for (uint32_t i = 0; i < n; ++i) { const uint64_t o = *(uint64_t*)(a + 8ull * i); if (*(uint32_t*)o != act) continue; const uint64_t w = *(uint64_t*)(o + 0x20); if (*(uint16_t*)(w + 4) & RM_BIT) return 1; for (int s = 0; s < 16; ++s) if (*(uint16_t*)(w + 0x40 + 6 * s) == 10545) return 1; return 0; } }
    __except (EXCEPTION_EXECUTE_HANDLER) { } return -1; }
static const RmRow* RmRowOf(const RmFile* f, uint32_t act) { for (int i = 0; i < f->n; ++i) if (kRmRow[f->first + i].act == act) return &kRmRow[f->first + i]; return 0; }
static uint64_t RmSetOf(uint64_t ctrl) { uint64_t o = 0, s = 0; return ctrl && Rd64(ctrl + 0xE8, &o) && o && Rd64(o + 0x30, &s) ? s : 0; }
static int g_rm_said[RM_NFILE]; static struct { uint64_t c; const RmFile* f; uint32_t act, last; int ours, lit; } g_rm_e[48];   // last: the last attack he was in
static int RmEnt(uint64_t c) { for (int i = 0; i < 48; ++i) if (g_rm_e[i].c == c) return i; return -1; }
static int RmWant(void) { return g_rm_on && g_am_want && lg_on() && !g_on.on; }   // also in Boss Match and a Boss Rush: it is no part of the overhaul's numbers
static __attribute__((noinline)) void RmLook(const uint64_t* l, int n, int want, uint64_t mine) {   // every 200 ms: the files of the enemies around, all of a file at once
    uint64_t done[48]; const RmFile* df[48]; int dform[48], nd = 0; 
    for (int k = 0; k < 48; ++k) { int here = 0; for (int i = 0; i < n; ++i) here |= l[i] == g_rm_e[k].c; if (!here) memset(&g_rm_e[k], 0, sizeof g_rm_e[k]); }
    for (int i = 0; i < n && i < 48; ++i) { const uint64_t set = RmSetOf(RxCtrl(l[i])); int k = 0, e = RmEnt(l[i]); if (e < 0 && (e = RmEnt(0)) < 0) continue; g_rm_e[e].c = l[i]; g_rm_e[e].f = 0; g_rm_e[e].ours = 0; if (!set || set == mine) continue;
        while (k < nd && done[k] != set) ++k;
        if (k == nd) { int form = RM_NOT; const RmFile* f = RmFind(set, &form); done[nd] = set; df[nd] = f; dform[nd++] = form;
            if (!f && want) { static uint8_t told[RM_NFILE]; uint32_t odd = 0; const RmFile* q = RmMissed(set, &odd); if (q && !told[q - kRmFile]) { told[q - kRmFile] = 1; Log("RED ATTACKS NOT CHANGED: %s (file %08X): attack 0x%X does not look as in the game any more (another mod?): he keeps his red attacks", q->who, q->key, odd); } }
            if (f && form != (want ? RM_OURS : RM_GAME)) {
                int busy = 0; if (!g_on.on) for (int j = 0; j < n && !busy; ++j) { const uint64_t ct = RxCtrl(l[j]); busy = RmSetOf(ct) == set && RmRowOf(f, ActIdOf(ct)); }   // somebody is in one of these attacks: when it is over
                if (!busy) { const int ok = RmApply(set, f, want); int now = RM_NOT; const RmFile* g = RmFind(set, &now); dform[k] = now; InterlockedIncrement(&g_rm_nset); const int fi = (int)(f - kRmFile);
                    if (!ok || g != f || now != (want ? RM_OURS : RM_GAME)) { if (want) RmApply(set, f, 0); g_rm_bad = 9; Log("RED ATTACKS: %s (file %08X) did not take the change (%d, form %d): put back, off for this session", f->who, f->key, ok, now); return; }
                    if (g_rm_said[fi] != want + 1) { g_rm_said[fi] = want + 1; int a = 0; for (int q = 0; q < f->n; ++q) a += kRmRow[f->first + q].red != 0; Log("RED ATTACKS %s: %s (file %08X): %d attacks are red now, %d red ones normal", want ? "changed" : "as in the game again", f->who, f->key, want ? a : f->n - a, want ? f->n - a : a); } } } }
        g_rm_e[e].f = df[k]; g_rm_e[e].ours = dform[k] == RM_OURS; }
}
static __attribute__((noinline)) void RmTick(void) {
    static ULONGLONG last; static int had; if (g_rm_bad) return; const int want = RmWant(); if (!want && !had) return;   // never switched on: nothing is read at all
    const uint64_t me = PlayerChar(); if (!me) return; uint64_t l[48]; const int n = RxNear(l, 48, me, RX_NEARMAX); const ULONGLONG now = GetTickCount64();
    if (now - last >= (g_on.on ? 50u : 200u)) { last = now; had = 1; RmLook(l, n, want, RmSetOf(RxCtrl(me))); if (g_rm_bad) return; }
    for (int i = 0; i < n; ++i) { const int e = RmEnt(l[i]); if (e < 0 || !g_rm_e[e].f || !g_rm_e[e].ours) continue; const uint64_t ct = RxCtrl(l[i]); const uint32_t act = ActIdOf(ct);
        { const RmRow* p = act < 0xFFFFu ? RmRowOf(g_rm_e[e].f, act) : 0; if ((p && p->red == 2) || g_rm_e[e].lit) {   // red for the second swing only: say when it goes on and off, and at which frame of the attack (controller +40, what the events are timed by: 3DC156)
            uint64_t b = 0; float fr = 0; Rd64(ct + 0x1060, &b); RxRdF(ct + 0x40, &fr); const int lit = p && p->red == 2 && (b >> 0xB & 1); static int nt;
            if (lit != g_rm_e[e].lit) { g_rm_e[e].lit = lit; if (nt++ < 1000) Log("RED ATTACKS %s %p: red %s in 0x%X at frame %.0f%s", g_rm_e[e].f->who, (void*)l[i], lit ? "ON" : "OFF", act, fr, p && p->red == 2 ? lit ? " (wanted 110: after the first dash)" : " (wanted 160: after the second dash)" : " of the next act"); } } }
        if (act == g_rm_e[e].act || act >= 0xFFFFu) continue;
        const RmFile* f = g_rm_e[e].f; const RmRow* r = RmRowOf(f, act); const uint32_t was = g_rm_e[e].act, from = g_rm_e[e].last; g_rm_e[e].act = act; const char* boss = RxHasBossBar(l[i]) ? " BOSS" : ""; static int nl;
        int hit = 0, again = 0; for (int q = 0; q < f->nrx; ++q) { hit |= f->to[q] == act; again |= f->to[q] == was; }
        if (hit && !again && was) { const RmRow* w = RmRowOf(f, from); InterlockedIncrement(&g_rm_nctr);   // out of the attack itself or through the shared "hit" act
            if (nl++ < 4000) Log("RED ATTACKS%s %s %p: stagger 0x%X out of 0x%X, his last changed attack was 0x%X (%s); %ld so far", boss, f->who, (void*)l[i], act, was, from, !w ? "none yet" : w->red ? "a new red one" : "red in the game, normal now", g_rm_nctr); }
        else if (r) { g_rm_e[e].last = act; uint64_t bits = 0; Rd64(ct + 0x1060, &bits); if (nl++ < 4000) Log("RED ATTACKS%s %s %p: begins 0x%X, %s, red state %d", boss, f->who, (void*)l[i], act, r->red == 2 ? "red for its second swing only" : r->red ? "red now (normal in the game)" : "normal now (red in the game)", (int)(bits >> 0xB & 1)); } }
}
#endif
