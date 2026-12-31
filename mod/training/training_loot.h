// training_loot.h - an in-place retry clears the last round's ground pickups (human #65174). A mission load does that by itself, a retry in
// place does not. The game walks one drop manager; every object whose type word masked with ~0xF is 0x10 is a pickup. We call the manager's own
// remove on each: nothing is collected. All four functions are found by byte pattern, no fixed address; a miss leaves the pickups.
// Game thread only: LootClearAsk (TrainRetry), LootTick (the pump). LootResolve searches the whole game code (a 239 ms freeze on the first
// "Fight again", docs/stutter-ideas.md): with [Speed] AddressesAhead = 1 the worker does it at start. Included once from training.c.
typedef struct { uint64_t cur, sent, bucket, bucketEnd; } LootIter;
typedef struct { const uint8_t* b; const char* m; size_t n; } LootPat;  // m: 'x' = must match
static struct {
    volatile LONG state;  // 0 not looked, 2 looking (the worker), 1 ready, -1 off
    void (*get)(LootIter*);
    LootIter* (*bind)(LootIter*, uint64_t, uint64_t);
    void (*next)(LootIter*);
    void (*kill)(void*, void*);
    uint64_t mgrSlot;
    DWORD askedAt;
} g_loot;
static void LootClearAsk(void) { g_loot.askedAt = GetTickCount() | 1; }
static void LootFault(DWORD code) { g_loot.askedAt = 0; g_loot.state = -1; Log("LOOT clear faulted %08lX, off", code); }

