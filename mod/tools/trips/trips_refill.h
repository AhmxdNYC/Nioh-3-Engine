// trips_refill.h - what the player used up comes back when a fight starts again (trips_again.h), and when a new one starts in place. One copy for every mod.
// Which game code: common/player_refill_calc.h.
// Back: health, Ki, ailments, buffs and debuffs, ninjutsu uses, soul core uses; the Amrita gauge up to what it was when this fight began.
// NEVER Arts Proficiency, in no mode and for no caller (the user, 12-24): it stays what the player earned. It is only read, for the log.
// Elixirs and ammo: trips_items.h. Every other counted item stays as it is.
// Game thread, except TpSvcRefill and RefillFind. Never online.
#pragma once
#include "../../common/scene_read.h"
#include "../../common/player_style.h"
#include "../../common/player_refill_calc.h"
#include "../../common/item_counts.h"
#include "../../common/item_master.h"
#include "trips_items.h"

static N3RfOffs g_rf_at;
static volatile LONG g_rf_can = -1;  // N3RfDecode's answer; -1 = not looked yet
typedef struct { uint64_t player; float amrita; } RfMark;
static RfMark g_rf_mark, g_rf_try;   // when the fight that runs now began; when the trial began
static char g_rf_tryOwner[25];       // game thread: whose trial, "" = none
static N3RfAsk g_rf_ask;             // under g_tp_lock

