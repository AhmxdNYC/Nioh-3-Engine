// tg_rates_calc.h - the frame governor's rates for the AILOG lines, from the Core ctx keys EngineFix publishes (shared/ef_ctx_keys.h).
// Pure: get(key, def) is Core's ctx_get. Any key missing = EngineFix off, missing or not measuring yet: the line says "TG unknown".
// Test: tests/ailog_test.cpp.
#pragma once
#include "../shared/ef_ctx_keys.h"
#include "ailog_calc.h"

namespace tgrates {

template <class Get>
void Read(Get get, ailog::Rates& r) {
    const int64_t t = get(N3CTX_EF_TG_TICKS, N3CTX_EF_NONE), f = get(N3CTX_EF_TG_RENDERED, N3CTX_EF_NONE);
    const int64_t c = get(N3CTX_EF_TG_CAP, N3CTX_EF_NONE), s = get(N3CTX_EF_TG_STATE, N3CTX_EF_NONE);
    r.tgKnown = t != N3CTX_EF_NONE && f != N3CTX_EF_NONE && c != N3CTX_EF_NONE && s != N3CTX_EF_NONE;
    if (!r.tgKnown) return;
    r.tgTicks = (double)t / 1000.0;
    r.tgRendered = (double)f / 1000.0;
    r.tgCap = (uint32_t)c;
    r.tgState = (long)s;
}

}  // namespace tgrates
