// arena_scan.h - #23436/#23447/#23451/#23479: the arena table derived in-process from the game's own data files at startup.
// Pure C (stdio + malloc + math), no game addresses: reads <game>/archive (archive_NN.bin + lfm_order_NN.bin bundles, loose XX/<hash> files),
// the LFM id table, the mission table (0x198-byte records), per mission its enemy tables (+0x54/+0x58, 0x138 B), PlacementBox table (+0x5C,
// 0xA0 B), start point table (+0x6C, 0xA4 B) and script (+0x50, trigger boxes tested with Player::IsEnter* / Wait_Invade* / Loop_*).
// A C port of tools/n3lfm.py + tools/auto_arena.py + rematch_catalog.pick_fight_start / pick_arena: same rules, same rows (checked offline by
// mod/Nioh3Training/tests/arena_scan_test.c against the Python generator). The known file paths are only the fast path: when they fail (a patch moved them) the
// tables are found again by structure. Every archive_*.bin present is indexed, so DLC bundles are seen without a code change.
// Host: define AS_LOG(fmt, ...) before including (default: nothing). Entry: AsScan(gameDir, cb, ctx) -> rows found (< 0 = data not readable).
#ifndef ARENA_SCAN_H
#define ARENA_SCAN_H
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#ifndef AS_LOG
#define AS_LOG(...) ((void)0)
#endif

