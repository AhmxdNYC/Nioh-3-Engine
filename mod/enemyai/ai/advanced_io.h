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
static void AdvPublish(const Nioh3CoreApi* api) {   // from Nioh3Mod_Init, once
    N3Codes cd; if (!N3CodesStart(&cd, api, &kAoCode)) Log(N3_CODES_NONE);
    const AdvIo io = {AoGet, AoText, AoPut, cd.api, cd.kind, AoRun}; g_adv = io; n3pk_init(&g_advKit, &kAdvDef);
    if (!N3ResetStart(&g_advKit.reset, api, &kAdvOwner)) Log(N3_RESET_NONE);
    const int ok = NIOH3_CORE_HAS_V4(api) && api->svc_publish && api->svc_publish("page.EnemyAI", N3PAGES_VERSION, &AdvPage_provider, (uint32_t)sizeof AdvPage_provider, "EnemyAI");
    Log("Nioh3EnemyAI: page \"Advanced\" %s", ok ? "published" : "not published (no v4 Core)"); }
