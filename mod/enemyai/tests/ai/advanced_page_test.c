// advanced_page_test.c - the Advanced page through its provider table, on a fake ini and a fake clipboard.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../../advanced_page.h"
static int g_fail;
#define CK(c) do { if (!(c)) { printf("FAIL %d %s\n", __LINE__, #c); ++g_fail; } } while (0)
static struct { char k[48], v[ADV_CODES]; } T[24]; static int nT, nPut; static wchar_t clip[1024]; static char copied[64];
static char* Slot(const char* s, const char* k) { char f[48]; snprintf(f, sizeof f, "%s.%s", s, k); for (int i = 0; i < nT; ++i) if (!strcmp(T[i].k, f)) return T[i].v; strcpy(T[nT].k, f); return T[nT++].v; }
static void FText(const char* s, const char* k, char* o, int cap) { snprintf(o, (size_t)cap, "%s", Slot(s, k)); }
static int FGet(const char* s, const char* k, int d) { const char* v = Slot(s, k); return *v ? atoi(v) : d; }
static void FPut(const char* s, const char* k, const char* v) { ++nPut; strcpy(Slot(s, k), v); }
static int32_t FClip(wchar_t* o, int32_t cap) { int n = 0; while (clip[n] && n < cap - 1) { o[n] = clip[n]; ++n; } o[n] = 0; return n > 0; }
static int32_t FCopy(const char* s) { snprintf(copied, sizeof copied, "%s", s); return 1; }
static int32_t FWhy(int32_t k, const wchar_t* t, char* why, int32_t n) { const int other = wcsstr(t, L"N3") != 0; CK(k == 1); snprintf(why, (size_t)n, other ? "another code" : "There is no code"); return other; }
static int g_run = -1; static int FRun(void) { return g_run; }
static uint64_t S;
static N3PageSnapshot Sn(void) { N3PageSnapshot o; memset(&o, 0, sizeof o); o.size = sizeof o; o.version = N3PAGES_SNAPSHOT_VERSION; CK(AdvPage_provider.copy_snapshot(S, &o, sizeof o) == N3PG_OK); return o; }
static N3PageSnapshot Post(uint32_t a) { N3PageSnapshot o = Sn(); CK(AdvPage_provider.post(S, o.generation, a) == N3PG_OK); return Sn(); }
static int Row(const N3PageSnapshot* o, const char* t) { for (uint32_t i = 0; i < o->row_count; ++i) if (strstr(o->rows[i].text, t)) return (int)i; return -1; }
int main(void) {
    char c[ADV_CODES]; N3PageSnapshot o;
    CK(AdvCodes(L"  w1rj-hs34-6adr\r\n", c, sizeof c) && !strcmp(c, "W1RJ-HS34-6ADR"));
    CK(AdvCodes(L"my world: W1RJ-HS34-6ADR, and E1AB-CD!", c, sizeof c) && !strcmp(c, "W1RJ-HS34-6ADR E1AB-CD"));
    CK(!AdvCodes(L"hello world", c, sizeof c) && !AdvCodes(L"", c, sizeof c) && !AdvCodes(L"W1RJ-HS34-6ADR", c, 8));
    CK(AdvPct(100, 1) == 110 && AdvPct(10, -1) == 10 && AdvPct(400, 1) == 400 && AdvPct(250, 0) == 100 && AdvPct(0, -1) == 10);
    static const N3CodesApi codes = {N3_SVC_HDR(N3CodesApi, 1), 0, 0, 0, 0, 0, FClip, FCopy, FWhy}; const AdvIo io = {FGet, FText, FPut, &codes, 1, FRun}; g_adv = io; n3pk_init(&g_advKit, &kAdvDef);
    CK(!strcmp(AdvPage_provider.mod, "EnemyAI") && !strcmp(AdvPage_provider.title, "Advanced"));
    CK(AdvPage_provider.attach(9, &S) == N3PG_OK); o = Post(N3PG_OPEN);
    CK(AdvSmart() == 1);   // no value in the ini = on, the default since 2026-12-27
    strcpy(Slot("AiMaster", "Enable"), "0"); o = Sn();
    // Smarter enemies off: only the attack timing counts
    CK(strstr(o.rows[Row(&o, "Random spawns")].text, "(not used)") && strstr(o.rows[Row(&o, "Attack cooldown")].text, "< 100 % >"));
    o = Post(N3PG_ACCEPT); CK(strstr(o.toast, "is off") && nPut == 0);
    for (int i = 0; i < 7; ++i) Post(N3PG_DOWN);
    o = Post(N3PG_LEFT); CK(!strcmp(Slot("BossAI", "AttackCooldownPct"), "90") && strstr(o.rows[Row(&o, "Attack cooldown")].text, "< 90 % >"));
    Post(N3PG_ACCEPT); CK(!strcmp(Slot("BossAI", "AttackCooldownPct"), "100"));
    // on: the other way round
    strcpy(Slot("AiMaster", "Enable"), "1"); nPut = 0; o = Post(N3PG_LEFT); CK(strstr(o.toast, "is on") && nPut == 0 && strstr(o.rows[Row(&o, "Groups attack")].text, "(not used)"));
    for (int i = 0; i < 7; ++i) Post(N3PG_UP);
    // the world: the master world, random, kept places, a new one, and back (2026-12-28)
    o = Sn(); CK(strstr(o.rows[Row(&o, "Random spawns")].text, "[OFF]") && strstr(o.rows[Row(&o, "Keep scrolls")].text, "[ON]") && strstr(o.rows[Row(&o, "Same random")].text, "(not used)") && Row(&o, "the master world") > 0 && strstr(o.rows[Row(&o, "Back to")].text, "in use"));
    Post(N3PG_DOWN); Post(N3PG_DOWN); o = Post(N3PG_ACCEPT); CK(strstr(o.toast, "Only for random") && !nPut); Post(N3PG_UP); Post(N3PG_UP);
    o = Post(N3PG_ACCEPT); CK(!strcmp(Slot("Spawns", "RandomSpawns"), "1") && strstr(o.rows[Row(&o, "Random spawns")].text, "[ON]") && Row(&o, "Now: random") > 0);
    Post(N3PG_DOWN); Post(N3PG_ACCEPT); CK(!strcmp(Slot("Spawns", "KeepFixed"), "0")); Post(N3PG_ACCEPT); CK(!strcmp(Slot("Spawns", "KeepFixed"), "1"));
    Post(N3PG_DOWN); o = Post(N3PG_ACCEPT); CK(!strcmp(Slot("Spawns", "PersistSpawns"), "1") && strstr(o.rows[Row(&o, "Same random")].text, "[ON]"));
    Post(N3PG_RIGHT); CK(!strcmp(Slot("Spawns", "PersistSpawns"), "1")); Post(N3PG_LEFT); CK(!strcmp(Slot("Spawns", "PersistSpawns"), "0"));
    Post(N3PG_DOWN); o = Post(N3PG_ACCEPT); CK(!strcmp(Slot("Spawns", "NewWorldCode"), "1") && strstr(o.toast, "new world")); Post(N3PG_DOWN); o = Post(N3PG_ACCEPT); CK(!strcmp(Slot("Spawns", "MasterWorld"), "1") && strstr(o.toast, "master world")); strcpy(Slot("Spawns", "RandomSpawns"), "0");
    Post(N3PG_DOWN); nPut = 0; o = Post(N3PG_ACCEPT); CK(strstr(o.toast, "no code") && !nPut);
    wcscpy(clip, L"N3BR1-abE1-2"); o = Post(N3PG_ACCEPT); CK(strstr(o.toast, "another code") && !nPut); wcscpy(clip, L"w1rj-hs34-6adr"); Post(N3PG_LEFT); CK(!nPut); o = Post(N3PG_ACCEPT); CK(!strcmp(Slot("Spawns", "EnterCode"), "W1RJ-HS34-6ADR") && strstr(o.toast, "W1RJ"));
    Post(N3PG_DOWN); o = Post(N3PG_ACCEPT); CK(strstr(o.toast, "master world") && !copied[0]);
    strcpy(Slot("Spawns", "WorldCode"), "W1RJ-HS34-6ADR"); strcpy(Slot("Spawns", "CodeResult"), "that code has a typo"); o = Post(N3PG_ACCEPT); CK(!strcmp(copied, "W1RJ-HS34-6ADR") && Row(&o, "typo") > 0);
    // a run with smarter enemies while the switch is off: the three do nothing, the values stay and count again after it
    strcpy(Slot("AiMaster", "Enable"), "0"); strcpy(Slot("BossAI", "AttackCooldownPct"), "50"); g_run = 1; Post(N3PG_DOWN); nPut = 0; o = Post(N3PG_LEFT);
    CK(strstr(o.toast, "in this run") && !nPut && strstr(o.rows[Row(&o, "Attack cooldown")].text, "(not used)") && strstr(o.rows[Row(&o, "Follow-up")].text, "(not used)") && strstr(o.rows[Row(&o, "Groups attack")].text, "(not used)"));
    g_run = 0; o = Sn(); g_run = -1; o = Post(N3PG_RIGHT); CK(!strcmp(Slot("BossAI", "AttackCooldownPct"), "60") && strstr(o.rows[Row(&o, "Attack cooldown")].text, "< 60 % >"));
    // the other way round: the run leaves its enemies stock although the switch is on
    strcpy(Slot("AiMaster", "Enable"), "1"); g_run = 0; o = Post(N3PG_LEFT); CK(!strcmp(Slot("BossAI", "AttackCooldownPct"), "50") && strstr(o.rows[Row(&o, "Attack cooldown")].text, "< 50 % >")); g_run = -1;
    g_adv.codes = 0; o = Sn(); CK(Row(&o, "Enter a code") < 0 && Row(&o, "world's code") < 0 && Row(&o, "Random spawns") > 0);   // no service: no code rows
    for (int i = ADV_SAME; i <= ADV_GROUP; ++i) CK(strlen(AdvHelp(0, 0, i)) > 20 && strlen(AdvHelp(0, 0, i)) < 170);
    printf(g_fail ? "advanced_page_test: %d FAILED\n" : "advanced_page_test: ok\n", g_fail); return g_fail != 0;
}
