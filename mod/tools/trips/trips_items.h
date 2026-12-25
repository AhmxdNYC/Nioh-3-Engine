// trips_items.h - elixirs and ammo when a fight starts again (rules and where the game's functions are: common/player_items_calc.h). They go in with the
// game's own "put into the bag", so its list, its counters and the carry limit stay its own business. Never the storehouse, never any other item, no save asked
// for by us. What the player had when the fight began is kept in memory only: after a crash there is nothing to give back but the game's own free number.
// Game thread, except ItemsFind. Only from RefillNow (never online) and ItemsTick.
#pragma once
#include "../../common/player_items_calc.h"
static N3ItOffs g_it_at;
static volatile LONG g_it_can;   // 1 = found
static N3ItLedger g_it, g_it_try;  // of the fight; of a trial that is tried over and over (trips_refill.h TpSvcTryBegin). Each looks at the bag for itself
typedef struct { uint64_t ctx, save, serial; } ItBag;
static __attribute__((noinline)) int ItBagRead(ItBag* b) {
    __try {
        b->ctx = *(const volatile uint64_t*)g_it_at.items; if (!b->ctx) return 0;
        b->save = *(const volatile uint64_t*)b->ctx; if (!b->save) return 0;
        b->serial = *(const volatile uint64_t*)(b->save + g_it_at.serial);
        return !g_it_at.other || !*(const volatile uint8_t*)(b->save + g_it_at.other);  // a mode with its own elixir: hands off
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// where the item stands (-1 = not in the bag), its number as the game reads it
static int ItSlot(const ItBag* b, uint16_t id, int hint, int* count) {
    const uint8_t* const l = (const uint8_t*)(b->save + g_it_at.list);
    int at = -1;
    if (hint >= 0 && hint < (int)g_it_at.n && *(const volatile uint16_t*)(l + (size_t)hint * g_it_at.size) == id) at = hint;
    else for (int i = 0; i < (int)g_it_at.n; ++i) if (*(const volatile uint16_t*)(l + (size_t)i * g_it_at.size) == id) { at = i; break; }
    *count = at < 0 ? 0 : ((int (*)(uint64_t))g_it_at.count1)((uint64_t)(l + (size_t)at * g_it_at.size));
    return at;
}
typedef struct { uint16_t id; int slot, count, base, limit; } ItLine;
// the elixir and every ammo of the game's own shrine table that the player knows
static __attribute__((noinline)) int ItLines(const ItBag* b, ItLine* o, int cap) {
    int n = 0;
    __try {
        const uint64_t data = *(const uint64_t*)g_it_at.data, t = *(const uint64_t*)*(const uint64_t*)(data + g_it_at.table);
        const uint32_t rows = *(const uint32_t*)(t + 4); if (rows > 256) return 0;
        for (uint32_t i = 0; i < rows && n < cap; ++i) {
            const uint16_t id = *(const uint16_t*)(t + 8 + i * 12u);
            if (!id || !((uint8_t (*)(uint64_t, uint16_t))g_it_at.known)(b->save, id)) continue;
            const uint8_t* r = ((const uint8_t* (*)(uint64_t, uint16_t))g_it_at.lookup)(*(const uint64_t*)(data + g_it_at.master), id);
            if (!r || N3ImRowId(r) != id || (id != g_it_at.elixir && *(const uint32_t*)(r + 0x64) != N3IT_AMMO)) continue;  // darts, powders and the like: not ours
            ItLine* l = &o[n++];
            l->id = id; l->slot = ItSlot(b, id, -1, &l->count);
            l->base = id == g_it_at.elixir ? ((int (*)(void))g_it_at.base)() : *(const int*)(t + 8 + i * 12u + 4);
            l->limit = ((int (*)(const uint8_t*))g_it_at.limit)(r);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return n;
}
static __attribute__((noinline)) int ItAdd(const ItBag* b, uint16_t id, int n) {
    __attribute__((aligned(16))) uint8_t item[0x200], out[0x200];
    memset(item, 0, sizeof item); memset(out, 0, sizeof out);
    __try {
        ((void* (*)(void*, uint16_t, uint32_t))g_it_at.make)(item, id, (uint32_t)n);
        ((void* (*)(uint64_t, void*, void*, void*, uint8_t))g_it_at.add)(b->ctx, out, item, 0, 0);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void ItOff(const char* what) { InterlockedExchange(&g_it_can, 0); g_it.on = g_it_try.on = 0; Log("REFILL items: %s, elixirs and ammo are not touched again", what); }
static void ItSay(const N3ItRow* r) { Log("REFILL items: 0x%X is left alone until the next fight: %s (%d at the start, %d last)", r->id, N3ItWhy(r->off), r->start, r->last); }
// what he has now is what this fight began with
static void ItemsBegin(N3ItLedger* g, const char* why) {
    ItBag b; ItLine l[N3IT_ROWS];
    g->on = 0;
    if (g_it_can != 1 || !ItBagRead(&b)) return;
    const int n = ItLines(&b, l, N3IT_ROWS);
    if (n < 0) { ItOff("the bag could not be read"); return; }
    N3ItBegin(g, b.save, b.serial);
    char s[200]; int k = 0; s[0] = 0;
    for (int i = 0; i < n; ++i) { N3ItAdd(g, l[i].id, l[i].slot, l[i].count, l[i].limit); if (k < 170) k += snprintf(s + k, sizeof s - (size_t)k, " 0x%X %d/%d", l[i].id, l[i].count, l[i].limit); }
    Log("REFILL items (%s): the fight begins with%s", why, n ? s : " no elixir or ammo");
}
// first: a new fight. Up to the game's free number, and that is what it begins with. Else: back to what this fight began with, too.
static void ItemsFill(N3ItLedger* g, const char* why, int first) {
    ItBag b; ItLine l[N3IT_ROWS]; int gave = 0;
    if (g_it_can != 1) return;
    if (!ItBagRead(&b)) { g->on = 0; Log("REFILL items (%s): nothing done (no bag, or a mode with its own elixir)", why); return; }
    if (first || !N3ItSame(g, b.save, b.serial)) g->on = 0;
    const int n = ItLines(&b, l, N3IT_ROWS);
    if (n < 0) { ItOff("the bag could not be read"); return; }
    for (int i = 0; i < n; ++i) {
        N3ItRow* r = g->on ? N3ItFind(g, l[i].id) : 0; int no = 0;
        if (r && N3ItSee(r, l[i].slot, l[i].count) && r->off) ItSay(r);
        const int give = N3ItGive(r, l[i].count, l[i].base, l[i].limit, &no);
        if (r && no && !r->off) { r->off = (uint16_t)no; ItSay(r); }
        if (give <= 0) continue;
        if (!ItAdd(&b, l[i].id, give)) { ItOff("the game's own add failed"); return; }
        int now = 0; __try { l[i].slot = ItSlot(&b, l[i].id, l[i].slot, &now); } __except (EXCEPTION_EXECUTE_HANDLER) { now = -1; }
        Log("REFILL items (%s): 0x%X %d -> %d (at the start %d, the game's free number %d, limit %d)", why, l[i].id, l[i].count, now, r ? r->start : -1, l[i].base, l[i].limit);
        if (now != l[i].count + give) { ItOff("the number is not what it should be"); return; }
        ++gave;
        if (r) { r->last = now; r->slot = l[i].slot; }
    }
    if (!g->on) ItemsBegin(g, why);
    else { ItBag c; if (ItBagRead(&c)) g->serial = c.serial; if (!gave) Log("REFILL items (%s): nothing missing", why); }
}
// Every tick of a fight: a shot or a drink takes one. More at once was not the fight.
static __attribute__((noinline)) void ItemsTick(N3ItLedger* g, int ready) {
    static uint32_t beats[2]; uint32_t* const at = &beats[g == &g_it_try]; ItBag b;
    if (!g->on || !ready || g_it_can != 1) return;
    if (!ItBagRead(&b)) return;
    if (!N3ItSame(g, b.save, b.serial)) { g->on = 0; Log("REFILL items: another save: the last fight's numbers are forgotten"); return; }
    const uint32_t beat = ++*at;
    __try {
        for (int i = 0; i < g->n; ++i) {
            N3ItRow* r = &g->r[i]; int c = 0;
            if (r->off || (r->slot < 0 && (beat + (uint32_t)i) % 16)) continue;  // used up: the whole bag is looked through, so not every tick
            const int s = ItSlot(&b, r->id, r->slot, &c);
            if (N3ItSee(r, s, c)) ItSay(r);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { ItOff("the bag could not be read"); }
}
static void ItemsFind(const uint8_t* lo, const uint8_t* hi, const N3RfOffs* rf) {  // the tool's worker
    N3ItOffs o; int ok = 0;
    __try { ok = rf->stock && N3ItDecode(rf->items, rf->stock, lo, hi, &o); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    if (ok) g_it_at = o;
    InterlockedExchange(&g_it_can, ok);
    Log("REFILL: found: elixirs and ammo %d (0 = not on this game version)", ok);
}
