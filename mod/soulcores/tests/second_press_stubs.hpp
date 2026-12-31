// second_press_stubs.hpp - forms_second_press.inc for the offline tests that cut other form code out: the second press is OFF.
#pragma once
std::atomic<uint64_t> g_spRel{0}, g_spRateWho{0}; std::atomic<float> g_spRate{1.f}; std::atomic<int> g_spTestHeld{0}, g_spPadBits{0};
inline bool SpPress(int, double) { return false; }
inline bool SpTakeRelease(uint64_t) { return false; }
inline void SpAloneTick(double) {}
inline void SpCapBody(uint64_t) {}
inline void SpPadHold(WORD*) {}
