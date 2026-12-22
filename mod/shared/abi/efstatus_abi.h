// efstatus_abi.h - what Engine Fix did at this start, for whoever shows it to the player (the overlay's startup popup). C and C++.
// Published once by Nioh3EngineFix.asi, after its patches are written: from then on nothing in the table changes. No table = Engine Fix is
// off, missing, or not done yet: show nothing about it (ask again later). Information only, never a reason to do or not do something.
#ifndef N3_EFSTATUS_ABI_H
#define N3_EFSTATUS_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_EFSTATUS_SVC "efstatus"
#define N3_EFSTATUS_VERSION 1

typedef struct N3EfStatus {
    N3SvcHeader hdr;            // N3_SVC_HDR(N3EfStatus, N3_EFSTATUS_VERSION)
    const char* mod_version;    // "2.0.28", never NULL
    const char* skipped_names;  // the groups that could not be applied, by a space ("W2c L1"), "" = none, never NULL
    int32_t applied, skipped;   // patch groups
    int32_t vrr;                // 1 = the VRR group is applied
    int32_t reserved;
    // ---- append below, bump N3_EFSTATUS_VERSION ----
} N3EfStatus;
N3_SVC_ASSERT_HDR(N3EfStatus);

#endif
