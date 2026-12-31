// diag_feed.h - what EngineFix lets a profiler read (the Probe tool's feed, shared/abi/probe_abi.h): the wait counters it keeps
// anyway, engine waits, particle counters, session info, its settings text for reports, a line into its log, live control.
// EngineFix does not know who reads it. Published once, from Nioh3Mod_Init.
#pragma once
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/probe_abi.h"

namespace diagfeed {

struct Wiring {
    N3PbCounters counters{};
    void (*log)(const char* fmt, ...) = nullptr;
    int32_t (*frame_stamps)(N3PbStamps* out) = nullptr;  // the TS probes' ring; 0 = not installed
    bool (*tuning)(const char* key, const char* val, char* reply, size_t n) = nullptr;  // LiveCtl "Tuning.<key>"
};
void Publish(const Nioh3CoreApi* core, const Wiring& w);
void LogReady();                              // the log file is open: lines may come in
void SetSession(const N3PbSession& s);        // strings stay valid for the session

}  // namespace diagfeed