// Every executable section of the game: hits of p, at most cap.
static int LootScan(const LootPat* p, const uint8_t** hit, int cap) {
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(B + *(uint32_t*)(B + 0x3C));
    const IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nt);
    int n = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections && n < cap; ++i) {
        if (!(sh[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) || sh[i].Misc.VirtualSize < p->n) continue;
        const uint8_t* cur = (const uint8_t*)B + sh[i].VirtualAddress; const uint8_t* hi = cur + sh[i].Misc.VirtualSize;
        while (n < cap && cur + p->n <= hi && (cur = (const uint8_t*)memchr(cur, p->b[0], (size_t)(hi - cur) - p->n + 1))) {
            size_t k = 1;
            while (k < p->n && (p->m[k] != 'x' || cur[k] == p->b[k])) ++k;
            if (k == p->n) hit[n++] = cur;
            ++cur;
        }
    }
    return n;
}
// The globals loaded into rcx (mov rcx,[rip+d]) right before each call of target: the manager its own remove is called on.
static int LootCallers(const uint8_t* target, uint64_t* out, int cap) {
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(B + *(uint32_t*)(B + 0x3C));
    const IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nt);
    int n = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections && n < cap; ++i) {
        if (!(sh[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) || sh[i].Misc.VirtualSize < 12) continue;
        const uint8_t* cur = (const uint8_t*)B + sh[i].VirtualAddress + 7; const uint8_t* hi = cur - 7 + sh[i].Misc.VirtualSize;
        while (n < cap && cur + 5 <= hi && (cur = (const uint8_t*)memchr(cur, 0xE8, (size_t)(hi - cur) - 4))) {
            int32_t rel, d; memcpy(&rel, cur + 1, 4);
            if (cur + 5 + rel == target && cur[-7] == 0x48 && cur[-6] == 0x8B && cur[-5] == 0x0D) { memcpy(&d, cur - 4, 4); out[n++] = (uint64_t)cur + d; }
            ++cur;
        }
    }
    return n;
}
#define LOOT_PAT(bytes, mask) { (const uint8_t*)bytes, mask, sizeof(mask) - 1 }
// drop-list head: sub rsp,28; mov rdx,rcx; mov rcx,[manager]; call; mov rax,rdx; add rsp,28; ret
static const LootPat kLootGet = LOOT_PAT("\x48\x83\xEC\x28\x48\x8B\xD1\x48\x8B\x0D\0\0\0\0\xE8\0\0\0\0\x48\x8B\xC2\x48\x83\xC4\x28\xC3", "xxxxxxxxxx....x....xxxxxxxx");
// bind the walk's iterator (rcx) to [rdx, r8)
static const LootPat kLootBind = LOOT_PAT("\x48\x83\x21\x00\x48\x83\x61\x08\x00\x48\x89\x51\x10\x4C\x89\x41\x18\x49\x3B\xD0\x74\x06\x48\x8B\x02\x48\x89\x01\x48\x8B\xC1\xC3",
    "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
// next node; the game has several identical copies, any one is the same walk
static const LootPat kLootNext = LOOT_PAT("\x48\x8B\x01\x45\x33\xC0\x48\x8B\x10\x48\x89\x11\x48\x8B\x41\x08\x48\x3B\xD0\x74\x01\xC3"
    "\x48\x8B\x51\x10\x48\x83\xC2\x10\x48\x89\x51\x10\x48\x3B\x51\x18\x74\x0F\x48\x8B\x12\x49\x8B\xC0"
    "\x48\x89\x11\x4C\x89\x41\x08\xEB\xD9\x4C\x89\x41\x08\x4C\x89\x01\xC3",
    "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
// the manager's remove(manager, object base); object + E0 = its list node
static const LootPat kLootKill = LOOT_PAT("\x48\x85\xD2\x0F\x84\0\0\0\0\x53\x57\x48\x83\xEC\x28\x44\x8B\x02\x48\x8B\xDA\x41\x83\xE0\xF0"
    "\x48\x89\x6C\x24\x40\x41\xC1\xE0\x0C\x48\x8B\xF9\x44\x0B\x42\x04\x48\x81\xC2\xE0\x00\x00\x00",
    "xxxxx....xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");

static void LootResolve(void) {
    const uint8_t *kill[2], *get[8], *bind[1], *next[1]; uint64_t mgr[32];
    if (InterlockedCompareExchange(&g_loot.state, 2, 0)) return;
    // The remove is unique; it tells which drop-list head is the drop manager's (that shape can match twice, pc #65944).
    const int nk = LootScan(&kLootKill, kill, 2), nm = nk == 1 ? LootCallers(kill[0], mgr, 32) : 0;
    const int ng = LootScan(&kLootGet, get, 8), nb = LootScan(&kLootBind, bind, 1), nn = LootScan(&kLootNext, next, 1);
    int picks = 0;
    for (int i = 0; i < ng; ++i) {
        int32_t d; memcpy(&d, get[i] + 10, 4);
        const uint64_t slot = (uint64_t)(get[i] + 14) + d; int uses = 0;
        for (int k = 0; k < nm; ++k) uses += mgr[k] == slot;
        if (uses) { ++picks; g_loot.mgrSlot = slot; g_loot.get = (void (*)(LootIter*))get[i]; }
    }
    if (nk != 1 || picks != 1 || !nb || !nn) {
        Log("LOOT clear off: remove x%d, list heads %d (%d of the remove's manager), bind x%d, next x%d", nk, ng, picks, nb, nn);
        PSkip_Off("Training", "retry loot clear", NULL);
        InterlockedExchange(&g_loot.state, -1);
        return;
    }
    g_loot.kill = (void (*)(void*, void*))kill[0]; g_loot.bind = (LootIter* (*)(LootIter*, uint64_t, uint64_t))bind[0]; g_loot.next = (void (*)(LootIter*))next[0];
    InterlockedExchange(&g_loot.state, 1);
    Log("LOOT clear ready (%d list heads, %d remove calls on the manager)", ng, nm);
}
static int LootIsPickup(uint64_t obj) { uint64_t v = 0; return Rd64(obj, &v) && ((uint32_t)v & 0xFFFFFFF0u) == 0x10u; }
static void LootTick(void) {
    if (!g_loot.askedAt || GetTickCount() - g_loot.askedAt < 250) return;
    if (g_loot.state == 2) return;  // the worker is still looking: next tick
    g_loot.askedAt = 0;
    if (!g_loot.state) LootResolve();
    uint64_t mgr = 0;
    if (g_loot.state < 0 || !Rd64(g_loot.mgrSlot, &mgr) || !mgr) return;
    LootIter raw = {0}, it = {0};
    uint64_t obj[64]; int n = 0, gone = 0;
    g_loot.get(&raw);
    g_loot.bind(&it, raw.cur, raw.sent);
    for (int steps = 0; it.cur && steps < 512; ++steps) {
        const uint64_t o = it.cur - 0xE0;
        g_loot.next(&it);
        if (n < 64 && LootIsPickup(o)) obj[n++] = o;
    }
    for (int i = 0; i < n; ++i) if (LootIsPickup(obj[i])) { g_loot.kill((void*)mgr, (void*)obj[i]); ++gone; }
    Log("LOOT clear: retry removed %d pickups", gone);
}
