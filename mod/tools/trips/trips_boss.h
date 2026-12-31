// trips_boss.h - a trip to a boss by his character (trips_abi.h version 20 boss_trip): the bosses no mission of the list belongs to. The way there, the
// saves, the loading screen, the fight and its end are Boss Rush's (trips_rush.h); only who is fought and where comes from here.
//   His own place: his row in the arena table (tools/auto_arena.py, or the scan of the game's own files): an open field, a mission's spot.
//   No place of his own: the caller names an arena, as Boss Rush does for its later bosses.
// Such rows share the mission of a region or of another boss, so the pick goes under a number no mission can have (they are 16 bits).
#pragma once
static struct { int on; ArenaRow row; uint32_t mission, chr; } g_tb;  // mission: the one his place belongs to (his DLC), 0 = none
static uint32_t TbMission(uint32_t mission) { return mission == TP_BOSS ? g_tb.on ? g_tb.mission : 0 : mission; }
static ArenaRow* TbRow(void) { return g_tb.on ? &g_tb.row : 0; }
// 0 = g_tb stands, else why not
static const char* TbPick(uint32_t chr, uint32_t arena) {
    const ArenaRow* own = arena ? 0 : FindRowChr(chr);
    const ArenaRow* at = arena ? FindRow(arena) : own;
    if (!chr) return "no boss was named";
    if (!at) return arena ? "that arena is not in the table" : "no place in the world is known for this boss";
    const char* name = 0;
    for (int i = 0; i < g_nrows && !name; ++i) if (g_rows[i].chr == chr) name = g_rows[i].name;
    if (!name) name = SummonName(chr);
    ArenaRow r = *at;
    r.mission = TP_BOSS; r.chr = chr;
    snprintf(r.id, sizeof r.id, "S%u", chr);  // never the roster of a mission
    if (!own) r.placement = r.bgm = 0;
    if (name) snprintf(r.name, sizeof r.name, "%s", name); else if (!own) snprintf(r.name, sizeof r.name, "Boss %u", chr);
    g_tb.row = r; g_tb.chr = chr; g_tb.mission = own ? own->mission : 0; g_tb.on = 1;
    return 0;
}
