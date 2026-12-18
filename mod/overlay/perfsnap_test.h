// perfsnap_test.h - test seams of perfsnap (rewrite M5 F11); only tests/perfsnap_test.cpp calls them.
#pragma once
#include <cstddef>
#include <cstdint>
#include "perfsnap.h"

namespace perfsnap {

// tests: feed fixed frames / samples / hardware strings instead of the live sources
void ResetForTest(const StartInfo& info);  // like Start without the worker thread; clears the rings
void SetHardwareForTest(const char* cpu, int cores, const char* gpu, const char* ids, const char* driver, uint64_t vramTotalMb,
                        uint64_t vramUsedMb, uint64_t vramBudgetMb, uint64_t ramTotalMb, uint64_t ramUsedMb);
void ThreadTickForTest();  // one per-thread CPU tick now (the live worker runs one per second)
void ProcMemNowForTest();  // #193356: game RAM + disk sampled now (the worker does it every 5 s)
void RefreshModForTest();                  // the worker's 30 s mod_settings re-read, now (#97850)
const char* ThreadNameForTest(unsigned long tid);  // cached per-thread name ("" = not tracked) (#97817)
bool SettingsTableFoundForTest(uintptr_t base, uintptr_t end);  // #98375 hash-free table gate
bool SettingsValuesVerifiedForTest(uintptr_t base, uintptr_t end);  // #98560 live index array trusted
int HitchKeptForTest();  // detailed records held (<= 64)
const char* HitchThreadsForTest(int newest);  // busiest-thread text of the newest-but-`newest` record ("" = not filled yet)
void SetSettingsForTest(const char* gameJson, const char* modJson, int fpsCap, const char* upscaler, const char* frameGen);

}  // namespace perfsnap
