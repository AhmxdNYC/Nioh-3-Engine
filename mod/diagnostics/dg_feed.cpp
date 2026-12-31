// dg_feed.cpp - see dg_feed.h.
#include "dg_feed.h"

#include "../common/game_menu.h"
#include "../shared/abi/menustate_abi.h"

namespace dg {
namespace {

const Nioh3CoreApi* g_core = nullptr;
const N3ProbeFeed kEmpty = {N3_SVC_HDR(N3ProbeFeed, N3_PROBE_FEED_VERSION)};

// Looked up again until it is there: a mod that publishes later in the start order is still found.
template <class T>
const T* Svc(const T* volatile& slot, const char* name, uint32_t ver) {
    if (const T* t = slot) return t;
    return slot = static_cast<const T*>(N3SvcGet(g_core, name, ver));
}

}  // namespace

void BindCore(const Nioh3CoreApi* core) { g_core = NIOH3_CORE_HAS_V4(core) ? core : nullptr; }
const Nioh3CoreApi* Core() { return g_core; }

const N3ProbeApi* ProbeTool() {
    static const N3ProbeApi* volatile s = nullptr;
    return Svc(s, N3_PROBE_SVC, 1);  // the parts are v2: AnyPart checks
}
const N3PresentApi* PresentTool() {
    static const N3PresentApi* volatile s = nullptr;
    return Svc(s, N3_PRESENT_SVC, 2);  // the lowest version with what is used here (trace, frame observers)
}
int64_t Frames() {
    const N3PresentApi* p = PresentTool();
    return p && p->hdr.version >= 3 ? p->frames() : 0;
}
const N3PsoApi* PsoTool() {
    static const N3PsoApi* volatile s = nullptr;
    return Svc(s, N3_PSO_SVC, N3_PSO_VERSION);
}

bool HaveFeed() {
    const N3ProbeApi* p = ProbeTool();
    return p && p->feed() != nullptr;
}
const N3ProbeFeed& Feed() {
    const N3ProbeApi* p = ProbeTool();
    const N3ProbeFeed* f = p ? p->feed() : nullptr;
    return f ? *f : kEmpty;
}

bool KickLimit(int32_t& stock, int32_t& divisor) {
    const N3ProbeFeed& f = Feed();
    return N3_SVC_HAS(&f, N3ProbeFeed, kick_limit) && f.kick_limit && f.kick_limit(&stock, &divisor) != 0;
}
bool FrameStamps(N3PbStamps& out) {
    const N3ProbeFeed& f = Feed();
    return N3_SVC_HAS(&f, N3ProbeFeed, frame_stamps) && f.frame_stamps && f.frame_stamps(&out) != 0 && out.ring && out.next;
}

namespace {
// f(part) for every mod that has something to say, in load order, until it returns true
template <class F>
bool AnyPart(F f) {
    const N3ProbeApi* p = ProbeTool();
    if (!N3_SVC_HAS(p, N3ProbeApi, part)) return false;
    for (int i = 0;; ++i) {
        const N3ProbePart* m = p->part(i);
        if (!m) return false;
        if (f(*m)) return true;
    }
}
}  // namespace
bool LoaderQueues(int act[2], int pend[2]) {
    return AnyPart([&](const N3ProbePart& m) { return m.loader_queues && m.loader_queues(act, pend) != 0; });
}
int InflatesNow() {
    int n = -1;
    AnyPart([&](const N3ProbePart& m) { return m.inflates_now && (n = m.inflates_now()) >= 0; });
    return n < 0 ? -1 : n;
}

bool MenuOpen() {
    static const N3MenuStateApi* volatile s = nullptr;
    const N3MenuStateApi* m = Svc(s, N3_MENUSTATE_SVC, 1);
    return m && m->menu_open && m->menu_open() != 0;
}
int OtherSettings(SettingsFn* out, int cap) {
    int n = 0;
    AnyPart([&](const N3ProbePart& m) {
        if (m.settings && n < cap) out[n++] = m.settings;
        return n >= cap;
    });
    return n;
}
const char* HoldGameState() { return N3GameStateStart("Diagnostics"); }
int GamePauseReason() {
    if (const N3GameStateApi* g = N3GameStateGet("Diagnostics")) {
        N3GameState s = {};
        s.size = sizeof s;
        const int have = g->get(&s), r = N3GmReason(&s, have, g->stop_flags());
        if (r >= 0) return r;
    }
    const auto f = Feed().game_pause;
    return f ? f() : 0;
}
bool ReportWindowHeld() {
    const auto f = Feed().report_window_held;
    return f && f() != 0;
}

bool PsoTracking() {
    const N3PsoApi* p = PsoTool();
    return p && p->tracking() != 0;
}
uint32_t PsoSetId(const void* pso) {
    const N3PsoApi* p = PsoTool();
    return p ? p->set_id(pso) : 0;
}
int DescribeSet(uint32_t id, char* buf, size_t n) {
    const N3PsoApi* p = PsoTool();
    if (p) return p->describe_set(id, buf, n);
    if (buf && n) buf[0] = 0;
    return 0;
}

}  // namespace dg