static int Session(int what);         // trips_return.h
static void RefillFind(void) {  // the tool's worker, once the game's code is there
    const uint8_t* m[N3RF_N] = {0};
    if (g_rf_can >= 0) return;
    const int style = N3PsFind();
    N3ScriptFns(kN3RfFn, N3RF_N, m);
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(B + ((const IMAGE_DOS_HEADER*)B)->e_lfanew);
    int can = 0;
    __try { can = N3RfDecode(m, (const uint8_t*)B, (const uint8_t*)B + nt->OptionalHeader.SizeOfImage, &g_rf_at); } __except (EXCEPTION_EXECUTE_HANDLER) { can = 0; }
    if (!g_n3ps.status) can &= 3;  // where the character's values are is not known
    Log("REFILL: found: health / Ki / ailments %d, ninjutsu uses %d, soul core uses %d, Amrita gauge %d, health held back %d (0 = not on this game version). Arts Proficiency: left alone", can & 1, style >> 1 & 1, can >> 1 & 1, can >> 3 & 1, g_rf_at.lost != 0);
    ItemsFind((const uint8_t*)B, (const uint8_t*)B + nt->OptionalHeader.SizeOfImage, &g_rf_at);
    InterlockedExchange(&g_rf_can, can);
}
// the player if he can take it now, else 0. floored: a session in which he cannot die: his health may stand at 0
static __attribute__((noinline)) uint64_t RefillPlayer(uint64_t* st, int floored) {
    const uint8_t* gs = GameState();
    uint64_t pl = 0, hp = 0;
    if (g_rf_can < 1 || !gs || gs[2] || N3OnlineRead() != 0) return 0;
    __try { pl = PlayerChar(); if (!pl || !Rd64(pl + (g_n3ps.status ? g_n3ps.status : 0x3A0), st) || !*st || (!floored && (*(const volatile int32_t*)(*st + 0x48) == 1 || !Rd64(*st + 0x58, &hp) || !hp))) return 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return pl;
}
static __attribute__((noinline)) int RefillCores(void) {  // the uses of all soul cores, -1 = not known
    int n = 0, sum = 0; uint32_t size = 0;
    __try { const uint8_t* r = N3Items(&n, &size); if (!r) return -1; for (int i = 0; i < n; ++i, r += size) if (N3ItemId(r)) sum += *(const volatile int32_t*)(r + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return sum;
}
static __attribute__((noinline)) void RefillAmrita(uint64_t pl, uint64_t st, RfMark* m) {  // the trial's: exactly as at its start, and that stays its start
    const int can = (int)g_rf_can, same = m->player == pl, trial = m == &g_rf_try;
    float amrita = 0;
    __try {
        if (can & 8) {
            const uint64_t g = st + g_rf_at.amrita;
            const float was = *(const volatile float*)(g + 0x14);
            const int most = *(const volatile int32_t*)(st + g_rf_at.amritaMax);
            const float to = !same || most <= 0 || most >= 1000000 ? was : trial ? N3RfSame(was, m->amrita, (float)most) : N3RfBack(was, m->amrita, (float)most);
            if ((int)to != (int)was) { ((void (*)(uint64_t, uint32_t))g_rf_at.amritaSet)(g, (uint32_t)to); Log("REFILL: Amrita gauge %.0f -> %.0f, as when the fight began", was, to); }
            amrita = to;
        }
        if (!trial || !same) { m->player = pl; m->amrita = amrita; }  // the next fight begins now
    } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedAnd(&g_rf_can, ~8); g_rf_mark.player = g_rf_try.player = 0; Log("REFILL: the Amrita gauge faulted, not touched again"); }
}
// What he has, before and after: one line each, so a log shows what a fight used and what came back
static struct { DWORD at; char who[41]; } g_rf_last;  // the last time his health was filled up. who "" = never
static __attribute__((noinline)) void RefillSay(const char* why, const char* when, uint64_t pl, uint64_t st, const N3ItLedger* g) {
    uint64_t hp = 0, top = 0; float ki = 0, kiMost = 0, arts = -1, artsMost = -1; int amrita = -1, amritaMost = -1; char it[160], last[80]; int k = 0;
    __try {
        Rd64(st + 0x58, &hp); Rd64(st + 0x50, &top); ki = *(const volatile float*)(st + 0xAC); kiMost = *(const volatile float*)(st + 0xB0);
        if (g_rf_can & 4) { arts = *(const volatile float*)(st + g_rf_at.arts); artsMost = *(const volatile float*)(st + g_rf_at.artsMax); }
        if (g_rf_can & 8) { amrita = (int)*(const volatile float*)(st + g_rf_at.amrita + 0x14); amritaMost = *(const volatile int32_t*)(st + g_rf_at.amritaMax); }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    snprintf(it, sizeof it, " %s", g->on && g_it_can == 1 ? "none" : "not known");
    if (g->on && g_it_can == 1) for (int i = 0; i < g->n; ++i) {  // counted every tick
        const N3ItRow* r = &g->r[i]; if (r->last < r->start && k < 140) k += snprintf(it + k, sizeof it - (size_t)k, " 0x%X %d of %d left", r->id, r->last, r->start); }
    if (g_rf_last.who[0]) snprintf(last, sizeof last, "health last filled up %lu ms ago (%s)", GetTickCount() - g_rf_last.at, g_rf_last.who); else snprintf(last, sizeof last, "health never filled up before");
    Log("REFILL %s (%s): health %llu / %llu, Ki %.0f / %.0f, ninjutsu slots not full %d, soul core uses %d, Arts Proficiency: left alone (%.0f / %.0f), Amrita %d / %d, items used:%s; %s",
        when, why, hp, top, ki, kiMost, N3PsNinjutsu(pl, 0), RefillCores(), arts, artsMost, amrita, amritaMost, it, last);
}
// 1 = given, 0 = not now (no player, dead, a load, online) or not on this game version. parts: N3REFILL_*
static __attribute__((noinline)) int RefillParts(const char* why, int first, int floored, int trial, uint32_t parts) {
    uint64_t st = 0, pl = RefillPlayer(&st, floored); N3ItLedger* const g = trial ? &g_it_try : &g_it;
    if (!pl) { Log("REFILL (%s): not given (%s)", why, g_rf_can < 1 ? "not on this game version, or not looked up yet" : "no player who can take it, a load, or online"); return 0; }
    static uint32_t bodies; const int say = parts != N3REFILL_BODY || ++bodies <= 200;  // infinite health may ask often
    if (say) RefillSay(why, "before", pl, st, g);
    if (parts & N3REFILL_BODY) {
        if (g_rf_at.lost) __try {  // the Crucible's enemies took a part of the bar: else it is filled only up to there
            volatile uint64_t* const lost = (volatile uint64_t*)(st + g_rf_at.lost); const uint64_t was = *lost;
            if (was && was <= *(const volatile uint64_t*)(st + 0x50)) { *lost = 0; Log("REFILL (%s): %llu health was held back, given back", why, was); }
        } __except (EXCEPTION_EXECUTE_HANDLER) { g_rf_at.lost = 0; Log("REFILL (%s): the health held back faulted, not touched again", why); }
        __try { ((void (*)(uint64_t, uint8_t, uint64_t))g_rf_at.recover)(*(const uint64_t*)g_rf_at.manager, 0, 0); }
        __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&g_rf_can, 0); Log("REFILL (%s): the game's recovery faulted, off", why); return 0; }
        g_rf_last.at = GetTickCount(); snprintf(g_rf_last.who, sizeof g_rf_last.who, "%s", why);
    }
    if (parts & N3REFILL_NINJUTSU) N3PsNinjutsuFull(pl);
    if ((parts & N3REFILL_CORES) && (g_rf_can & 2)) {
        __try {
            const uint64_t mode = *(const uint64_t*)g_rf_at.modeAt, items = *(const uint64_t*)g_rf_at.items;
            if (mode && items && !((uint16_t (*)(uint64_t))g_rf_at.mode)(mode)) ((void (*)(uint64_t))g_rf_at.cores)(items);  // the game's own condition
        } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedAnd(&g_rf_can, ~2); Log("REFILL: the soul core uses faulted, not touched again"); }
    }
    if (parts & N3REFILL_GAUGES) RefillAmrita(pl, st, trial ? &g_rf_try : &g_rf_mark);
    if (parts & N3REFILL_ITEMS) ItemsFill(g, why, first);
    if (say) RefillSay(why, "after", pl, st, g);
    return 1;
}
static int RefillGive(const char* why, int first, int floored, int trial) { return RefillParts(why, first, floored, trial, N3REFILL_ALL); }
static int TpSvcRefillParts(const char* owner, uint32_t parts) { char w[41]; snprintf(w, sizeof w, "%.40s", owner && *owner ? owner : "?"); return (parts & N3REFILL_ALL) ? RefillParts(w, 0, 1, 0, parts & N3REFILL_ALL) : 0; }
static int RefillNow(const char* why) { return RefillGive(why, 1, 0, 0); }  // a new fight in place
static int TpSvcRefillNow(const char* owner) { char w[40]; snprintf(w, sizeof w, "%.24s: again", owner ? owner : "?"); return RefillGive(w, 0, 0, 0); }
// ---- a trial: the same few seconds tried over and over (Combo Trials). Everything comes back as at Fight again, but the Amrita gauge goes to exactly
// what it was when the trial began, up or down, so each try is the same. The fight that runs beside it keeps its own numbers. Game thread.
static int TpSvcTryBegin(const char* owner) {
    uint64_t st = 0; const uint64_t pl = RefillPlayer(&st, 0);
    if (!owner || !*owner || g_rf_can < 1) return 0;  // not on this game version: the mod's own refill
    if (Session(N3TRIPS_SESSION_RUSH) || !pl) return -1;
    char w[48]; snprintf(w, sizeof w, "%.24s: the trial begins", owner);
    snprintf(g_rf_tryOwner, sizeof g_rf_tryOwner, "%.24s", owner);
    g_rf_try.player = 0; RefillAmrita(pl, st, &g_rf_try); ItemsBegin(&g_it_try, w);
    return 1;
}
static int TpSvcTryAgain(const char* owner) {
    char w[48];
    if (!owner || !*owner || strncmp(owner, g_rf_tryOwner, 24)) return 0;
    if (Session(N3TRIPS_SESSION_RUSH)) { Log("REFILL (%.24s): not inside a Boss Rush", owner); return -1; }
    snprintf(w, sizeof w, "%.24s: the next try", owner);
    return RefillGive(w, 0, 0, 1);
}
static void TpSvcTryEnd(const char* owner) { if (owner && *owner && !strncmp(owner, g_rf_tryOwner, 24)) { g_rf_tryOwner[0] = 0; g_rf_try.player = 0; g_it_try.on = 0; } }
static int RefillAsk(const char* owner, int first, int load) {  // under g_tp_lock
    const int had = g_rf_ask.on;
    if (!N3RfAskSet(&g_rf_ask, owner, 1, GetTickCount())) return 0;
    if (!had) { g_rf_ask.first = first; g_rf_ask.load = load; }
    return 1;
}
// Training's session starts again: at once, or as soon as he can take it
static void RefillSession(const char* why) {
    if (RefillGive(why, 0, 1, 0)) return;
    AcquireSRWLockExclusive(&g_tp_lock); RefillAsk("Training", 0, 0); ReleaseSRWLockExclusive(&g_tp_lock);
}
static int AgBegan(const char* owner);  // trips_again.h: 1 = the fight that begins now is the one asked for again
// a fight of owner's begins with a mission load: first = remember what he has once he stands there, again = give back what is missing
static void RefillAfterLoad(const char* owner) {
    const int again = AgBegan(owner);
    AcquireSRWLockExclusive(&g_tp_lock); g_rf_ask.on = 0; RefillAsk(owner, !again, 1); ReleaseSRWLockExclusive(&g_tp_lock);
}
static volatile LONG g_rf_first;
static void TpSvcFightFirst(const char* owner) { (void)owner; InterlockedExchange(&g_rf_first, 1); }
static int TpSvcRefill(const char* owner, int on) {
    const int again = on && AgBegan(owner);
    AcquireSRWLockExclusive(&g_tp_lock); const int ok = on ? RefillAsk(owner, !again, 0) : N3RfAskSet(&g_rf_ask, owner, 0, GetTickCount()); ReleaseSRWLockExclusive(&g_tp_lock);
    return ok && g_rf_can != 0;
}
static int RefillBusy(void) { return g_rf_ask.on != 0; }  // a refill was asked for and has not been given yet (it goes in at once, elixirs and ammo too)
static void RefillTick(void) {
    uint64_t st = 0; char w[48];
    const int ready = RefillPlayer(&st, 0) != 0;
    if (ready && InterlockedExchange(&g_rf_first, 0)) ItemsBegin(&g_it, "a new fight");
    ItemsTick(&g_it, ready); ItemsTick(&g_it_try, ready);
    if (!g_rf_ask.on) return;
    const uint8_t* gs = GameState(); const N3RfAsk a = g_rf_ask;
    AcquireSRWLockExclusive(&g_tp_lock); const int r = N3RfAskStep(&g_rf_ask, !gs || gs[2], ready, GetTickCount()); snprintf(w, sizeof w, "%s: %s", g_rf_ask.owner, a.first ? "a new start" : "again"); ReleaseSRWLockExclusive(&g_tp_lock);
    if (r == N3RF_GIVE && a.load && a.first) { g_rf_mark.player = 0; RefillAmrita(PlayerChar(), st, &g_rf_mark); ItemsBegin(&g_it, w); }  // the game filled him up at the mission's start
    else if (r == N3RF_GIVE) RefillGive(w, a.first, 0, 0);
    else if (r == N3RF_LATE) Log("REFILL (%s): never possible, forgotten", w);
}
