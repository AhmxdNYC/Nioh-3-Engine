// red_moves_test.c - ai/red_moves.h: the generated table keeps its rules; one attack is recognised as the game's, ours, half changed or foreign; with N3_RED_DUMP (the real move files, not in the repo) every file
// is changed and put back in memory laid out as in the game.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include "../../../common/gamerva.h"
static uintptr_t TestRva(uintptr_t rva);
#define Grva TestRva
#define GrFn(r) ((void*)(B + TestRva(r)))
#include "../../enemyai.c"
#include "red_links_gen.h"
#undef Grva
static uintptr_t TestRva(uintptr_t rva) { return rva & 0; }
static int fails;
#define CK(c) do { if (!(c)) { if (fails++ < 20) printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
typedef struct { uint32_t key, n, nt; uint8_t *rows, *orig, *objs, *objs0; uint64_t set[64], *ptr, *lists, *tp; } F;
static uint8_t* Zero(size_t n) { return (uint8_t*)calloc(1, n + 64); }
static void Load(F* f, const uint8_t** at) {   // set, attacks, rows, one array of all lists: as the game builds them
    const uint8_t* p = *at; memcpy(&f->key, p, 12); p += 12; const size_t rs = 0x150u * (size_t)f->n; f->rows = Zero(rs); f->orig = Zero(rs); memcpy(f->rows, p, rs); memcpy(f->orig, p, rs); p += rs;
    f->objs = Zero(0xF0u * (size_t)f->n); f->objs0 = Zero(0xF0u * (size_t)f->n); f->ptr = (uint64_t*)Zero(8u * (size_t)f->n); f->tp = (uint64_t*)Zero(8u * (size_t)f->nt); const uint8_t* q = p; size_t tot = 0;
    for (uint32_t i = 0; i < f->n; ++i) { uint16_t c; memcpy(&c, q, 2); tot += c; q += 2 + 2 * c; }
    uint8_t* tr = Zero(0x80u * (size_t)f->nt); memcpy(tr, q, 0x80u * (size_t)f->nt); for (uint32_t i = 0; i < f->nt; ++i) f->tp[i] = (uint64_t)(tr + 0x80u * i);
    f->lists = (uint64_t*)Zero(8 * tot); size_t w = 0;
    for (uint32_t i = 0; i < f->n; ++i) { uint8_t *o = f->objs + 0xF0u * i, *r = f->rows + 0x150u * i; uint16_t c, t; memcpy(&c, p, 2); p += 2; f->ptr[i] = (uint64_t)o; *(uint32_t*)o = *(uint16_t*)(r + 0xC); *(uint64_t*)(o + 0x20) = (uint64_t)r; *(uint64_t*)(o + 0x30) = (uint64_t)f->set;
        *(uint64_t*)(o + 0x50) = (uint64_t)f->lists; *(uint16_t*)(o + 0x58) = (uint16_t)w; *(uint16_t*)(o + 0x5A) = c; for (int k = 0; k < c; ++k, p += 2) { memcpy(&t, p, 2); f->lists[w++] = f->tp[t]; } }
    memcpy(f->objs0, f->objs, 0xF0u * (size_t)f->n); p += 0x80u * (size_t)f->nt; *at = p; f->set[0xB0 / 8] = (uint64_t)f->lists; f->set[0x110 / 8] = (uint64_t)f->tp; f->set[0x1E8 / 8] = (uint64_t)f->ptr; f->set[0x1F0 / 8] = f->n; }
static int Same(const F* f) { return !memcmp(f->rows, f->orig, 0x150u * (size_t)f->n) && !memcmp(f->objs, f->objs0, 0xF0u * (size_t)f->n); }
static uint64_t* List(const uint8_t* o, int* n) { *n = *(uint16_t*)(o + 0x5A); return (uint64_t*)*(uint64_t*)(o + 0x50) + *(uint16_t*)(o + 0x58); }
static int g_wide, g_fx, g_cut, g_second;
// two files may be the same in all we look at (two Jailer Oni): then it does not matter which one is found
static int Twin(const RmFile* a, const RmFile* b) { if (a->n != b->n || a->nrx != b->nrx || memcmp(a->rx, b->rx, sizeof a->rx) || memcmp(a->to, b->to, sizeof a->to)) return 0;
    for (int i = 0; i < a->n; ++i) { RmRow x = kRmRow[a->first + i], y = kRmRow[b->first + i]; for (int k = 0; k < x.nev; ++k) if (kRmEv[x.ev + k] != kRmEv[y.ev + k]) return 0; x.ev = y.ev = 0; if (memcmp(&x, &y, sizeof x)) return 0; } return 1; }
