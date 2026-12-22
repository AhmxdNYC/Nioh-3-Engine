// stall_calc.h - STALL lines: what the process does during a no-frame stretch (GH #291). Pure logic, no Windows calls:
// tests/stall_test.cpp runs it; heartbeat.cpp (its 1 s thread) feeds it.
//
// Report #291 (2.0.18 on 3.00.01): a 240 s stretch without one game frame right after boot ("freeze #5 t 261.1 s 240198 ms
// loading: process 1.78 cores, read 853 MB in 132997 ops, page faults 348333, threads -"). The freeze record is written when
// the next frame arrives and carries only totals; nothing said what the threads were doing meanwhile. Now, while no frame has
// been presented for kFirstMs (once a first frame was seen: heartbeat.cpp passes frameKnown only then), the heartbeat thread
// logs three
// STALL: lines every kEveryMs (at most kMaxLines rounds per stretch) and one when frames resume:
//   STALL: #n no game frame for 30 s (...) | load: pause / loader queues / inflates / PSO boot list | io + faults | cpu
//   STALL: #n threads N: run a ready b wait c (top wait reasons)
//   STALL: #n busiest: name(tid) 95% Running, name(tid) 3% Wait:WrPageIn, ... + the loader / game threads
// Each line stays under the report's 300-char key-line cut.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace stall {

constexpr int kFirstMs = 30000;
constexpr int kEveryMs = 30000;
constexpr int kMaxLines = 10;  // rounds per stretch (5 min); the end line always comes
constexpr int kNameLen = 24;

// 0 = nothing, 1 = a stretch reached kFirstMs, 2 = still no frame (another round), 3 = frames resumed after a logged stretch
struct Watch {
    bool on = false;
    int rounds = 0;
    int lastAt = 0;   // age at the last round
    int maxAge = 0;   // longest age seen in this stretch
    int Tick(bool frameKnown, int frameAgeMs, uint32_t upMs) {
        const int age = frameKnown ? frameAgeMs : (upMs > 2000000000u ? 2000000000 : (int)upMs);
        if (age >= kFirstMs) {
            if (age > maxAge) maxAge = age;
            if (!on) {
                on = true;
                rounds = 1;
                lastAt = age;
                return 1;
            }
            if (age < lastAt) {  // a frame came between two ticks and a new stretch already passed kFirstMs: same stretch
                lastAt = age;
                return 0;
            }
            if (age - lastAt >= kEveryMs && rounds < kMaxLines) {
                ++rounds;
                lastAt = age;
                return 2;
            }
            return 0;
        }
        if (on) {
            on = false;
            return 3;
        }
        maxAge = 0;
        return 0;
    }
};

// GH #299: a loading screen that runs long WITH frames still flowing (930 s in the report) never reached Watch (it needs 30 s
// without a frame). LoadWatch fires on the level-load window itself (GameMain+58A / DLC2 +592h, the LOADTIME flag in
// Diagnostics' assetlog.cpp, else LoadCount): the same STALL samples at kLoadFirstMs, then every kLoadEveryMs, at most kLoadMaxRounds per load, and one end
// event when a load that got rounds is over. The lines carry the load number (the LOADTIME table's #).
constexpr int kLoadFirstMs = 60000;
constexpr int kLoadEveryMs = 30000;
constexpr int kLoadMaxRounds = 10;

// Tick(load #, ms since that load began): load 0 = no load running. 0 nothing, 1 first round, 2 another round, 3 a load with
// rounds ended (or a new load began: the old one's end comes first; the new one starts counting from its own age).
struct LoadWatch {
    uint32_t load = 0;   // the load with rounds (0 = none)
    int rounds = 0;
    int lastAt = 0;      // load age at the last round
    int maxAge = 0;      // that load's age at the last tick
    uint32_t endedLoad = 0;
    int endedRounds = 0, endedAge = 0;  // what an event 3 refers to
    int Tick(uint32_t loadNo, int ageMs) {
        if (load && loadNo != load) {  // the load with rounds is over
            endedLoad = load;
            endedRounds = rounds;
            endedAge = maxAge;
            load = 0;
            rounds = 0;
            return 3;
        }
        if (!loadNo) return 0;
        if (load) {
            if (ageMs > maxAge) maxAge = ageMs;
            if (ageMs - lastAt >= kLoadEveryMs && rounds < kLoadMaxRounds) {
                ++rounds;
                lastAt = ageMs;
                return 2;
            }
            return 0;
        }
        if (ageMs >= kLoadFirstMs) {
            load = loadNo;
            rounds = 1;
            lastAt = ageMs;
            maxAge = ageMs;
            return 1;
        }
        return 0;
    }
};

// The level loads as this tool sees them (once a second, "the game is loading" from the Game State tool): for when Diagnostics,
// which times them to 50 ms, is off or not installed. number 0 = no load running.
struct LoadCount {
    uint32_t n = 0;
    uint64_t since = 0;
    bool on = false;
    void Tick(bool loading, uint64_t nowMs, uint32_t& number, uint32_t& ageMs) {
        if (loading && !on) ++n, since = nowMs;
        on = loading;
        number = on ? n : 0;
        ageMs = on ? (uint32_t)(nowMs - since) : 0;
    }
};

