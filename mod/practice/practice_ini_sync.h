// practice_ini_sync.h - B4 save discipline (audit M1, G1 #7, LS C2 #3) for Training's [Practice] section.
// Included by practice_stats_ini.h (Training) and tests/practice_ini_sync_test.c. Needs <windows.h>, <stdio.h>
// and practice_stats.h.
//
// Rule: a save writes ONLY the keys the player changed in game (per-key dirty flags), never the whole section from
// memory. Before writing, the section is re-read from disk into memory for every key with no pending in-game change, so
// a Mod Forge or hand edit made while the game runs is both kept in the file and taken in by the running game.
// TimeOfDayMin / Weather live in Nioh3Weather.ini (#204526) and are never read or written here.
#pragma once

#include "practice_keys.h"  // kPstKey / PstKey / PstSkyKey (one table, shared with practice_stats_ini.h)

typedef void (*PsyLogFn)(const char* key, int from, int to);
// Optional per-key reader for the merge (0 = PsyReadKey). Training passes one that returns the latched frame meter master
// (PS_FRAME_METER is decided once per session by [Mods] FrameMeter, never re-read from [Practice]).
typedef int (*PsyReadFn)(const char* ini, int i);

// The disk value of one key, clamped like a load.
static int PsyReadKey(const char* ini, int i) {
    return PstClamp(i, PstFromIni(i, (int)GetPrivateProfileIntA("Practice", PstKey(i), PstToIni(i, PstDefault(i)), ini)));
}

// The player changed `what` in game: it is written by the next save. Set this BEFORE storing the new value, so a
// concurrent merge never replaces it with the disk copy.
static void PsyMarkDirty(volatile LONG* dirty, int what) {
    if (what >= 0 && what < PS_N && !PstSkyKey(what)) InterlockedExchange(&dirty[what], 1);
}

// Disk -> memory for every key with no pending in-game change. Returns how many values moved.
static int PsyMerge(const char* ini, int* v, volatile LONG* dirty, PsyLogFn log, PsyReadFn read) {
    int moved = 0;
    WritePrivateProfileStringA(0, 0, 0, ini);  // drop any cached profile view: read what is on disk now
    for (int i = 0; i < PS_N; ++i) {
        if (PstSkyKey(i) || dirty[i]) continue;
        const int nv = read ? read(ini, i) : PsyReadKey(ini, i);
        if (nv == v[i] || dirty[i]) continue;  // re-check: the player may have changed it meanwhile
        if (log) log(PstKey(i), v[i], nv);
        v[i] = nv;
        ++moved;
    }
    return moved;
}

// The save: re-read the file first (merge), then write only the keys the player changed, clearing their flags.
// Returns how many keys were written.
static int PsySave(const char* ini, int* v, volatile LONG* dirty, PsyLogFn log, PsyReadFn read) {
    PsyMerge(ini, v, dirty, log, read);
    int wrote = 0;
    char s[16];
    for (int i = 0; i < PS_N; ++i) {
        if (PstSkyKey(i) || !InterlockedExchange(&dirty[i], 0)) continue;
        snprintf(s, sizeof s, "%d", PstToIni(i, v[i]));
        if (WritePrivateProfileStringA("Practice", PstKey(i), s, ini)) ++wrote;
        else InterlockedExchange(&dirty[i], 1);  // not written: keep it pending for the next save
    }
    WritePrivateProfileStringA(0, 0, 0, ini);
    return wrote;
}
