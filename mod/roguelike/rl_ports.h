// rl_ports.h - Roguelike: the two parts of the mode that touch the player's character, as the run loop sees them. Both may be missing in a build; then the port
// stays empty and a run does not start (rl_driver.h asks before anything else).
//   the hold : the Trips tool's run_* (trips_abi.h, version 18; version 19 for "My build", where nothing of his is put away): saved, copied, nothing written any more, the player's own things put away, back through the title
//   the kit  : rl_kit_game.h: gear, stats, skills, supplies. It asks the hold itself before every change
// Included inside the mod's namespace by rl_driver.h. In the game: rl_ports_game.h; a test brings its own RlPortsFind and RlArena (tests/rl_world.h).
#pragma once

#define RL_OWNER "Roguelike"
constexpr int kRlOwnGear = 1;  // = N3RUN_OWN_GEAR
struct RlHold {
    int (*begin)(const char* owner, const N3ScrollArenaReq* arena) = nullptr;  // 1 = on its way
    int (*begin_as)(const char* owner, const N3ScrollArenaReq* arena, int how) = nullptr;  // version 19; how: 1 = he keeps what is his. Missing = no "My build"
    int (*state)(char* why, int n) = nullptr;                                  // kHs*
    int (*ready)(const char* owner) = nullptr;                                 // 1 = the character may be changed now; 2 = held, but his own things are his own
    int (*end)(const char* owner, const char* why) = nullptr;
    int (*refusal)(char* out, int n) = nullptr;
    bool Here() const { return begin && state && ready && end; }
};
enum RlHoldState : int { kHsNone = 0, kHsSaving, kHsComing, kHsIn, kHsLeaving, kHsBroken };  // = N3RUN_* of trips_abi.h
struct RlKit {
    int (*find)() = nullptr;                                 // any thread; a search of the game's code, once
    bool (*offers)(int kind, uint16_t gameId) = nullptr;     // game thread: can this version give such a thing, and would the game hand out this one
    bool (*clear)() = nullptr;                               // game thread: before the first order
    int (*act)(const rl::Orders& o, bool* done) = nullptr;   // game thread
    bool (*own)(n3run::PickOwn* o, int* level, int* stat) = nullptr;  // game thread, reads only: what he came with (kStats stats). Missing = no "My build"
    bool (*combos)(rl::Combos* c) = nullptr;                  // game thread, reads only: the buttons of every Martial Art as the player's controls are now. Missing = none are shown
    bool Here() const { return find && offers && clear && act; }
};
struct RlPorts { RlHold hold; RlKit kit; };
void RlPortsFind(RlPorts* p);  // the worker, again and again until both are here
bool RlArena(int index, N3ScrollArenaReq* q, char* name, int cap);  // the first arena of a run: Picture Scroll 0..19. false = not in the catalogue (yet)
bool RlPlace(const char* id, float* pos, int* world);               // where one stands in an arena of rl_acts_calc.h: x, y, z, yaw. false = not in the catalogue
uint32_t RlOwns();                                                  // his DLCs, for the bosses: rl::Can::own
uint32_t RlMaps();                                                  // which maps the player owns, a bit for each rl::ActMap
