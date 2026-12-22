// probe_calc.h - who may take a slot of the Probe tool (pure; tests/probe_calc_test.c).
#ifndef PROBE_CALC_H
#define PROBE_CALC_H
#include <stddef.h>
#include <stdint.h>
#include "../../shared/abi/n3svc.h"

// 1 = take the slot, 2 = the same table is in it already, 0 = refused. need = the size of the version 1 table: a shorter one
// would be read past its end by the other side.
static int PbTake(const void* held, const void* table, uint32_t need) {
    const N3SvcHeader* h = (const N3SvcHeader*)table;
    if (!h || h->size < need || h->version < 1) return 0;
    if (held) return held == table ? 2 : 0;
    return 1;
}
#endif
