// objopt.h - Object update loop: cheaper records, plain loads, prefetch, bounds, and the null-entry guard
// (SFA, SFB, LRL, OBJN, OPF, LK, MA, BPO).
#pragma once
#include "../ef_feature.h"

extern "C" {
// kids_micro.asm
void caveSfa();
void caveSfbFull();
void caveOpf1();
void caveOpf2a();
void caveOpf2b();
void caveOpf3();
void caveOpf4a();
void caveOpf4b();
void caveObjn();
// BPO (caves.asm)
void caveBpoQA();
void caveBpoQB();
void caveBpoL1();
void caveBpoL2();
void caveBpoV();
}

namespace objopt {

// [Patches] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
    int sfa = 1, sfb = 1, lrl = 1, opf = 1;       // same results, bit for bit
    int objn = 1;                                 // skip a null / invalid table entry (stops the Nioh3.exe+0x131957 crash)
    int lk = 0, ma = 0;                           // locked "atomic loads" -> plain loads (code bytes, next launch)
    int bpo = 0, bpoMask = 7, bpoTableBits = 14;  // 2 = installed, switched off; mask 1 Q, 2 L, 4 V
};
extern Settings set;

extern const ef::Feature kSFA, kSFB, kLRL, kOBJN, kOPF, kLK, kMA, kBPO;

}  // namespace objopt
