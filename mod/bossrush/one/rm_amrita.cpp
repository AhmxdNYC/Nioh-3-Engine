// rm_amrita.cpp - dying in a Boss Rush fight costs no Amrita: see amrita_keep_calc.h. One hook, on one call in the game's death code. It writes no game data:
// for a death of ours it answers the game's question "does a death here take the Amrita?" with no, for every other death the game answers itself.
// If the game stops in the middle of a fight, the save on the disk is the one from before the trip (rm_attempt.cpp, the Trips tool), with all his Amrita.
#include "rm_amrita.h"
#include "amrita_keep_calc.h"
#include "rematch.h"
#include "rm_reach.h"
#include "rm_say.h"
#include "save_hook.h"

namespace addon {
namespace rematch {
namespace {
using QuestionFn = uint8_t (*)();
QuestionFn g_question = nullptr;
amritakeep::Death g_death;        // game thread
bool g_reachHeld = false;         // game thread
std::atomic<bool> g_runHeld{false};  // Boss Rush worker: a run

bool OursNow() {
    if (g_runHeld.load() || g_reachHeld) return true;
    const ResumeHoldState& r = ResumeHold();  // the same question as "is this save held": he is in the match's mission, or fights in his own
    uint32_t live = 0;
    if (!r.armed.load() || !ReadLiveMission(live)) return false;
    return rcore::ResumeBlocksWrite(true, r.trip.load(), r.source.load(), live, true, r.session.load() != 0);
}
uint8_t HkQuestion() {
    const bool ours = amritakeep::Ours(g_death, OursNow(), Ms());
    const char* const no = ours ? SessionGate(ReadSnap()) : nullptr;
    if (ours && !no) {
        Log("Rematch: a death in a Boss Rush fight: the player keeps his Amrita");
        return 0;
    }
    if (no) Log("Rematch: a death in a Boss Rush fight, but %s: the game's own rule", no);
    return g_question();
}
}  // namespace

uint32_t PlayerDeaths() {
    const auto* b = (const N3BossesApi*)N3ToolGet(N3_BOSSES_SVC, 1, N3_BOSSES_DLL);
    return b && (b->caps & N3_BOSSES_CAP_PLAYERDIED) && b->counter ? b->counter(N3_BEV_PLAYER_DIED) : 0u;
}

void PrepareAmritaKeep() {
    const uint32_t at = Grva(0xE4993C);
    amritakeep::Place p;
    const char* why = amritakeep::Check(at, [](uint32_t rva, uint8_t* out, uint32_t n) {
        return rva && (uint64_t)rva + n <= g_img.end - g_img.base && Copy(out, g_img.base + rva, n);
    }, p);
    if (!why) {
        savehook::Call c = {(uint8_t*)(g_img.base + at + amritakeep::kCallAt), g_img.base + p.question, CallStub((void*)&HkQuestion), (void**)&g_question, "", false};
        int bad = 0, left = 0;
        why = savehook::Install(&c, 1, g_img.base, g_img.end, &bad, &left);
    }
    if (why) {
        Log("Rematch: dying in a Boss Rush fight costs Amrita as always, nothing changed (%s)", why);
        PSkip_Off("BossRush", "Rematch: keep the Amrita after a death (death penalty call)", nullptr);
        return;
    }
    Log("Rematch: dying in a Boss Rush fight costs no Amrita (call +%X, the game's question +%X)", at + amritakeep::kCallAt, p.question);
}
void AmritaTick(ULONGLONG t) {
    amritakeep::TripHeld(g_reachHeld, BrTripsHoldsSaves(), ReachRunRow() >= 0);
    amritakeep::Watch(g_death, OursNow(), PlayerDeaths(), t);
}
}  // namespace rematch
void RunTick(bool on) {
    static bool mine = false;
    rematch::g_runHeld.store(amritakeep::TripHeld(mine, rematch::BrTripsHoldsSaves(), on));
}
}  // namespace addon
