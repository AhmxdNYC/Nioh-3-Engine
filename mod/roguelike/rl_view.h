// rl_view.h - Roguelike: what the run loop (rl_driver.h) shows of a run: the page (rl_page.h), the HUD and the end card (rl_hud.h) and the records (rl_records.h) read only
// this. Plain data, copied under a lock; no game access. Included inside the mod's namespace, after rl_run_calc.h and common/run_cards_offer_calc.h.
#pragma once

enum RlState : int { kRlOff = 0, kRlAsk, kRlHold, kRlPick, kRlKit, kRlDoors, kRlFight, kRlReward, kRlGear, kRlSwap, kRlShop, kRlMove, kRlLeaving, kRlRest };  // kRlShop: he spends the Amrita of the run (rl_shop.h). kRlMove: a door is taken, the way to its arena. kRlRest: he died and stands in the arena, healed, his saves still held: a new run or the way back
inline bool RlOver(int s) { return s == kRlLeaving || s == kRlRest; }  // a run is over, his own character is not back yet
struct RlEndInfo { bool have = false, died = false; int rooms = 0, bosses = 0, code = 0, cls = 0, tier = 0, pick[2] = {-1, -1}, spirit = 0; bool rhythm = false; uint32_t assist = 0; uint64_t ms = 0, at = 0; uint32_t no = 0;  /* counts the ends */ char why[96] = ""; };
struct RlView {
    int state = kRlOff, room = 0, bosses = 0, loop = 0, left = 0, choice = 0, code = 0, cls = 0, tier = 0; uint64_t ms = 0; bool rhythm = false;  // rhythm: the player chose it for this run
    bool again = false;          // a new run starts as soon as the character is there
    bool here = false;           // kRlRest: a run with a class would start right here
    char title[64] = "", line[320] = "", msg[128] = "";
    char no[96] = "";            // why no run can start now, "" = it can
    n3run::PickFace face[8]; char more[3][256] = {{0}, {0}, {0}};  // more: the doors
    char kit[1200] = "";         // kRlPick, both weapons chosen: what he starts with, a line each
    rl::Combos combos;           // the buttons of the Martial Arts
    RlEndInfo end;               // the last run that was played
};
inline bool RlRuns(int s) { return s >= kRlPick && s <= kRlMove; }  // the hold is on and the player is in the arena
inline bool RlBusy(int s) { return s != kRlOff && s != kRlLeaving && s != kRlRest; }