// Parts, in this order (each uses the ones above it): inflate, LFM archive reader, tables, arena walls; below: mission -> rows.
#include "arena_inflate.h"
#include "arena_lfm.h"
#include "arena_tables.h"
#include "arena_walls.h"
static const char* const AS_BAD_TRIG[] = {"BGM", "JUKE", "ITEM", "GUEST", "INV", "SILENCE", "CLEAR", "VOICE", "TALK", "NOKATANA", "NO_KATANA", 0};
static int AsHasAny(const char* u, const char* const* k) { for (; *k; ++k) if (strstr(u, *k)) return 1; return 0; }
static void AsUpperCopy(char* d, const char* s, size_t cap) { snprintf(d, cap, "%s", s); AsUpper(d); }
static void AsEnemies(AsMis* m, const uint8_t* et, size_t n) {
    uint32_t c = AsTab(et, n, AS_EREC); if (!c) return;
    size_t pool = 8 + (size_t)c * AS_EREC;
    for (uint32_t j = 0; j < c; ++j) {
        const uint8_t* e = et + 8 + (size_t)j * AS_EREC;
        m->en = (AsPt*)AsPush(m->en, &m->nen, sizeof(AsPt)); AsPt* p = &m->en[m->nen - 1];
        uint32_t no = AsU32(e + 0x134);
        if (pool + no < n) { size_t l = strnlen((const char*)et + pool + no, n - pool - no); snprintf(p->name, sizeof p->name, "%.*s", (int)(l < 127 ? l : 127), (const char*)et + pool + no); }
        p->pid = AsU32(e); p->chr = AsU32(e + 4); p->fl = e[0x9C];
        for (int k = 0; k < 3; ++k) p->pos[k] = AsR0(AsF32(e + 0x40 + 4 * k));
        p->yaw = AsR1(AsF32(e + 0x4C));
    }
}
static inline __attribute__((always_inline)) void AsMissionStarts(AsMis* m, uint8_t* d, size_t n) {
    const uint32_t srec = AsTab(d, n, 0xA8) ? 0xA8u : (uint32_t)AS_SREC;
    for (uint32_t j = 0, c = AsTab(d, n, srec); j < c; ++j) {
        const uint8_t* s = d + 8 + (size_t)j * srec; m->st = (AsPt*)AsPush(m->st, &m->nst, sizeof(AsPt)); AsPt* p = &m->st[m->nst - 1];
        p->id = AsU32(s); p->flags = AsU32(s + 8); p->sub = AsU32(s + 0xC);
        for (int k = 0; k < 3; ++k) p->pos[k] = AsR0(AsF32(s + 0x40 + 4 * k));
        p->yaw = AsR1(AsF32(s + 0x4C));
    }
}
static inline __attribute__((always_inline)) void AsMissionBoxes(AsMis* m, uint8_t* d, size_t n, uint32_t c, size_t pool, int64_t* trig, int ntrig) {
    for (uint32_t j = 0; j < c; ++j) {
        const uint8_t* b = d + 8 + (size_t)j * AS_BREC; uint32_t no = AsU32(b + 0x9C);
        if (pool + no >= n) break;
        char nm[64], u[600]; size_t l = strnlen((const char*)d + pool + no, n - pool - no);
        char raw[512]; snprintf(raw, sizeof raw, "%.*s", (int)(l < 511 ? l : 511), (const char*)d + pool + no);
        AsUpperCopy(u, raw, sizeof u); AsName(nm, (const uint8_t*)raw, sizeof raw);
        AsPt v; memset(&v, 0, sizeof v); v.id = AsU32(b);
        for (int k = 0; k < 3; ++k) { v.pos[k] = AsR0(AsF32(b + 0x10 + 4 * k)); v.ext[k] = AsR0(AsF32(b + 0x28 + 4 * k)); }
        v.yaw = AsR1(AsF32(b + 0x20)); snprintf(v.name, sizeof v.name, "%s", nm);
        if (AsSetHas(trig, ntrig, (int64_t)v.id)) { m->trig = (AsPt*)AsPush(m->trig, &m->ntrig, sizeof(AsPt)); m->trig[m->ntrig - 1] = v; }
        static const char* const ab[] = {"AREA", "BOX", "BARRIER", 0}, *const bj[] = {"BGM", "JUKE", "ITEM", 0};
        if (strstr(u, "BOSS") && AsHasAny(u, ab) && !AsHasAny(u, bj)) { m->box = (AsPt*)AsPush(m->box, &m->nbox, sizeof(AsPt)); m->box[m->nbox - 1] = v; }
    }
}
static void AsMission(AsLfm* L, const AsIdTab* E, const uint8_t* r, AsMis* m) {
    memset(m, 0, sizeof *m);
    m->mid = r[0x158] | (r[0x159] << 8); m->kind = r[0x15A]; m->world = r[0x15C]; m->flags = AsU32(r + 0x40); m->nameId = AsU32(r + 0x70);
    uint32_t ids[8]; for (int k = 0; k < 8; ++k) ids[k] = AsU32(r + 0x50 + 4 * k);
    const char* sp = AsIdPath(E, ids[0]);
    m->shipped = sp != 0; for (int k = 1; k < 7; ++k) if (ids[k] && !AsIdPath(E, ids[k])) m->shipped = 0;
    size_t n; uint8_t* d;
    for (int k = 1; k <= 2; ++k) { d = AsGet(L, AsIdPath(E, ids[k]), &n); AsEnemies(m, d, n); free(d); }
    d = AsGet(L, AsIdPath(E, ids[7]), &n);
    AsMissionStarts(m, d, n);
    free(d);
    int64_t* trig = 0; int ntrig = 0;
    d = AsGet(L, sp, &n);
    if (d) {
        m->inventory = AsInventoryScript(d, n); ntrig = AsScriptTrig(d, n, &trig);
        uint32_t w[64]; const int nw = AsScriptArenaWalls(d, n, w, 64); for (int k = 0; k < nw; ++k) AsWallsAdd(m->mid, w[k]);  // TASK #156432
        free(d);
    }
    d = AsGet(L, AsIdPath(E, ids[3]), &n);
    uint32_t c = AsTab(d, n, AS_BREC);
    size_t pool = 8 + (size_t)c * AS_BREC;
    AsMissionBoxes(m, d, n, c, pool, trig, ntrig);
    free(d); free(trig);
}
static void AsMisFree(AsMis* m) { free(m->en); free(m->st); free(m->box); free(m->trig); }

