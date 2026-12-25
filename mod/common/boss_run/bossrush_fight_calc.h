// bossrush_fight_calc.h - Boss Rush: the fight signals a run follows, from the Bosses tool (pure; tests: tests/boss_rush_test.cpp).
// A win is "the boss fight ended and stayed ended" (brush::WinWatch over ends / fights / active). With the tool's boss-mode counters
// (N3_BOSSES_CAP_BOSSMODE) those are the game's BossBattleMode start / end. Without them (a build where that hook did not resolve) the
// same three come from the tool's slot table: a fight began when a tracked boss (native HUD row, or one this run summoned) stood alive
// after none did; it ended when none is alive any more and at least one of them died (a boss that only left, GONE, is no win).
#pragma once
#include <cstdint>

namespace brush {

struct FightSignals {
    long ends = 0, fights = 0;
    bool active = false;
};
// slot-table fallback: alive / dead = tracked bosses in those states this sample
struct SlotFight {
    long ends = 0, fights = 0;
    bool active = false;
    bool sawDead = false;  // a tracked boss died during the current fight
    void Step(int alive, int dead) {
        if (alive > 0) {
            if (!active) { active = true; ++fights; sawDead = false; }
            if (dead > 0) sawDead = true;
            return;
        }
        if (!active) return;
        active = false;
        if (dead > 0 || sawDead) ++ends;
        sawDead = false;
    }
    FightSignals Signals() const { FightSignals s; s.ends = ends; s.fights = fights; s.active = active; return s; }
};
// The game's counters when the tool has them (N3_BOSSES_CAP_BOSSMODE): START = native boss HUD rows appeared, END = a WIN only (the HUD
// closed with every boss on it dead; a death, leaving or a reload closes it without END). Those rows exclude tool-spawned bosses, so this
// run's own summons add their own slot fight (own). active = a native HUD boss or one of ours stands alive now (the slot table), never
// starts != ends (a lost fight never ends that way). Without the counters: the slot table over natives and ours (all).
inline FightSignals PickFight(bool bossMode, uint32_t starts, uint32_t winEnds, int nativeAlive, const SlotFight& all, const SlotFight& own) {
    if (!bossMode) return all.Signals();
    FightSignals s;
    s.ends = (long)winEnds + own.ends;
    s.fights = (long)starts + own.fights;
    s.active = nativeAlive > 0 || own.active;
    return s;
}

}  // namespace brush
