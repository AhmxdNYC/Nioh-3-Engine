// rl_drops.h - Roguelike: nobody drops an item while a run is on: everything comes from the cards, the doors and the shop. The game rolls the items of a dead enemy in one
// function, for all enemies (also what he wore, a boss, the phantom of a grave, and the people of the world who die when their part of it is unloaded): in a run that roll does
// not take place, so nothing ever lies on the ground. Amrita is worked out by its caller and stays. As a net, when the list it adds to cannot be read, the enemies of the full
// run drop for the level of the room (rl_drops_calc.h). Outside a run: untouched. Found by pattern on any version; not found = the game's own drops, and the log says so. Included inside the mod's namespace after rl_driver.h.
#pragma once
typedef uint64_t (*RlDropFn)(rl::DropRules* rules, uint64_t items, uint64_t who, float luck);
RlDropFn o_rlDrop = nullptr;
SRWLOCK g_rlDropLock = SRWLOCK_INIT;
rl::DropRoom g_rlDrop;  // g_rlDropLock: the worker writes, the game's threads read
volatile LONG g_rlDropN = 0;
__attribute__((noinline)) int RlDropRead(uint64_t who, uint32_t* handle) {
    __try { const uint64_t a = *(const volatile uint64_t*)who; if (!a) return 0; *handle = *(const volatile uint32_t*)(a + 4); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
__attribute__((noinline)) int RlDropWrite(rl::DropRules* r, int level, bool elite) {
    __try { return rl::DropFit(*r, level, elite); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
typedef void (*RlLevelFn)(uint8_t* rec, uint16_t level);
RlLevelFn g_rlLevel = nullptr;  // the game's own: sets the level of a piece and works its effects out anew
__attribute__((noinline)) int RlDropHas(uint64_t items) { __try { return items ? rl::DropCount(*(const rl::DropList*)items) : -1; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
__attribute__((noinline)) bool RlDropCut(uint64_t items, int i, int level, int* id, int* was, int* is) {  // true = it was too high
    __try {
        uint8_t* r = (uint8_t*)(((const rl::DropList*)items)->from + (uint64_t)i * rl::kDropRec);
        *id = rl::Rec16(r, 0); *was = rl::TooHigh(r, level); if (!*was) return false;
        if (g_rlLevel) { *(uint16_t*)(r + 0xA) = 0; *(uint16_t*)(r + 8) = (uint16_t)level; g_rlLevel(r, (uint16_t)level); }
        *is = rl::Rec16(r, 6); return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
volatile LONG g_rlNoLoot = 0;   // a run is on: nobody drops an item
volatile LONG g_rlNoLootN = 0;  // so many rolls did not take place; the worker says it
uint64_t RlDropRoll(rl::DropRules* rules, uint64_t items, uint64_t who, float luck) {
    if (g_rlNoLoot) { if (RlDropHas(items) >= 0) { InterlockedIncrement(&g_rlNoLootN); return 0; } static int lines; if (lines++ < 5) Log(RL_OWNER ": the drops cannot be stopped here, the level of the room holds"); }
    uint32_t handle = 0; int level = 0; bool elite = false;
    if (g_rlDropN && RlDropRead(who, &handle)) {
        AcquireSRWLockShared(&g_rlDropLock);
        if (const rl::DropFoe* f = rl::DropOf(g_rlDrop, handle)) { level = g_rlDrop.level; elite = f->elite; }
        ReleaseSRWLockShared(&g_rlDropLock);
    }
    if (level) { const int ok = RlDropWrite(rules, level, elite); Log(RL_OWNER ": drops of %08X: %s level %d%s", handle, ok ? "for" : "left alone, not for", level, elite ? ", an elite" : ""); }
    const int had = level ? RlDropHas(items) : -1;
    const uint64_t got = o_rlDrop(rules, items, who, luck);
    const int has = had >= 0 ? RlDropHas(items) : -1;
    for (int i = had, id = 0, was = 0, is = 0; i < has; ++i) if (RlDropCut(items, i, level, &id, &was, &is)) Log(RL_OWNER ": %08X wore item 0x%X of level %d: now %d", handle, id, was, is);
    return got;
}
// the function behind its first bytes (another mod may stand on those), and the place where it adds the level out of the rules
#define RL_DROP_HEAD "48 8D A8 ?? ?? FF FF 48 81 EC ?? ?? 00 00 0F 29 70 A8 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 ?? ?? 00 00 4D 8B 68 08 4C 8B ?? 41 8B 48 1C 45 33 E4"
#define RL_DROP_LEVEL "44 8B 4C 24 ?? 45 03 ?? 14"
// the function that sets the level of a piece, as the roll itself calls it for what an enemy wore
#define RL_DROP_SET "48 83 EC 28 F7 41 18 00 00 20 00 75 ?? B8 ?? 00 00 00 66 3B D0 66 0F 43 D0 66 89 51 06 E8 ?? ?? ?? ??"
__attribute__((noinline)) RlLevelFn RlDropSetOf(const uint8_t* f) {
    const uint8_t* at = nullptr;
    __try {
        for (int i = 0x400; i < 0xC00; ++i) {
            if (f[i] != 0xE8) continue;
            const uint8_t* t = N3PsCall(f + i, 1); const int64_t far_ = t - f;
            if (far_ > 0x4000000 || far_ < -0x4000000 || (uintptr_t)t < B || !N3PsMatch(t, t + 0x40, RL_DROP_SET)) continue;
            if (at && at != t) return nullptr;
            at = t;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
    return (RlLevelFn)at;
}
__attribute__((noinline)) bool RlDropIs(const uint8_t* f) {
    __try {
        if (!N3PsMatch(f + 15, f + 0x100, RL_DROP_HEAD)) return false;
        for (int i = 0x200; i < 0x400; ++i) if (N3PsMatch(f + i, f + 0x420, RL_DROP_LEVEL)) return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}
void RlDropsHook() {  // once
    static const uint8_t head[] = {0x48, 0x8B, 0xC4, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57};
    static bool tried = false; int chained = 0, rc = 0;
    if (tried) return;
    tried = true;
    const uint32_t at = Grva(0x9D92B0);
    const bool is = at && RlDropIs((const uint8_t*)(B + at));
    if (is) g_rlLevel = RlDropSetOf((const uint8_t*)(B + at));
    const bool ok = is && HookChainIf((void**)&o_rlDrop, 0x9D92B0, head, sizeof head, 5, (void*)RlDropRoll, &chained, &rc);
    Log(RL_OWNER ": the drops of the enemies: %s (at %X, %d)", ok ? "none while a run is on" : "NOT found, they stay the game's own", at, rc);
    if (ok && !g_rlLevel) Log(RL_OWNER ": the level of what an enemy wears cannot be set in this version: it stays as it is");
}
void RlDropsTick(bool boss) {  // the worker, every pass, after RlTick. boss: a boss run is on, and the player did not ask for the loot of its bosses
    static rl::DropRoom d; const RlRun& g = g_rl;
    const bool on = RlRuns(g.state) && g.r.phase != rl::kPhNone, stop = boss || g.state >= kRlPick;  // until his own character is back
    bool news = false;
    if (stop) RlDropsHook();
    if (InterlockedExchange(&g_rlNoLoot, stop) != (LONG)stop && !stop) Log(RL_OWNER ": %ld times nothing was dropped in this run; from here on the drops are the game's own", (long)InterlockedExchange(&g_rlNoLootN, 0));
    if (!on) { if (!d.level) return; d = rl::DropRoom{}; news = true; }
    else if (g.f.n > 0) {  // else between two rooms: the last one may still be falling
        if (!d.level || d.code != g.code || d.room != g.f.room.room) { rl::DropBegin(d, g.code, g.f.room.room, g.f.room.hard.level); news = true; }
        for (int i = 0; i < g.f.n; ++i) if (g.f.foe[i].id) news |= rl::DropSee(d, g.f.foe[i].handle, g.f.foe[i].lead && g.f.room.type == rl::kElite);
    }
    if (!news) return;
    AcquireSRWLockExclusive(&g_rlDropLock); g_rlDrop = d; ReleaseSRWLockExclusive(&g_rlDropLock);
    InterlockedExchange(&g_rlDropN, d.n);
}
