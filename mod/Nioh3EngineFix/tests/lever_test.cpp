// lever_test.cpp - rewrite M5 F2: every lever's StartInfo starts with lever::Base {log, iniPath}, every LiveCtl tuning
// entry point fits lever::TuningFn (dllmain kLeverTuning), every 30 s status line fits lever::StatusRow (kLeverStats),
// and a table walk answers with the first lever that knows the key (the old if-chain order).
#include "../../perf/lever.h"
#include "../../perf/cbvupload.h"
#include "../../perf/extraperf.h"
#include "../../perf/frameoverlap.h"
#include "../../perf/gimerge.h"
#include "../../perf/gpuopt.h"
#include "../../perf/gpuprof.h"
#include "../../overlay/perfsnap.h"
#include "../../perf/psojournal.h"
#include "../../perf/psoswap.h"
#include "../../perf/replayprof.h"
#include "../../perf/thrsched.h"
#include "../../overlay/bkstats.h"
#include "../../perf/samelook.h"
#include "../../perf/timerres.h"
#include "../../perf/psomemo.h"
#include <cstdio>
#include <cstring>
#include <type_traits>

#define BASED(ns) static_assert(std::is_base_of<lever::Base, ns::StartInfo>::value, #ns "::StartInfo lacks lever::Base")
BASED(cbvupload); BASED(extraperf); BASED(frameoverlap); BASED(gimerge); BASED(gpuopt); BASED(gp);
BASED(perfsnap); BASED(pj); BASED(psoswap); BASED(replayprof); BASED(thrsched);

// Same signatures dllmain puts in kLeverTuning / kLeverStats (unevaluated: nothing is linked or called).
#define TUNES(f) static_assert(std::is_same<decltype(&f), lever::TuningFn>::value, #f " is not a lever::TuningFn")
TUNES(gpuopt::SetVrsTuning); TUNES(bkstats::SetTuning); TUNES(frameoverlap::SetTuning);
TUNES(replayprof::SetTuning); TUNES(cbvupload::SetTuning); TUNES(samelook::SetTuning);
#define LINE(call) static_assert(std::is_same<decltype(call), void>::value, #call)
LINE(samelook::StatusLine((char*)0, 0u, 30u)); LINE(extraperf::StatusLine((char*)0, 0u));
LINE(timerres::StatusLine((char*)0, 0u, 30u)); LINE(psomemo::StatusLine((char*)0, 0u, 30u));
LINE(cbvupload::StatusLine((char*)0, 0u)); LINE(frameoverlap::StatusLine((char*)0, 0u, 30u));
LINE(thrsched::RtpStatusLine((char*)0, 0u)); LINE(thrsched::FlpStatusLine((char*)0, 0u));
static void Fill(char* b, unsigned n) { std::snprintf(b, n, "%s", "abcdefghij"); }
static void Quiet(char* b, unsigned) { b[0] = 0; }

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static int calls[3];
static bool A(const char* k, const char*, char* r, size_t n) { ++calls[0]; if (std::strcmp(k, "X")) return false; std::snprintf(r, n, "A"); return true; }
static bool B(const char* k, const char*, char* r, size_t n) { ++calls[1]; if (std::strcmp(k, "X") && std::strcmp(k, "Y")) return false; std::snprintf(r, n, "B"); return true; }
static bool C(const char*, const char*, char*, size_t) { ++calls[2]; return false; }
static bool Walk(const lever::TuningFn* t, size_t cnt, const char* k, char* r, size_t n) {
    for (size_t i = 0; i < cnt; ++i) if (t[i](k, "1", r, n)) return true;  // dllmain LiveTuning loop
    return false;
}

int main() {
    const lever::TuningFn t[] = {&A, &B, &C};
    char r[16] = {};
    CHECK(Walk(t, 3, "X", r, sizeof r) && !std::strcmp(r, "A") && calls[1] == 0);  // first lever wins, later ones not asked
    CHECK(Walk(t, 3, "Y", r, sizeof r) && !std::strcmp(r, "B") && calls[2] == 0);
    CHECK(!Walk(t, 3, "Z", r, sizeof r) && calls[2] == 1);                          // nobody's key -> false
    // kLeverStats walk: cap truncates like the old per-lever buffer; an empty line logs nothing.
    const lever::StatusRow rows[] = {{"stats/s %s", 5, &Fill}, {"%s", 1024, &Quiet}, {"stats %s", 1024, &Fill}};
    char out[3][64] = {};
    int logged = 0;
    for (const lever::StatusRow& row : rows) {
        char buf[1024];
        row.line(buf, row.cap);
        if (buf[0]) std::snprintf(out[logged++], sizeof out[0], row.fmt, buf);
    }
    CHECK(logged == 2 && !std::strcmp(out[0], "stats/s abcd") && !std::strcmp(out[1], "stats abcdefghij"));
    lever::Base b;
    CHECK(b.log == nullptr && b.iniPath == nullptr);
    std::printf(fails ? "lever_test: %d FAIL\n" : "lever_test: PASS\n", fails);
    return fails ? 1 : 0;
}
