#define _CRT_SECURE_NO_WARNINGS
// charhelp_test.cpp - CharHelpWait offline proof (no game; TASK #170620).
// 1. The help loop against a fake job pool that follows the engine's JobHelpStep 403A0 rule in mode 0 (the phase-5 join's
//    rule): only jobs nested at least as deep as the group run on the waiting thread. Phase-6 bucket jobs (vtable 38EE858,
//    depth G+2) and the signal job (3A9CD28, depth G+1, runnable after every bucket) run once each; shallower jobs of other
//    systems are never taken; the loop ends as soon as the event is set; an empty pool ends by the time limit.
// 2. With a dump path (decrypted v2.02 image, file offset == RVA): every checked byte block and call target of
//    charhelp_sites.h matches the game.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../../fps120/charhelp_calc.h"
#include "../../fps120/charhelp_sites.h"
#include "../src/patches_gen.h"

using namespace charhelp;

static int g_fail = 0;
#define CHECK(c, ...)                                  \
    do {                                               \
        if (!(c)) {                                    \
            ++g_fail;                                  \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
        }                                              \
    } while (0)

constexpr uint32_t kBucketVt = 0x38EE858, kSignalVt = 0x3A9CD28;

struct Job {
    uint32_t vt;
    int depth;
    int runs = 0;
    bool byHelper = false;
};

struct Pool {
    std::vector<Job> jobs;
    bool eventSet = false;
    int groupDepth = 0;
    int helperRuns = 0;
    bool BucketsLeft() const {
        for (const Job& j : jobs)
            if (j.vt == kBucketVt && !j.runs) return true;
        return false;
    }
    void Run(Job& j, bool helper) {
        ++j.runs;
        j.byHelper = helper;
        if (helper) ++helperRuns;
        if (j.vt == kSignalVt) eventSet = true;
    }
    // JobHelpStep mode 0: take one pending job of depth >= group depth (the signal job only once its buckets are done)
    void HelpStep() {
        for (Job& j : jobs) {
            if (j.runs || j.depth < groupDepth) continue;
            if (j.vt == kSignalVt && BucketsLeft()) continue;
            Run(j, true);
            return;
        }
    }
    // an s3 worker that wakes late and runs whatever phase-6 job is still pending
    void WorkerStep() {
        for (Job& j : jobs) {
            if (j.runs || (j.vt != kBucketVt && j.vt != kSignalVt)) continue;
            if (j.vt == kSignalVt && BucketsLeft()) continue;
            Run(j, false);
            return;
        }
    }
};

static Pool Phase6(int buckets, int G) {
    Pool p;
    p.groupDepth = G;
    for (int i = 0; i < buckets; ++i) p.jobs.push_back({kBucketVt, G + 2});
    p.jobs.push_back({kSignalVt, G + 1});
    p.jobs.push_back({0x3B833E0, G - 1});  // ObjBuckets map-object job of a shallower group: must wait for a worker
    p.jobs.push_back({0x1111111, 0});      // top-level job of another system
    return p;
}

static void TestHelpRunsPhase6Only() {
    for (int buckets : {1, 2, 8, 49}) {
        Pool p = Phase6(buckets, 5);
        uint32_t us = 0;
        const LoopResult r = HelpUntilSet([&] { return p.eventSet; }, [&] { p.HelpStep(); ++us; }, [&] { return us; }, 400, 1u << 20);
        CHECK(r.eventSet && !r.timedOut, "buckets %d: event not set by the help loop", buckets);
        CHECK(r.steps == (uint32_t)buckets + 1, "buckets %d: %u steps", buckets, r.steps);
        for (const Job& j : p.jobs) {
            if (j.vt == kBucketVt || j.vt == kSignalVt)
                CHECK(j.runs == 1, "buckets %d: phase-6 job vt %X ran %d times", buckets, j.vt, j.runs);
            else
                CHECK(j.runs == 0, "buckets %d: unrelated job vt %X (depth %d) was taken", buckets, j.vt, j.depth);
        }
    }
}

static void TestWorkerRaceOnceEach() {
    // a worker wakes after k help steps and both drain the phase: still once each, loop stops at the event
    for (int k = 0; k < 6; ++k) {
        Pool p = Phase6(4, 3);
        uint32_t steps = 0;
        const LoopResult r = HelpUntilSet([&] { return p.eventSet; },
                                          [&] {
                                              p.HelpStep();
                                              if (++steps > (uint32_t)k) p.WorkerStep();
                                          },
                                          [&] { return steps; }, 400, 1u << 20);
        CHECK(r.eventSet, "k %d: event not set", k);
        int run = 0;
        for (const Job& j : p.jobs) {
            if (j.vt == kBucketVt || j.vt == kSignalVt) CHECK(j.runs == 1, "k %d: vt %X ran %d", k, j.vt, j.runs);
            else CHECK(j.runs == 0, "k %d: unrelated vt %X taken", k, j.vt);
            run += j.runs;
        }
        CHECK(run == 5, "k %d: %d runs", k, run);
    }
}

