// frameoverlap_test.h - FO harness entry points (rewrite M5 F11); built only with FO_TEST (tests/frameoverlap_harness.cpp).
#pragma once
#include <cstddef>
#include <cstdint>
#include "frameoverlap_engine.h"

namespace frameoverlap {

// harness entry points: the engine functions are injected, the state machine is the real one
void TestInstall(uintptr_t fakeBase, const Engine* e);
void TestPresent(uintptr_t dev);
void TestNode(uintptr_t renderer);
uint32_t TestGetBB(void* swapchain);
void TestPresentSpin(uintptr_t dev);  // WaitSubmitThread's present spin (7D9B91)
void TestPPUpdate(uintptr_t pool, uintptr_t dev);
uint64_t TestNotFreed(int64_t* p, uint64_t h);
const uint8_t* TestStub(size_t* n);
void TestTail(void* lc, void* rec);
void TestPPHandler(uintptr_t ctx, uint8_t** cur, void (*orig)(uintptr_t, uint8_t**));
uint64_t TestIssued();
uint32_t TestPrevGen();
uint64_t TestTailDone();
bool TestDisabled();
void TestAct(int v);          // Tuning.FO_Test actions 1 2 3 4 9
bool TestRestore(uint8_t* at, const uint8_t* orig, unsigned n);  // Restore of one code site: true = it failed and FO says so
bool TestInstalled();         // false after the watchdog restored every patch
void TestWatchdogSuppress(int on);  // for frames that are slow on purpose
bool TestWatchdogFired();
int64_t TestMisses();         // frames rendered into a non-current back buffer (must stay 0)
int64_t TestResyncs();        // wrong predictions fixed before the frame replayed
int64_t TestExactFirst();     // TAIL published the real index before the frame began
bool TestPPFree();            // FO's PP lock is not held

}  // namespace frameoverlap
