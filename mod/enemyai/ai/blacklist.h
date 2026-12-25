// blacklist.h - [Spawns] AddBlacklist: enemies the mod never adds (user 2026-12-23: "a blacklist of enemies that we exclude from all adds everywhere", first of all the Jailer Oni and
// every variant of him, both DLCs too). Names as the game shows them, with commas between them; a name takes every variant that has it. A number is one character key.
// Covers groups, bases, codes, ambushes, field bosses, the Biwa of the graves. Asked by AddBlocked (spawndeny.h). Pure: tests/ai/blacklist_test.c.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "spawndeny.h"
#include "spawn_seed_gen.h"
// 2026-12-24: the Grudge Spirit (a Dweller's body that only clings to you) and Ichimokuren, the wind dragon of DLC 1 (he was barred before: deny_keys.h; here he can be seen)
#define BL_DEFAULT "Jailer Oni, Grudge Spirit, Ichimokuren"
static const struct { const char* name; uint32_t key; } kBlMore[] = {{"Ichimokuren", 450193}, {"Ichimokuren", 541994}, {"Grudge Spirit", 466187}};   // characters no list of ours knows
static void BlPut(uint32_t k) { if (BlHas(k) || g_bl_n >= BL_MAX) return; int i = g_bl_n++; while (i && g_bl[i - 1] > k) { g_bl[i] = g_bl[i - 1]; --i; } g_bl[i] = k; }
static int BlName(const char* n, const char* s, size_t l) { return !_strnicmp(n, s, l) && (!n[l] || !strncmp(n + l, " (", 2)); }
// *bad = the first entry nobody has ("" = none). Returns how many characters are on the list
static int BlSet(const char* s, char* bad, size_t cap) {
    g_bl_n = 0; if (cap) bad[0] = 0;
    while (*s) {
        while (*s == ' ' || *s == '\t' || *s == ',') ++s; const char* e = s; while (*e && *e != ',') ++e; size_t l = (size_t)(e - s); while (l && (s[l - 1] == ' ' || s[l - 1] == '\t' || s[l - 1] == '\r')) --l; if (!l) break;
        int hit = 0; if (strspn(s, "0123456789") >= l) { BlPut((uint32_t)strtoul(s, 0, 10)); hit = 1; }
        else { for (int i = 0; i < PL_NTYPE; ++i) if (BlName(kPlName[kPlType[i].name], s, l)) { BlPut(kPlType[i].key); hit = 1; }
            for (int i = 0; i < SD_NTYPE; ++i) if (BlName(kSdType[i].name, s, l)) { BlPut(kSdType[i].key); hit = 1; }
            for (int i = 0; i < (int)(sizeof kBlMore / sizeof *kBlMore); ++i) if (BlName(kBlMore[i].name, s, l)) { BlPut(kBlMore[i].key); hit = 1; } }
        if (!hit && cap && !bad[0]) { if (l >= cap) l = cap - 1; memcpy(bad, s, l); bad[l] = 0; }
        s = e; }
    return g_bl_n; }
