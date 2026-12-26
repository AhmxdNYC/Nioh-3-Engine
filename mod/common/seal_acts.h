// seal_acts.h - the player's action while a Summoning Seal (soul core) is thrown. Pure.
// The standing throw was 0x28FD; on game 3.00.02 it is 0x28B4 (found by Zack7214, public v2.0.29: 230 of 230 seals in his log). Both count on every
// version, no version is asked. It goes on to 0x28FB, then 0x28AF, unless it is cut off.
#ifndef N3_SEAL_ACTS_H
#define N3_SEAL_ACTS_H
#include <stdint.h>
#define N3_SEAL_THROWS "0x28FD,0x28B4"  // the same ids as an ini list
static inline int N3SealThrow(uint32_t act) { return act == 0x28FD || act == 0x28B4; }
static inline int N3SealGoesOn(uint32_t act) { return act == 0x28FB || act == 0x28AF; }
#endif