static void Changed(F* f, const RmFile* m) {   // everything that differs from the game's own is what the table says
    for (uint32_t i = 0; i < f->n; ++i) { const RmRow* r = 0; for (int k = 0; k < m->n; ++k) if (kRmRow[m->first + k].idx == i) r = &kRmRow[m->first + k];
        const uint8_t *a = f->rows + 0x150u * i, *b = f->orig + 0x150u * i, *o = f->objs + 0xF0u * i; if (!r) { CK(!memcmp(a, b, 0x150) && !memcmp(o, f->objs0 + 0xF0u * i, 0xF0)); continue; }
        const uint32_t fa = *(const uint32_t*)(a + 0x34), fb = *(const uint32_t*)(b + 0x34); CK(r->fx == RM_NOFX ? fa == fb : fa == RM_NOFX && fb == r->fx && !r->red); g_fx += r->fx != RM_NOFX;
        CK(!memcmp(a, b, 4) && !memcmp(a + 6, b + 6, 0x2E) && !memcmp(a + 0x38, b + 0x38, 8) && !memcmp(a + 0xA0, b + 0xA0, 0xB0)); CK((RmU16(a + 4) & RM_BIT) == (r->red == 1 ? RM_BIT : 0)); int on = 0, off = 0, ended = 0, nn, on0; uint64_t *l = List(o, &nn), *l0 = List(f->objs0 + 0xF0u * i, &on0);
        for (int s = 0; s < 16; ++s) { const uint16_t id = RmU16(a + 0x40 + 6 * s), fr = RmU16(a + 0x42 + 6 * s); on += id == 10254 || id == 10544; off += id == 10255 || id == 10546; if (id == 10255 || id == 10546) ended = fr; }
        if (r->red == 2) { int f1 = 0, f2 = 0, lit = 0; for (int s = 0; s < 16; ++s) { const uint16_t id = RmU16(a + 0x40 + 6 * s), fr = RmU16(a + 0x42 + 6 * s); CK(id != 10250 && id != 10251); if (id == 10545) f1 += fr == r->on; if (id == 10249) f2 += fr == r->off; if (id == 10254) lit += fr == r->on; }
            CK(on == 1 && off == 1 && ended == r->off && f1 == 1 && f2 == 1 && lit == 1); ++g_second; }
        else if (r->red) { CK(on == 1 && off == 1 && ended > r->on && ended == r->off); } else CK(!on && !off);
        int w = 0; for (int k = 0; k < on0; ++k) { if (nn != on0 && k == r->ins) for (int j = 0; j < m->nrx; ++j) CK(l[w++] == f->tp[m->rx[j]]); CK(l[w++] == l0[k]); } CK(w == nn); CK((nn != on0) == (r->ins != 0xFFFF)); g_wide += nn != on0; } }
// Another mod (the Skill Mod does this when an enemy loads, seen in the running game 2026-12-28): every list with a hit reaction moves to a place of its own, one more transition in front of the first hit
static uint8_t g_alien[0x80];
static void Alien(F* f) { for (uint32_t i = 0; i < f->n; ++i) { uint8_t* o = f->objs + 0xF0u * i; int n, at = 0; uint64_t* l = List(o, &n); while (at < n && !RmCond(l[at], RM_HIT)) ++at; if (at == n) continue;
    uint64_t* m = (uint64_t*)Zero(8 * (size_t)(n + 1)); memcpy(m, l, 8u * at); m[at] = (uint64_t)g_alien; memcpy(m + at + 1, l + at, 8u * (n - at)); *(uint64_t*)(o + 0x50) = (uint64_t)m - 8ull * *(uint16_t*)(o + 0x58); *(uint16_t*)(o + 0x5A) = (uint16_t)(n + 1); } }
