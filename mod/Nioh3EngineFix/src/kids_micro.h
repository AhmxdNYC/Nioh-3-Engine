// kids_micro.h - KIDS object-update micro-optimizations (2026-12-15, Gemini Angle B):
//   SFA  ([Patches] SFA = 0) : ObjCountValidSlots 425B0 (site 428E0) register-built 8B slot record
//                              (eliminates 66%-of-function store-forwarding stall at 42948; bit-exact).
//   SFB  ([Patches] SFB = 0) : ObjUpdateEntryList CE1E0 (site CE29E) inlined 4x4 SSE mul (no CE5F0 call /
//                              8-XMM spill) + vectorized transpose + vectorized origin-delta + next-bone prefetch
//                              (0-ULP bit-exact IEEE-754 ordering, ~4x fewer insns/bone, zero SF stalls).
//   LRL  ([Patches] LRL = 0) : Pure-bytes atomic-load cleanup:
//                              LRL2 @ 1A1928 (ObjHandleResolve 1A188C, verified 0/157.8M mismatches)
//                              LRL3 @ 1A83D1 (ObjUpdatePerObject 1A7BF0, r15d=0 proved @ 1A83C5, 6% of 1A7BF0 self).
//   OPF  ([Patches] OPF = 0) : Object-loop software prefetch pipeline (5 pure-prefetcht0 caves, bit-exact):
//                              OPF1  @ 2046BF (JobParallelForSplit 204584: K=2 handle, K=1 obj hot lines)
//                              OPF2a @ 2040FB (ObjMarkDirtyRecursive 2040A0: K=2/1 child parts)
//                              OPF2b @ 1A7B96 (ObjSetField3B0Propagate 1A7B38: K=2/1 child vtbl/+3B0)
//                              OPF3  @ 1ABB9C (1A7BF0 -> 3AF00 submesh loop: 3-stage K=3/2/1 pointer pipeline)
//                              OPF4a @ 13233DD (sub_13233B0: K=3/1 94%-cold-miss loop)
//                              OPF4b @ 1A75CE (1A7408 attached-child loop: K=2/1 child obj hot lines)
#pragma once
#include <cstdint>

extern "C" {
void caveSfa();
void caveSfbFull();
void caveOpf1();
void caveOpf2a();
void caveOpf2b();
void caveOpf3();
void caveOpf4a();
void caveOpf4b();
void caveObjn();

extern uint64_t sfa_exit;
extern uint64_t sfb_exit;
extern uint64_t opf1_ret;
extern uint64_t opf2a_ret;
extern uint64_t opf2b_ret;
extern uint64_t opf3_ret;
extern uint64_t opf4a_ret;
extern uint64_t opf4b_ret;
extern uint64_t objn_ret;
extern uint64_t objn_skip;
}
