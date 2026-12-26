// ap_weapon_log.h - [KiColor] Log=1 only: what changes on the player's weapon models while Arts Proficiency is on. The weapon itself glows then
// and the dumps do not show where the game sets it. Reads only (ReadProcessMemory on ourselves: a bad address is an error, never a fault).
// Three pictures of the same memory: gauge full (before), half a second after AP begins (during), after it ends (after). The log names each value
// that differs during AP and is back afterwards, and each object that appears for it, with the way to it from the weapon.
// The weapon slots (328F98 / 3291DC / 301188 in 3.00.02): character + A00 = the slot table, its array at +20 or [+9F60] when +9F6C is set, 340
// bytes each, 0..23 = the weapons; +10 = the slot's object, that +40 = its model, +E8 = its part. Every step is checked by the read only.
// Needs Log, B. Included by ap_fx_game.h.
#ifndef N3_AP_WEAPON_LOG_H
#define N3_AP_WEAPON_LOG_H
enum { APWL_BLOCKS = 3000, APWL_BYTES = 0x300, APWL_STEP = 250, APWL_DEPTH = 4, APWL_LINES = 160, APWL_SLOTS = 24 };
typedef struct { uint64_t at; int from; uint16_t off; uint8_t depth, slot, ok; } ApWlBlock;  // from = the block that points to it, at off
typedef struct { ApWlBlock b[APWL_BLOCKS]; uint32_t hash[8192]; uint8_t before[APWL_BLOCKS][APWL_BYTES], during[APWL_BLOCKS][APWL_BYTES]; } ApWlData;
static ApWlData* g_wl; static int g_wl_n, g_wl_at, g_wl_step, g_wl_lines, g_wl_back, g_wl_moved;  // step: 0 idle, 1 before, 2 wait AP, 3 during, 4 wait end, 5 after
static uint64_t g_wl_me, g_wl_lo, g_wl_hi; static DWORD g_wl_t;

