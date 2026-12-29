// advanced_io.h - what the Advanced page (advanced_page.h) reads and writes in the game: this mod's own ini, and the clipboard through the Menu tool's share codes. The ini is read at most every 300 ms and
// only while the page is open; writes go through the ini thread of spawn_seed_game.h, and until they are in the file the page shows what was chosen.
#pragma once
#include "../advanced_page.h"
#include "../../common/codes_client.h"
static struct { char sec[12], key[24], val[ADV_CODES]; } g_ao_new[8]; static int g_ao_n; static char g_ao_txt[3][32768]; static ULONGLONG g_ao_t; static SRWLOCK g_ao_lk = SRWLOCK_INIT;
static const char* const kAoSec[3] = {"Spawns", "BossAI", "AiMaster"};
static void AoFresh(void) {   // under g_ao_lk
    const ULONGLONG now = GetTickCount64(); if ((g_ao_t && now - g_ao_t < 300) || g_sd_wrun) return;
    char ini[MAX_PATH]; AiPath(ini, sizeof ini, "Nioh3EnemyAI.ini"); g_ao_t = now; g_ao_n = 0;
    for (int i = 0; i < 3; ++i) { memset(g_ao_txt[i], 0, 2); GetPrivateProfileSectionA(kAoSec[i], g_ao_txt[i], sizeof g_ao_txt[i], ini); } }
static void AoText(const char* sec, const char* key, char* out, int cap) {
    out[0] = 0; AcquireSRWLockExclusive(&g_ao_lk); AoFresh(); int hit = 0;
    for (int i = 0; i < g_ao_n && !hit; ++i) if (!strcmp(g_ao_new[i].sec, sec) && !strcmp(g_ao_new[i].key, key)) { snprintf(out, (size_t)cap, "%s", g_ao_new[i].val); hit = 1; }
    for (int i = 0; i < 3 && !hit; ++i) if (!strcmp(kAoSec[i], sec)) IsGet(g_ao_txt[i], key, out, (size_t)cap);
    ReleaseSRWLockExclusive(&g_ao_lk); }
static int AoGet(const char* sec, const char* key, int def) { char b[32]; AoText(sec, key, b, sizeof b); return b[0] ? atoi(b) : def; }
static void AoPut(const char* sec, const char* key, const char* val) {
    char full[40]; snprintf(full, sizeof full, "%s%s%s", strcmp(sec, "Spawns") ? sec : "", strcmp(sec, "Spawns") ? "." : "", key);
    AcquireSRWLockExclusive(&g_ao_lk); int i = 0; while (i < g_ao_n && (strcmp(g_ao_new[i].sec, sec) || strcmp(g_ao_new[i].key, key))) ++i;
    if (i < 8) { if (i == g_ao_n) ++g_ao_n; snprintf(g_ao_new[i].sec, sizeof g_ao_new[i].sec, "%s", sec); snprintf(g_ao_new[i].key, sizeof g_ao_new[i].key, "%s", key); snprintf(g_ao_new[i].val, sizeof g_ao_new[i].val, "%s", val); }
    SdStore(full, val); g_ao_t = GetTickCount64(); ReleaseSRWLockExclusive(&g_ao_lk); }
static int AoRun(void) { return g_ai_asked ? g_ai_mind.on != 0 : -1; }
static int32_t AoIsCode(const wchar_t* in) {   // is there a world or encounter code in this text? Its check characters say so. Any thread
    char c[ADV_CODES]; uint64_t seed; SdEnc e; if (!AdvCodes(in, c, sizeof c)) return 0;
    for (const char* s = c; *s;) { const int n = (int)strcspn(s, " "), r = SdRead(s, n, &seed, &e); if (r > 0 || r == SD_E_VERSION) return 1; s += n; if (*s) ++s; }
    return 0; }
static const N3CodeKind kAoCode = {sizeof kAoCode, 1, "EA", "Enemy Encounters", "Enemy Encounters > Advanced > Enter a code", NULL, AoIsCode};   // the codes themselves are spawn_seed.h's
// "Travel to a boss" (map_travel.h). Its rows are what the tick has written down; the page only reads them
static int AoTravel(void) { return g_mt_on; }
static void AoBosses(N3PkSink* o) {
    InterlockedExchange64(&g_mt_looked, (LONG64)GetTickCount64()); const LONG mis = g_mt_mis, here = g_mt_here; int any = 0;
    n3pk_section(o, mis > 0 ? "In this mission" : "On this map");
    for (int pass = 0; pass < 2; ++pass) { if (pass) n3pk_section(o, mis > 0 ? "In other missions" : "In main missions (start the mission first)");
        for (int i = 0; i < FM_N; ++i) { const MtRow r = g_mt_row[i]; if (!r.name || !r.place) continue; const int now = mis > 0 ? r.mission == (uint32_t)mis : !r.mission && r.map == here; if (pass ? now || !r.mission : !now) continue; if (!pass) ++any; char l[72], v[56];
            snprintf(l, sizeof l, "%s%s", r.name, i >= FB_ALL ? " (swap)" : ""); if (r.mission && !now) snprintf(v, sizeof v, "%.40s", r.place); else if (r.m) snprintf(v, sizeof v, "%s%d m %s of %.24s", r.st == 2 ? "beaten, " : "", r.m, r.dir, r.place); else snprintf(v, sizeof v, "nearest shrine");
            n3pk_row_vc(o, ADV_BOSS + i, now ? ADV_WHITE : ADV_DIM, l, v, now ? ADV_CYAN : ADV_DIM); }
        if (!pass && !any) n3pk_note(o, ADV_DIM, here > 0 ? "None here." : "A moment, or load your save first."); } }
static const char* AoGo(int i) {
    if (i < 0 || i >= FM_N) return "Not known."; const MtRow r = g_mt_row[i]; const LONG mis = g_mt_mis; if (r.mission && r.mission != (uint32_t)mis) return "First start that mission: at its place on the map, or Boss tab."; if (!r.mission && mis > 0) return "First leave the mission."; if (g_mt.st) return "You are on the way already.";
    InterlockedExchange(&g_mt_want, i + 1); return 0; }
static void AdvPublish(const Nioh3CoreApi* api) {   // from Nioh3Mod_Init, once
    N3Codes cd; if (!N3CodesStart(&cd, api, &kAoCode)) Log(N3_CODES_NONE);
    const AdvIo io = {AoGet, AoText, AoPut, cd.api, cd.kind, AoRun, AoTravel, AoBosses, AoGo}; g_adv = io; n3pk_init(&g_advKit, &kAdvDef);
    if (!N3ResetStart(&g_advKit.reset, api, &kAdvOwner)) Log(N3_RESET_NONE);
    const int ok = NIOH3_CORE_HAS_V4(api) && api->svc_publish && api->svc_publish("page.EnemyAI", N3PAGES_VERSION, &AdvPage_provider, (uint32_t)sizeof AdvPage_provider, "EnemyAI");
    Log("Nioh3EnemyAI: page \"Advanced\" %s", ok ? "published" : "not published (no v4 Core)"); }
