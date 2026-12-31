// trips_script_room_calc.h - the second region for the game's script memory (trips_script_room.h): its blocks, and finding the game's own.
// The blocks look like the game's: 32 bytes before each {the block before, size (negative = in use), 16 bytes of the caller's}. So the game's own
// "how large is it", "its 16 bytes" and "make it larger" work on them as they are.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

enum { SR_HEAD = 32, SR_MIN = 16 };
typedef struct SrBlock { struct SrBlock* before; int64_t size; struct SrBlock *up, *down; } SrBlock;  // up / down: the free ones; in use = the caller's 16 bytes
typedef struct { uint8_t *lo, *hi; SrBlock* free; uint64_t used, peak; uint32_t n; } SrRegion;

static SrBlock* SrNext(const SrRegion* r, SrBlock* b) {
    uint8_t* e = (uint8_t*)b + SR_HEAD + (b->size < 0 ? -b->size : b->size);
    return e < r->hi ? (SrBlock*)e : 0;
}
static void SrLink(SrRegion* r, SrBlock* b) { b->up = 0; b->down = r->free; if (r->free) r->free->up = b; r->free = b; }
static void SrUnlink(SrRegion* r, SrBlock* b) {
    if (b->up) b->up->down = b->down; else r->free = b->down;
    if (b->down) b->down->up = b->up;
}
static void SrInit(SrRegion* r, void* mem, size_t bytes) {  // mem: zeroed, on a 16-byte border
    memset(r, 0, sizeof *r); r->lo = (uint8_t*)mem; r->hi = r->lo + (bytes & ~(size_t)15);
    SrBlock* b = (SrBlock*)r->lo; b->before = 0; b->size = (int64_t)(r->hi - r->lo) - SR_HEAD; SrLink(r, b);
}
static int SrOwns(const SrRegion* r, const void* p) { return r->lo && (const uint8_t*)p > r->lo && (const uint8_t*)p < r->hi; }
// b keeps `want` bytes; what is left behind it becomes a free block of its own when it can hold one
static void SrCut(SrRegion* r, SrBlock* b, int64_t want) {
    const int64_t left = b->size - want;
    if (left < SR_HEAD + SR_MIN) return;
    SrBlock* const after = SrNext(r, b); SrBlock* t = (SrBlock*)((uint8_t*)b + SR_HEAD + want);
    b->size = want; t->before = b; t->size = left - SR_HEAD; if (after) after->before = t;
    SrLink(r, t);
}
static void* SrAlloc(SrRegion* r, size_t n, size_t align, const void* tag) {
    if (n > (size_t)(r->hi - r->lo) || (align & (align - 1)) || align > 0x10000) return 0;
    if (align < 16) align = 16;
    const int64_t want = n < SR_MIN ? SR_MIN : (int64_t)((n + 15) & ~(size_t)15);
    for (SrBlock* b = r->free; b; b = b->down) {
        if (b->size < want) continue;
        uint8_t* const p = (uint8_t*)b + SR_HEAD; uint8_t* q = (uint8_t*)(((uintptr_t)p + align - 1) & ~(uintptr_t)(align - 1));
        if (q != p && q - p < SR_HEAD + SR_MIN) q = (uint8_t*)(((uintptr_t)p + SR_HEAD + SR_MIN + align - 1) & ~(uintptr_t)(align - 1));  // the piece before it stays a block
        if (b->size - (q - p) < want) continue;
        if (q != p) { SrCut(r, b, (q - p) - SR_HEAD); b = (SrBlock*)(q - SR_HEAD); }  // cut: the rest is a free block that begins right before q
        SrUnlink(r, b); SrCut(r, b, want);
        r->used += (uint64_t)b->size; if (r->used > r->peak) r->peak = r->used; ++r->n;
        b->size = -b->size; memset(&b->up, 0, 16); if (tag) memcpy(&b->up, tag, 16);
        return q;
    }
    return 0;
}
static int SrFree(SrRegion* r, void* p) {  // 0 = not a block in use
    SrBlock* b = (SrBlock*)((uint8_t*)p - SR_HEAD), *o;
    if (!SrOwns(r, p) || ((uintptr_t)p & 15) || b->size >= 0) return 0;
    b->size = -b->size; r->used -= (uint64_t)b->size; --r->n;
    if ((o = SrNext(r, b)) && o->size > 0) { SrUnlink(r, o); b->size += SR_HEAD + o->size; }
    if ((o = b->before) && o->size > 0) { SrUnlink(r, o); o->size += SR_HEAD + b->size; b = o; }
    if ((o = SrNext(r, b))) o->before = b;
    SrLink(r, b);
    return 1;
}
static int SrWhole(const SrRegion* r) {  // every block follows the one before, two free ones never do, and the sums are right
    uint64_t used = 0; uint32_t n = 0, nf = 0, lf = 0; SrBlock* before = 0;
    for (SrBlock* b = (SrBlock*)r->lo; b; before = b, b = SrNext(r, b)) {
        if (b->before != before || !b->size || (b->size & 15) || (before && before->size > 0 && b->size > 0)) return 0;
        if (b->size < 0) { used += (uint64_t)-b->size; ++n; } else ++nf;
    }
    for (SrBlock* b = r->free; b; b = b->down) { ++lf; if (b->size <= 0 || (b->down && b->down->up != b)) return 0; }
    return used == r->used && n == r->n && nf == lf;
}

