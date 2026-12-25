// rm_endbox.cpp - the end gate of a Boss Match or Picture Scroll opens our page (Fight again / Leave) instead of the game's own box.
// Only while one of our fights owns the gate and a menu can draw the page. In every other case the game's box opens as always.
#include "rm_endbox.h"
#include "rm_again.h"
#include "rm_fight.h"
#include "rm_rows.h"
#include "rm_reach.h"

namespace addon {
namespace rematch {
void EndBoxTick() {
    static bool held = false;
    if (BrTripsGateUsed()) {
        Log("Rematch: end gate used: our page opens instead of the game's box");
        ui::OpenGatePage();
    }
    uint32_t mission = NativeGateMission();
    if (!mission && WavesGateNow()) mission = rcore::ScrollMission(Rows(), ActiveRow());
    const bool arena = !mission && ReachOverRow() >= 0;  // a fight in place: the object of the tool, not the game's box
    const bool on = arena ? BrTripsGateHoldArena(ui::GatePageReady()) : mission && ui::GatePageReady() && BrTripsGateHold(mission);
    if (on != held) {
        held = on;
        if (!on) BrTripsGateDrop();
        if (on && arena) Log("Rematch: the Return object of this fight opens our page");
        else Log(on ? "Rematch: the end of mission 0x%X is ours: its gate opens our page" : "Rematch: the end gate is the game's again", mission);
    }
}
}  // namespace rematch
}  // namespace addon
