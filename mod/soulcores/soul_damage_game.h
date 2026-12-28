// soul_damage_game.h - soul core damage, game side (soulcores.cpp only). A user of the Combat tool (shared/abi/combat_abi.h): for every hit
// it multiplies the hit's percentage when the attacker is one of our yokai. Everywhere, with every other mod on or off. A Boss Rush keeps its
// own percentages off such a hit (N3CB_HIT_SOUL_*). No Combat tool, or not on this game version: the yokai hits as the game made it.
#include "soul_damage.h"
#include "../shared/abi/combat_abi.h"
#include "../common/tool_bind.h"
static volatile LONG g_scd_pct[SCD_N] = {200, 400};
static volatile LONG g_scd_state;  // 0 not asked yet, 1 on, -1 not there
static volatile LONG g_scd_lines;
static volatile long* g_scd_gate;  // the SoulCores mod switch

extern "C" __declspec(dllexport) int Nioh3SoulCores_SoulCoreActorIs(uint64_t chr);  // forms.cpp: 1 a summon, 2 a transformation
extern "C" int ScSecondPressOn(void);                       // forms.cpp: [SecondPress] is on, or its yokai is still out
extern "C" int ScSecondPressPct(uint64_t attacker, int raw);  // % of its last hit after a Samurai press, 0 = none
extern "C" int ScSecondPressKiPct(void);                    // the same for Ki
extern "C" void ScSecondPressSeen(uint64_t attacker, int before, int after);  // what a hit took from the enemy

