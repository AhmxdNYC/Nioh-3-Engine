// soul_damage_test.cpp - soul core damage: the steps, the saved values, and the real hit user of soul_damage_game.h behind a small stand-in
// of the Combat tool that runs the users by order. This mod's build runs it alone. mod/tests/contracts/run_contract_tests.py builds it once more
// with WITH_OTHERS and the real rules of Training and of the Boss Rush linked in: before us, after us, on, off or not there. No game.
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#define N3_TOOL_BIND_H  // the stand-in below answers instead
static const void* g_tool;
static const void* N3ToolGet(const char* name, uint32_t v, const char*) { return !strcmp(name, "combat") && v == 1 ? g_tool : nullptr; }
static char g_last[256]; static void ScFileLog(const char* f, ...) { va_list a; va_start(a, f); vsnprintf(g_last, sizeof g_last, f, a); va_end(a); }
static int Rd64(uint64_t a, uint64_t* o) { *o = *(const uint64_t*)(uintptr_t)a; return 1; }
static int GameRead32(uint64_t a, uint32_t* o) { *o = *(const uint32_t*)(uintptr_t)a; return 1; }
static wchar_t g_ini[MAX_PATH];
namespace addon { const wchar_t* IniPath() { return g_ini; } }
static ULONGLONG g_now; static ULONGLONG Clock() { return g_now; }
#define GetTickCount64 Clock
#include "../soul_damage_game.h"
#ifdef WITH_OTHERS
#include "../../shared/tests/contract_seams.h"
#else  // nobody else there
static int CombatRushHitPct(int, int pct, uint32_t, int, int, int, int) { return pct; }
#endif
static int g_n, g_bad;
#define CHECK(x) do { ++g_n; if (!(x)) { ++g_bad; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)

struct Actor { uint64_t w[0x20]; uint64_t team[4]; };
static Actor g_me, g_yokai, g_form, g_foe, g_ally, g_wild;
static uint64_t P(Actor& a) { return (uint64_t)(uintptr_t)&a; }
static void Team(Actor& a, uint32_t t) { a.w[0xB0 / 8] = (uint64_t)(uintptr_t)a.team; *(uint32_t*)((char*)a.team + 0x10) = t; }
extern "C" int Nioh3SoulCores_SoulCoreActorIs(uint64_t c) { return c == P(g_yokai) || c == P(g_wild) ? 1 : c == P(g_form) ? 2 : 0; }

