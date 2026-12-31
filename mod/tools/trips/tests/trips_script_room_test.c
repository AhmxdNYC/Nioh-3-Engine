// trips_script_room_test.c - the second region for the game's script memory (trips_script_room.h).
// 1. The game's own code (arguments: dumps, raw = mapped): the memory is found on every version, its methods are as known, one changed byte = off.
// 2. A memory with the game's block layout and method table, full: without the region the request gets null (the crash), with it everything works. No game code runs.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdint.h>
#include "../../../common/tests/dump_file.h"
static int g_n, g_f, g_logs, g_off;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_f; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static uintptr_t B, g_end;
static struct { const uint8_t* p; size_t n; } g_gr_exec[2];
static int g_gr_nexec;
static void Log(const char* f, ...) { char b[400]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); ++g_logs; printf("  log: %s\n", b); }
static void PSkip_Off(const char* m, const char* w, const char* d) { (void)m; (void)w; (void)d; ++g_off; }
static void GrWaitCode(const char* w) { (void)w; }
static int GdCopy(void* d, uintptr_t s, size_t n) { __try { memcpy(d, (const void*)s, n); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static int Rd64(uint64_t a, uint64_t* v) { return GdCopy(v, (uintptr_t)a, 8); }
static uintptr_t GdImageEnd(void) { return g_end; }
#include "../trips_script_room.h"

static int Shape(const uint8_t* f, const char* hex) {  // the first bytes of a method, ?? = any
    for (; *hex; ++f) { while (*hex == ' ') ++hex; if (!*hex) break; if (hex[0] != '?') { char t[3] = {hex[0], hex[1], 0}; if (*f != strtoul(t, 0, 16)) return 0; } hex += 2; }
    return 1;
}
static void Dump(const char* path) {
    FILE* f = DumpOpen(path); if (!f) return;
    fseek(f, 0, SEEK_END); const size_t n = (size_t)ftell(f); fseek(f, 0, SEEK_SET); uint8_t* d = (uint8_t*)malloc(n); CHECK(d && fread(d, 1, n, f) == n); fclose(f); if (!d) return;
    uint32_t pe, lo, sz; uint16_t opt, ns; uint64_t base; memcpy(&pe, d + 0x3C, 4); memcpy(&base, d + pe + 0x30, 8); memcpy(&opt, d + pe + 0x14, 2); memcpy(&ns, d + pe + 6, 2);
    const uint8_t* const sec = d + pe + 0x18 + opt; memcpy(&sz, sec + 8, 4); memcpy(&lo, sec + 12, 4);
    const uint8_t *const c0 = d + lo, *const c1 = c0 + sz; uint32_t slot, at, s2, a2;
    const int ok = SrFind(d, d + n, c0, c1, &slot, &at); CHECK(ok);
    // the table of the inner memory: the one whose "is it mine" / "how large" / tag / free are as known
    int tables = 0; uint64_t where = 0; const uint8_t* m[SR_SLOTS] = {0};
    for (size_t o = 0x1000; ok && o + SR_SLOTS * 8 <= n; o += 8) {
        uint64_t v; memcpy(&v, d + o + SR_OWNS * 8, 8); v -= base; if (v < lo || v + 96 > lo + (uint64_t)sz || memcmp(d + v, "\x33\xC0\x48\x85\xD2\x74", 6)) continue;
        const uint8_t* t[SR_SLOTS] = {0}; int all = 1;
        static const uint8_t need[] = {SR_ALLOC, SR_ALIGNED, SR_FREE, SR_SIZE, SR_TAG, SR_OWNS};
        for (int i = 0; i < 6; ++i) { memcpy(&v, d + o + need[i] * 8, 8); v -= base; if (v < lo || v + 96 > lo + (uint64_t)sz) { all = 0; break; } t[need[i]] = d + v; }
        if (all && !SrMethods(t)) { ++tables; where = o; memcpy(m, t, sizeof m); }
    }
    printf("  %s: table of memories at %X, script memory at +%X, %d method table(s) as known, last %llX\n", path, slot, at, tables, (unsigned long long)where);
    CHECK(tables >= 1);
    if (tables) {
        // allocate (self, size, 16 bytes) and allocate on a border (self, size, border, 16 bytes): locked, then handed on with the same order
        CHECK(Shape(m[SR_ALLOC], "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 48 8D 59 60"));
        CHECK(Shape(m[SR_ALIGNED], "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 41 56 48 83 EC 20"));
        CHECK(SrHas(m[SR_ALIGNED] + 25, 40, "\x49\x8B\xF9", 3) || SrHas(m[SR_ALIGNED] + 25, 40, "\x49\x8B\xF1", 3));  // the fourth argument is used
        for (int i = 0; i < 4; ++i) {
            static const uint8_t w[] = {SR_OWNS, SR_SIZE, SR_TAG, SR_FREE}; uint8_t* p = (uint8_t*)m[w[i]]; uint8_t was[96]; memcpy(was, p, 96);
            memset(p, 0x90, 96); CHECK(SrMethods(m)); memcpy(p, was, 96); CHECK(!SrMethods(m));
        }
    }
    if (ok) {  // the getter replaced by a jump (somebody's hook): not there
        int k = 0; for (const uint8_t* g = c0; g + 20 < c1; ++g)
            if (!memcmp(g, "\x48\x8B\x05", 3) && !memcmp(g + 7, "\x48\x85\xC0\x74", 4) && !memcmp(g + 12, "\x48\x8B\x80", 3) && g[19] == 0xC3 && (uint32_t)SrRel(g + 15) == at && (uint32_t)(g + 7 + SrRel(g + 3) - d) == slot) { ((uint8_t*)g)[0] = 0xE9; ++k; }
        CHECK(k > 0 && !(SrFind(d, d + n, c0, c1, &s2, &a2) && s2 == slot && a2 == at));
    }
    free(d);
}

// ---- the model
typedef struct { void** vt; uint64_t align, total, head; void *buf, *first, *end, *buckets; uint32_t p[4]; uint64_t peak, used; SRWLOCK mx; SrRegion r; } Arena;
static int g_same = 1;
static void Sync(Arena* a) { a->used = a->r.used; a->peak = a->r.peak; }
static void* m_alloc(Arena* a, size_t n, const void* tag) { AcquireSRWLockExclusive(&a->mx); void* p = SrAlloc(&a->r, n, 16, tag); Sync(a); ReleaseSRWLockExclusive(&a->mx); return p; }
static void* m_aligned(Arena* a, size_t n, size_t al, const void* tag) {
    if (al <= 16) return ((void* (*)(Arena*, size_t, const void*))a->vt[SR_ALLOC])(a, n, tag);  // as the game's: over the table
    AcquireSRWLockExclusive(&a->mx); void* p = SrAlloc(&a->r, n, al, tag); Sync(a); ReleaseSRWLockExclusive(&a->mx); return p;
}
static void m_free(Arena* a, void* p) { AcquireSRWLockExclusive(&a->mx); if (!SrFree(&a->r, p)) g_same = 0; Sync(a); ReleaseSRWLockExclusive(&a->mx); }
static uint64_t m_size(Arena* a, void* p) { return (uint64_t)-((SrBlock*)((uint8_t*)p - a->head))->size; }
static void* m_tag(Arena* a, void* p) { return (uint8_t*)p - a->head + 16; }
static void* Get(Arena* a, size_t n, const void* t) { return ((void* (*)(Arena*, size_t, const void*))a->vt[SR_ALLOC])(a, n, t); }
static void* GetOn(Arena* a, size_t n, size_t al, const void* t) { return ((void* (*)(Arena*, size_t, size_t, const void*))a->vt[SR_ALIGNED])(a, n, al, t); }
static void Put(Arena* a, void* p) { ((void (*)(Arena*, void*))a->vt[SR_FREE])(a, p); }
static int Mine(Arena* a, void* p) { return ((uint8_t (*)(Arena*, void*))a->vt[SR_OWNS])(a, p); }
static void* Grow(Arena* a, void* p, size_t n) { void* q = Get(a, n, m_tag(a, p)); if (q) { const size_t o = m_size(a, p); memcpy(q, p, o < n ? o : n); Put(a, p); } return q; }  // as the game's
static uint8_t* g_img; enum { IMG = 0x20000, CODE = 0x1000, DATA = 0x10000 };
static void Jump(uint32_t at, void* to, const char* marks, int len) { uint8_t* p = g_img + at; p[0] = 0x48; p[1] = 0xB8; memcpy(p + 2, &to, 8); p[10] = 0xFF; p[11] = 0xE0; if (len) memcpy(p + 12, marks, (size_t)len); }
static uint64_t g_table[64], g_outer[64], g_inner[8]; static Arena g_a;
static void Model(void) {
    static uint8_t* mem; const size_t N = 1 << 20;
    if (!mem) mem = (uint8_t*)_aligned_malloc(N, 64);
    if (!g_img) g_img = (uint8_t*)VirtualAlloc(0, IMG, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memset(mem, 0, N); memset(g_img, 0xCC, IMG); memset(&g_a, 0, sizeof g_a);
    void** const vt = (void**)(g_img + DATA + 0x100); for (int i = -1; i < SR_SLOTS; ++i) vt[i] = g_img + CODE;
    Jump(CODE + 0x200, m_alloc, 0, 0); Jump(CODE + 0x300, m_aligned, 0, 0); Jump(CODE + 0x400, m_free, "\x4C\x2B\x56\x18", 4);
    Jump(CODE + 0x500, m_size, "\x48\x2B\x7E\x18\x48\x8B\x7F\x08\x48\xF7\xDF", 11); Jump(CODE + 0x600, m_tag, "\x48\x2B\x7B\x18\x48\x8D\x47\x10", 8);
    memcpy(g_img + CODE + 0x700, "\x33\xC0\x48\x85\xD2\x74\x0E\x48\x39\x51\x28\x77\x08\x48\x3B\x51\x30\x73\x02\xB0\x01\xC3", 22);  // the game's own bytes
    vt[SR_ALLOC] = g_img + CODE + 0x200; vt[SR_ALIGNED] = g_img + CODE + 0x300; vt[SR_FREE] = g_img + CODE + 0x400; vt[SR_SIZE] = g_img + CODE + 0x500; vt[SR_TAG] = g_img + CODE + 0x600; vt[SR_OWNS] = g_img + CODE + 0x700;
    // outer memory -> inner -> arena, the getter, and one object that starts "script_main"
    void** const ov = (void**)(g_img + DATA + 0x800); ov[SR_ALLOC] = g_img + CODE + 0x800; memcpy(g_img + CODE + 0x800, "\x48\x83\xEC\x28\x48\x8B\x89\x40\0\0\0", 11);
    memcpy(g_img + DATA + 0x1000, "script_main", 12);
    uint8_t* const g = g_img + CODE + 0x900; memcpy(g, "\x48\x8B\x05\0\0\0\0\x48\x85\xC0\x74\x07\x48\x8B\x80\x30\0\0\0\xC3", 20); int32_t r = (int32_t)(g_img + DATA - (g + 7)); memcpy(g + 3, &r, 4);
    uint8_t* const c = g_img + CODE + 0xA00; c[0] = 0xE8; r = (int32_t)(g - (c + 5)); memcpy(c + 1, &r, 4); c[20] = 0x48; c[21] = 0x8D; c[22] = 0x15; r = (int32_t)(g_img + DATA + 0x1000 - (c + 27)); memcpy(c + 23, &r, 4);
    *(uint64_t*)(g_img + DATA) = (uint64_t)(uintptr_t)g_table; g_table[6] = (uint64_t)(uintptr_t)g_outer; g_outer[0] = (uint64_t)(uintptr_t)ov; g_outer[8] = (uint64_t)(uintptr_t)g_inner; g_inner[3] = (uint64_t)(uintptr_t)&g_a;
    SrInit(&g_a.r, mem, N); g_a.vt = vt; g_a.align = 16; g_a.total = N; g_a.head = 32; g_a.buf = mem; g_a.first = mem; g_a.end = mem + N;
    B = (uintptr_t)g_img; g_end = B + IMG; g_gr_nexec = 1; g_gr_exec[0].p = g_img + CODE; g_gr_exec[0].n = 0xF000;
}
static int Fill(Arena* a, void** p, int cap, size_t n, const void* tag) { int k = 0; while (k < cap && (p[k] = Get(a, n, tag))) ++k; return k; }
static volatile LONG g_bad;
static DWORD WINAPI Many(LPVOID s) {
    uint32_t x = (uint32_t)(uintptr_t)s * 2654435761u | 1; struct { uint8_t* p; uint32_t n; uint8_t v; } h[64] = {0}; const uint8_t tag[16] = {(uint8_t)x};
    for (int i = 0; i < 60000; ++i) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5; const int k = x & 63;
        if (h[k].p) {
            for (uint32_t j = 0; j < h[k].n; ++j) if (h[k].p[j] != h[k].v) { InterlockedIncrement(&g_bad); break; }
            if (x & 0x4000) { const uint32_t n = 1 + (x >> 16) % 9000; uint8_t* q = (uint8_t*)Grow(&g_a, h[k].p, n); if (!q) { InterlockedIncrement(&g_bad); continue; } for (uint32_t j = 0; j < n && j < h[k].n; ++j) if (q[j] != h[k].v) { InterlockedIncrement(&g_bad); break; } h[k].p = q; h[k].n = n; memset(q, h[k].v, n); }
            else { Put(&g_a, h[k].p); h[k].p = 0; }
        } else {
            h[k].n = 1 + (x >> 12) % 6000; h[k].v = (uint8_t)(x >> 8); const size_t al = (size_t)16 << (x >> 6 & 3);
            h[k].p = (uint8_t*)(x & 32 ? GetOn(&g_a, h[k].n, al, tag) : Get(&g_a, h[k].n, tag));
            if (!h[k].p || (x & 32 && (uintptr_t)h[k].p & (al - 1))) { InterlockedIncrement(&g_bad); h[k].p = 0; continue; } memset(h[k].p, h[k].v, h[k].n);
        }
    }
    for (int k = 0; k < 64; ++k) if (h[k].p) Put(&g_a, h[k].p);
    return 0;
}
static void Region(void) {  // the region alone
    enum { N = 1 << 16 }; uint8_t* m = (uint8_t*)_aligned_malloc(N, 4096); memset(m, 0, N); SrRegion r; SrInit(&r, m, N); void* p[64]; CHECK(SrWhole(&r));
    CHECK(!SrAlloc(&r, N, 16, 0) && !SrAlloc(&r, (size_t)-1, 16, 0) && !SrAlloc(&r, 64, 24, 0) && SrWhole(&r));
    for (int i = 0; i < 64; ++i) { p[i] = SrAlloc(&r, (size_t)(i * 7), (size_t)16 << (i & 3), 0); CHECK(p[i] && !((uintptr_t)p[i] & ((16u << (i & 3)) - 1)) && SrWhole(&r)); }
    for (int i = 0; i < 64; i += 2) CHECK(SrFree(&r, p[i]) && SrWhole(&r));
    CHECK(!SrFree(&r, p[0]) && !SrFree(&r, m + N) && !SrFree(&r, (uint8_t*)p[1] + 8) && r.n == 32);
    for (int i = 63; i > 0; i -= 2) CHECK(SrFree(&r, p[i]) && SrWhole(&r));
    CHECK(!r.used && r.free == (SrBlock*)m && !r.free->down && r.free->size == N - 32);  // one block again
    CHECK((p[0] = SrAlloc(&r, N - 32, 16, 0)) && !SrAlloc(&r, 1, 16, 0) && SrFree(&r, p[0]) && SrWhole(&r));
    _aligned_free(m);
}
int main(int argc, char** argv) {
    setvbuf(stdout, 0, _IONBF, 0);
    Region();
    static void* p[4096]; uint8_t tag[16]; for (int i = 0; i < 16; ++i) tag[i] = (uint8_t)(i + 1);
    // the crash: full, and the next request gets nothing
    Model(); int k = Fill(&g_a, p, 4096, 0xCE0, tag); CHECK(k > 200 && !Get(&g_a, 0xCE0, tag) && !GetOn(&g_a, 0xCE0, 64, tag));
    // not as known: nothing is written, the object keeps its own table
    int again; uint32_t slot, at;
#define OFF(what) do { Model(); what; void** const was_ = g_a.vt; CHECK(SrFind(g_img, g_img + IMG, g_img + CODE, g_img + DATA, &slot, &at)); CHECK(SrInstallAt(slot, at, B, g_end, &again) && g_a.vt == was_ && !g_sr.on); } while (0)
    OFF(g_a.head = 48); OFF(g_a.used = g_a.total + 1); OFF(g_a.end = g_a.first); OFF(g_a.total += 16); OFF(g_a.vt = (void**)g_table);
    OFF(g_img[CODE + 0x700] = 0xE9); OFF(memset(g_img + CODE + 0x500 + 12, 0x90, 11)); OFF(memset(g_img + CODE + 0x600 + 12, 0x90, 8)); OFF(memset(g_img + CODE + 0x400 + 12, 0x90, 4)); OFF(g_img[CODE + 0x800] = 0xE9);
    OFF(g_a.vt[SR_ALLOC] = (void*)m_alloc);  // somebody's hook in the table
    OFF(g_table[6] = 0); CHECK(again == 1); OFF(g_inner[3] = 0); CHECK(again == 1); g_inner[3] = (uint64_t)(uintptr_t)&g_a;
    Model(); g_img[CODE + 0x900] = 0xE9; CHECK(!SrFind(g_img, g_img + IMG, g_img + CODE, g_img + DATA, &slot, &at));
    // on, by the worker as in the game
    Model(); void** const was = g_a.vt; SrWorker(0); CHECK(g_sr.on == 1 && g_a.vt != was && !g_off && g_a.vt[-1] == was[-1]);
    for (int i = 0; i < SR_SLOTS; ++i) CHECK((g_a.vt[i] == was[i]) == !(i == SR_ALLOC || i == SR_ALIGNED || i == SR_FREE || i == SR_OWNS));
    k = 0; while (k < 4096 && !g_sr.tried) p[k++] = Get(&g_a, 0xCE0, tag);
    CHECK(k > 200 && !SrMine(p[k - 2]) && SrMine(p[k - 1]) && g_sr.r.n == 1);  // the region only once the game's has no room
    for (int i = k; i < 4096; ++i) { p[i] = Get(&g_a, 0xCE0, tag); if (!p[i]) { CHECK(0); break; } memset(p[i], i, 0xCE0); }
    void* b = p[4000]; CHECK(m_size(&g_a, b) == 0xCE0 && !memcmp(m_tag(&g_a, b), tag, 16) && Mine(&g_a, b) && Mine(&g_a, p[0]) && !Mine(&g_a, &again) && !Mine(&g_a, 0) && !((uintptr_t)b & 15));
    CHECK((b = GetOn(&g_a, 5000, 256, tag)) && !((uintptr_t)b & 255) && SrMine(b)); Put(&g_a, b); CHECK((b = GetOn(&g_a, 5000, 16, tag)) && SrMine(b)); Put(&g_a, b);
    memset(p[4000], 0x5A, 0xCE0); p[4000] = Grow(&g_a, p[4000], 0x4000); CHECK(p[4000] && ((uint8_t*)p[4000])[0xCDF] == 0x5A && !memcmp(m_tag(&g_a, p[4000]), tag, 16));
    p[0] = Grow(&g_a, p[0], 0x5000); CHECK(p[0] && SrMine(p[0]));  // from the game's into ours
    CHECK(SrWhole(&g_sr.r) && SrWhole(&g_a.r)); SrTick();
    for (int i = 0; i < 4096; ++i) Put(&g_a, p[i]);
    CHECK(g_same && !g_a.used && !g_sr.r.used && !g_sr.r.n && SrWhole(&g_sr.r) && SrWhole(&g_a.r));
    b = Get(&g_a, 64, tag); CHECK(b && !SrMine(b)); Put(&g_a, b);  // room again: the game's own again
    CHECK(!Get(&g_a, (size_t)SR_BYTES, tag) && g_sr.refused == 1);
    { HANDLE t[8]; for (int i = 0; i < 8; ++i) t[i] = CreateThread(0, 0, Many, (LPVOID)(uintptr_t)(i + 1), 0, 0); WaitForMultipleObjects(8, t, TRUE, INFINITE); }
    printf("  8 threads: the second region held %llu KB at most\n", (unsigned long long)(g_sr.r.peak >> 10));
    CHECK(!g_bad && g_same && !g_a.used && !g_sr.r.used && SrWhole(&g_sr.r) && SrWhole(&g_a.r));
    // Windows gives nothing: null as before, no second try each time
    const SrRegion keep = g_sr.r; memset(&g_sr.r, 0, sizeof g_sr.r); k = Fill(&g_a, p, 4096, 0xCE0, tag); CHECK(k > 200 && k < 4096 && !Mine(&g_a, (void*)8)); while (k) Put(&g_a, p[--k]); g_sr.r = keep;
    for (int i = 1; i < argc; ++i) Dump(argv[i]);
    printf("%s trips_script_room_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    return g_f != 0;
}
