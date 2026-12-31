// rm_reach.h - the bosses no mission of the list belongs to (catalogue column reach, tools/boss_reach.py): his own place in the world or a named arena
// (the Trips tool's boss_trip), or the Battlefield of Carnage (its carnage_start). First made by Zack7214 (public v2.0.29).
// Started like every row: Post(kReqFight, row). Owns: the running trip, and that its end is ours until the player leaves.
#pragma once
#include "rm_base.h"

namespace addon {
namespace rematch {

// what other files may read
bool ReachRow(int row);        // this row is one of them
const char* CanReach(int row); // nullptr = it can start, else why not
bool ReachFighting();          // his fight is on
int ReachRunRow();             // his trip or his fight runs: the row, else -1
int ReachOverRow();            // his fight is over and the player is still there: the row, else -1. The Return object then opens page uGate

// what other files may call
bool ReachAgain(const char* via);  // the same fight again, from the menu. false = there is none
void ExecReach(int row);           // game thread, behind the gates
void ReachTick();                  // game thread, every tick
}  // namespace rematch
}  // namespace addon
