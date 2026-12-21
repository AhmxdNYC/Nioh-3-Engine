// LFM archive namespace: archive_NN.bin bundles + loose files (n3lfm.py) (part of arena_scan.h, rewrite M8; included only from there).
#pragma once
// ---------------------------------------------------------------- LFM namespace (n3lfm.py)
typedef struct { char path[68]; int arc; uint64_t off, usize, csize; uint32_t comp; } AsEnt;   // arc -1 = loose file (path on disk in AsLfm.loose)
typedef struct { char root[512]; AsEnt* e; int n, cap; char (*arcPath)[540]; int narc; } AsLfm;
static int AsCmpEnt(const void* a, const void* b) { return strcmp(((const AsEnt*)a)->path, ((const AsEnt*)b)->path); }
static void AsUpper(char* s) { for (; *s; ++s) if (*s >= 'a' && *s <= 'z') *s -= 32; }
static AsEnt* AsAdd(AsLfm* L) { if (L->n == L->cap) { L->cap = L->cap ? L->cap * 2 : 8192; L->e = (AsEnt*)realloc(L->e, L->cap * sizeof(AsEnt)); } memset(&L->e[L->n], 0, sizeof(AsEnt)); return &L->e[L->n++]; }
static uint8_t* AsReadFile(const char* p, size_t* n) {
    FILE* f = fopen(p, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t* b = sz > 0 ? (uint8_t*)malloc((size_t)sz) : 0;
    if (b && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); b = 0; }
    fclose(f); *n = b ? (size_t)sz : 0; return b;
}
#ifdef _WIN32
#define AS_SEP "\\"
static int AsListLoose(AsLfm* L) {   // archive\XX\<62 hex>
    char pat[600]; snprintf(pat, sizeof pat, "%s\\??", L->root); WIN32_FIND_DATAA d; HANDLE h = FindFirstFileA(pat, &d); int n = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || strlen(d.cFileName) != 2) continue;
        char sub[600]; snprintf(sub, sizeof sub, "%s\\%s\\*", L->root, d.cFileName); WIN32_FIND_DATAA f; HANDLE g = FindFirstFileA(sub, &f);
        if (g == INVALID_HANDLE_VALUE) continue;
        do { if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue; AsEnt* e = AsAdd(L); snprintf(e->path, sizeof e->path, "/%s/%s", d.cFileName, f.cFileName); AsUpper(e->path); e->arc = -1; ++n; } while (FindNextFileA(g, &f));
        FindClose(g);
    } while (FindNextFileA(h, &d));
    FindClose(h); return n;
}
#else
#include <dirent.h>
#define AS_SEP "/"
static int AsListLoose(AsLfm* L) {
    DIR* d = opendir(L->root); struct dirent* x; int n = 0; if (!d) return 0;
    while ((x = readdir(d))) {
        if (strlen(x->d_name) != 2 || x->d_name[0] == '.') continue;
        char sub[600]; snprintf(sub, sizeof sub, "%s/%s", L->root, x->d_name); DIR* g = opendir(sub); struct dirent* y; if (!g) continue;
        while ((y = readdir(g))) { if (y->d_name[0] == '.') continue; AsEnt* e = AsAdd(L); snprintf(e->path, sizeof e->path, "/%s/%s", x->d_name, y->d_name); AsUpper(e->path); e->arc = -1; ++n; }
        closedir(g);
    }
    closedir(d); return n;
}
#endif
static void AsLfmFree(AsLfm* L) { free(L->e); free(L->arcPath); memset(L, 0, sizeof *L); }
static int AsLfmOpen(AsLfm* L, const char* game) {
    memset(L, 0, sizeof *L); snprintf(L->root, sizeof L->root, "%s" AS_SEP "archive", game);
    L->arcPath = (char(*)[540])calloc(100, 540);
    for (int nn = 0; nn < 100; ++nn) {   // archive_00 .. archive_99 (DLC bundles add new numbers)
        char ap[540], op[540]; snprintf(ap, sizeof ap, "%s" AS_SEP "archive_%02d.bin", L->root, nn); snprintf(op, sizeof op, "%s" AS_SEP "lfm_order_%02d.bin", L->root, nn);
        FILE* f = fopen(ap, "rb"); if (!f) continue;
        uint8_t head[0x20]; size_t on = 0; uint8_t* o = 0;
        if (fread(head, 1, 0x20, f) != 0x20 || memcmp(head, "LFMB", 4) || !(o = AsReadFile(op, &on)) || on < 0x14 || memcmp(o, "LFMO", 4)) { fclose(f); free(o); continue; }
        uint32_t cnt; memcpy(&cnt, head + 8, 4);
        uint8_t* tab = (uint8_t*)malloc((size_t)cnt * 0x20 + 1);
        if (!tab || fread(tab, 1, (size_t)cnt * 0x20, f) != (size_t)cnt * 0x20) { fclose(f); free(o); free(tab); continue; }
        fclose(f);
        int ai = L->narc++; snprintf(L->arcPath[ai], 540, "%s", ap);
        uint32_t ocnt, toff; memcpy(&ocnt, o + 8, 4); memcpy(&toff, o + 0x10, 4);
        for (uint32_t k = 0; k < ocnt && toff + 12 * (k + 1) <= on; ++k) {
            uint32_t idx, so; memcpy(&idx, o + toff + 12 * k + 4, 4); memcpy(&so, o + toff + 12 * k + 8, 4);
            if (idx >= cnt || so >= on) continue;
            AsEnt* e = AsAdd(L); snprintf(e->path, sizeof e->path, "%.*s", (int)strnlen((const char*)o + so, on - so), (const char*)o + so); AsUpper(e->path);
            e->arc = ai; memcpy(&e->off, tab + 0x20 * idx, 8); memcpy(&e->usize, tab + 0x20 * idx + 8, 8); memcpy(&e->csize, tab + 0x20 * idx + 16, 8); memcpy(&e->comp, tab + 0x20 * idx + 24, 4);
        }
        free(o); free(tab);
    }
    int loose = AsListLoose(L);
    if (!L->n) return 0;
    qsort(L->e, L->n, sizeof(AsEnt), AsCmpEnt);
    // a loose file overrides a bundled entry of the same path: keep the last of equal paths with arc -1 preferred
    int w = 0;
    for (int i = 0; i < L->n; ++i) {
        if (w && !strcmp(L->e[w - 1].path, L->e[i].path)) { if (L->e[i].arc == -1 || L->e[w - 1].arc != -1) L->e[w - 1] = L->e[i]; continue; }
        L->e[w++] = L->e[i];
    }
    L->n = w;
    AS_LOG("ARENASCAN: %d LFM entries (%d bundles, %d loose files) in %s", L->n, L->narc, loose, L->root);
    return L->n;
}
static AsEnt* AsFind(AsLfm* L, const char* path) {
    AsEnt k; snprintf(k.path, sizeof k.path, "%s", path); AsUpper(k.path);
    return (AsEnt*)bsearch(&k, L->e, L->n, sizeof(AsEnt), AsCmpEnt);
}
// entry -> bytes (malloc). cap > 0: stop after cap bytes (header sniffing). *n = bytes returned.
static uint8_t* AsGetEnt(AsLfm* L, const AsEnt* e, size_t cap, size_t* n) {
    *n = 0;
    if (e->arc < 0) {
        char p[700]; snprintf(p, sizeof p, "%s" AS_SEP "%.2s" AS_SEP "%s", L->root, e->path + 1, e->path + 4);
        if (cap) { FILE* f = fopen(p, "rb"); if (!f) return 0; uint8_t* b = (uint8_t*)malloc(cap); size_t got = b ? fread(b, 1, cap, f) : 0; fclose(f); *n = got; return b; }
        size_t sz; uint8_t* b = AsReadFile(p, &sz); if (!b) return 0;
        *n = sz; return b;
    }
    size_t want = cap && cap < e->usize ? cap : (size_t)e->usize;
    if (!e->usize || e->usize > (512u << 20)) return 0;
    FILE* f = fopen(L->arcPath[e->arc], "rb"); if (!f) return 0;
    size_t clen = e->comp ? (size_t)e->csize : want;
    if (e->comp && cap) clen = clen < 4096 + cap * 2 ? clen : 4096 + cap * 2;
    uint8_t* c = (uint8_t*)malloc(clen + 1), *out = (uint8_t*)malloc(want + 1);
#ifdef _WIN32
    _fseeki64(f, (long long)e->off, SEEK_SET);
#else
    fseeko(f, (off_t)e->off, SEEK_SET);
#endif
    size_t got = c ? fread(c, 1, clen, f) : 0; fclose(f);
    if (!c || !out || got < (e->comp ? 4 : want)) { free(c); free(out); return 0; }
    if (!e->comp) { memcpy(out, c, want); free(c); *n = want; return out; }
    size_t p = 0, ol = 0;
    while (ol < want && p + 4 <= got) {
        uint32_t hdr; memcpy(&hdr, c + p, 4);
        if (p + 5 < got && c[p + 4] == 0x78) {
            size_t produced = 0, used = 0;
            int r = AsInflate(c + p + 6, got - p - 6, out + ol, want - ol, &produced, &used);
            ol += produced;
            if (r < 0) break;
            if (r == 1) break;            // cap reached
            p += 4 + 2 + used + 4;        // chunk header, zlib header, deflate data, adler32
        } else {                          // stored chunk: hdr = raw size
            size_t m = (hdr & 0x7FFF) ? (hdr & 0x7FFF) : (0x4000 < want - ol ? 0x4000 : want - ol);
            if (p + 4 + m > got) m = got - p - 4;
            if (m > want - ol) m = want - ol;
            memcpy(out + ol, c + p + 4, m); ol += m; p += 4 + m;
        }
        p = (p + 15) & ~(size_t)15;
    }
    free(c);
    if (ol < want) { free(out); return 0; }
    *n = want; return out;
}
static uint8_t* AsGet(AsLfm* L, const char* path, size_t* n) { AsEnt* e = path ? AsFind(L, path) : 0; *n = 0; return e ? AsGetEnt(L, e, 0, n) : 0; }