// ---------------------------------------------------------------- picks (rematch_catalog.pick_fight_start / pick_arena, auto_arena.field_point)
static double AsDist(const double* a, const double* b) { double x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return sqrt(x * x + y * y + z * z) / 100.0; }
typedef struct { const AsPt* s; int kind; int conf; double dist; uint32_t box; } AsStart;   // kind 0 mission start, 1 retry, 2 shrine, 3 spawn, 4 gadget; conf 2 high 1 medium 0 low
static const double* g_as_bp;
static int AsCmpStart(const void* a, const void* b) {
    const AsPt* x = *(const AsPt* const*)a, *y = *(const AsPt* const*)b;
    int fx = fabs(x->pos[1] - g_as_bp[1]) > 500, fy = fabs(y->pos[1] - g_as_bp[1]) > 500; if (fx != fy) return fx - fy;
    double dx = AsDist(x->pos, g_as_bp), dy = AsDist(y->pos, g_as_bp); if (dx != dy) return dx < dy ? -1 : 1;
    return x->id < y->id ? -1 : x->id > y->id;
}
static int AsPickStart(const AsMis* m, const AsPt* boss, AsStart* o) {
    if (!m->nst) return 0;
    const double* bp = boss->pos; memset(o, 0, sizeof *o);
    if (m->nst == 1) { o->s = &m->st[0]; o->kind = 0; o->dist = AsDist(o->s->pos, bp); o->conf = o->dist <= 30 ? 2 : o->dist <= 80 ? 1 : 0; return 1; }
    const AsPt** ok = (const AsPt**)malloc(m->nst * sizeof(AsPt*)); int nok = 0;
    for (int i = 0; i < m->nst; ++i) if (!(m->st[i].flags & 0x200)) ok[nok++] = &m->st[i];
    g_as_bp = bp; qsort(ok, nok, sizeof(AsPt*), AsCmpStart);
    int found = 0;
    for (int i = 0; i < nok && !found; ++i) { double d = AsDist(ok[i]->pos, bp); if ((ok[i]->flags & 0x40) && d <= 40) { o->s = ok[i]; o->kind = 1; o->conf = 2; o->dist = d; found = 1; } }
    for (int i = 0; i < nok && !found; ++i) {
        double d = AsDist(ok[i]->pos, bp); uint32_t k = ok[i]->sub;
        if (d >= 8 && (((k == 0 || k == 908) && d <= 40) || ((k == 906 || k == 907 || k == 909) && d <= 60))) { o->s = ok[i]; o->kind = (k == 906 || k == 907 || k == 909) ? 2 : k == 0 ? 3 : 4; o->conf = 1; o->dist = d; found = 1; }
    }
    for (int i = 0; i < nok && !found; ++i) {
        double d = AsDist(ok[i]->pos, bp); uint32_t k = ok[i]->sub;
        if (d <= 120) { o->s = ok[i]; o->kind = (k == 906 || k == 907 || k == 909) ? 2 : k == 0 ? 3 : 4; o->conf = 0; o->dist = d; found = 1; }
    }
    free(ok); return found;
}
static int AsCmpBox(const AsPt* a, const AsPt* b, const double* bp) { double x = AsDist(a->pos, bp), y = AsDist(b->pos, bp); if (x != y) return x < y ? -1 : 1; return a->id < b->id ? -1 : a->id > b->id; }
static int AsPickArena(const AsMis* m, const AsPt* boss, const AsStart* f, double* out /* x y z yaw */) {
    const double* bp = boss->pos; const AsPt* best = 0; char u[80];
    for (int i = 0; i < m->ntrig; ++i) {
        AsUpperCopy(u, m->trig[i].name, sizeof u);
        if (strstr(u, "BOSS") && !AsHasAny(u, AS_BAD_TRIG) && AsDist(m->trig[i].pos, bp) <= 40 && (!best || AsCmpBox(&m->trig[i], best, bp) < 0)) best = &m->trig[i];
    }
    if (!best) for (int i = 0; i < m->nbox; ++i) {
        AsUpperCopy(u, m->box[i].name, sizeof u);
        if (AsDist(m->box[i].pos, bp) <= 40 && !AsHasAny(u, AS_BAD_TRIG) && (!best || AsCmpBox(&m->box[i], best, bp) < 0)) best = &m->box[i];
    }
    if (!best) return 0;
    const double* c = best->pos, *ext = best->ext, *sp = f->s->pos; double a = best->yaw * 3.14159265358979323846 / 180.0;
    double dx = sp[0] - c[0], dz = sp[2] - c[2];
    double lx = dx * cos(a) - dz * sin(a), lz = dx * sin(a) + dz * cos(a), hx = ext[0] / 2, hz = ext[2] / 2;
    double t = fmin(fmin(lx != 0 ? hx / fabs(lx) : 1e9, lz != 0 ? hz / fabs(lz) : 1e9), 1.0);
    double wx = c[0] + dx * t * 0.6, wz = c[2] + dz * t * 0.6;
    double hs = hypot(sp[0] - wx, sp[2] - wz), hb = hypot(bp[0] - wx, bp[2] - wz);
    double wy = (sp[1] * hb + bp[1] * hs) / (hs + hb != 0 ? hs + hb : 1) + 100;
    if (fabs(sp[1] - bp[1]) > 500) wy = bp[1] + 100;
    double lo = c[1] - ext[1] / 2, hi = c[1] + ext[1] / 2;
    if (!(lo <= wy && wy <= hi) && lo <= bp[1] + 100 && bp[1] + 100 <= hi) wy = bp[1] + 100;
    out[0] = wx; out[1] = wy; out[2] = wz; out[3] = atan2(bp[0] - wx, bp[2] - wz) * 180.0 / 3.14159265358979323846;
    return 1;
}
static uint32_t AsNearestStart(const AsMis* m, const double* pos) {
    const AsPt* best = 0; int anyOk = 0;
    for (int i = 0; i < m->nst; ++i) if (!(m->st[i].flags & 0x200)) anyOk = 1;
    for (int i = 0; i < m->nst; ++i) {
        if (anyOk && (m->st[i].flags & 0x200)) continue;
        if (!best) { best = &m->st[i]; continue; }
        double a = AsDist(m->st[i].pos, pos), b = AsDist(best->pos, pos);
        if (a < b || (a == b && m->st[i].id < best->id)) best = &m->st[i];
    }
    return best ? best->id : 0;
}

