// trips_points.h - what Boss Matches asks of the tool's own files through the service (shared/abi/trips_abi.h version 5): the arena list
// (Nioh3Trips_arenas.tsv) and the fast load settings (Nioh3Trips.ini). Part of trips.c, after trips_table.h. Both read the file on each
// call and touch none of the tool's state: any thread, and no game data scan (that is LoadTable's). TpSetSetting: the one key a player sees.
#pragma once
static int TpArenaPoints(N3TripArenaPoint* out, int cap) {
    char path[MAX_PATH]; TpFilePath(path, "Nioh3Trips_arenas.tsv");
    FILE* f = fopen(path, "r"); if (!f) return 0;
    char line[512]; int n = 0;
    while (fgets(line, sizeof line, f)) {
        N3ArenaTsvRow t;
        if (!N3ArenaTsvParse(line, &t) || !t.mission) continue;
        if (out && n < cap) {
            N3TripArenaPoint* p = &out[n]; memset(p, 0, sizeof *p);
            p->mission = t.mission; memcpy(p->pos, t.p, sizeof p->pos); snprintf(p->kind, sizeof p->kind, "%s", t.kind);
        }
        ++n;
    }
    fclose(f);
    return n;
}
static volatile LONG g_set_keep = -1;  // a KeepGearInArenas value on its way to the file, -1 = none
static DWORD WINAPI TpSaveKeep(LPVOID p) {
    char ini[MAX_PATH]; TpIniPath(ini); (void)p;
    for (LONG v; (v = g_set_keep) >= 0;) {
        if (!WritePrivateProfileStringA("Rematch", "KeepGearInArenas", v ? "1" : "0", ini)) { Log("SETTING KeepGearInArenas = %ld could not be saved (error %lu)", v, GetLastError()); InterlockedExchange(&g_set_keep, -1); break; }
        Log("SETTING KeepGearInArenas = %ld saved (from the next start of the game)", v);
        InterlockedCompareExchange(&g_set_keep, -1, v);  // changed again meanwhile: once more
    }
    return 0;
}
static int TpSetSetting(int id, int value) {
    if (id != N3TRIPS_SET_KEEP_GEAR || (value != 0 && value != 1)) return 0;
    if (InterlockedExchange(&g_set_keep, value) >= 0) return 1;  // a save is still running: it takes this value too
    const HANDLE h = CreateThread(0, 0, TpSaveKeep, 0, 0, 0);
    if (h) CloseHandle(h); else TpSaveKeep(0);
    return 1;
}
static int TpSetting(int id) {
    char ini[MAX_PATH]; TpIniPath(ini);
    if (id == N3TRIPS_SET_KEEP_GEAR) { const LONG v = g_set_keep; return v >= 0 ? (int)v : GetPrivateProfileIntA("Rematch", "KeepGearInArenas", 1, ini) != 0; }
    if (id == N3TRIPS_SET_LOADSCREEN_END_MS) return GetPrivateProfileIntA("ArenaSwap", "LoadingScreenEndMs", -1, ini);
    if (id == N3TRIPS_SET_COVER_RELEASE_MS) return GetPrivateProfileIntA("ArenaSwap", "CoverReleaseMs", -1, ini);
    return -1;
}
