// game_gate_calc.h - what the menu does with one sample of the GameState tool (shared/abi/gamestate_abi.h): which game screen holds
// the pad, when overlays hide, when the left stick steps through a list. Pure (tools/gamestate/tests/game_gate_test.cpp). The game's signals and
// their debounce are the tool's; the menu reads no game address for them.
#pragma once
#include <cstdint>

#include "game_menu.h"

namespace gamegate {

constexpr uint32_t kStaleMs = 1000;  // no new sample for this long while the picture still runs: nothing it says is current

// #140978 (human): with the game's own menu open (Start once), a held left stick still walked the character: that menu
// raises the menu signal (5A37D4) but keeps game time running, and the game's player movement keeps reading the stick
// (live 11-27: signal OPEN, then PAD move E and idle 0x7D0 -> run 0x82A while still open). The game ignores the stick in
// its lists (#138487), so the menu cursor already moves only from the StickStep D-pad pulses above (a fresh tilt steps at
// once, a hold repeats). So while the menu signal is on and game time runs, the left stick values are held back from the
// game (centred); the D-pad pulses still navigate. Not when only the stop flags are on (58B/58C: game time is stopped,
// the player cannot move, any screen there keeps its analog stick) or only control-off (shrine, blacksmith: the game itself
// takes control from the player). Universal: decided by the game's signals only, no per-menu list.
// #196 (player report, live probe #172646): the BACK map pans with the left stick, so holding it back froze the map. The map
// adds an input-block entry of type 6 (map 42/6; Start menu only 2E/3, character walks there). While any entry in the game's
// input-block list has type 6, the stick goes to the game unchanged. Universal: decided by the block TYPE the game itself
// sets (SetInputBlock edx), no screen id or per-menu list (#87625).
inline bool StickHeldBack(bool menuSignal, bool timeStopped, bool stickBlock = false) { return menuSignal && !timeStopped && !stickBlock; }

// #192 (live probe #165444): the game's field reads the pad again the moment its input-block list (SetInputBlock 0x3AA368)
// empties, ~0.5 s BEFORE the menu signal 5A37D4 drops (the close animation); a held stick's pulse in that gap fired a soul core.
// So once the open menu has put an entry in that list, the menu signal counts only while the list still holds one.
// #168467 (human, Main PC): menus that never add an entry (signal D63C0: title / system screens, live log n=0 for the whole
// open) lost left-stick navigation under the plain "list empty = no pulse" rule; an empty list means "closing" only after
// the menu had an entry (blockSeen). blocks < 0 = list unreadable: the menu signal alone (old rule).
// Time stop and control-off stay as they were: there the field does not act on the pad (game time stopped / control taken).
// #196: while an input block of type 6 (map) is in the list the stick goes to the game (StickHeldBack), so no D-pad pulse
// either: the map would get both a pan and a D-pad press (layer / menu jump).
inline bool StickPulseLive(bool menuSignal, long long blocks, bool blockSeen, bool timeStopped, bool controlOff, bool stickBlock = false) {
    if (stickBlock) return false;
    return (menuSignal && (blocks != 0 || !blockSeen)) || timeStopped || controlOff;
}
// blockSeen for StickPulseLive: set while the menu signal is on and the list holds an entry, cleared when the signal drops.
struct MenuBlockSeen {
    bool seen = false;
    bool Update(bool menuSignal, long long blocks) {
        if (!menuSignal) seen = false;
        else if (blocks > 0) seen = true;
        return seen;
    }
};

enum Source { kSrcMenu = 0, kSrcStop = 1, kSrcBoth = 2 };  // [Menu] PauseHintSource

struct Gates {
    bool menuShown = false;   // the game's own "a menu is open", debounced
    bool stopPaused = false;  // game time stopped while frames run
    bool controlOff = false;  // the game took the pad from the player (shrine, blacksmith keep time running)
    bool open = false;        // hold-to-repeat: any of the three
    bool live = false;        // #192: a game menu still holds the pad at this sample, so stick pulses may be sent
    bool overlay = false;     // #156832: overlays hide. A time stop alone is not a menu (Practice freeze stops time too)
    bool stick = false;       // #140978 / #196: the left stick is kept from the game
    bool paused = false;      // the reminder's "game is paused", by PauseHintSource
    int reason = 0;           // 0 none or unknown, 1 game menu, 2 time stopped, 3 loading
};

// s / have = get(); live = stop_flags() now (-1 = unknown). seen = one per menu. No tool, no sample or an old one: every gate is
// closed, the pad and the overlays stay as they are. Only loading is then still known, from the live flags.
inline Gates From(const N3GameState& s, bool have, int liveFlags, int source, MenuBlockSeen& seen) {
    Gates g;
    const bool ok = have && s.age_ms < kStaleMs;
    const auto on = [&](uint32_t bit) { return ok && (s.on & bit) != 0; };
    const int reason = N3GmReason(&s, ok, liveFlags);
    g.reason = reason > 0 ? reason : 0;
    g.menuShown = on(N3GS_MENU);
    g.stopPaused = on(N3GS_PAUSED);
    g.controlOff = on(N3GS_CONTROL_OFF);
    g.open = on(N3GS_GATE_PAD);
    g.overlay = on(N3GS_GATE_OVERLAY);
    const bool menuNow = on(N3GS_MENU_NOW), stickScreen = on(N3GS_STICK_SCREEN);
    const long long blocks = ok ? s.input_blocks : -1;
    g.live = StickPulseLive(menuNow, blocks, seen.Update(menuNow, blocks), g.stopPaused, on(N3GS_CONTROL_NOW), stickScreen);
    g.stick = StickHeldBack(g.menuShown, g.stopPaused, stickScreen);
    const bool menuKnown = ok && (s.known & N3GS_MENU);  // the signal chosen in the ini is not on this game version: the other one
    g.paused = ((source != kSrcStop && menuKnown) && g.menuShown) || ((source != kSrcMenu || !menuKnown) && g.stopPaused);
    return g;
}

// ---- a load, and what is left of it. The loading screen raises the menu signal (D63C0) too and keeps it 0.56 to 0.61 s longer than the load, while the player
// has control again (237 of 239 loads in the kept logs; the other two were paused in between). Taken for an open menu, a stick pushed there became a D-pad
// press and used a soul core (12-26, 9:41 AM). So from the first frame of a load until its signals (menu, control-off) have gone off, nothing is made up from
// the stick and it is not held back either. Sooner only if a menu puts its own entry into the input-block list, or while the player pauses.
// The title screen is not affected: no samples are taken there, every gate is closed.
enum LoadPad { kPadFree = 0, kPadTail = 1, kPadLoading = 2 };
struct LoadTail {
    int now = kPadFree;
    int Update(const N3GameState& s, bool have) {
        if (!have || s.age_ms >= kStaleMs) return now = kPadFree;
        if (s.on & N3GS_LOADING) return now = kPadLoading;
        const bool left = (s.on & (N3GS_MENU | N3GS_MENU_NOW | N3GS_CONTROL_OFF | N3GS_CONTROL_NOW)) && s.input_blocks <= 0;
        return now = now != kPadFree && left ? kPadTail : kPadFree;
    }
};
// The sample is taken once per picture, so a pad read can come after a signal changed and before the next one (test of 12-26, 10:54 AM: one pulse 2 ms after the
// load's end). live = the game's own flags at this pad read (stop_flags(), -1 = unknown)
inline bool LoadRuns(int state, int live) { return live >= 0 ? (live & N3GS_STOP_LOADING) != 0 : state == kPadLoading; }
inline bool NoMenuYet(int state, bool paused, int live) { return state == kPadLoading || (live >= 0 && (live & N3GS_STOP_LOADING)) || (state == kPadTail && !(paused && live > 0 && (live & N3GS_STOP_PAUSED))); }
// Buttons that use a soul core, an item or an attack, held since the load: the game would take them for a fresh press. Hidden until each is let go. A press
// after the load, the sticks and every other button are the game's
constexpr uint32_t kUseButtons = 0x000F | 0x4000 | 0x8000;  // D-pad, X, Y
inline uint32_t LoadHeld(uint32_t held, uint32_t raw, bool loading) { return raw & kUseButtons & (loading ? ~0u : held); }

}  // namespace gamegate
