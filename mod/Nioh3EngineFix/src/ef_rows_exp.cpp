// ef_rows_exp.cpp - Engine Fix's experimental switches (ef_rows.h): CPU, GPU, scheduling and the two measurements. One family: live
// when the patch is in with a switch, else the ini value for the next start.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "ef_rows.h"
#include "patch_defaults.h"

namespace efrows {
namespace {
constexpr const char* kCpu = "Same picture. Applies now.";
constexpr const char* kCpuNext = "Same picture. Applies at the next launch.";

int g_ini[kNumExp];      // what Save writes (the live state while there is a switch)
int g_start[kNumExp];    // ... at the start or after a reset
bool g_auto[kNumExp];    // the ini holds -1: decided by the OS
bool g_isReset[kNumExp];  // nothing changed since a reset: the ini gets the shipped value itself

const ExpFix& Fix(const Row& r) { return Host().exp[r.arg]; }

Now ExpNow(const Row& r) {
    const ExpFix& x = Fix(r);
    const int v = g_ini[r.arg];
    if (x.enable) {
        const bool on = *x.enable != 0;
        const RowHost& h = Host();
        if (on && r.arg == kExpTS) return {InputDelayText(h.tsInDispUs ? *h.tsInDispUs : -1), 1};
        if (on && r.arg == kExpTG) return {TickGovernorText(h.tgState ? *h.tgState : 0, h.tgCap ? *h.tgCap : 0), 1};
        return {OnOff(on), on};
    }
    return {ExpBootText(v, x.ini, x.applied, Host().knownBuild, g_auto[r.arg] && v == g_start[r.arg]), v != 0, true, v != x.ini, true};
}
void ExpSet(const Row& r, int v) {
    if (volatile uint32_t* sw = Fix(r).enable) *sw = v ? 1u : 0u;
    g_ini[r.arg] = v ? 1 : 0;
    g_isReset[r.arg] = false;
}
void ExpReset(const Row& r, int v) {
    const bool on = v < 0 ? Host().wine : v == 1;
    g_ini[r.arg] = g_start[r.arg] = v < 0 ? on : v;
    g_auto[r.arg] = v < 0;
    g_isReset[r.arg] = true;
    if (volatile uint32_t* sw = Fix(r).enable) *sw = on ? 1u : 0u;
}
// Installed with the switch off stays installed (2), so the live A/B keeps working after the next start. (TG needs no install.)
bool StaysInstalled(int e) {
    switch (e) {
        case kExpED: case kExpWG: case kExpDS: case kExpCP: case kExpSPF: case kExpMQ: case kExpPT1: case kExpDL: case kExpDQ: case kExpP1E7:
        case kExpBPO: case kExpAABB: case kExpW1B: case kExpRPA: case kExpAS: case kExpPJH: case kExpVSMA: case kExpLPVR: case kExpSKYR:
        case kExpFOGT: case kExpCLDR: case kExpPCM: return true;
        default: return false;
    }
}
void ExpSave(const Row& r, Sink& out) {
    const ExpFix& x = Fix(r);
    int v = g_ini[r.arg];
    if (!v && !g_isReset[r.arg] && x.enable && !*x.enable && StaysInstalled(r.arg)) v = 2;
    Put(out, r.section, r.key, g_auto[r.arg] && v == g_start[r.arg] ? -1 : v);  // unchanged automatic stays automatic
}
void ExpFile(const Row& r, int v) { if (Fix(r).enable) ExpSet(r, v == 1); }

const Row kRows[] = {
    {{40, "W6", "Main thread sleeps while a frame is shown", "(W6)", "The main thread sleeps while it waits for the picture to be handed over, instead of keeping a core busy.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "W6", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpW6},
    {{41, "B", "Quicker search in the draw list", "(B)", "Finds the end of a group in the draw list in fewer steps.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "B", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpB},
    {{42, "PP", "Texture memory count every few frames", "(PP)", "The count of used texture memory runs every 4th frame instead of every frame.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "PP", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpPP},
    {{43, "FPC", "Remember material lookups", "(FPC)", "Material values that are asked for again in the same frame come from a small memory.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "FPC", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpFPC},
    {{44, "AABB", "Quicker character bounds", "(AABB)", "Works out the space each character takes up with fewer instructions. Same results.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "AABB", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpAABB},
    {{45, "M1", "Geometry memory summed once", "(M1)", "Workers add up the free geometry memory once per call instead of once per piece. An approximation.",
      "Same picture. Applies now. Measured: +0.1 %, so no real gain.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "M1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpM1},
    {{46, "X1", "No hitch from empty controller slots", "(X1)", "New controllers are looked for on a thread of its own, so the game never waits for that.",
      "Same picture. Applies now. Measured on one PC: a wait of 3 to 9 ms about once a second is gone.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "X1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpX1},
    {{47, "E1", "Hidden effects update less often", "(E1)", "Effects nobody can see are updated every other time. An effect that comes back into view can lag.",
      "Applies now. No gain measured.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "E1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpE1},
    {{48, "M2", "Lighter reads in geometry workers", "(M2)", "Geometry workers read shared marks without locking them.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "M2", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpM2},
    {{49, "J1", "Lighter reads while workers look for work", "(J1)", "Idle workers look into the job lists without locking them.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "J1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpJ1},
    {{50, "S1", "Gentler wait at the end of a frame", "(S1)", "The main thread's wait at the end of a frame gives the processor core short breaks.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "S1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpS1},
    {{51, "IK", "Read the controller earlier", "(IK)", "The controller is read at the start of a game step instead of at its end.",
      "Same picture. Applies now. On the Ally no difference was measured.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "IK", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpIK},
    {{52, "TS", "Input-to-screen timing", "(TS)", "Measures the time from a button press to the frame that shows it (middle value; add half a screen refresh).",
      "Measurement only. Applies now.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "TS", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpTS},
    {{53, "WakeStats", "Count worker wake-ups", "(WakeStats)", "Counts how often workers wake up and sleep (a log line every 30 s).",
      "Measurement only. Applies now.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "WakeStats", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpWS},
    {{54, "ED", "Skip empty effect lists", "(ED)", "Workers for effects are not woken when there is nothing to update.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "ED", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpED},
    {{55, "GF", "Sleep until the graphics card is done", "(GF)", "Threads that wait for the graphics card sleep until it is done instead of keeping cores busy.",
      "Same picture. Applies now. Automatic: on under Linux/Proton. Measured on the Ally: main thread 85 % to 32 % busy, same FPS.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "GF", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpGF},
    {{56, "WL", "Close leaked handles", "(WL)", "Closes a system handle the game opens each frame and forgets (Windows).",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "WL", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpWL},
    {{57, "WG", "Wake one worker at a time", "(WG)", "No second worker is woken while the first one is still on its way.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "WG", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpWG},
    {{58, "TG", "Game steps follow the frame rate", "(TG)", "The game takes as many steps per second as it shows frames, 30 or more. This changes how the game plays.",
      "Applies now. Needs the sleeping frame limiter. Measured on one slower PC: about +3 % FPS.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "TG", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpTG},
    {{59, "DS", "Main loop sleeps while no frame is due", "(DS)", "The main loop's 1 ms wait for the next frame sleeps instead of keeping a core busy. Needs the sleeping frame limiter.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "DS", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpDS},
    {{60, "LK", "Lighter reads in worker code", "(LK)", "18 reads in worker code no longer lock the value they read.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "LK", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpLK},
    {{61, "CP", "Fetch collision data ahead", "(CP)", "Collision workers fetch the next shapes from memory a little ahead. Same results.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "CP", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpCP},
    {{62, "SPF", "Fetch level objects ahead", "(SPF)", "The worker that updates level objects fetches the next four from memory ahead. Same results.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "SPF", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpSPF},
    {{63, "MQ", "Quicker skeleton maths", "(MQ)", "Works out bone positions with fewer instructions. Same results.",
      "Same picture. Applies now. Automatic: on under Linux/Proton.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "MQ", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpMQ},
    {{64, "PT1", "One lock per texture", "(PT1)", "Requests for texture pieces lock the texture memory once per texture instead of once per piece.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "PT1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpPT1},
    {{65, "DL", "Skip a useless collision search", "(DL)", "Leaves out a search in the collision update whose result is thrown away.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "DL", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpDL},
    {{66, "DQ", "Look for the next frame more often", "(DQ)", "The main loop looks for the next frame every 0.2 ms instead of every 1 ms.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "DQ", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpDQ},
    {{67, "P1E7", "Fetch texture data ahead", "(P1E7)", "The main thread fetches the next texture's data from memory a little ahead. Same results.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "P1E7", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpP1E7},
    {{68, "MA", "Lighter reads in the main thread", "(MA)", "25 reads in the main thread no longer lock the value they read.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "MA", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpMA},
    {{69, "BPO", "Quicker bounds of body parts", "(BPO)", "Reuses each part's rotation instead of working it out again every frame. Same results.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "BPO", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpBPO},
    {{70, "W1B", "Quicker clearing of text images", "(W1B)", "Clears the edges around letters in a quicker way. Same result.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "W1B", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpW1B},
    {{71, "RPA", "Quicker copy of drawing settings", "(RPA)", "Copies the drawing settings in large pieces instead of value by value. Same result.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "RPA", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpRPA},
    {{72, "AS", "Some work beside the main drawing", "(AS)", "Effects, grass and tree wind are worked out on the graphics card's second line of work.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "AS", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpAS},
    {{73, "PJH", "Shaders ready before they are needed", "(PJH)", "Shaders from earlier sessions are prepared at the title screen, so fewer have to be built during play.",
      "Same picture. Applies now. Helps from the second launch on. Measured on one route: 81 to 43 builds during play.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "PJH", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpPJH},
    {{75, "VSMA", "Fewer shadow redraws", "(VSMA)", "Shadow pieces that wait for their turn are drawn again less often.",
      "Same picture. Applies now. No gain measured.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "VSMA", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpVSMA},
    {{76, "LPVR", "Bounce light updates less often", "(LPVR)", "Bounce light follows changes more slowly.",
      "Changes the look. Applies now. No gain measured.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "LPVR", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpLPVR},
    {{77, "SKYR", "Sky light updates less often", "(SKYR)", "The light from the sky follows changes more slowly.",
      "Changes the look. Applies now. No gain measured.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "SKYR", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpSKYR},
    {{78, "FOGT", "Fog blended over time", "(FOGT)", "Fog is mixed with the frames before it: smoother, but it lags behind moving lights.",
      "Changes the look. Applies now. No gain measured.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "FOGT", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpFOGT},
    {{79, "CLDR", "Clouds blended over time", "(CLDR)", "Clouds are mixed with the frames before them.",
      "Changes the look. Applies now. No gain measured.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "CLDR", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpCLDR},
    {{81, "PCM", "Remember the last shaders", "(PCM)", "The thread that sends work to the graphics card remembers the shaders it used last instead of searching for them each time.",
      "Same picture. Applies now. Measured on one slower PC: +0.5 % FPS.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "PCM", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpPCM},
};
}  // namespace

Page ExpRows() { return {kRows, (int)(sizeof kRows / sizeof kRows[0])}; }
void ExpStart(const wchar_t* ini) {
    for (const Row& r : kRows) {
        const ExpFix& x = Fix(r);
        g_ini[r.arg] = g_start[r.arg] = x.enable ? *x.enable != 0 : x.ini;
        g_auto[r.arg] = (int)patchdef::PatchIniInt(std::wstring(r.key, r.key + strlen(r.key)).c_str(), 0, ini) < 0;
    }
}
}  // namespace efrows