static void TestAlreadySetNoStep() {
    Pool p = Phase6(3, 4);
    p.eventSet = true;  // the worker finished before Scheduler0 arrived
    const LoopResult r = HelpUntilSet([&] { return p.eventSet; }, [&] { p.HelpStep(); }, [] { return 0u; }, 400, 1u << 20);
    CHECK(r.eventSet && r.steps == 0 && p.helperRuns == 0, "set event still stepped (%u)", r.steps);
}

static void TestEmptyPoolTimesOut() {
    // every phase-6 job already taken by a worker that is still running it: nothing to help, the limit ends the spin
    Pool p = Phase6(2, 4);
    for (Job& j : p.jobs)
        if (j.vt == kBucketVt) j.runs = 1;
    for (Job& j : p.jobs)
        if (j.vt == kSignalVt) j.runs = 1;  // running on the worker, event not set yet
    uint32_t us = 0;
    const LoopResult r = HelpUntilSet([&] { return p.eventSet; }, [&] { p.HelpStep(); us += 3; }, [&] { return us; }, 400, 1u << 20);
    CHECK(r.timedOut && !r.eventSet, "empty pool did not time out");
    CHECK(us >= 400 && us < 403 + 3, "spin overran the limit: %u us", us);
    CHECK(p.helperRuns == 0, "empty pool ran %d jobs", p.helperRuns);
    // limit 0 = no help at all (stock wait at once)
    Pool q = Phase6(2, 4);
    const LoopResult z = HelpUntilSet([&] { return q.eventSet; }, [&] { q.HelpStep(); }, [] { return 0u; }, 0, 1u << 20);
    CHECK(z.timedOut && z.steps == 0 && q.helperRuns == 0, "limit 0 stepped");
    // the step cap also ends the loop
    Pool c = Phase6(2, 4);
    for (Job& j : c.jobs) j.runs = 1;
    const LoopResult m = HelpUntilSet([&] { return false; }, [&] { c.HelpStep(); }, [] { return 0u; }, 400, 64);
    CHECK(m.timedOut && m.steps == 64, "step cap: %u", m.steps);
}

static int32_t Rel(const uint8_t* img, uint32_t at) {
    int32_t r;
    memcpy(&r, img + at + 1, 4);
    return r;
}
static uint32_t Target(const uint8_t* img, uint32_t at) { return img[at] == 0xE8 ? at + 5 + Rel(img, at) : 0; }

static void TestDump(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) {
        CHECK(false, "cannot open dump %s", path);
        return;
    }
    std::vector<uint8_t> img(0x4000000);
    const size_t n = fread(img.data(), 1, img.size(), f);
    fclose(f);
    // DLC2 Day-1 RVAs for the dump check (charhelp_sites.h keeps v2.02 Grva lookup keys).
    constexpr uint32_t dCallerFn = 0x5A98C0, dCallAt = dCallerFn + 0x17, dJoin = 0x5A98F0,
                       dEventWait = 0x21840C, dPhase5Join = 0x16005C, dGroupWait = 0x9A2FC, dHelpStep = 0x9B540;
    CHECK(n > dJoin + 0x100, "dump too short");
    if (n <= dJoin + 0x100) return;
    const uint8_t* b = img.data();
    static_assert(kCallAt == kCallerFn + 0x17, "call offset");
    CHECK(MatchBytes(b + dCallerFn, kCallerBytes, sizeof kCallerBytes / 2), "5A98C0 bytes");
    CHECK(Target(b, dCallAt) == dJoin, "5A98D7 -> %X", Target(b, dCallAt));
    CHECK(MatchBytes(b + dJoin, kJoinBytes, sizeof kJoinBytes / 2), "5A98F0 bytes");
    CHECK(Target(b, dJoin + kJoinCallOff) == dEventWait, "5A98F0 wait -> %X", Target(b, dJoin + kJoinCallOff));
    CHECK(MatchBytes(b + dPhase5Join, kPhase5Bytes, sizeof kPhase5Bytes / 2), "16005C bytes");
    CHECK(Target(b, dPhase5Join + kPhase5CallOff) == dGroupWait, "16005C -> %X", Target(b, dPhase5Join + kPhase5CallOff));
    CHECK(MatchGroupWait(b + dGroupWait), "9A2FC bytes");
    {  // #170851: the same site with EF J1 applied (both count reads plain) must still match; a third form must not
        uint8_t gw[sizeof kGroupWaitBytes / 2];
        memcpy(gw, b + dGroupWait, sizeof gw);
        memcpy(gw + kGwJ1Off[0], kGwJ1Plain[0], 6);
        CHECK(MatchGroupWait(gw), "9A2FC bytes, J1 read 1 only");
        memcpy(gw + kGwJ1Off[1], kGwJ1Plain[1], 6);
        CHECK(MatchGroupWait(gw), "9A2FC bytes with J1");
        gw[kGwJ1Off[1] + 2] = 0x90;
        CHECK(!MatchGroupWait(gw), "9A2FC foreign bytes at J1 site accepted");
    }
    CHECK(Target(b, dGroupWait + kGroupWaitCallOff) == dHelpStep, "9A2FC -> %X", Target(b, dGroupWait + kGroupWaitCallOff));
    CHECK(MatchBytes(b + dHelpStep, kHelpStepBytes, sizeof kHelpStepBytes / 2), "9B540 bytes");
    // KtglEventWait reads the signalled byte at +99h
    const uint8_t sig[] = {0x80, 0xBB, 0x99, 0x00, 0x00, 0x00, 0x00};
    CHECK(memcmp(b + dEventWait + 0x16, sig, sizeof sig) == 0, "218422 signalled byte");
    printf("dump %s: sites checked\n", path);
}

