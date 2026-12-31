// host.h - what One boss (this folder) and the DLL it is part of, Nioh3BossRush.dll, give each other. Nothing else crosses between them.
#pragma once
#include <windows.h>
#include "../../common/reset_client.h"

namespace addon {
void HostLog(const char* fmt, ...);  // bossrush.cpp: a line into Nioh3BossRush.log
bool HostOn();                       // bossrush.cpp: [Mods] BossRush now (Mods page, Mod Forge)
// Starts One boss: hooks, page, services. Not from DllMain. Later calls do nothing. false = it cannot run, StartWhy() says why
bool Boot(HMODULE self);
// ---- One boss's page and fight -> the rest of the DLL (rematch.cpp) ----
enum MatchKind { kMatchNone, kMatchArena, kMatchShrine };
struct MatchNow {
    MatchKind kind;        // a fight of ours that was asked for, loads or is on; replays from the game's list, practice and scrolls are none
    bool fighting;         // boss mode is open
    long fights, ends;     // boss modes opened / won, this session
    int journey;           // 1..4, 0 = not known
    const char* journeyName;  // "" = not known
    char id[24], name[80];
};
void MatchRead(MatchNow& m);
void RunTick(bool on);               // a run is on; from the worker, every pass, on or off (rm_amrita.cpp: a death in it costs no Amrita)
void Say(const char* fmt, ...);      // a line on the player's screen (ui.cpp ToastF)
// ---- its difficulty, a row of its page (one_boss.h) ----
int HostTierNow();                   // 0 = Default
const char* HostTierName();
const char* HostTierWhy();           // null = it counts, else why not
const char* HostTierHelp();
const char* HostRhythmNote();        // the line under it, and its help
const char* HostRhythmHelp();
void HostTierStep(int dir);
// ---- "Reset to defaults" (reset_owner.h). page 0 = every setting of One boss's own pages, any thread; else one page, its thread ----
const N3Reset* HostReset();
int OneDiffer(int page);             // how many are not at their default, -1 = this page has none
int OneReset(int page);              // how many could not be set
const char* StartWhy();              // null = it started, or was never asked to
}  // namespace addon
