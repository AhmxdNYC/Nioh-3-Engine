// trips_ready.h - what of the arena around a point is still on its way (trips_ready_calc.h says when that is enough). Used by trips_ahead.h (a run's
// change of arena) and trips_place.h (the Boss run's). Game reads only, guarded.
// The game's pieces (ground, buildings, props with their meshes and textures) are the placeables of a cell's area object o = [cell+0x30]: list o+0x180
// (16 bytes each, +8 = the piece), count o+0x188, o+0x1EC = loads in flight, o+0x1F0 = set up. A piece: +0x10D 3 = its load is in flight, centre +0x80,
// scale +0x70, extent +0x90 (trips_xstream.h has the places in the code; the same offsets in 2.02 and in the DLC versions).
#pragma once
#include "trips_ready_calc.h"
static float ArGap(uint64_t piece, const float* p) {  // from its edge to p
    const float *c = (const float*)(piece + 0x80), *s = (const float*)(piece + 0x70), *e = (const float*)(piece + 0x90);
    const float dx = c[0] - p[0], dy = c[1] - p[1], dz = c[2] - p[2], x = e[0] * s[0], y = e[1] * s[1], z = e[2] * s[2];
    const float d = __builtin_sqrtf(dx * dx + dy * dy + dz * dz) - 0.5f * __builtin_sqrtf(x * x + y * y + z * z);
    return d == d ? d : 0.0f;  // not a number: it counts
}
static __attribute__((noinline)) ArNow ArReadEx(const float* p, int (*counts)(uint64_t)) {  // counts(o): count what is loaded in this cell too
    ArNow r = {0}; uint64_t s = StageMgr(), n = 0;
    if (!s || !GrFn(0xD3B9C) || !Rd64(s + 0x560, &n) || !n) return r;
    __try {
        for (uint64_t i = 0; i < n && i < 256; ++i) {
            const uint64_t a = ((uint64_t (*)(uint64_t, uint64_t))GrFn(0xD3B9C))(s + 0x540, i), o = a ? *(uint64_t*)(a + 0x30) : 0;
            if (!o) continue;
            if (!*(uint8_t*)(o + 0x1F0)) { ++r.unset; continue; }
            const int32_t c = *(int32_t*)(o + 0x1EC); const int count = counts && counts(o); if (c <= 0 && !count) continue;
            if (c > 0) r.all += c;
            const uint64_t list = *(uint64_t*)(o + 0x180), k = *(uint64_t*)(o + 0x188);
            if (!list || k > 200000) { if (c > 0) r.near_ += c; continue; }  // not readable as a list: all of it counts
            for (uint64_t j = 0; j < k; ++j) {
                const uint64_t piece = *(uint64_t*)(list + j * 16 + 8); const int st = piece ? *(uint8_t*)(piece + 0x10D) : 0;
                if ((st == 3 || (count && st == 5)) && ArGap(piece, p) < AR_NEAR) { if (st == 3) ++r.near_; else ++r.there; }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return r; }
    r.read = 1; return r;
}
static ArNow ArRead(const float* p) { return ArReadEx(p, 0); }
static __attribute__((noinline)) void ArCount(const float* p, ArNow* r) {  // every piece nearby, also those nobody loads yet. Walks all lists: only in the dark
    uint64_t s = StageMgr(), n = 0; r->known = r->loaded = r->coming = 0;
    if (!s || !GrFn(0xD3B9C) || !Rd64(s + 0x560, &n)) return;
    __try {
        for (uint64_t i = 0; i < n && i < 256; ++i) {
            const uint64_t a = ((uint64_t (*)(uint64_t, uint64_t))GrFn(0xD3B9C))(s + 0x540, i), o = a ? *(uint64_t*)(a + 0x30) : 0;
            if (!a) ++r->coming;
            if (!o || !*(uint8_t*)(o + 0x1F0)) continue;
            const uint64_t list = *(uint64_t*)(o + 0x180), k = *(uint64_t*)(o + 0x188); if (!list || k > 200000) continue;
            for (uint64_t j = 0; j < k; ++j) { const uint64_t q = *(uint64_t*)(list + j * 16 + 8); if (q && ArGap(q, p) < AR_NEAR) { ++r->known; r->loaded += *(uint8_t*)(q + 0x10D) == 5; } }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { }
}
static int ArTick(ArWait* w, uint32_t now, const float* p, ArNow* n) {  // AR_*. Counted often only when nothing is on its way any more: then the count decides
    *n = ArRead(p); n->known = w->last.known; n->loaded = w->last.loaded; n->coming = w->last.coming;
    if (n->read && (!w->tCount || now - w->tCount >= (n->unset || n->near_ ? 5 * AR_COUNT_MS : AR_COUNT_MS))) { w->tCount = now | 1u; ArCount(p, n); }
    return ArStep(w, now, n);
}
// What of the pieces nearby is to be seen, and why not: a place can be loaded and still be bare, when the game holds its buildings back. Flags +0xB8: bit 0 wanted;
// 0x20 its group (+0x111) is switched off in the stage (+0x19F0, a bit for each), 0x40 not in the stage's present phase (+0x840, valid: +0x842); +0x10E 0 or 1: set by an event
static char g_ar_said[640];  // its last line
static __attribute__((noinline)) void ArLook(const char* id, const float* p) {
    static const uint64_t kHeld[8] = {0x8, 0x10, 0x20, 0x40, 0x80, 0x2000, 0x80000, 0x8000000000ull};
    int all = 0, shown = 0, loaded = 0, unwanted = 0, off = 0, held[8] = {0}, phase = -1; uint16_t grp[256] = {0}; uint64_t bits[4] = {0}, s = StageMgr(), n = 0; char g[160] = ""; int len = 0;
    if (!s || !GrFn(0xD3B9C) || !Rd64(s + 0x560, &n) || !n) return;
    __try {
        if (*(uint8_t*)(s + 0x842)) phase = *(uint16_t*)(s + 0x840);
        for (int i = 0; i < 4; ++i) bits[i] = *(uint64_t*)(s + 0x19F0 + 8 * i);
        for (uint64_t i = 0; i < n && i < 256; ++i) {
            const uint64_t a = ((uint64_t (*)(uint64_t, uint64_t))GrFn(0xD3B9C))(s + 0x540, i), o = a ? *(uint64_t*)(a + 0x30) : 0; if (!o || !*(uint8_t*)(o + 0x1F0)) continue;
            const uint64_t list = *(uint64_t*)(o + 0x180), k = *(uint64_t*)(o + 0x188); if (!list || k > 200000) continue;
            for (uint64_t j = 0; j < k; ++j) {
                const uint64_t q = *(uint64_t*)(list + j * 16 + 8); if (!q || ArGap(q, p) >= AR_NEAR) continue;
                const uint64_t f = *(uint64_t*)(q + 0xB8); int h = 0; ++all;
                for (int b = 0; b < 8; ++b) if (f & kHeld[b]) { ++held[b]; h = 1; }
                if (f & 0x20) ++grp[*(uint8_t*)(q + 0x111)];
                unwanted += !(f & 1); off += *(uint8_t*)(q + 0x10E) == 0;
                if (*(uint8_t*)(q + 0x10D) == 5) { ++loaded; shown += !h && (f & 1); }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("ARENA LOOK %s: not readable", id); return; }
    for (int t = 0; t < 8; ++t) { int m = 0; for (int i = 1; i < 256; ++i) if (grp[i] > grp[m]) m = i; if (!grp[m]) break; len += snprintf(g + len, sizeof g - (size_t)len, " %d:%d", m, grp[m]); grp[m] = 0; }
    snprintf(g_ar_said, sizeof g_ar_said, "ARENA LOOK %s: %d pieces nearby, %d loaded, %d of them to be seen; held back: 8:%d 10:%d group:%d phase:%d 80:%d 2000:%d 80000:%d 39:%d, too far %d, set to 0 by an event %d; groups%s; stage phase %d, groups off %llX %llX %llX %llX",
        id, all, loaded, shown, held[0], held[1], held[2], held[3], held[4], held[5], held[6], held[7], unwanted, off, *g ? g : " none", phase, (unsigned long long)bits[0], (unsigned long long)bits[1], (unsigned long long)bits[2], (unsigned long long)bits[3]);
    Log("%s", g_ar_said);
}
static __attribute__((noinline)) int ArCellAhead(uint64_t o, const float* player, const float* ahead) {  // o = a cell's area object
    float a = 1e30f, b = 1e30f;
    __try {
        const uint64_t list = *(uint64_t*)(o + 0x180), k = *(uint64_t*)(o + 0x188); if (!list || k > 200000) return 0;
        for (uint64_t j = 0; j < k; ++j) {
            const uint64_t piece = *(uint64_t*)(list + j * 16 + 8); if (!piece) continue;
            const float x = ArGap(piece, player), y = ArGap(piece, ahead); if (x < a) a = x; if (y < b) b = y;
            if (a <= AR_KEEP) return 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return ArAheadOnly(a, b);
}
