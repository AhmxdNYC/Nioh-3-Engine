// round_items.h (Nioh3Training, pure logic, no game access) - user 2026-12-23 a round reset (Training FreshRound, field boss instant
// reset) puts the player's items back to the counts they had when the fight started: consumables (medicine, throwables, talismans, ammo...)
// and soul cores (a soul core is an inventory item whose count drops by 1 per use: soul_use_game.h, ally #57367 proven live).
// Rules: only a record that still exists is changed (no item is ever created), only a count that went DOWN is raised, never above the count
// at the fight start, never a gear record. Record layout: inv_record.h (MatRecCount / MatRecSet / MatRecCap). Tests: tests/round_items_test.c.
#pragma once
#include <stdint.h>
#include <string.h>

#define RI_MAX 1700   // the two 0xE8 item lists: 1500 + 200
typedef struct { uint16_t id, base, idx; uint8_t list, pad; uint32_t count; } RiEnt;
typedef struct { int n, valid; uint32_t serial; RiEnt e[RI_MAX]; } RiSnap;

// the count to write back: 0 = leave it (not lower than at the start, or the record cannot hold it)
static inline uint32_t RiTarget(uint32_t snap, uint32_t cur, uint32_t cap) {
    if (!snap || cur >= snap || !cap) return 0;
    return snap > cap ? cap : snap;
}
// the snapshot entry for (list, index) when the record still holds the same item; else the first entry of that item in the list not used yet.
// used[] marks entries already matched in this restore. -1 = the item is not in the snapshot (picked up during the fight: left alone).
static inline int RiMatch(const RiSnap* s, uint8_t list, uint16_t idx, uint16_t id, uint16_t base, const uint8_t* used) {
    for (int i = 0; i < s->n; ++i) { const RiEnt* e = &s->e[i]; if (!used[i] && e->list == list && e->idx == idx && e->id == id && e->base == base) return i; }
    for (int i = 0; i < s->n; ++i) { const RiEnt* e = &s->e[i]; if (!used[i] && e->list == list && e->id == id && e->base == base) return i; }
    return -1;
}