// The team an actor fights for: [[actor+0xB0]+0x10]
static __attribute__((noinline)) int ScdTeam(uint64_t actor) {
    uint64_t c = 0; uint32_t t = 0;
    return actor && Rd64(actor + 0xB0, &c) && c && GameRead32(c + 0x10, &t) ? (int)t : -999;
}
static void ScdScale(void*, N3CbHpHit* h) {  // game thread, for every hit: the cheap refusals first
    if (h->raw <= 0 || !h->hit || !h->attacker || !h->player || (h->flags & (N3CB_HIT_ATK_PLAYER | N3CB_HIT_VIC_PLAYER))) return;
    const int summon = (int)g_scd_pct[SCD_SUMMON], form = (int)g_scd_pct[SCD_FORM];
    const int second = ScSecondPressOn();
    if (summon == 100 && form == 100 && !second) return;
    const int kind = Nioh3SoulCores_SoulCoreActorIs(h->attacker);
    if (!kind) return;
    const int team = ScdTeam(h->player);
    if (team == -999 || ScdTeam(h->attacker) != team) return;  // a yokai that came from an enemy
    h->flags |= kind == 2 ? N3CB_HIT_SOUL_FORM : N3CB_HIT_SOUL_SUMMON;
    h->pct = ScdHitPct(h->pct, kind, summon, form);
    if (second && kind == 2) if (const int x = ScSecondPressPct(h->attacker, h->raw)) h->pct = (int)((long long)h->pct * x / 100);
    if (InterlockedIncrement(&g_scd_lines) <= 30)
        ScFileLog("SOULDMG: %s hit %d at %d %%", kind == 2 ? "transformation" : "summon", h->raw, h->pct);
}
// ---- only with the second press on (ScdSecond): Ki, and the health a hit really took ----
static int ScdOurs(uint64_t attacker, uint64_t player) {  // the yokai of a transformation, on the player's side
    if (!attacker || !player || Nioh3SoulCores_SoulCoreActorIs(attacker) != 2) return 0;
    const int team = ScdTeam(player); return team != -999 && ScdTeam(attacker) == team;
}
static void ScdKi(void*, N3CbKiHit* h) {
    const int pct = ScSecondPressKiPct();
    if (!pct || !h->hit || (h->flags & (N3CB_HIT_ATK_PLAYER | N3CB_HIT_VIC_PLAYER)) || !ScdOurs(h->attacker, h->player)) return;
    const float was = h->amt; h->amt = was * (float)pct / 100.f;
    static LONG lines; if (InterlockedIncrement(&lines) <= 30) ScFileLog("SOULDMG: last hit of the second press, Ki %.1f -> %.1f", was, h->amt);
}
static struct { uint64_t hp, attacker; int before; ULONGLONG at; } g_scd_seen[8];
static void ScdSeen(void*, N3CbHpHit* h) {  // right before the game applies it
    if (h->dmg <= 0 || !ScSecondPressOn() || (h->flags & (N3CB_HIT_ATK_PLAYER | N3CB_HIT_VIC_PLAYER)) || !ScdOurs(h->attacker, h->player)) return;
    uint64_t v = 0; if (!Rd64(h->hp + 0x20, &v)) return;  // the health now (the game's own field, as in the lethal decision of the Training mod)
    for (auto& s : g_scd_seen) if (!s.hp) { s.hp = h->hp; s.attacker = h->attacker; s.before = (int)v; s.at = GetTickCount64(); return; }
}
static void ScdSecond(void) {  // game thread, after ScdTick
    static int added; static ULONGLONG next;
    if (g_scd_state != 1 || (!added && !ScSecondPressOn())) return;
    const ULONGLONG now = GetTickCount64();
    for (auto& s : g_scd_seen) if (s.hp && now != s.at) { uint64_t v = 0; if (Rd64(s.hp + 0x20, &v)) ScSecondPressSeen(s.attacker, s.before, (int)v); s.hp = 0; }
    if (added == 2 || now < next) return;
    next = now + 1000;
    const N3CombatApi* t = (const N3CombatApi*)N3ToolGet(N3_COMBAT_SVC, 1, "Nioh3Combat"); if (!t) return;
    if (!added) { added = 1; t->hp_add(N3CB_OBSERVE, 90, ScdSeen, nullptr, g_scd_gate, "SoulCores"); t->ki_add(N3CB_SCALE, 90, ScdKi, nullptr, g_scd_gate, "SoulCores"); }
    const uint32_t caps = t->hooks_want(N3CB_CAP_HP | N3CB_CAP_KI | N3CB_CAP_ATTACKER, "soul core second press");
    if (!(caps & N3CB_CAP_KI) && (caps & N3CB_CAP_PENDING)) return;
    added = 2; ScFileLog("SOULDMG: second press: Ki of the last hit %s", caps & N3CB_CAP_KI ? "can be raised" : "stays the game's on this version");
}
static void ScdTick(void) {  // game thread: asks the tool for its hit hook as soon as a percentage needs it, once a second until it can tell
    static ULONGLONG next; static int added, tries;
    if (g_scd_state || (g_scd_pct[SCD_SUMMON] == 100 && g_scd_pct[SCD_FORM] == 100 && !ScSecondPressOn())) return;
    const ULONGLONG now = GetTickCount64();
    if (now < next) return;
    next = now + 1000;
    const N3CombatApi* t = (const N3CombatApi*)N3ToolGet(N3_COMBAT_SVC, 1, "Nioh3Combat");
    if (!t) {
        if (++tries < 10) return;  // it may start after us
        InterlockedExchange(&g_scd_state, -1);
        ScFileLog("SOULDMG: the Combat tool is not loaded (Mods\\Tools\\Combat): soul core damage stays as the game has it");
        return;
    }
    if (!added && !(added = t->hp_add(N3CB_SCALE, 90, ScdScale, nullptr, g_scd_gate, "SoulCores") > 0)) {
        InterlockedExchange(&g_scd_state, -1);
        ScFileLog("SOULDMG: the Combat tool took no more users: soul core damage stays as the game has it");
        return;
    }
    const uint32_t need = N3CB_CAP_HP | N3CB_CAP_ATTACKER, caps = t->hooks_want(need, "soul core damage");
    if ((caps & need) != need && ((caps & N3CB_CAP_PENDING) || !(caps & N3CB_CAP_ATTACKER))) return;  // the game's code is not there yet
    const int ok = (caps & need) == need;
    InterlockedExchange(&g_scd_state, ok ? 1 : -1);
    ScFileLog("SOULDMG: %s (summons %ld %%, transformations %ld %%)", ok ? "on through the Combat tool" : "not on this game version", (long)g_scd_pct[SCD_SUMMON], (long)g_scd_pct[SCD_FORM]);
}
static void ScdLoadIni(const wchar_t* ini) {
    for (int i = 0; i < SCD_N; ++i) {
        wchar_t key[40]; const char* k = ScdKey(i); int n = 0;
        for (; k[n]; ++n) key[n] = (wchar_t)k[n];
        key[n] = 0;
        InterlockedExchange(&g_scd_pct[i], ScdClamp((int)GetPrivateProfileIntW(L"SoulCore", key, ScdDefault(i), ini)));
    }
}
// sc_menu.cpp (the two rows) and forms.cpp (the exports)
extern "C" int ScDmgGet(int which) { return which >= 0 && which < SCD_N ? (int)g_scd_pct[which] : -1; }
extern "C" int ScDmgState(void) { return (int)g_scd_state; }
extern "C" int ScDmgSet(int which, int pct) {  // live and saved; the value now
    if (which < 0 || which >= SCD_N) return -1;
    const int v = ScdClamp(pct);
    InterlockedExchange(&g_scd_pct[which], v); InterlockedExchange(&g_scd_lines, 0);
    wchar_t key[40], val[16]; const char* k = ScdKey(which); int n = 0;
    for (; k[n]; ++n) key[n] = (wchar_t)k[n];
    key[n] = 0; wsprintfW(val, L"%d", v);
    const BOOL saved = WritePrivateProfileStringW(L"SoulCore", key, val, addon::IniPath());
    ScFileLog("SOULDMG: %s -> %d %%%s", k, v, saved ? " (saved)" : " (could NOT be saved)");
    return v;
}