// #170851: J1 (shipped default) rewrites the two count reads in JobGroupWait; the site check must accept both forms.
// Synthetic copy of the pattern (wildcards 0) so this runs without a dump.
static void TestGroupWaitJ1Forms() {
    const size_t n = sizeof kGroupWaitBytes / sizeof kGroupWaitBytes[0];
    std::vector<uint8_t> s(n);
    for (size_t i = 0; i < n; ++i) s[i] = kGroupWaitBytes[i] == W ? 0 : (uint8_t)kGroupWaitBytes[i];
    for (int k = 0; k < 2; ++k) memcpy(&s[kGwJ1Off[k]], kGwJ1Stock[k], 6);
    CHECK(MatchGroupWait(s.data()), "stock JobGroupWait rejected");
    std::vector<uint8_t> j = s;
    for (int k = 0; k < 2; ++k) memcpy(&j[kGwJ1Off[k]], kGwJ1Plain[k], 6);
    CHECK(MatchGroupWait(j.data()), "J1 JobGroupWait rejected (CharHelpWait would not install with J1 = 1)");
    j[kGwJ1Off[0]] = 0xCC;
    CHECK(!MatchGroupWait(j.data()), "int3 at the J1 site accepted");
    std::vector<uint8_t> o = s;
    o[0] = 0xE9;
    CHECK(!MatchGroupWait(o.data()), "hooked JobGroupWait head accepted");
}

// #170851: the accepted J1 form is exactly what EF writes - cross-check against the generated patch table (J1g/J1h),
// so a later J1 change breaks this build instead of silently making CharHelpWait refuse again. Also: the J1 bytes never
// touch the checked call to JobHelpStep (+76..+80), and CHARHELP never calls JobGroupWait itself (it steps 403A0 with
// its own flag byte and polls the phase-6 event), so the count read J1 changes is not on CHARHELP's hold path.
static void TestJ1MatchesPatchTable() {
    constexpr uint32_t kDlc2GroupWait = 0x9A2FC;  // DLC2 Day-1 JobGroupWait (patches_gen.h J1g=0x9A325, J1h=0x9A351)
    int seen = 0;
    for (const gen::Site& site : gen::kSites) {
        if (strcmp(site.group, "J1") != 0) continue;
        const uint32_t gwEnd = kDlc2GroupWait + (uint32_t)(sizeof kGroupWaitBytes / sizeof kGroupWaitBytes[0]);
        const int k = site.rva == kDlc2GroupWait + kGwJ1Off[0] ? 0 : site.rva == kDlc2GroupWait + kGwJ1Off[1] ? 1 : -1;
        // other J1 sites (queue polls) must lie outside the checked JobGroupWait bytes
        CHECK(k >= 0 || site.rva + site.len <= kDlc2GroupWait || site.rva >= gwEnd, "J1 site %s inside JobGroupWait", site.id);
        if (k < 0) continue;
        ++seen;
        CHECK(site.kind == gen::Kind::Bytes && site.len == 6, "J1 %s not a 6-byte write", site.id);
        CHECK(site.rva == kDlc2GroupWait + kGwJ1Off[k], "J1 %s offset", site.id);
        CHECK(!memcmp(site.orig, kGwJ1Stock[k], 6), "J1 %s orig differs from kGwJ1Stock", site.id);
        CHECK(!memcmp(site.repl, kGwJ1Plain[k], 6), "J1 %s repl differs from kGwJ1Plain", site.id);
        CHECK(kGwJ1Off[k] + 6 <= kGroupWaitCallOff || kGwJ1Off[k] >= kGroupWaitCallOff + 5, "J1 %s overlaps the 403A0 call",
              site.id);
    }
    CHECK(seen == 2, "J1 sites in patch table: %d (want 2)", seen);
}

int main(int argc, char** argv) {
    TestGroupWaitJ1Forms();
    TestJ1MatchesPatchTable();
    TestHelpRunsPhase6Only();
    TestWorkerRaceOnceEach();
    TestAlreadySetNoStep();
    TestEmptyPoolTimesOut();
    if (argc > 1) TestDump(argv[1]);
    if (g_fail) {
        printf("charhelp_test: %d FAILED\n", g_fail);
        return 1;
    }
    printf("charhelp_test: all passed\n");
    return 0;
}
