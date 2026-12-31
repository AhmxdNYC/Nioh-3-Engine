// trips_table.h - the arena table (Nioh3Training_arenas.tsv + the in-process AutoArena scan + Nioh3Training_bgm.tsv). MOVED verbatim from
// Training training_arena.h (batch C): g_rows, AsAddRow, LoadTable, FindRowChr. Summon-only rows go to the host's AddSummonRow (Training's
// summon roster); with Training off they are skipped. Training triggers the load from its worker (view LoadTable) so its roster is filled;
// with Training off the tool loads on first use (TpTableEnsure).
#pragma once
// #23451: the table is generated from the game data by tools/auto_arena.py (every boss incl. DLC: one R/D row per mission, then S<chr> rows for every
// further boss character, kind 'field' = an open-field placement with no arena trigger). MAXROWS leaves room for future DLC.
#define MAXROWS N3_ARENA_MAXROWS
static ArenaRow g_rows[MAXROWS]; static int g_nrows;
// #23436/#23447/#23451/#23479: rows derived in-process from the game's own data files (arena_scan.h, the C port of tools/auto_arena.py, no game
// addresses). [ArenaSwap] AutoArena = 1 (default): after the TSV (= cache + override) every scanned row whose mission (R/D rows) or boss character
// (S rows) the TSV does not have is added, so a game patch / DLC boss gets its arena with no table update; new characters also join the summon
// roster (named 'Boss <chr>' until the TSV names them). 0 = TSV only; inventory safety scanning still runs.
static int g_cfg_autoarena = 1;
static void AsAddRow(const AsRow* s, void* ctx) {
    int* added = (int*)ctx;
    if (!strcmp(s->kind, "summon")) {
        const char* name = 0; char fallback[64];
        for (int i = 0; i < g_nrows && !name; ++i) if (g_rows[i].mission == s->mission) name = g_rows[i].name;
        snprintf(fallback, sizeof fallback, "Boss %u", s->chr);
        AddSummonRow(s->mission, s->chr, s->id, name ? name : fallback);
        return;
    }
    if (!g_cfg_autoarena) return;
    for (int i = 0; i < g_nrows; ++i) {
        if (s->id[0] != 'S' && g_rows[i].id[0] != 'S' && g_rows[i].mission == s->mission) return;  // the TSV has this mission
        if (g_rows[i].chr == s->chr && (s->id[0] == 'S' || !_stricmp(g_rows[i].id, s->id))) return;  // or this boss character
    }
    if (g_nrows >= MAXROWS) return;
    ArenaRow* r = &g_rows[g_nrows++]; memset(r, 0, sizeof *r);
    r->mission = s->mission; r->start = s->start; r->world = s->world; r->chr = s->chr; r->placement = s->placement;
    for (int i = 0; i < 4; ++i) r->p[i] = (float)s->p[i];
    for (int i = 0; i < 3; ++i) r->b[i] = (float)s->b[i];
    for (int i = 0; i < g_nrows - 1 && !r->nwcells; ++i) if (g_rows[i].wlOwn && g_rows[i].world == r->world) { memcpy(r->wcells, g_rows[i].wcells, sizeof r->wcells); r->nwcells = g_rows[i].nwcells; }  // was kCellsB1 for world 0xB1
    snprintf(r->kind, sizeof r->kind, "%s", s->kind); snprintf(r->id, sizeof r->id, "%s", s->id);
    const char* nm = SummonName(s->chr);  // host: Training's summon roster name
    for (int i = 0; i < g_nrows - 1 && !nm; ++i) if (g_rows[i].chr == s->chr) nm = g_rows[i].name;
    if (nm) snprintf(r->name, sizeof r->name, "%s", nm); else snprintf(r->name, sizeof r->name, "Boss %u", s->chr);
    if (r->id[0] == 'S') RosterAdd(s->chr, r->id, r->name);  // host: joins Training's summon roster when not in it
    Log("ARENASCAN: added %s %s mission 0x%X world 0x%02X chr %u (%s), not in the TSV", r->kind, r->id, r->mission, r->world, r->chr, r->name);
    ++*added;
}
static void AsNoRow(const AsRow* s, void* ctx) { (void)s; (void)ctx; }
static void LoadTable(void) {
    char path[MAX_PATH]; TrFilePath(path, "Nioh3Trips_arenas.tsv");  // host edit: the tool's own copy (was Training's Nioh3Training_arenas.tsv; same source)
    FILE* f = fopen(path, "r"); char line[512];
    if (!f) Log("arena table %s not found", path);
    while (f && fgets(line, sizeof line, f) && g_nrows < MAXROWS) {
        N3ArenaTsvRow t;  // common/arena_tsv.h (shared with Nioh3Jumpscare's roster)
        if (!N3ArenaTsvParse(line, &t)) continue;
        ArenaRow* r = &g_rows[g_nrows];
        r->mission = t.mission; r->start = t.start; r->world = t.world; r->chr = t.chr; r->placement = t.placement;
        for (int i = 0; i < 4; ++i) r->p[i] = t.p[i];
        for (int i = 0; i < 3; ++i) r->b[i] = t.b[i];
        snprintf(r->kind, sizeof r->kind, "%s", t.kind); snprintf(r->id, sizeof r->id, "%s", t.id); snprintf(r->name, sizeof r->name, "%s", t.name);
        r->ncells = 0; r->nwcells = 0; r->wlOwn = 0;  // optional col 17 = wl_cells: whitelist for CrossWorldCellSkip / PlaceableSkip when it differs from col 16 (empty = col 16). Col 16, optional: comma list of arena cell ids (CrossWorldCellSkip whitelist)
        if (t.cells) for (const char* q = t.cells; *q && r->ncells < 32; ) { char* e; unsigned long v = strtoul(q, &e, 0); if (e == q) { ++q; continue; } r->cells[r->ncells++] = (uint32_t)v; q = e; }
        if (t.wcells) for (const char* q = t.wcells; *q && r->nwcells < 32; ) { char* e; unsigned long v = strtoul(q, &e, 0); if (e == q) { ++q; continue; } r->wcells[r->nwcells++] = (uint32_t)v; q = e; }
        r->wlOwn = r->nwcells > 0;  // the row names a whitelist itself: scan-added rows of the same world copy it (AddScanRow)
        if (!r->nwcells) { memcpy(r->wcells, r->cells, sizeof r->wcells); r->nwcells = r->ncells; }
        if (!strcmp(r->kind, "summon")) {
            AddSummonRow(r->mission, r->chr, r->id, r->name);
            continue;
        }
        if (r->mission && r->chr) ++g_nrows;
    }
    if (f) fclose(f);
    { char ini[MAX_PATH]; TrIniPath(ini); g_cfg_autoarena = GetPrivateProfileIntA("ArenaSwap", "AutoArena", 1, ini); }
    if (g_cfg_autoarena) {
        DWORD t0 = GetTickCount(); int added = 0, n = AsScan(g_game_dir[0] ? g_game_dir : g_dir, AsAddRow, &added);
        Log("ARENASCAN (#23451, [ArenaSwap] AutoArena 1): %d rows from the game data, %d not in the TSV added (%lu ms)", n, added, GetTickCount() - t0);
    } else AsScan(g_game_dir[0] ? g_game_dir : g_dir, AsNoRow, 0);  // no rows added, but the worlds whose scripts change items / gear are still needed (trips_keepgear.h)
    if (!g_nrows) { Log("arena table empty: Fight now keeps the native load"); return; }

    TrFilePath(path, "Nioh3Trips_bgm.tsv");  // mission<TAB>0xHASH (host edit: the tool's own copy of Nioh3Training_bgm.tsv)
    int nb = 0; if ((f = fopen(path, "r"))) {
        while (fgets(line, sizeof line, f)) {
            if (line[0] == '#' || line[0] == '\n') continue;
            char* t = strchr(line, '\t'); if (!t) continue; *t = 0;
            uint32_t m = (uint32_t)strtoul(line, 0, 0), h = (uint32_t)strtoul(t + 1, 0, 0);
            for (int i = 0; i < g_nrows; ++i) if (g_rows[i].mission == m && h) { g_rows[i].bgm = h; ++nb; }
        }
        fclose(f);
    }
    Log("arena table: %d bosses, %d with a boss BGM id; %d summon-only rows (%d roster)", g_nrows, nb, SumCount(0), SumCount(1));
}
static ArenaRow* FindRowChr(uint32_t chr) {  // the boss's own mission row first, else its S<chr> row
    ArenaRow* s = 0;
    for (int i = 0; chr && i < g_nrows; ++i) if (g_rows[i].chr == chr) { if (g_rows[i].id[0] != 'S') return &g_rows[i]; if (!s) s = &g_rows[i]; }
    return s;
}
