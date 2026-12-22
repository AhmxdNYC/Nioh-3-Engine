// latency.cpp - see ../shared/ef/latency.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <vector>

#include "../Nioh3EngineFix/src/patcher.h"
#include "../shared/ef/latency.h"
#include "../shared/pattern_skip.h"

extern "C" {
extern uint32_t lat_ik, lat_ts, lat_iklatch;
extern uint64_t lat_cap, lat_qpcNow, lat_inputKick, lat_padWait1, lat_padWaitN, lat_padEvent, lat_latMarker, lat_iatSetEvent;
extern uint64_t lat_lastkick, lat_agesum, lat_agecnt, lat_agemax, lat_timeouts, lat_ringidx, lat_kstock, lat_kik;
extern uint8_t lat_ring[];
}

namespace latency {

Settings set;
volatile LONG g_tsInDispUs = -1;

namespace {
using patcher::Item;
void (*Log)(const char* fmt, ...) = nullptr;
bool s_ikDone = false, s_tsDone = false;
uint64_t ikAgeSum = 0, ikAgeCnt = 0, ikTo = 0, ikKs = 0, ikKi = 0;  // counts at the last IK line

void LoadIk(const ef::LoadCtx& c) {
    set.ik = c.num(L"Patches", L"IK", set.ik);
    set.ikCapMs = std::clamp(c.num(L"Tuning", L"IK_PadWaitCapMs", set.ikCapMs), 0, 8);
    if (!c.controllerFeatures) set.ik = 0;  // human 2026-12-13: the game reads its pads at the stock time, on stock code
}
void LoadTs(const ef::LoadCtx& c) {
    set.ts = c.num(L"Patches", L"TS", set.ts);
    if (!set.ts && c.controllerFeatures && c.padLatency(c.iniPath)) set.ts = 1, set.tsForPad = true;  // PadLatency reads the TS ring (C/L/W/P); measurement only
}

// ---- TS: per-stage medians from the probe ring (patcher\latency_live.fsx `stats`). Ids: 1 K pad kick, 2 C pad
// consumed, 3 W render begin, 4 B after the waitable wait, 5 P present hand-off, 6 L limiter exit.
// Input -> display on vkd3d = B(n+1) - K(n): with the latency-1 waitable, B of the next render frame is released when
// frame n was presented (vkWaitForPresentKHR). Add half a refresh for mid-screen. Menu shows it (g_tsInDispUs).
void TsAnalyse(bool logIt, double freq) {
    const uint64_t idx = lat_ringidx;
    const uint64_t n = std::min<uint64_t>(idx, 4096);
    struct Ev {
        int64_t q;
        int t;
    };
    std::vector<Ev> ev;
    ev.reserve((size_t)n);
    const volatile int64_t* ring = reinterpret_cast<const volatile int64_t*>(lat_ring);
    for (uint64_t k = idx - n; k < idx; ++k) {
        const size_t s = (size_t)(k & 4095) * 2;
        const int64_t q = ring[s];
        const int t = (int)(ring[s + 1] & 0xFF);
        if (q > 0 && t >= 1 && t <= 6) ev.push_back({q, t});
    }
    std::sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.q < b.q; });
    std::vector<int64_t> T[7];
    for (const Ev& e : ev) T[e.t].push_back(e.q);
    auto next = [&](int t, int64_t from) -> int64_t {
        if (from < 0) return -1;
        auto it = std::upper_bound(T[t].begin(), T[t].end(), from);
        return it == T[t].end() ? -1 : *it;
    };
    auto prev = [&](int t, int64_t before) -> int64_t {
        auto it = std::lower_bound(T[t].begin(), T[t].end(), before);
        return it == T[t].begin() ? -1 : *(it - 1);
    };
    const double toMs = 1000.0 / freq;
    auto med = [](std::vector<double>& v) -> double {
        if (v.empty()) return -1;
        std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
        return v[v.size() / 2];
    };
    auto gaps = [&](int a, int b) {
        std::vector<double> v;
        for (int64_t q : T[a]) {
            const int64_t q2 = next(b, q);
            if (q2 >= 0) v.push_back((double)(q2 - q) * toMs);
        }
        return v;
    };
    auto diffs = [&](int t) {
        std::vector<double> v;
        for (size_t i = 1; i < T[t].size(); ++i) v.push_back((double)(T[t][i] - T[t][i - 1]) * toMs);
        return v;
    };
    std::vector<double> kc, kp, k2b;
    for (int64_t c : T[2]) {
        const int64_t k = prev(1, c);
        if (k < 0) continue;
        kc.push_back((double)(c - k) * toMs);
        const int64_t l = next(6, c), w = next(3, l), p = next(5, w), b2 = next(4, p);
        if (p >= 0) kp.push_back((double)(p - k) * toMs);
        if (b2 >= 0) k2b.push_back((double)(b2 - k) * toMs);
    }
    std::vector<double> cl = gaps(2, 6), lw = gaps(6, 3), wb = gaps(3, 4), bp = gaps(4, 5), cc = diffs(2), pp = diffs(5);
    const double mK2b = med(k2b);
    InterlockedExchange(&g_tsInDispUs, mK2b >= 0 ? (LONG)(mK2b * 1000.0) : -1);
    if (!logIt) return;
    const double mKc = med(kc), mCl = med(cl), mLw = med(lw), mWb = med(wb), mBp = med(bp), mCc = med(cc), mPp = med(pp), mKp = med(kp);
    Log("stats latency (TS medians over the last %zu probes, ms): K->C input age %.2f | C->L update+limiter %.2f | L->W %.2f | "
        "W->B waitable wait %.2f | B->P render %.2f | C->C logic frame %.2f | P->P present %.2f | K->P sample->present %.2f | "
        "input->display B(n+1)-K(n) %.2f (+ half a refresh for mid-screen; vkd3d latency-1 semantics)",
        ev.size(), mKc, mCl, mLw, mWb, mBp, mCc, mPp, mKp, mK2b);
}