static int ApWlRead(uint64_t a, void* out, size_t n) {
    SIZE_T got = 0;
    return a >= 0x10000 && a < 0x7FFFFFFF0000ull && ReadProcessMemory(GetCurrentProcess(), (const void*)(uintptr_t)a, out, n, &got) && got == n;
}
static uint64_t ApWlQ(uint64_t a) { uint64_t v = 0; return ApWlRead(a, &v, 8) ? v : 0; }
// Above 4 GB, where the game keeps its objects: below that, a float beside a zero looks like an address.
static int ApWlPtr(uint64_t p) { return p >= 0x100000000ull && p < 0x7FFFFFFF0000ull && !(p & 7) && !(p >= g_wl_lo && p < g_wl_hi); }
static void ApWlAdd(uint64_t p, int from, uint32_t off, int depth, int slot) {
    if (g_wl_n >= APWL_BLOCKS || !ApWlPtr(p) || p == g_wl_me) return;
    uint32_t h = (uint32_t)((p >> 3) * 2654435761u) >> 19;
    for (; g_wl->hash[h]; h = (h + 1) & 8191) if (g_wl->b[g_wl->hash[h] - 1].at == p) return;
    ApWlBlock b = {p, from, (uint16_t)off, (uint8_t)depth, (uint8_t)slot, 0};
    g_wl->b[g_wl_n++] = b; g_wl->hash[h] = (uint32_t)g_wl_n;
}
static int ApWlSlots(uint64_t me) {  // the weapons' objects and models; 0 = none found
    uint8_t b[16]; const uint64_t t = me + 0xA00; uint64_t arr = t + 0x20;
    if (ApWlRead(t + 0x9F60, b, 16) && *(uint64_t*)b && *(uint32_t*)(b + 12)) arr = *(uint64_t*)b;
    for (int s = 0; s < APWL_SLOTS; ++s) {
        const uint64_t o = ApWlQ(arr + 0x340ull * (uint64_t)s + 0x10);
        if (!ApWlPtr(o)) continue;
        ApWlAdd(o, -1, 0x10, 0, s); ApWlAdd(ApWlQ(o + 0x40), -1, 0x40, 0, s); ApWlAdd(ApWlQ(o + 0xE8), -1, 0xE8, 0, s);
    }
    return g_wl_n;
}
static int ApWlName(int i, char* out, size_t cap) {  // "slot 0 +40 > +128 > +30 class 3C01298"
    int way[APWL_DEPTH + 2], n = 0; const uint64_t vt = *(uint64_t*)g_wl->before[i];
    for (int k = i; k >= 0 && n < APWL_DEPTH + 2; k = g_wl->b[k].from) way[n++] = k;
    int at = snprintf(out, cap, "slot %d", g_wl->b[i].slot);
    while (n-- > 0 && at > 0 && (size_t)at < cap) at += snprintf(out + at, cap - (size_t)at, " > +%X", g_wl->b[way[n]].off);
    if (vt >= g_wl_lo && vt < g_wl_hi && at > 0 && (size_t)at < cap) at += snprintf(out + at, cap - (size_t)at, " class %llX", (unsigned long long)(vt - B));
    return at;
}
static int ApWlSame(uint32_t a, uint32_t b) {
    float x, y; if (a == b) return 1;
    memcpy(&x, &a, 4); memcpy(&y, &b, 4);
    return x > -1e6f && x < 1e6f && y > -1e6f && y < 1e6f && x - y < 0.002f && y - x < 0.002f && (x > 1e-6f || x < -1e-6f || y > 1e-6f || y < -1e-6f);
}
static void ApWlDiff(int i, const uint8_t* after) {  // one block, all three pictures
    const uint8_t *a = g_wl->before[i], *d = g_wl->during[i]; char name[160]; int named = 0;
    if (!memcmp(a, d, APWL_BYTES)) return;
    for (uint32_t o = 0; o + 4 <= APWL_BYTES; o += 4) {
        uint32_t x, y, z; memcpy(&x, a + o, 4); memcpy(&y, d + o, 4); memcpy(&z, after + o, 4);
        if (!(o & 7)) {
            uint64_t p, q; memcpy(&p, a + o, 8); memcpy(&q, d + o, 8);
            if (ApWlPtr(q) || ApWlPtr(p)) {  // an address: only an object that is there during AP alone is worth a line
                if (p != q && !p) {
                    const uint64_t vt = ApWlQ(q);
                    if (g_wl_lines < APWL_LINES) { ++g_wl_lines; ApWlName(i, name, sizeof name); Log("AP WEAPON LOG: %s, at +%X: new object %llX during AP, class %llX", name, o, (unsigned long long)q, (unsigned long long)(vt >= g_wl_lo && vt < g_wl_hi ? vt - B : 0)); }
                }
                o += 4; continue;
            }
        }
        if (ApWlSame(x, y)) continue;
        if (!ApWlSame(x, z)) { ++g_wl_moved; continue; }
        ++g_wl_back;
        if (g_wl_lines >= APWL_LINES) continue;
        if (!named) { named = 1; ApWlName(i, name, sizeof name); }
        float f, g; memcpy(&f, &x, 4); memcpy(&g, &y, 4); ++g_wl_lines;
        Log("AP WEAPON LOG: %s, at +%X: %08X (%.4g) -> %08X (%.4g) during AP, then back", name, o, x, f, y, g);
    }
}
static void ApWlTick(uint64_t me, int full, int ap, DWORD now) {  // game thread; at most APWL_STEP reads a frame, and only around AP
    if (!me || me != g_wl_me) { g_wl_step = 0; g_wl_me = me; g_wl_t = now; if (!me) return; }
    if (!g_wl) {
        if (!(g_wl = (ApWlData*)VirtualAlloc(0, sizeof *g_wl, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE))) return;
        g_wl_lo = B; g_wl_hi = B ? B + ((const IMAGE_NT_HEADERS*)(B + (uintptr_t)((const IMAGE_DOS_HEADER*)B)->e_lfanew))->OptionalHeader.SizeOfImage : 0;
    }
    if (g_wl_step == 0) {
        if (!full || ap) { g_wl_t = now; return; }
        if (now - g_wl_t < 200) return;
        g_wl_n = g_wl_at = 0; memset(g_wl->hash, 0, sizeof g_wl->hash);
        g_wl_step = ApWlSlots(me) ? 1 : 6;
        if (g_wl_step == 6) { Log("AP WEAPON LOG: no weapon model found from the character"); return; }
    }
    if (g_wl_step == 6) { if (!full && !ap) g_wl_step = 0, g_wl_t = now; return; }  // one line per filled gauge
    if (g_wl_step == 1) {
        if (ap) { Log("AP WEAPON LOG: AP began before the first picture was ready (%d of %d): wait a second after the gauge fills", g_wl_at, g_wl_n); g_wl_step = 6; return; }
        for (int k = 0; k < APWL_STEP && g_wl_at < g_wl_n; ++k, ++g_wl_at) {
            ApWlBlock* b = &g_wl->b[g_wl_at];
            if (!(b->ok = (uint8_t)ApWlRead(b->at, g_wl->before[g_wl_at], APWL_BYTES))) { memset(g_wl->before[g_wl_at], 0, APWL_BYTES); continue; }
            if (b->depth < APWL_DEPTH) for (uint32_t o = 0; o < APWL_BYTES; o += 8) ApWlAdd(*(uint64_t*)(g_wl->before[g_wl_at] + o), g_wl_at, o, b->depth + 1, b->slot);
        }
        if (g_wl_at == g_wl_n) { g_wl_step = 2; Log("AP WEAPON LOG: ready: %d blocks before AP", g_wl_n); }
    } else if (g_wl_step == 2) {
        if (ap) { if (now - g_wl_t >= 500) { g_wl_step = 3; g_wl_at = 0; } }
        else { g_wl_t = now; if (!full) g_wl_step = 0; }
    } else if (g_wl_step == 3) {
        for (int k = 0; k < APWL_STEP && g_wl_at < g_wl_n; ++k, ++g_wl_at)
            if (g_wl->b[g_wl_at].ok && !ApWlRead(g_wl->b[g_wl_at].at, g_wl->during[g_wl_at], APWL_BYTES)) g_wl->b[g_wl_at].ok = 0;
        if (!ap) { Log("AP WEAPON LOG: AP was too short (%d of %d)", g_wl_at, g_wl_n); g_wl_step = 0; g_wl_t = now; }
        else if (g_wl_at == g_wl_n) { g_wl_step = 4; Log("AP WEAPON LOG: second picture taken during AP"); }
    } else if (g_wl_step == 4) {
        if (ap) g_wl_t = now;
        else if (now - g_wl_t >= 1000) { g_wl_step = 5; g_wl_at = g_wl_lines = g_wl_back = g_wl_moved = 0; }
    } else if (g_wl_step == 5) {
        uint8_t after[APWL_BYTES];
        for (int k = 0; k < APWL_STEP && g_wl_at < g_wl_n; ++k, ++g_wl_at) if (g_wl->b[g_wl_at].ok && ApWlRead(g_wl->b[g_wl_at].at, after, APWL_BYTES)) ApWlDiff(g_wl_at, after);
        if (g_wl_at == g_wl_n) {
            Log("AP WEAPON LOG: done: %d values changed for AP and came back, %d changed and did not, %d blocks", g_wl_back, g_wl_moved, g_wl_n);
            g_wl_step = 0; g_wl_t = now;
        }
    }
}
#endif