// ---------------------------------------------------------------- rows (auto_arena.build_rows without the committed-table carry-over)
typedef struct { uint32_t mission, start, chr, placement; uint8_t world; double p[4], b[3]; char kind[8], id[16]; } AsRow;
typedef void (*AsRowFn)(const AsRow* r, void* ctx);
static int AsValid(const AsPt* e) { return e->chr > 0 && e->chr < 0xFFFFFFFFu && e->pid > 0 && e->pid < 0xFFFFFFFFu && isfinite(e->pos[0]) && isfinite(e->pos[1]) && isfinite(e->pos[2]) && (e->pos[0] != 0 || e->pos[1] != 0 || e->pos[2] != 0); }
static int AsHasBossWord(const char* nm) { char u[160]; AsUpperCopy(u, nm, sizeof u); return strstr(u, "BOSS") != 0; }
static int AsIsBoss(const AsPt* e) { return AsValid(e) && ((e->fl & 4) || AsHasBossWord(e->name)); }
static const AsPt* AsOpponent(const AsMis* m) {
    const AsPt* one = 0; int nv = 0, nz = 0; const AsPt* z = 0;
    for (int i = 0; i < m->nen; ++i) {
        if (!AsValid(&m->en[i])) continue;
        ++nv; one = &m->en[i]; char u[160]; AsUpperCopy(u, m->en[i].name, sizeof u);
        if (!strstr(u, "ZAKO")) { ++nz; if (!z) z = &m->en[i]; }
    }
    if (nv == 1) return one;
    return nz == 1 && nv > 1 ? z : 0;
}
typedef struct { uint32_t* chr; int n; } AsChrSet;
static int AsChrHas(const AsChrSet* s, uint32_t c) { for (int i = 0; i < s->n; ++i) if (s->chr[i] == c) return 1; return 0; }
static void AsChrAdd(AsChrSet* s, uint32_t c) { if (!AsChrHas(s, c)) { s->chr = (uint32_t*)realloc(s->chr, (s->n + 1) * 4); s->chr[s->n++] = c; } }
static void AsEmit(const AsMis* m, const AsPt* e, const char* id, AsChrSet* have, AsRowFn cb, void* ctx) {
    AsRow r; memset(&r, 0, sizeof r); AsStart f; double ar[4];
    const AsPt* bp = e; for (int k = 0; k < m->nen; ++k) if (m->en[k].pid == e->pid) bp = &m->en[k];   // the generator's {pid: record} map keeps the last record of a pid
    int hasF = AsPickStart(m, bp, &f);
    if (hasF && f.kind != 0 && AsPickArena(m, bp, &f, ar)) hasF = 2;
    r.mission = m->mid; r.world = m->world; r.chr = e->chr; r.placement = e->pid; memcpy(r.b, e->pos, sizeof r.b); snprintf(r.id, sizeof r.id, "%s", id);
    if (m->kind == 2 || !hasF) {   // open-field region / no start point: 8 m in front of the boss along its facing, facing it
        double a = e->yaw * 3.14159265358979323846 / 180.0, x = e->pos[0] + 800 * sin(a), z = e->pos[2] + 800 * cos(a);
        r.p[0] = x; r.p[1] = e->pos[1] + 100; r.p[2] = z; r.p[3] = atan2(e->pos[0] - x, e->pos[2] - z) * 180.0 / 3.14159265358979323846;
        snprintf(r.kind, sizeof r.kind, "field"); r.start = AsNearestStart(m, e->pos);
    } else if (hasF == 2) {
        memcpy(r.p, ar, sizeof r.p); snprintf(r.kind, sizeof r.kind, "arena"); r.start = f.s->id;
    } else {
        memcpy(r.p, f.s->pos, 3 * sizeof(double)); r.p[3] = f.s->yaw; snprintf(r.kind, sizeof r.kind, "start"); r.start = f.s->id;
    }
    AsChrAdd(have, e->chr); cb(&r, ctx);
}
// gameDir = the folder holding 'archive'. Calls cb once per row in the generator's order. Returns the row count, -1 = no data.
static int AsScan(const char* gameDir, AsRowFn cb, void* ctx) {
#ifndef AS_TEST_NO_KNOWN   // test hook: force the structure search
    static const char* const KNOWN_IDTAB = "/AE/50B70535D0EDD19523951019C533295915AE7D4F65FE37E351E09D3858A8C5";
    static const char* const KNOWN_MIS = "/52/BD29D45533CFACBFA2D6EC80A3B9F40E07CBF9183727358B0B3C3ABE3E4FC2";
#else
    static const char* const KNOWN_IDTAB = "/00/X", *const KNOWN_MIS = "/00/X";
#endif
    AsLfm L; if (!AsLfmOpen(&L, gameDir)) { AS_LOG("ARENASCAN: no LFM archives under %s", gameDir); AsLfmFree(&L); return -1; }
    size_t n; uint8_t* d = AsGet(&L, KNOWN_IDTAB, &n); AsIdTab E; int ok = AsParseIdTab(d, n, &E); free(d);
    for (int i = 0; !ok && i < L.n; ++i) {   // by structure: u32 0, u32 count, 8-byte {id, rel offset} rows -> 'XX/<62 hex>' strings
        size_t hn; uint8_t* h = AsGetEnt(&L, &L.e[i], 16, &hn);
        int cand = h && hn >= 8 && AsU32(h) == 0 && AsU32(h + 4) >= 100; free(h);
        if (!cand) continue;
        d = AsGetEnt(&L, &L.e[i], 0, &n); ok = AsParseIdTab(d, n, &E); free(d);
        if (ok) AS_LOG("ARENASCAN: id table found by structure at %s (known path failed)", L.e[i].path);
    }
    if (!ok) { AS_LOG("ARENASCAN: no LFM id table"); AsLfmFree(&L); return -1; }
    uint8_t* md = AsGet(&L, KNOWN_MIS, &n); size_t mn = n;
    if (!AsMissionsOk(md, mn, &E)) {
        free(md); md = 0;
        for (int i = 0; i < L.n && !md; ++i) {
            if ((L.e[i].arc >= 0 && (L.e[i].usize < 8 || (L.e[i].usize - 8) % AS_MREC >= 64))) continue;
            size_t hn; uint8_t* h = AsGetEnt(&L, &L.e[i], 16, &hn); int cand = h && hn >= 8 && AsU32(h) == AS_MAGIC; free(h);
            if (!cand) continue;
            uint8_t* c = AsGetEnt(&L, &L.e[i], 0, &n);
            if (AsMissionsOk(c, n, &E)) { md = c; mn = n; AS_LOG("ARENASCAN: mission table found by structure at %s", L.e[i].path); } else free(c);
        }
    }
    if (!md) { AS_LOG("ARENASCAN: no mission table"); free(E.v); AsLfmFree(&L); return -1; }
    uint32_t nm = AsTab(md, mn, AS_MREC);
    free(as_walls); as_walls = 0; as_nwalls = 0;  // TASK #156432: rebuilt by AsMission
    AsMis* ms = (AsMis*)calloc(nm, sizeof(AsMis));
    for (uint32_t i = 0; i < nm; ++i) AsMission(&L, &E, md + 8 + (size_t)i * AS_MREC, &ms[i]);
    memset(as_kg_worlds, 0, sizeof as_kg_worlds);
    for (uint32_t i = 0; i < nm; ++i) if (ms[i].inventory) as_kg_worlds[ms[i].world] = 1;
    AsChrSet have = {0, 0}; int rows = 0;
    struct { AsRowFn cb; void* ctx; int* n; } cnt = {cb, ctx, &rows};
    (void)cnt;
#define AS_USABLE(m) ((m)->shipped && (m)->world && (m)->nen)
    for (uint32_t i = 0; i < nm; ++i) {   // 1. one row per startable (non-region) mission with a boss record (or its only opponent)
        AsMis* m = &ms[i]; if (!AS_USABLE(m) || m->kind == 2) continue;
        const AsPt* e = 0; char id[16];
        for (int k = 0; k < m->nen && !e; ++k) if (AsIsBoss(&m->en[k]) && (m->en[k].fl & 4) && AsHasBossWord(m->en[k].name)) e = &m->en[k];
        for (int k = 0; k < m->nen && !e; ++k) if (AsIsBoss(&m->en[k]) && (m->en[k].fl & 4)) e = &m->en[k];
        for (int k = 0; k < m->nen && !e; ++k) if (AsIsBoss(&m->en[k])) e = &m->en[k];
        if (!e) e = AsOpponent(m);
        if (!e) continue;
        snprintf(id, sizeof id, "%c%04X", (m->flags & 0x41) ? 'D' : 'R', m->mid);
        AsEmit(m, e, id, &have, cb, ctx); ++rows;
    }
    for (int pass = 0; pass < 2; ++pass)   // 2. every further boss character: missions, then open-field regions (id S<chr>)
        for (uint32_t i = 0; i < nm; ++i) {
            AsMis* m = &ms[i]; if (!AS_USABLE(m) || (m->kind == 2) != (pass == 1)) continue;
            for (int k = 0; k < m->nen; ++k) {
                const AsPt* e = &m->en[k]; char id[16];
                if (!AsIsBoss(e) || !(e->fl & 4) || AsChrHas(&have, e->chr)) continue;
                snprintf(id, sizeof id, "S%u", e->chr); AsEmit(m, e, id, &have, cb, ctx); ++rows;
            }
        }
#undef AS_USABLE
    AS_LOG("ARENASCAN: %u missions, %d rows derived from the game data", nm, rows);
    for (uint32_t i = 0; i < nm; ++i) AsMisFree(&ms[i]);
    free(ms); free(have.chr); free(md); free(E.v); AsLfmFree(&L);
    return rows;
}
#endif