static int g_second, g_secondPct; static uint64_t g_secondWho;  // forms.cpp: the second press, its final attack
extern "C" int ScSecondPressOn(void) { return g_second; }
extern "C" int ScSecondPressPct(uint64_t c, int) { g_secondWho = c; return g_secondPct; }
extern "C" int ScSecondPressKiPct(void) { return g_secondPct; }
static int g_seenFrom, g_seenTo, g_seenN; extern "C" void ScSecondPressSeen(uint64_t, int a, int b) { g_seenFrom = a; g_seenTo = b; ++g_seenN; }
static N3CbHpFn g_obs; static N3CbKiFn g_ki;
static int KiAdd(int stage, int, N3CbKiFn fn, void*, volatile long*, const char*) { if (stage == N3CB_SCALE) g_ki = fn; return 1; }
static struct { int order; N3CbHpFn fn; volatile long* gate; } g_user[8]; static int g_users, g_full; static uint32_t g_caps;
static int HpAdd(int stage, int order, N3CbHpFn fn, void*, volatile long* gate, const char*) {
    if (stage == N3CB_OBSERVE) { g_obs = fn; return 1; }
    if (stage != N3CB_SCALE || g_full) return 0;
    int i = g_users++; for (; i > 0 && g_user[i - 1].order > order; --i) g_user[i] = g_user[i - 1];
    g_user[i] = {order, fn, gate}; return g_users;
}
static uint32_t Want(uint32_t, const char*) { return g_caps; }
static int Hit(Actor& atk, Actor& vic, int rush) {  // the damage of a raw 1000 hit
    N3CbHpHit h{}; h.size = sizeof h; h.stage = N3CB_SCALE; h.hp = h.hit = 1; h.raw = 1000; h.pct = 100; h.attacker = P(atk); h.player = P(g_me);
    h.flags = (&atk == &g_me ? N3CB_HIT_ATK_PLAYER : 0u) | (&vic == &g_me ? N3CB_HIT_VIC_PLAYER : 0u);
    for (int i = 0; i < g_users; ++i) if (!g_user[i].gate || *g_user[i].gate) g_user[i].fn(nullptr, &h);
    const int pct = CombatRushHitPct(rush, h.pct, h.flags, &vic == &g_foe, &atk == &g_foe, 50, 300);
    return h.raw * pct / 100;
}
#ifdef WITH_OTHERS
static int g_dealt = 100, g_boss = 100;
static void Training(void*, N3CbHpHit* h) { h->pct = TrainingHitPct(h->pct, h->flags, h->attacker == P(g_foe), g_dealt, g_boss); }
static void WithOthers(volatile long* gate) {
    // a Boss Rush: its own percentages on the player's and the boss's hits, soul core hits keep theirs
    CHECK(Hit(g_me, g_foe, 1) == 500 && Hit(g_foe, g_me, 1) == 3000 && Hit(g_yokai, g_foe, 1) == 2000 && Hit(g_form, g_foe, 1) == 4000);
    *gate = 0; CHECK(Hit(g_form, g_foe, 1) == 1000); *gate = 1;
    // with Training, whichever of the two comes first: neither wipes the other out
    for (int order = 80; order <= 100; order += 20) {
        g_users = 0; HpAdd(N3CB_SCALE, 90, ScdScale, nullptr, gate, ""); HpAdd(N3CB_SCALE, order, Training, nullptr, nullptr, "");
        g_dealt = g_boss = 100; CHECK(Hit(g_yokai, g_foe, 0) == 2000 && Hit(g_form, g_foe, 0) == 4000 && Hit(g_me, g_foe, 0) == 1000);
        g_dealt = 300; g_boss = 50; CHECK(Hit(g_yokai, g_foe, 0) == 2000 && Hit(g_form, g_foe, 0) == 4000 && Hit(g_me, g_foe, 0) == 3000 && Hit(g_foe, g_me, 0) == 500);
        CHECK(Hit(g_yokai, g_foe, 1) == 2000 && Hit(g_form, g_foe, 1) == 4000);
        const int a = Hit(g_me, g_foe, 1), b = Hit(g_foe, g_me, 1);  // a rush hit with Training there: what it is without us
        g_users = 0; HpAdd(N3CB_SCALE, 100, Training, nullptr, nullptr, ""); CHECK(Hit(g_me, g_foe, 1) == a && Hit(g_foe, g_me, 1) == b);
        CHECK(Hit(g_yokai, g_foe, 0) == 1000 && Hit(g_me, g_foe, 0) == 3000);  // Training alone
    }
    g_users = 0; g_dealt = g_boss = 100; HpAdd(N3CB_SCALE, 90, ScdScale, nullptr, gate, "");  // Soul Cores alone again, for the checks after this
    printf("with Training and a Boss Rush\n");
}
#endif
static int Ini(const wchar_t* k) { return (int)GetPrivateProfileIntW(L"SoulCore", k, -1, g_ini); }
static void Ticks(int n) { while (n--) { g_now += 1000; ScdTick(); ScdSecond(); } }
static float KiHit(Actor& atk, uint32_t flags = 0) { N3CbKiHit h{}; h.hit = 1; h.raw = h.amt = 50; h.attacker = P(atk); h.player = P(g_me); h.flags = flags; g_ki(nullptr, &h); return h.amt; }