static void Plus(const F* f, const RmFile* m, int on, int alien) {   // the lists: all of the game's in order, his exactly so often, ours together or not at all
    for (int q = 0; q < m->n; ++q) { const RmRow* r = &kRmRow[m->first + q]; int n, n0, k = 0, a = 0, x = 0; if (r->ins == 0xFFFF) continue; uint64_t *l = List(f->objs + 0xF0u * r->idx, &n), *l0 = List(f->objs0 + 0xF0u * r->idx, &n0);
        for (int i = 0; i < n; ++i) if (l[i] == (uint64_t)g_alien) ++a; else if (k < n0 && l[i] == l0[k] && (!on || x == 0 || x == m->nrx)) { if (k++ == r->ins) CK(x == (on ? m->nrx : 0)); } else { CK(x < m->nrx && l[i] == f->tp[m->rx[x]]); ++x; }
        CK(k == n0 && a == alien && x == (on ? m->nrx : 0)); } }
static uint8_t g_chr[8][0x500]; static uint64_t g_comp[8][16], g_ctl[8][0x240];
static uint64_t Man(int k, F* f, uint32_t i) { *(uint64_t*)(g_chr[k] + 0x3B0) = (uint64_t)g_comp[k]; g_comp[k][1] = (uint64_t)g_ctl[k]; g_ctl[k][0xE8 / 8] = f->ptr[i]; return (uint64_t)g_chr[k]; }
int main(void) {
    InitializeCriticalSection(&g_logcs);
    // the table
    int red = 0, was = 0, most = 0, none = 0; for (int i = 0; i < RM_NFILE; ++i) { const RmFile* f = &kRmFile[i]; int a = 0; CK(f->nrx <= 8 && f->n >= 1 && f->first + f->n <= RM_NROW && f->rows <= 4096); for (int j = 0; j < i; ++j) CK(kRmFile[j].key != f->key);
        for (int k = 0; k < f->n; ++k) { const RmRow* r = &kRmRow[f->first + k]; CK(r->idx < f->rows && r->act >= 0x4E20 && r->act < 0x8000); for (int q = 0; q < k; ++q) CK(kRmRow[f->first + q].idx != r->idx); a += r->red != 0; int bits = 0; for (int s = 0; s < 16; ++s) bits += r->mask >> s & 1; CK(bits == r->nev);
            if (r->red == 2) {   // Yoritomo's two dashes: hits at frame 96 to 107 and 143 to 158 (second_swing.py checks that against the move file). Red after the first, before the second, off after it; the stagger was there
                CK(kRmFile[i].key == 0xFA5FBD42u && r->on > 107 && r->on < 143 && r->off >= 158 && r->off < 180 && r->nev == 4 && r->ev + 4 <= RM_NPART && r->ins == 0xFFFF && r->fx == RM_NOFX); int have = 0;
                for (int s = 0; s < 4; ++s) { const RmPart* q = &kRmPart[r->ev + s]; const int z = q->now[0] == 10545 ? 1 : q->now[0] == 10249 ? 2 : q->now[0] == 10254 ? 4 : q->now[0] == 10255 ? 8 : 0; CK(z && q->now[1] == (z == 1 || z == 4 ? r->on : r->off) && q->now[2] == 0xFFFF); have |= z; } CK(have == 15); }
            else if (r->red) { ++red; CK(!(r->flags & RM_BIT) && r->nev == 2 && r->off >= r->on + 40); CK((kRmEv[r->ev] == 10254 && kRmEv[r->ev + 1] == 10255) || (kRmEv[r->ev] == 10544 && kRmEv[r->ev + 1] == 10546)); CK(r->ins == 0xFFFF || (f->nrx && r->ins < r->ntr)); CK(r->fx == RM_NOFX); } else { ++was; CK(r->ins == 0xFFFF); } }
        most = a > most ? a : most; none += !a; }   // a file without a new red one keeps a single one of the game's own (checked against the move files by the generator's verify.py)
    CK(red >= 100 && was >= 200 && red < was && most <= 8 && none < 20);   // fewer red ones than in the game
    // each file carries the name of who really uses it (character table), and a boss is measured as a boss: until 2026-12-29 the DLC bosses had no name and counted as ordinary enemies, so two had one single red attack too few
    CK(sizeof kRmLink / sizeof *kRmLink == RM_NFILE);
    for (int i = 0; i < RM_NFILE; ++i) { const char *p = kRmFile[i].who, *names = 0; for (unsigned k = 0; k < sizeof kRmLink / sizeof *kRmLink; ++k) if (kRmLink[k].key == kRmFile[i].key) names = kRmLink[k].names; CK(names && *p); if (!names) continue;
        while (*p) { char w[64]; int n = 0; w[n++] = '|'; while (*p && *p != ',' && n < 62) w[n++] = *p++; w[n++] = '|'; w[n] = 0; if (*p == ',') p += 2; const int ok = strstr(names, w) != 0; if (!ok) printf("%08X is called %s, but used by %s\n", kRmFile[i].key, w, names); CK(ok); } }
    { int oni = 0, tsu = 0, gone = 0; for (int i = 0; i < RM_NFILE; ++i) for (int k = 0; k < kRmFile[i].n; ++k) { const RmRow* r = &kRmRow[kRmFile[i].first + k]; if (kRmFile[i].key == 0x7ED542B0u) oni += r->red; if (kRmFile[i].key == 0x4CDEB8A0u) { tsu += r->red; gone |= r->act == 0x4E62; } }
      CK(oni == 2 && tsu == 1 && !gone); }   // Onryoki of DLC 2: two new ones; Tsuchigumo: a new one, and his own single 4E62 stays red
    { int dash = 0, realm = 0; for (int i = 0; i < RM_NFILE; ++i) for (int k = 0; kRmFile[i].key == 0xFA5FBD42u && k < kRmFile[i].n; ++k) { const RmRow* y = &kRmRow[kRmFile[i].first + k]; const uint32_t a = y->act; realm |= a == 0x4E42 || y->red == 1; if (y->red == 2) dash += a == 0x4E6C || a == 0x4E6D || a == 0x4E6E || a == 0x4EAC || a == 0x4EAD || a == 0x4EAE; }
      CK(dash == 6 && !realm); }   // the way into the Dark Realm is not red any more, both forms of the dashes are
    // one attack with a red second swing: known as the game's, as ours, half done, foreign in the id, the frame or the length
    for (int i = 0; i < RM_NROW; ++i) if (kRmRow[i].red == 2) { RmRow q = kRmRow[i]; uint8_t w[98], g[98]; memset(w, 0xFF, sizeof w); RmPut(w, q.flags); int at[4], n = 0; for (int s = 0; s < 16; ++s) { RmPut(w + 4 + 6 * s, 0); if (q.mask >> s & 1) { at[n] = 2 + 6 * s; memcpy(w + at[n], kRmPart[q.ev + n].was, 6); ++n; } }
        CK(n == 4); q.hash = RmHash(w, 98); memcpy(g, w, 98); CK(RmForm(&q, w) == RM_GAME); for (int s = 0; s < 4; ++s) { memcpy(w + at[s], kRmPart[q.ev + s].now, 6); if (s < 3) CK(RmForm(&q, w) == RM_MIXED); } RmPut(w, RmFlags(&q)); CK(RmForm(&q, w) == RM_OURS && !(RmU16(w) & RM_BIT));
        for (int z = 0; z < 6; z += 2) { w[at[1] + z] ^= 1; CK(RmForm(&q, w) == RM_NOT); w[at[1] + z] ^= 1; } g[at[2] + 2] ^= 1; CK(RmForm(&q, g) == RM_NOT); }
    // one attack
    uint8_t v[98]; memset(v, 0xFF, sizeof v); RmPut(v, 0x41); for (int s = 0; s < 16; ++s) RmPut(v + 4 + 6 * s, 0); const RmRow* r = 0; for (int i = 0; i < RM_NROW && !r; ++i) if (kRmRow[i].red == 1) r = &kRmRow[i]; RmRow t = *r; t.flags = 0x41; t.mask = 3; t.hash = RmHash(v, 98);
    CK(RmForm(&t, v) == RM_GAME); RmPut(v, 0x2041); CK(RmForm(&t, v) == RM_MIXED); RmPut(v + 2, kRmEv[t.ev]); RmPut(v + 8, kRmEv[t.ev + 1]); CK(RmForm(&t, v) == RM_OURS); v[50] ^= 1; CK(RmForm(&t, v) == RM_NOT); v[50] ^= 1; RmPut(v + 2, 7); CK(RmForm(&t, v) == RM_NOT); RmPut(v + 2, kRmEv[t.ev]); RmPut(v, 0x43); CK(RmForm(&t, v) == RM_NOT);
    // one burst attack at a time (burst.h) asks the attack itself: what is red NOW counts, not what the game ships. 4E43 of the gaki is normal in the game, 4E3F red (burst_acts_gen.h)
    { static uint8_t row[3][0x150], ob[3][0x60]; static uint64_t set[64], ptr[3], ct[0x240]; static const uint16_t id[3] = {0x4E3F, 0x4E43, 0x4E50}; int gf = -1; for (int i = 0; i < RX_NFILES; ++i) if (kRxFileKey[i] == 0x4F99765Fu) gf = i;
        for (int i = 0; i < 3; ++i) { *(uint32_t*)ob[i] = id[i]; *(uint64_t*)(ob[i] + 0x20) = (uint64_t)row[i]; *(uint64_t*)(ob[i] + 0x30) = (uint64_t)set; ptr[i] = (uint64_t)ob[i]; for (int e = 0; e < 16; ++e) RmPut(row[i] + 0x40 + 6 * e, 0xFFFF); } set[0x1E8 / 8] = (uint64_t)ptr; set[0x1F0 / 8] = 3; ct[0xE8 / 8] = ptr[0]; const uint64_t c = (uint64_t)ct;
        RmPut(row[0] + 4, RM_BIT); CK(gf >= 0 && BuIs(gf, 0x4E3F) && !BuIs(gf, 0x4E43)); CK(BuNow(c, gf, 0x4E3F) && !BuNow(c, gf, 0x4E43) && BuHere((uint64_t)row[0]) && !BuHere((uint64_t)row[1]));   // as shipped
        RmPut(row[0] + 4, 0); RmPut(row[1] + 4, RM_BIT); CK(!BuNow(c, gf, 0x4E3F) && BuNow(c, gf, 0x4E43) && !BuHere((uint64_t)row[0]) && BuHere((uint64_t)row[1]));   // changed: the other way round
        RmPut(row[2] + 0x40 + 6 * 5, 10545); CK(BuNow(c, gf, 0x4E50) && BuHere((uint64_t)row[2]) && BuNow(c, -1, 0x4E50));   // red by its event only; a move file no table knows
        set[0x1F0 / 8] = 0; CK(BuNow(c, gf, 0x4E3F) && !BuNow(c, -1, 0x4E3F)); ct[0xE8 / 8] = 0; CK(BuNow(c, gf, 0x4E3F) && !BuNow(c, gf, 0x4E43) && !BuNow(c, gf, 0xFFFF)); CK(!BuHere(8) && !BuHere(0)); }   // not in his table, nothing to read: the list of the game
    // off by itself, and never in co-op
    g_rm_on = 0; CK(!RmWant()); g_rm_on = 1; g_on.on = 1; CK(!RmWant()); g_on.on = 0; g_am_want = 0; CK(!RmWant()); g_am_want = 1;
    const char* dn = getenv("N3_RED_DUMP"); FILE* fp = dn ? fopen(dn, "rb") : 0;
    if (fp) { fseek(fp, 0, SEEK_END); const long sz = ftell(fp); rewind(fp); uint8_t* d = (uint8_t*)malloc((size_t)sz); CK(fread(d, 1, (size_t)sz, fp) == (size_t)sz); fclose(fp); uint32_t nf; memcpy(&nf, d, 4); const uint8_t* at = d + 4; int seen = 0, other = 0; static F fs[600];
        for (uint32_t i = 0; i < nf; ++i) { F* f = &fs[i]; Load(f, &at); int form = 9; const RmFile* m = RmFind((uint64_t)f->set, &form); int want = -1; for (int k = 0; k < RM_NFILE; ++k) if (kRmFile[k].key == f->key) want = k;
            if (want < 0) { uint32_t odd; CK(!m); const RmFile* z = RmMissed((uint64_t)f->set, &odd); if (z) printf("file %08X looks like %s %08X\n", f->key, z->who, z->key); ++other; continue; }
            CK(m && (m == &kRmFile[want] || Twin(m, &kRmFile[want])) && form == RM_GAME); if (!m) continue; ++seen;
            for (int round = 0; round < 2; ++round) { CK(RmApply((uint64_t)f->set, m, 1)); CK(RmFind((uint64_t)f->set, &form) == m && form == RM_OURS); Changed(f, m); CK(RmApply((uint64_t)f->set, m, 1)); Changed(f, m); CK(RmApply((uint64_t)f->set, m, 0)); CK(Same(f)); CK(RmFind((uint64_t)f->set, &form) == m && form == RM_GAME); }
            // his lists changed by another mod: before us, after us, and both
            { uint8_t* before = Zero(0xF0u * (size_t)f->n); const uint64_t s = (uint64_t)f->set; Alien(f); memcpy(before, f->objs, 0xF0u * (size_t)f->n); CK(RmFind(s, &form) == m && form == RM_GAME); CK(RmApply(s, m, 1)); CK(RmFind(s, &form) == m && form == RM_OURS); Plus(f, m, 1, 1);
                CK(RmApply(s, m, 0)); CK(!memcmp(before, f->objs, 0xF0u * (size_t)f->n)); CK(RmFind(s, &form) == m && form == RM_GAME); Plus(f, m, 0, 1);
                memcpy(f->objs, f->objs0, 0xF0u * (size_t)f->n); CK(RmApply(s, m, 1)); Alien(f); CK(RmFind(s, &form) == m && form == RM_OURS); Plus(f, m, 1, 1); CK(RmApply(s, m, 0)); CK(RmFind(s, &form) == m && form == RM_GAME); Plus(f, m, 0, 1);
                for (int round = 0; round < 3; ++round) { CK(RmApply(s, m, 1)); CK(RmFind(s, &form) == m && form == RM_OURS); Plus(f, m, 1, 1); CK(RmApply(s, m, 0)); CK(RmFind(s, &form) == m && form == RM_GAME); Plus(f, m, 0, 1); }
                memcpy(f->objs, f->objs0, 0xF0u * (size_t)f->n); CK(Same(f)); free(before);
                for (int q = 0; q < m->n; ++q) { const RmRow* w = &kRmRow[m->first + q]; if (w->ins == 0xFFFF) continue; uint32_t odd = 0; *(uint16_t*)(f->objs + 0xF0u * w->idx + 0x5A) -= 1; CK(!RmFind(s, &form) && RmMissed(s, &odd) && odd == w->act); *(uint16_t*)(f->objs + 0xF0u * w->idx + 0x5A) += 1; ++g_cut; break; } }   // one of the game's own is missing: left alone, and the log says who
            const int bi = kRmRow[m->first].idx; f->rows[0x150 * bi + 4] ^= 1; CK(!RmFind((uint64_t)f->set, &form)); f->rows[0x150 * bi + 4] ^= 1;   // a changed file is nobody's
            // the look at the enemies: two of this file. One in a changed attack: it waits; then all at once. The player's own file: never. Co-op: back at once, attack or not
            const uint32_t idle = 0, atk = (uint32_t)bi; uint64_t l[2] = {Man(0, f, idle), Man(1, f, atk)};
            RmLook(l, 2, 1, 0); CK(Same(f)); Man(1, f, idle); RmLook(l, 2, 1, (uint64_t)f->set); CK(Same(f)); RmLook(l, 2, 1, 0); CK(!Same(f) && g_rm_e[RmEnt(l[0])].ours); Changed(f, m);
            CK(RmRedAct((uint64_t)g_ctl[0], kRmRow[m->first].act) == (kRmRow[m->first].red != 0));
            Man(1, f, atk); RmLook(l, 2, 0, 0); CK(!Same(f)); g_on.on = 1; RmLook(l, 2, 0, 0); CK(Same(f)); g_on.on = 0; CK(!g_rm_bad); }
        CK(seen == RM_NFILE && g_second >= 6); printf("red_moves_test: %d real files changed and put back, %d others left alone, %d lists made longer, %d lists kept, %d effects of an animation taken off, %d with lists of another mod\n", seen, other, g_wide / 5, g_rm_nblk, g_fx / 5, g_cut); }
    if (!fails) puts("red_moves_test: ok"); return fails != 0;
}
