// Mission / enemy / box / start tables and script trigger boxes (part of arena_scan.h, rewrite M8; included only from there).
#pragma once
// ---------------------------------------------------------------- tables
#define AS_MAGIC 0x20042200u
#define AS_MREC 0x198
#define AS_EREC 0x138
#define AS_BREC 0xA0
#define AS_SREC 0xA4
static uint32_t AsU32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static float AsF32(const uint8_t* p) { float v; memcpy(&v, p, 4); return v; }
static uint32_t AsTab(const uint8_t* d, size_t n, size_t stride) {
    if (!d || n < 8 || AsU32(d) != AS_MAGIC) return 0;
    uint32_t c = AsU32(d + 4); return c && 8 + (uint64_t)c * stride <= n ? c : 0;
}
typedef struct { uint32_t id; char path[68]; } AsId;
typedef struct { AsId* v; int n; } AsIdTab;
static int AsCmpId(const void* a, const void* b) { uint32_t x = ((const AsId*)a)->id, y = ((const AsId*)b)->id; return x < y ? -1 : x > y; }
static const char* AsIdPath(const AsIdTab* t, uint32_t id) { AsId k; k.id = id; AsId* r = t->v ? (AsId*)bsearch(&k, t->v, t->n, sizeof(AsId), AsCmpId) : 0; return r ? r->path : 0; }
static int AsIsHexPath(const char* s) {   // XX/<62 hex>
    if (strlen(s) != 65 || s[2] != '/') return 0;
    for (int i = 0; i < 65; ++i) { if (i == 2) continue; char c = s[i]; if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'))) return 0; }
    return 1;
}
static int AsParseIdTab(const uint8_t* d, size_t n, AsIdTab* t) {
    t->v = 0; t->n = 0;
    if (!d || n < 16 || AsU32(d) != 0) return 0;
    uint32_t c = AsU32(d + 4); if (c < 100 || c > 1000000 || 8 + (uint64_t)c * 8 > n) return 0;
    t->v = (AsId*)malloc(c * sizeof(AsId)); int good = 0;
    for (uint32_t i = 0; i < c; ++i) {
        size_t e = 8 + (size_t)i * 8; int32_t o; memcpy(&o, d + e + 4, 4);
        if ((int64_t)e + o < 0 || e + o >= n) { free(t->v); t->v = 0; return 0; }
        const char* s = (const char*)d + e + o; size_t l = strnlen(s, n - e - o); if (e + o + l >= n) { free(t->v); t->v = 0; return 0; }
        t->v[i].id = AsU32(d + e); snprintf(t->v[i].path, sizeof t->v[i].path, "/%.*s", (int)(l < 66 ? l : 66), s); AsUpper(t->v[i].path);
        if (i < 200 && AsIsHexPath(s)) ++good;
    }
    t->n = (int)c;
    if (good < (c < 150 ? (int)c : 150)) { free(t->v); t->v = 0; t->n = 0; return 0; }
    qsort(t->v, t->n, sizeof(AsId), AsCmpId);
    return 1;
}
static int AsMissionsOk(const uint8_t* d, size_t n, const AsIdTab* E) {
    uint32_t c = AsTab(d, n, AS_MREC); if (c < 20 || c > 4096) return 0;
    uint32_t ok = 0;
    for (uint32_t i = 0; i < c; ++i) { const uint8_t* r = d + 8 + (size_t)i * AS_MREC; ok += AsIdPath(E, AsU32(r + 0x50)) && AsIdPath(E, AsU32(r + 0x54)); }
    return ok >= c / 3;
}

// ---------------------------------------------------------------- per mission data (auto_arena.mission_data)
typedef struct { double pos[3], yaw, ext[3]; uint32_t id, flags, sub, pid, chr; uint8_t fl; char name[128]; } AsPt;
typedef struct { uint32_t mid, flags, nameId; uint8_t kind, world, shipped, inventory; AsPt *en, *st, *box, *trig; int nen, nst, nbox, ntrig; } AsMis;
// #65732: worlds whose mission scripts strip the player's items / gear (tutorial, dojo). Not a block list any more: the Trips tool
// (tools/trips/trips_keepgear.h) publishes 2 for a trip into such a world so its script guards (trips_guard.h) skip the sandbox kit natives from the first frame. Decided by the script text.
static uint8_t as_kg_worlds[256];
static volatile int as_kg_known;  // 1 once a scan has filled the flags
// Other threads read the flags during a rescan: built aside, then only the changed ones are written, so a set flag never reads 0 in between.
static void AsKgPublish(const AsMis* ms, uint32_t n) {
    uint8_t f[256] = {0};
    for (uint32_t i = 0; i < n; ++i) if (ms[i].inventory) f[ms[i].world] = 1;
    for (int w = 0; w < 256; ++w) if (as_kg_worlds[w] != f[w]) *(volatile uint8_t*)&as_kg_worlds[w] = f[w];
    as_kg_known = 1;
}
static int AsInventoryScript(const uint8_t* d, size_t n) {
    static const char* const symbols[] = {"Item::ReserveAllItem", "Item::ClearEquipment"};
    for (unsigned k = 0; k < sizeof symbols / sizeof symbols[0]; ++k) {
        size_t len = strlen(symbols[k]);
        for (size_t i = 0; i + len <= n; ++i) if (!memcmp(d + i, symbols[k], len)) return 1;
    }
    return 0;
}
static double AsR0(double v) { char b[64]; snprintf(b, sizeof b, "%.0f", v); return strtod(b, 0); }   // the Python f0 / f1 rounding
static double AsR1(double v) { char b[64]; snprintf(b, sizeof b, "%.1f", v); return strtod(b, 0); }
static void AsName(char* dst, const uint8_t* src, size_t max) {   // rematch_catalog.ascii_(latin1)[:60]: non-ASCII -> '?', stripped
    char t[512]; size_t n = 0;
    for (; n < max && n < sizeof t - 1 && src[n]; ++n) t[n] = (src[n] >= 32 && src[n] < 127) ? (char)src[n] : '?';
    t[n] = 0; char* a = t; while (*a == ' ') ++a; size_t l = strlen(a); while (l && a[l - 1] == ' ') a[--l] = 0;
    snprintf(dst, 61, "%s", a);
}
static void* AsPush(void* arr, int* n, size_t sz) { arr = realloc(arr, (*n + 1) * sz); memset((char*)arr + *n * sz, 0, sz); ++*n; return arr; }
static int AsSetHas(const int64_t* v, int n, int64_t x) { for (int i = 0; i < n; ++i) if (v[i] == x) return 1; return 0; }
// script -> the int constants pushed (op 0x29) in the 5 ops before a native call whose name starts with Player::IsEnter / Function::Wait_Invade /
// Function::Loop_ and contains Box or Invade (rematch_catalog._script_box_calls, 'out' part)
static int AsScriptTrig(const uint8_t* d, size_t n, int64_t** outv) {
    *outv = 0; int nout = 0;
    if (!d || n < 4) return 0;
    size_t q = 1 + d[0]; if (q + 2 > n) return 0;
    unsigned cnt = d[q] | (d[q + 1] << 8); q += 2;
    const char** names = (const char**)calloc(cnt + 1, sizeof(char*)); uint16_t* nlen = (uint16_t*)calloc(cnt + 1, 2);
    for (unsigned i = 0; i < cnt; ++i) { if (q + 6 > n) goto done; unsigned l = d[q] | (d[q + 1] << 8); if (q + 6 + l > n) goto done; names[i] = (const char*)d + q + 6; nlen[i] = (uint16_t)l; q += 6 + l + 1; }
    if (q + 2 > n) goto done;
    unsigned ns = d[q] | (d[q + 1] << 8); q += 2;
    static int32_t symOf[65536]; for (int i = 0; i < 65536; ++i) symOf[i] = -1;
    for (unsigned i = 0; i < ns; ++i) { if (q + 6 * i + 6 > n) goto done; unsigned a = d[q + 6 * i] | (d[q + 6 * i + 1] << 8), b = d[q + 6 * i + 2] | (d[q + 6 * i + 3] << 8); symOf[b] = (int32_t)a; }
    q += 6 * (size_t)ns;
    // string pool end: the first run of >= 3 printable/high bytes ending in NUL, then runs <= 5 bytes apart
    size_t pe = q, i = q; int first = 1;
    while (i < n) {
        int cls = d[i] >= 0x20 && d[i] != 0x7F;
        if (!cls) { ++i; continue; }
        size_t rs = i; while (i < n && d[i] >= 0x20 && d[i] != 0x7F) ++i;
        if (i < n && d[i] == 0 && i - rs >= 3) {
            if (!first && rs - pe > 5) break;
            pe = i + 1; first = 0; ++i;
        }
    }
    {
        size_t k = pe; while (k + 1 < n && !(d[k] == 0x35 && d[k + 1] == 0)) ++k;
        if (k + 1 >= n) goto done;
        i = k;
    }
    {
        // op walker with a ring of the last 5 ops
        int ro[5] = {0}; int32_t rv[5] = {0}; int nr = 0;
        while (i + 2 <= n) {
            unsigned o = d[i] | (d[i + 1] << 8); size_t ln;
            if (o == 0x1b || o == 0x1f || o == 0x3b || o == 0x3a || o == 0x01 || o == 0x2f || o == 0x50 || o == 0x51) ln = 2;
            else if (o == 0x29 || o == 0x2d || o == 0x22 || o == 0x23 || o == 0x24 || o == 0x30 || o == 0x31 || o == 0x05 || o == 0x11 || o == 0x3e || o == 0x3d) ln = 4;
            else if (o == 0x35 || o == 0x2c || o == 0x2e) { if (i + 4 > n) break; ln = 2 + (size_t)(o == 0x35 ? 8 : 4) * (d[i + 2] | (d[i + 3] << 8)); }
            else ln = 0;
            if (o > 0x5f || i + 2 + ln > n) break;
            const uint8_t* x = d + i + 2;
            if ((o == 0x1b || o == 0x1f) && ln == 2) {
                unsigned v = x[0] | (x[1] << 8); int32_t si = symOf[v];
                if (si >= 0 && (unsigned)si < cnt && names[si]) {
                    char nm[256]; snprintf(nm, sizeof nm, "%.*s", nlen[si] < 255 ? nlen[si] : 255, names[si]);
                    if ((!strncmp(nm, "Player::IsEnter", 15) || !strncmp(nm, "Function::Wait_Invade", 21) || !strncmp(nm, "Function::Loop_", 15)) && (strstr(nm, "Box") || strstr(nm, "Invade"))) {
                        for (int j = 0; j < nr && j < 5; ++j) { int s = (nr - 1 - j) % 5; if (ro[s] == 0x29 && !AsSetHas(*outv, nout, rv[s])) { *outv = (int64_t*)realloc(*outv, (nout + 1) * sizeof(int64_t)); (*outv)[nout++] = rv[s]; } }
                    }
                }
            }
            int s = nr % 5; ro[s] = (int)o; rv[s] = ln == 4 ? (int32_t)AsU32(x) : 0; if (ln != 4 && o == 0x29) ro[s] = -1; ++nr;
            i += 2 + ln;
        }
    }
done:
    free(names); free(nlen); return nout;
}