int main() {
    GetTempPathW(MAX_PATH, g_ini); wchar_t t[64]; wsprintfW(t, L"n3_soul_damage_%lu.ini", GetCurrentProcessId()); wcscat(g_ini, t); DeleteFileW(g_ini);
    // steps: the stops of the old rows, both ends, A goes round
    CHECK(ScdStep(200, 1) == 300 && ScdStep(300, 1) == 400 && ScdStep(400, 1) == 500 && ScdStep(1000, 1) == 1000 && ScdStep(400, -1) == 300 && ScdStep(10, -1) == 10);
    CHECK(ScdStep(200, 0) == 300 && ScdStep(1000, 0) == 10 && ScdStep(230, 1) == 300 && ScdStep(230, -1) == 200 && ScdClamp(0) == 10 && ScdClamp(5000) == 1000);
    // no file = 2x and 4x; a set value is live and in the file; read back clamped; the other key stays
    ScdLoadIni(g_ini); CHECK(ScDmgGet(0) == 200 && ScDmgGet(1) == 400 && ScDmgGet(2) == -1 && ScDmgSet(2, 100) == -1);
    CHECK(ScDmgSet(0, 300) == 300 && ScDmgGet(0) == 300 && Ini(L"SoulCoreDamagePct") == 300 && Ini(L"SoulCoreTransformDamagePct") == -1 && ScDmgGet(1) == 400);
    CHECK(ScDmgSet(1, 5000) == 1000 && Ini(L"SoulCoreTransformDamagePct") == 1000);
    WritePrivateProfileStringW(L"SoulCore", L"SoulCoreDamagePct", L"3", g_ini); ScdLoadIni(g_ini); CHECK(ScDmgGet(0) == 10 && ScDmgGet(1) == 1000);
    ScDmgSet(0, 200); ScDmgSet(1, 400);

    Team(g_me, 0); Team(g_yokai, 0); Team(g_form, 0); Team(g_ally, 0); Team(g_foe, 1); Team(g_wild, 1);
    static volatile long gate = 1; g_scd_gate = &gate;
    static N3CombatApi api{}; api.hp_add = HpAdd; api.ki_add = KiAdd; api.hooks_want = Want;
    // no Combat tool: asked for ten seconds, then it says so once and the hits stay the game's
    Ticks(9); CHECK(ScDmgState() == 0); Ticks(1); CHECK(ScDmgState() == -1 && strstr(g_last, "not loaded") && Hit(g_yokai, g_foe, 0) == 1000);
    // the tool there: its hook can come later, one user only; both at 100 % = nothing is asked at all
    g_scd_state = 0; g_tool = &api; g_caps = N3CB_CAP_PENDING; Ticks(5); CHECK(ScDmgState() == 0 && g_users == 1);
    g_caps = N3CB_CAP_HP | N3CB_CAP_ATTACKER; Ticks(3); CHECK(ScDmgState() == 1 && g_users == 1);
    // Soul Cores alone
    CHECK(Hit(g_yokai, g_foe, 0) == 2000 && Hit(g_form, g_foe, 0) == 4000);
    CHECK(Hit(g_me, g_foe, 0) == 1000 && Hit(g_foe, g_me, 0) == 1000 && Hit(g_ally, g_foe, 0) == 1000 && Hit(g_yokai, g_me, 0) == 1000 && Hit(g_wild, g_foe, 0) == 1000);
    // switched off on the Mods page: at once
    gate = 0; CHECK(Hit(g_yokai, g_foe, 0) == 1000 && Hit(g_form, g_foe, 0) == 1000); gate = 1;
#ifdef WITH_OTHERS
    WithOthers(&gate);
#endif
    // the second press: off = nothing asked for, nothing changed; on = the last hit alone, health and Ki, our transformation's only
    Ticks(3); CHECK(!g_obs && !g_ki); g_secondPct = 200; CHECK(Hit(g_form, g_foe, 0) == 4000); g_secondPct = 0;
    g_second = 1; g_caps |= N3CB_CAP_KI; Ticks(2); CHECK(g_obs && g_ki && strstr(g_last, "can be raised"));
    CHECK(Hit(g_form, g_foe, 0) == 4000 && KiHit(g_form) == 50.f);
    g_secondPct = 200; CHECK(Hit(g_form, g_foe, 0) == 8000 && g_secondWho == P(g_form) && Hit(g_yokai, g_foe, 0) == 2000 && Hit(g_me, g_foe, 0) == 1000);
    CHECK(KiHit(g_form) == 100.f && KiHit(g_yokai) == 50.f && KiHit(g_foe) == 50.f && KiHit(g_form, N3CB_HIT_VIC_PLAYER) == 50.f);
    { uint64_t hp[8] = {}; hp[4] = 900; N3CbHpHit h{}; h.dmg = 300; h.hp = (uint64_t)(uintptr_t)hp; h.hit = 1; h.attacker = P(g_form); h.player = P(g_me); g_obs(nullptr, &h); hp[4] = 600; Ticks(1);
      CHECK(g_seenN == 1 && g_seenFrom == 900 && g_seenTo == 600); Ticks(2); CHECK(g_seenN == 1); }
    g_secondPct = 0; g_second = 0; CHECK(Hit(g_form, g_foe, 0) == 4000);
    // not on this game version; no room
    g_scd_state = 0; g_caps = N3CB_CAP_ATTACKER; Ticks(1); CHECK(ScDmgState() == -1 && strstr(g_last, "not on this game version"));
    DeleteFileW(g_ini);
    printf("soul_damage_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