// ---- input latency (notes\input-latency.md): IK late input kick (sites K 5AB6CF + C 5ACAAA) and TS timestamp
// probes (L/W/B/P; K and C stamp too). The K/C caves are installed for either key; with IK off they behave stock.
void InstallIk(const ef::InstallCtx& c) {
    Log = c.log;
    s_ikDone = c.on("IK", [&]() {
        Item* k = c.item("IK");
        Item* cc = c.item("IKc");
        const uintptr_t kick = ef::Callee(k->addr), wait1 = ef::Callee(cc->addr);
        if (kick != k->expect || wait1 != cc->expect) {
            PSkip_Off("EngineFix", "IK", set.ik ? "IK" : "TS");  // #163749
            return false;
        }
        uint8_t* w = reinterpret_cast<uint8_t*>(wait1);  // 86C018: lea rcx,[padStageEvent] @+17h; call KtglEventWaitFor @+1Eh
        const uintptr_t ev = (uintptr_t)(w + 0x1E + *(int32_t*)(w + 0x1A));
        const uintptr_t waitN = ef::Callee(w + 0x1E);
        if (!c.inModule(ev) || !c.inModule(waitN)) {
            Log("IK: pad-stage event / wait function out of the module");
            PSkip_Off("EngineFix", "IK", set.ik ? "IK" : "TS");  // #163749
            return false;
        }
        lat_inputKick = kick;
        lat_padWait1 = wait1;
        lat_padEvent = ev;
        lat_padWaitN = waitN;
        if (!c.gameAddr(0x205530, lat_qpcNow, "IK", set.ik ? "IK" : "TS")) return false;  // QpcNow (deps-checked)
        lat_cap = (uint64_t)set.ikCapMs;
        lat_ik = set.ik ? 1u : 0u;
        return true;
    });
}
void InstallTs(const ef::InstallCtx& c) {
    if (set.ts && !s_ikDone) Log("TS: needs the IK sites (the K/C stamps) - skipped");
    if (s_ikDone)
        s_tsDone = c.on("TS", [&]() {
            Item* b = c.item("TSb");
            Item* p = c.item("TSp");
            const uintptr_t marker = ef::Callee(b->addr);
            if (marker != b->expect) { PSkip_Off("EngineFix", "TS", "TS"); return false; }  // #163749
            uint8_t* slot = p->addr + 6 + *(int32_t*)(p->addr + 2);  // FF 15 disp32 -> SetEvent IAT slot
            if (!c.inModule((uintptr_t)slot) || !*(void**)slot) {
                Log("TS: SetEvent IAT slot looks wrong");
                PSkip_Off("EngineFix", "TS", "TS");  // #163749
                return false;
            }
            lat_latMarker = marker;
            lat_iatSetEvent = (uint64_t)(uintptr_t)slot;
            lat_ts = 1;
            return true;
        });
    if (s_ikDone) Log("IK: input kick %s (pad-stage wait cap %d ms)%s%s", set.ik ? "at the logic-frame start" : "stock (switch off)",
                      set.ikCapMs, s_tsDone ? "; TS probes on" : "", s_tsDone && set.tsForPad ? " (for [Debug] PadLatency)" : "");
}

// one tick for both: the TS medians are logged before the IK line
void Tick(unsigned sec) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    if (s_tsDone && sec % 2 == 0) TsAnalyse(sec % 30 == 0, (double)f.QuadPart);
    if (s_ikDone && sec % 30 == 0) {
        const uint64_t s = lat_agesum - ikAgeSum, n = lat_agecnt - ikAgeCnt;
        Log("stats latency: IK %s, kicks/s at frame end %llu / at frame start %llu, input age K->C mean %.2f ms "
            "(max since start %.2f ms), pad-stage wait timeouts %llu",
            lat_ik ? "ON" : "off", (unsigned long long)((lat_kstock - ikKs) / 30), (unsigned long long)((lat_kik - ikKi) / 30),
            n ? (double)s * 1000.0 / (double)f.QuadPart / (double)n : 0.0, (double)lat_agemax * 1000.0 / (double)f.QuadPart,
            (unsigned long long)(lat_timeouts - ikTo));
        ikAgeSum = lat_agesum; ikAgeCnt = lat_agecnt; ikTo = lat_timeouts; ikKs = lat_kstock; ikKi = lat_kik;
    }
}

const ef::SwitchRow kIkRow = {"IK", &set.ik, &s_ikDone, reinterpret_cast<volatile uint32_t*>(&lat_ik)};
const ef::SwitchRow kTsRow = {"TS", &set.ts, &s_tsDone, reinterpret_cast<volatile uint32_t*>(&lat_ts)};
}  // namespace

bool TsInstalled() { return s_tsDone; }
void StatsBegin() { ikAgeSum = lat_agesum; ikAgeCnt = lat_agecnt; ikTo = lat_timeouts; ikKs = lat_kstock; ikKi = lat_kik; }

const ef::Feature kIK = {"IK", &LoadIk, &InstallIk, nullptr, nullptr, nullptr, &kIkRow, 1};
const ef::Feature kTS = {"TS", &LoadTs, &InstallTs, &Tick, nullptr, nullptr, &kTsRow, 1};

}  // namespace latency
