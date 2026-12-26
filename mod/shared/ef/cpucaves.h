// cpucaves.h - Single-function CPU savings on the main and worker threads (B, PP, FPC, AABB, M1, M2, M2S, J1, X1, PGR, VST, MPT, E1, S1, ESM1,
// GL1, CP, DL, SPF, MQ, MPCS, PT1). All opt-in or live switches from [Patches]; 0 = not installed.
#pragma once
#include "../ef_feature.h"

extern "C" {
void caveGallop();
void cavePP();
void caveFPC();
void caveAabb();
void caveM1();
void caveM1cReset();
void cavePgr();
void caveVst();
void caveMpt();
void caveE1A();
void caveE1B();
void caveCP();
void caveSPF();
void caveMQ();
void caveDL();
void capPt1Acq();
void capPt1Rel();
void cavePt1B();
void cavePt1C();
void cavePt1D();
void caveGl1A();
void caveGl1B();
void caveMpcsA();
void caveMpcsB();
void caveMpcsC();
// counts the menu shows
extern uint32_t pp_ran, pp_skipped, m1_refresh;
extern uint64_t e1_upd, e1_skip, fpc_hits, fpc_misses;
}

namespace cpucaves {

// [Patches] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
    int b = 0, pp = 1, fpc = 0, aabb = 0, m1 = 0, m2 = 0, m2s = 0, j1 = 0, x1 = 1, e1 = 0, s1 = 0;
    int ppPeriod = 4, e1N = 2;  // PP: 2, 4, 8 or 16; E1: 1, 2, 4 or 8
    int esm1 = 0, gl1 = 0;
    int cp = 0, dl = 0, spf = 0, mq = 0, mpcs = 0, pt1 = 0;  // 2 = installed, switched off
    int pgr = 1;                                             // 2 = installed, switched off
    int vst = 0, mpt = 0;                                        // 2 = installed, switched off
    int cpuStats = 0;                                        // count MQ and DL
};
extern Settings set;

extern const ef::Feature kB, kPP, kFPC, kAABB, kM1, kM2, kM2S, kJ1, kX1, kPGR, kVST, kMPT, kE1, kS1, kESM1;
extern const ef::Feature kGL1, kCP, kDL, kSPF, kMQ, kMPCS, kPT1;

}  // namespace cpucaves