// KTHREAD_STATE / KWAIT_REASON (SYSTEM_THREAD_INFORMATION.ThreadState / WaitReason)
inline const char* StateName(int s) {
    static const char* const n[] = {"Init", "Ready", "Running", "Standby", "Terminated", "Wait", "Transition", "DeferredReady",
                                    "GateWait", "WaitSwap"};
    return s >= 0 && s < (int)(sizeof n / sizeof n[0]) ? n[s] : "?";
}
inline const char* WaitName(int w) {
    static const char* const n[] = {"Executive", "FreePage", "PageIn", "PoolAlloc", "Delay", "Suspended", "UserRequest",
                                    "WrExecutive", "WrFreePage", "WrPageIn", "WrPoolAlloc", "WrDelay", "WrSuspended",
                                    "WrUserRequest", "WrEventPair", "WrQueue", "WrLpcReceive", "WrLpcReply", "WrVirtualMemory",
                                    "WrPageOut", "WrRendezvous", "WrKeyedEvent", "WrTerminated", "WrProcessInSwap",
                                    "WrCpuRateControl", "WrCalloutStack", "WrKernel", "WrResource", "WrPushLock", "WrMutex",
                                    "WrQuantumEnd", "WrDispatchInt", "WrPreempted", "WrYieldExecution", "WrFastMutex",
                                    "WrGuardedMutex", "WrRundown", "WrAlertByThreadId", "WrDeferredPreempt", "WrPhysicalFault"};
    return w >= 0 && w < (int)(sizeof n / sizeof n[0]) ? n[w] : "?";
}

struct Thr {
    unsigned long tid = 0;
    char name[kNameLen] = {};
    float pct = 0;      // % of one core since the previous round (or the last heartbeat second)
    int state = -1;     // -1 = not in the system snapshot
    int wait = -1;
};

// "threads N: run a ready b wait c other d (WrQueue 60, UserRequest 30, ...)" - the kTopWaits most common wait reasons
inline int StateLine(char* out, size_t cap, const Thr* t, int n) {
    if (!out || !cap) return 0;
    int run = 0, ready = 0, wait = 0, other = 0, unknown = 0;
    int reason[64] = {};
    for (int i = 0; i < n; ++i) {
        const int s = t[i].state;
        if (s == 2) ++run;
        else if (s == 1 || s == 3 || s == 7) ++ready;
        else if (s == 5) {
            ++wait;
            if (t[i].wait >= 0 && t[i].wait < 64) ++reason[t[i].wait];
        } else if (s < 0) ++unknown;
        else ++other;
    }
    int k = snprintf(out, cap, "threads %d: run %d ready %d wait %d", n, run, ready, wait);
    if (other && k > 0 && (size_t)k < cap) k += snprintf(out + k, cap - (size_t)k, " other %d", other);
    if (unknown && k > 0 && (size_t)k < cap) k += snprintf(out + k, cap - (size_t)k, " unread %d", unknown);
    bool first = true;
    for (int shown = 0; shown < 6; ++shown) {
        int best = -1;
        for (int r = 0; r < 64; ++r)
            if (reason[r] && (best < 0 || reason[r] > reason[best])) best = r;
        if (best < 0 || k < 0 || (size_t)k >= cap) break;
        k += snprintf(out + k, cap - (size_t)k, "%s%s %d", first ? " (" : ", ", WaitName(best), reason[best]);
        reason[best] = 0;
        first = false;
    }
    if (!first && k > 0 && (size_t)k < cap) k += snprintf(out + k, cap - (size_t)k, ")");
    return k;
}

// A loader / game / device thread worth naming even when idle (its wait reason says where the stall is)
inline bool KeyThread(const char* name) {
    for (const char* k : {"Load", "[App]Game", "Render", "D3D", "Stream", "Archive", "IO"})
        if (strstr(name, k)) return true;
    return false;
}

// "busiest: name(tid) 95% Running, name(tid) 0% Wait:WrPageIn, ..." - the maxBusy busiest, then up to maxKey KeyThread ones,
// while the line fits cap
inline int BusyLine(char* out, size_t cap, const Thr* t, int n, int maxBusy, int maxKey) {
    if (!out || !cap) return 0;
    bool used[512] = {};
    const int lim = n < 512 ? n : 512;
    int k = snprintf(out, cap, "busiest:");
    auto add = [&](int i) {
        char st[32];
        if (t[i].state == 5) snprintf(st, sizeof st, "Wait:%s", WaitName(t[i].wait));
        else snprintf(st, sizeof st, "%s", t[i].state < 0 ? "-" : StateName(t[i].state));
        char one[96];
        const int m = snprintf(one, sizeof one, " %s(%lu) %.0f%% %s,", t[i].name[0] ? t[i].name : "?", t[i].tid, (double)t[i].pct, st);
        if (m <= 0 || k < 0 || (size_t)(k + m) >= cap) return false;
        memcpy(out + k, one, (size_t)m + 1);
        k += m;
        used[i] = true;
        return true;
    };
    for (int r = 0; r < maxBusy; ++r) {
        int best = -1;
        for (int i = 0; i < lim; ++i)
            if (!used[i] && (best < 0 || t[i].pct > t[best].pct)) best = i;
        if (best < 0 || !add(best)) break;
    }
    int keys = 0;
    for (int i = 0; i < lim && keys < maxKey; ++i)
        if (!used[i] && KeyThread(t[i].name)) {
            if (!add(i)) break;
            ++keys;
        }
    if (k > 0 && out[k - 1] == ',') out[--k] = 0;
    return k;
}

}  // namespace stall
