// readhook.h - one dispatcher for the game's 14 file-read call sites (M3 I-F2; the sites and their roles: read_sites.h).
// Every site's hook runs the consumers in this order, each only when it is on:
//   prefetch::Note (PF sites, observation only) -> readfix::Read (RC / AQ / SR) or the real import ->
//   readprobe::ReadEnd (probe accounting; ReadBegin before the call) -> loadstats::NoteRead (the 7 sites with a class).
// The game sees the real call's return value and last error. ReadFileEx (the last site) only has the prefetch and probe
// consumers. Before, these hooks lived inside readprobe.cpp with readfix / prefetch / LoadStats switches mixed into the
// probe. Since M3 I-F1 part 2 (#160698, N2) the dispatcher owns the install: Start (streaming.cpp, after readprobe::Start) starts
// readfix and prefetch, sets the consumers and patches the 14 sites on its own thunk page (hookpatch.h); RC (a shipped fix)
// no longer starts from inside the profiler. readfix puts its open/close hooks on its own page.
// Since #161252 (rest of I-F2) it also owns LoadStats' 7 read sites when LoadStats is the only read consumer
// (StartLoadStats): loadstats.cpp no longer hooks ReadFile at all, so this is the one owner of all 14 read sites.
#pragma once
#include <cstdint>

#include "ioctx.h"

namespace readhook {

// True when LoadStats >= 1 and a consumer other than LoadStats wants the read sites ([Profiler] ReadProbe >= 1, readfix
// RC / AQ / SR, prefetch PF): LoadStats then leaves its 7 ReadFile sites to this dispatcher, which feeds NoteRead.
bool WantsReads(const ioctx::Ctx& c);
// LoadStats >= 1 and !WantsReads (LoadStats is the only read consumer): patches the 7 read sites with a class on this
// module's page, feeding only loadstats::NoteRead. Call before loadstats::Start, which counts these sites in its
// "sites hooked" line through SiteResult (like zinfl::SiteResult). Logs nothing itself. True when it patched.
bool StartLoadStats(const ioctx::Ctx& c);
// StartLoadStats' result for read site rva: 0 hooked, 1 bytes differ, 2 no page / not atomic; -1 = not tried here.
int SiteResult(uint32_t rva);
// Logs the SR decision, starts readfix / prefetch when wanted, then patches the 14 read sites when the probe
// (readprobe::ProbeOn, so call after readprobe::Start), readfix or prefetch wants them. Logs "ReadFix: n/14 read sites
// hooked ..." without the probe, else hands the counts to readprobe::NoteReadSites (its summary line). True when patched.
// loadStatsOn = loadstats::Start returned true (it left its 7 read sites here when WantsReads).
bool Start(const ioctx::Ctx& c, bool loadStatsOn);

struct Consumers {
    bool probe = false;      // [Profiler] ReadProbe: readprobe::ReadBegin / ReadEnd around the call
    bool fix = false;        // readfix::Start succeeded: readfix::Read serves the call
    bool prefetch = false;   // prefetch::Start succeeded: prefetch::Note before the call
    bool loadStats = false;  // LoadStats left its 7 read sites to this dispatcher: feed loadstats::NoteRead
};
// Sets the image base and the consumers (Start does; harnesses call it directly). Call before the first site goes live (the
// hooks read the flags without a lock).
void Set(uintptr_t base, const Consumers& c);

}  // namespace readhook
