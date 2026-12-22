// dg_feed.h - what Diagnostics reads from outside itself, each from the service that owns it and "no data" without it:
//   the Probe tool's feed  wait counters, back-end waits, particle counters, session info, the log line (EngineFix publishes it)
//   the Pso tool           PSO -> shader set names (GPUProf = 2, FrameCap, the bind census)
//   Menu State             "is the mod menu open"
//   the Probe tool's parts the settings of the mods that keep their own ini, the loader queues (Streaming)
// dg_feed.cpp. Any thread, never blocks.
#pragma once
#include <cstddef>
#include <cstdint>

#include "../n3engine/src/core_api.h"
#include "../shared/abi/probe_abi.h"
#include "../shared/abi/present_abi.h"
#include "../shared/abi/pso_abi.h"

namespace dg {

void BindCore(const Nioh3CoreApi* core);  // Nioh3Mod_Init, first
const Nioh3CoreApi* Core();
const N3ProbeFeed& Feed();  // never null: a table of empty fields while nobody feeds
bool HaveFeed();
const N3ProbeApi* ProbeTool();      // null = tool missing
const N3PresentApi* PresentTool();  // null = tool missing or older than v2
const N3PsoApi* PsoTool();          // null = tool missing

bool BackendWaits(double out[4]);
bool BackendLastFrame(double out[6]);
bool LoaderQueues(int act[2], int pend[2]);  // false = no counters (LoadStats off / no Streaming)
int InflatesNow();                           // -1 = not measured
bool MenuOpen();                             // the mod menu
using SettingsFn = uint32_t (*)(const wchar_t* section, wchar_t* out, uint32_t cap);  // N3ProbePart.settings
int OtherSettings(SettingsFn* out, int cap);  // of the mods that report theirs, in load order; how many. Not on the crash path
const char* HoldGameState();                 // at start: the GameState tool samples while held; null, or why it does not
int GamePauseReason();                       // GameState tool, else N3ProbeFeed.game_pause; 0 = running or unknown
bool ReportWindowHeld();

bool PsoTracking();
uint32_t PsoSetId(const void* pso);                 // 0 = unknown PSO
int DescribeSet(uint32_t id, char* buf, size_t n);  // "vs=<32 hex> ps=<32 hex>"; returns the length

}  // namespace dg