// ---- finding the game's: every object with a script starts it by its name "script_main", and asks for the script memory right before
static int32_t SrRel(const uint8_t* p) { int32_t v; memcpy(&v, p, 4); return v; }
// img: the mapped image, [c0, c1) its code. 1 = where the pointer to the table of memories is, and the place of the script memory's in it
static int SrFind(const uint8_t* img, const uint8_t* end, const uint8_t* c0, const uint8_t* c1, uint32_t* slot, uint32_t* at) {
    static const char key[] = "script_main"; int hits = 0; *slot = *at = 0;
    for (const uint8_t* p = c0; p + 7 <= c1; ++p) {
        if (p[0] != 0x48 || p[1] != 0x8D || p[2] != 0x15) continue;  // lea rdx, "script_main"
        const uint8_t* s = p + 7 + SrRel(p + 3);
        if (s < img || s + sizeof key > end || memcmp(s, key, sizeof key)) continue;
        int calls = 0; uint32_t sl = 0, a = 0;
        for (const uint8_t* q = p - 5; q >= c0 && q > p - 0x80; --q) {
            if (q[0] != 0xE8) continue;
            const uint8_t* g = q + 5 + SrRel(q + 1);  // mov rax,[rip+x]; test rax,rax; je; mov rax,[rax+disp32]; ret
            if (g < c0 || g + 20 > c1 || g[0] != 0x48 || g[1] != 0x8B || g[2] != 0x05 || memcmp(g + 7, "\x48\x85\xC0\x74", 4) || memcmp(g + 12, "\x48\x8B\x80", 3) || g[19] != 0xC3) continue;
            const uint8_t* const t = g + 7 + SrRel(g + 3);
            if (t < img || t + 8 > end) continue;
            const uint32_t nsl = (uint32_t)(t - img), na = (uint32_t)SrRel(g + 15);
            if (calls++ && (nsl != sl || na != a)) return 0;
            sl = nsl; a = na;
        }
        if (!calls) continue;
        if (hits > 0 && (sl != *slot || a != *at)) return 0;  // not one and the same
        *slot = sl; *at = a; ++hits;
    }
    return hits > 0;
}
// The code of the methods this relies on, by where they are in the table of the inner memory. f(slot) = its code or 0
enum { SR_ALLOC = 0x28 / 8, SR_ALIGNED = 0x38 / 8, SR_FREE = 0x58 / 8, SR_SIZE = 0x78 / 8, SR_TAG = 0x88 / 8, SR_OWNS = 0xA0 / 8, SR_SLOTS = 0x40 };
static int SrHas(const uint8_t* f, int n, const char* what, int len) { for (int i = 0; i + len <= n; ++i) if (!memcmp(f + i, what, (size_t)len)) return 1; return 0; }
static const char* SrMethods(const uint8_t* const* f) {  // 0 = as known (32 bytes before a block, size at +8 and negative, first / end at +28 / +30)
    if (memcmp(f[SR_OWNS], "\x33\xC0\x48\x85\xD2\x74", 6) || !SrHas(f[SR_OWNS], 24, "\x48\x39\x51\x28", 4) || !SrHas(f[SR_OWNS], 24, "\x48\x3B\x51\x30", 4)) return "\"is it mine\" is another";
    if (!SrHas(f[SR_SIZE], 80, "\x48\x2B\x7E\x18", 4) || !SrHas(f[SR_SIZE], 80, "\x48\x8B\x7F\x08\x48\xF7\xDF", 7)) return "\"how large\" is another";
    if (!SrHas(f[SR_TAG], 80, "\x48\x2B\x7B\x18", 4) || !SrHas(f[SR_TAG], 80, "\x48\x8D\x47\x10", 4)) return "the caller's 16 bytes are elsewhere";
    if (!SrHas(f[SR_FREE], 96, "\x48\x2B\x56\x18", 4) && !SrHas(f[SR_FREE], 96, "\x4C\x2B\x56\x18", 4)) return "\"free\" is another";
    return 0;
}
// The outer memory hands every call on: sub rsp,28; mov rcx,[rcx+disp32]. 0 = another shape
static uint32_t SrInnerAt(const uint8_t* alloc) { return memcmp(alloc, "\x48\x83\xEC\x28\x48\x8B\x89", 7) ? 0 : (uint32_t)SrRel(alloc + 7); }
