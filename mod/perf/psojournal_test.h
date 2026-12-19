// psojournal_test.h - test seams of pj (rewrite M5 F11); only tests/pj_harness.cpp calls them.
#pragma once
#include <cstddef>
#include <cstdint>

namespace pj {

// tests: wait until the writer queue is drained / the prewarm has finished / the boot gate opened (true) or the timeout
// expired (false)
bool WaitIdleForTest(unsigned long ms);
bool WaitBootForTest(unsigned long ms);
bool WaitPrewarmForTest(unsigned long ms);
bool WaitPlReadyForTest(unsigned long ms);  // the PL library is open (or PL decided it is off)
bool WaitPlDoneForTest(unsigned long ms);   // PL closed at the boot gate (library written when it grew)
// hook this slot as the game's PreloadPSOLoadRequest::Execute (the boot-gate signal) instead of scanning the exe; call
// before the device is reported
bool BootListHookForTest(void** slot);

}  // namespace pj
