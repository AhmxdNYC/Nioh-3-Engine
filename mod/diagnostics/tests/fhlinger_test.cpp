// fhlinger_test.cpp - FileLinger bookkeeping (perf/fhlinger_calc.h) on a simulated game, no game needed. #299.
// The simulation is the game's archive entry as read from 3.00.01 / 3.00.02 (Acquire +8A07C, Release +899CC, close +85EDA0,
// cap check +5CAAF8, RefRelease +899A0 -> Unregister +389884): open++ at a fresh open (refused above the cap), open-- only in
// close; refcount 0 unregisters the entry and it is later destroyed or rebuilt (handle field zeroed), never closed.
// Replay: the 2.0.23 logic (copied below as OldLinger) leaks a slot for every entry that dies while it lingers until the
// game's cap refuses loads; the new logic keeps the open count bounded. With the DLC2 dumps present, the RefRelease byte
// template (rvas.json 0x493024) must be unique on both and be vtable slot +8 next to Acquire (+10h).
#include "../fhlinger_calc.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#define CHECK(c)                                               \
    do {                                                       \
        if (!(c)) {                                            \
            printf("FAIL line %d: %s\n", __LINE__, #c);        \
            exit(1);                                           \
        }                                                      \
    } while (0)

// ---- simulated game ----
struct SimEntry {
    uintptr_t vt = 0;  // 0 = destroyed
    uintptr_t handle = 0;
    int users = 0, refs = 0, spin = 0;
};
struct Sim {
    static constexpr uintptr_t kVt = 0x1000;
    int open = 0, cap = 64, failed = 0;
    uintptr_t nextHandle = 0x100;
    std::vector<SimEntry> e;  // entry id = index + 1 (uintptr_t), owner = 1
    explicit Sim(int n) : e(n) {}
    SimEntry& E(uintptr_t id) { return e[id - 1]; }
    // Env
    bool IsEntry(uintptr_t id) { return id && id <= e.size() && E(id).vt == kVt; }
    uintptr_t Owner(uintptr_t) { return 1; }
    uintptr_t Handle(uintptr_t id) { return E(id).handle; }
    int Users(uintptr_t id) { return E(id).users; }
    int Open(uintptr_t) { return open; }
    int Cap(uintptr_t) { return cap; }
    bool TryLock(uintptr_t id) {
        if (E(id).spin) return false;
        E(id).spin = 1;
        return true;
    }
    void Lock(uintptr_t id) { CHECK(TryLock(id)); }  // single thread: never contended in the sim
    void Unlock(uintptr_t id) { E(id).spin = 0; }
    void Close(uintptr_t id) {  // the game's close: handle -> 0, open--
        if (!E(id).handle) return;
        E(id).handle = 0;
        --open;
    }
    void LockRing() {}
    void UnlockRing() {}
    // game: constructor zeroes the handle field (5CBB22 / 5CBC74)
    void Construct(uintptr_t id) {
        SimEntry& s = E(id);
        s = SimEntry{};
        s.vt = kVt;
        s.refs = 1;
    }
};

// The 2.0.23 fhlinger.cpp logic, verbatim apart from the Env calls (ring of 64, Push drops when full, EvictOne drops dead /
// rebuilt entries, nothing at refcount 0).
struct OldLinger {
    Sim* env;
    int g_max = 32, g_free = 24;
    static constexpr int kRing = 64;
    uintptr_t g_ring[kRing] = {};
    int g_head = 0, g_count = 0;
    void Push(uintptr_t e) {
        for (int i = 0; i < g_count; ++i) {
            if (g_ring[(g_head + i) % kRing] != e) continue;
            for (int j = i; j + 1 < g_count; ++j) g_ring[(g_head + j) % kRing] = g_ring[(g_head + j + 1) % kRing];
            --g_count;
            break;
        }
        if (g_count < kRing) {
            g_ring[(g_head + g_count) % kRing] = e;
            ++g_count;
        }
    }
    uintptr_t PopOldest() {
        if (!g_count) return 0;
        const uintptr_t e = g_ring[g_head];
        g_head = (g_head + 1) % kRing;
        --g_count;
        return e;
    }
    bool EvictOne(uintptr_t self) {
        for (int tries = g_count; tries > 0; --tries) {
            const uintptr_t e = PopOldest();
            if (!e) return false;
            if (e == self || !env->IsEntry(e)) continue;
            if (!env->TryLock(e)) {
                Push(e);
                continue;
            }
            bool closed = false;
            if (env->Users(e) == 0 && env->Handle(e) != 0) {
                env->Close(e);
                closed = true;
            }
            env->Unlock(e);
            if (closed) return true;
        }
        return false;
    }
    void OnLastRelease(uintptr_t e) {
        if (!env->IsEntry(e) || env->Handle(e) == 0) {
            env->Close(e);
            return;
        }
        const int cap = env->Cap(1);
        if (cap <= g_free) {
            env->Close(e);
            return;
        }
        for (int i = 0; i < 2 && (g_count >= g_max || env->Open(1) > cap - g_free); ++i)
            if (!EvictOne(e)) break;
        if (g_count >= g_max || env->Open(1) > cap - g_free) {
            env->Close(e);
            return;
        }
        Push(e);
    }
    void BeforeAcquire(uintptr_t e) {
        if (!env->IsEntry(e) || env->Handle(e) != 0) return;
        const int cap = env->Cap(1);
        for (int i = 0; i < 4 && cap > 0 && env->Open(1) >= cap - 2; ++i)
            if (!EvictOne(0)) break;
    }
    void OnRefZero(uintptr_t) {}
};

// The game's paths with the hooks in place (Acquire through AcquireWrap, Release's close through OnLastRelease, vt+8 through
// RefReleaseWrap).
template <class L>
struct Game {
    Sim& s;
    L& l;
    bool Acquire(uintptr_t id) {
        l.BeforeAcquire(id);
        SimEntry& x = s.E(id);
        CHECK(s.TryLock(id));
        if (!x.handle) {
            if (s.open + 1 > s.cap) {  // 5CAAF8: open++, over the cap -> undo, refuse
                s.Unlock(id);
                ++s.failed;
                return false;
            }
            ++s.open;
            x.handle = s.nextHandle++;
        }
        ++x.users;
        s.Unlock(id);
        return true;
    }
    void Release(uintptr_t id) {
        SimEntry& x = s.E(id);
        CHECK(s.TryLock(id));
        if (--x.users == 0) l.OnLastRelease(id);
        s.Unlock(id);
    }
    void RefRelease(uintptr_t id) {
        if (--s.E(id).refs == 0) {
            l.OnRefZero(id);
            // Unregister: the entry is gone from the owner's maps; later destroyed (vt cleared) or rebuilt (handle zeroed)
        }
    }
};

// One session: `files` archive entries are opened, read and released over and over (fast travel / loading screens); every
// `churn`-th use the entry's last reference goes away right after its release and the entry is destroyed or rebuilt.
template <class L>
int Replay(L& l, Sim& s, int rounds, bool rebuild, int* peakOut) {
    Game<L> g{s, l};
    const int files = (int)s.e.size();
    for (int id = 1; id <= files; ++id) s.Construct(id);
    int peak = 0;
    unsigned rng = 12345;
    std::vector<uintptr_t> held;  // the game's working set: 20 files read at once while playing, 40 during a loading screen

    auto drop = [&](uintptr_t id) {
        g.Release(id);
        rng = rng * 1103515245u + 12345u;
        if (s.E(id).users == 0 && (rng >> 4) % 7 == 0) {  // last reference gone: unregistered, then rebuilt or destroyed
            g.RefRelease(id);
            if (rebuild) s.Construct(id);
            else s.E(id).vt = 0;
        }
    };
    for (int r = 0; r < rounds; ++r) {
        rng = rng * 1103515245u + 12345u;
        const uintptr_t id = 1 + (rng >> 8) % files;
        if (!s.IsEntry(id)) s.Construct(id);  // the file's entry was destroyed: the game makes a new one when it is needed
        if (g.Acquire(id)) {
            held.push_back(id);
            if (s.open > peak) peak = s.open;
        }
        const size_t kHeld = (r % 5000) < 600 ? 40 : 20;  // a loading screen (fast travel) every 5000 rounds
        while (held.size() > kHeld) {
            drop(held.front());
            held.erase(held.begin());
        }
    }
    for (uintptr_t id : held) drop(id);
    if (peakOut) *peakOut = peak;
    return s.open;
}

// ---- dumps ----
static std::vector<uint8_t> Load(const char* path) {
    std::vector<uint8_t> d;
    FILE* f = fopen(path, "rb");
    if (!f) return d;
    fseek(f, 0, SEEK_END);
    d.resize((size_t)ftell(f));
    fseek(f, 0, SEEK_SET);
    if (fread(d.data(), 1, d.size(), f) != d.size()) d.clear();
    fclose(f);
    return d;
}
static std::vector<size_t> Find(const std::vector<uint8_t>& d, const char* pat) {
    std::vector<int> p;
    for (const char* c = pat; *c;) {
        while (*c == ' ') ++c;
        if (!*c) break;
        if (c[0] == '?') p.push_back(-1), c += 2;
        else p.push_back((int)strtol(std::string(c, 2).c_str(), nullptr, 16)), c += 2;
    }
    std::vector<size_t> hits;
    for (size_t i = 0; i + p.size() <= d.size(); ++i) {
        size_t k = 0;
        while (k < p.size() && (p[k] < 0 || d[i + k] == p[k])) ++k;
        if (k == p.size()) hits.push_back(i);
    }
    return hits;
}
static void CheckDump(const char* path) {
    const std::vector<uint8_t> d = Load(path);
    if (d.empty()) {
        printf("fhlinger_test: %s not found - RefRelease dump check skipped\n", path);
        return;
    }
    const char* kRefRel =
        "40 53 48 83 EC 20 83 CB FF F0 0F C1 59 28 83 EB 01 74 08 8B C3 48 83 C4 20 5B C3 48 8B D1 48 8B 49 08 E8 ?? ?? ?? ?? EB EA";
    const char* kAcq = "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 41 54 41 56 41 57 48 83 EC 40 48 8B 05";
    const std::vector<size_t> rr = Find(d, kRefRel), aq = Find(d, kAcq);
    CHECK(rr.size() == 1 && aq.size() == 1);
    uint32_t pe = 0;
    memcpy(&pe, &d[0x3C], 4);
    uint64_t ib = 0;
    memcpy(&ib, &d[pe + 24 + 24], 8);
    // the one pointer to Acquire is vtable +10h; +08h must be RefRelease, and no other pointer to RefRelease exists
    int acqPtrs = 0, rrPtrs = 0;
    size_t vt = 0;
    for (size_t i = 0; i + 8 <= d.size(); i += 8) {
        uint64_t q;
        memcpy(&q, &d[i], 8);
        if (q == ib + aq[0]) ++acqPtrs, vt = i - 0x10;
        if (q == ib + rr[0]) ++rrPtrs;
    }
    CHECK(acqPtrs == 1 && rrPtrs == 1);
    uint64_t slot8 = 0;
    memcpy(&slot8, &d[vt + 8], 8);
    CHECK(slot8 == ib + rr[0]);
    printf("fhlinger_test: %s RefRelease +%zX (vtable +%zX slot 8), unique\n", path, rr[0], vt);
}

int main() {
    using namespace fhlcalc;
    // ring
    {
        Ring<4> r;
        CHECK(r.PushBack(1) && r.PushBack(2) && r.PushBack(3) && r.PushBack(4) && !r.PushBack(5) && r.Full());
        CHECK(r.Remove(2) && !r.Remove(2) && r.Count() == 3 && r.PopOldest() == 1 && r.PushBack(6) && r.PushBack(7));
        CHECK(r.PopOldest() == 3 && r.PopOldest() == 4 && r.PopOldest() == 6 && r.PopOldest() == 7 && r.PopOldest() == 0);
    }
    // clamps and thresholds
    CHECK(ClampMax(0, 64) == 1 && ClampMax(99, 64) == 60 && ClampMax(32, 64) == 32);
    CHECK(ClampFree(0) == kValve + 4 && ClampFree(24) == 24);
    CHECK(RoomToKeep(0, 32, 40, 64, 24) && !RoomToKeep(0, 32, 41, 64, 24) && !RoomToKeep(32, 32, 10, 64, 24) &&
          !RoomToKeep(0, 32, 0, 24, 24));
    CHECK(!ValveNeeded(59, 64) && ValveNeeded(60, 64) && ValveNeeded(64, 64) && !ValveNeeded(0, 0));

    // refcount 0 while lingering: closed (slot back), out of the ring
    {
        Sim s(4);
        Linger<Sim, 64> l;
        l.env = &s;
        Game<Linger<Sim, 64>> g{s, l};
        for (int id = 1; id <= 4; ++id) s.Construct(id);
        CHECK(g.Acquire(1) && s.open == 1);
        g.Release(1);
        CHECK(s.open == 1 && l.Count() == 1 && l.st.kept == 1);  // lingering
        g.RefRelease(1);
        CHECK(s.open == 0 && l.Count() == 0 && l.st.refZero == 1 && l.st.refZeroUnlisted == 0);
        // refcount 0 with the handle in use (users > 0): not touched
        CHECK(g.Acquire(2));
        s.E(2).refs = 1;
        g.RefRelease(2);
        CHECK(s.open == 1 && s.E(2).handle != 0 && l.st.refZero == 1);
        g.Release(2);
    }
    // ring full: closed at once, never dropped (ring of 4, FileLingerMax above it)
    {
        Sim s(8);
        Linger<Sim, 4> l;
        l.env = &s;
        l.maxLinger = 60;
        Game<Linger<Sim, 4>> g{s, l};
        for (int id = 1; id <= 8; ++id) s.Construct(id);
        for (int id = 1; id <= 8; ++id) {
            CHECK(g.Acquire(id));
            g.Release(id);
        }
        CHECK(l.Count() == 4 && s.open == 4 && l.st.closedFull == 4 && l.st.closedNow == 4);
        for (int id = 1; id <= 8; ++id) g.RefRelease(id);
        CHECK(s.open == 0 && l.Count() == 0);
    }
    // valve: the game's own handles fill the slots; a fresh open within kValve of the cap closes lingering ones first
    {
        Sim s(64);
        Linger<Sim, 64> l;
        l.env = &s;
        Game<Linger<Sim, 64>> g{s, l};
        for (int id = 1; id <= 64; ++id) s.Construct(id);
        for (int id = 1; id <= 20; ++id) {
            CHECK(g.Acquire(id));
            g.Release(id);
        }
        CHECK(l.Count() == 20 && s.open == 20);
        for (int id = 21; id <= 62; ++id) CHECK(g.Acquire(id));  // held by the game (42): lingering ones closed as needed
        CHECK(s.failed == 0 && l.st.valveTrips == 2 && l.st.valveClosed == 2 && s.open == s.cap - kValve && l.Count() == 18);
        CHECK(l.st.peak.load() == s.cap - kValve);
        for (int id = 63; id <= 64; ++id) CHECK(g.Acquire(id));  // the game's own handles may still use every slot
        CHECK(s.failed == 0 && s.open == s.cap - kValve && l.Count() == 16);
    }

    // ---- #299 replay: entries die while lingering ----
    for (int rebuild = 0; rebuild < 2; ++rebuild) {
        Sim so(200);
        OldLinger ol{&so};
        int peakOld = 0;
        const int openOld = Replay(ol, so, 200000, rebuild != 0, &peakOld);
        // the game itself holds nothing open at the end of a round: every open slot left is a leaked lingering handle
        int lingerOld = 0;  // live entries holding a handle (the game holds none between rounds: all lingering)
        for (uintptr_t id = 1; id <= so.e.size(); ++id) lingerOld += so.IsEntry(id) && so.E(id).handle != 0;
        printf("fhlinger_test: old logic (%s): open %d at the end (%d lingering, %d leaked), peak %d, refused opens %d\n",
               rebuild ? "rebuilt entries" : "destroyed entries", openOld, lingerOld, openOld - lingerOld, peakOld, so.failed);
        CHECK(openOld - lingerOld >= 20);  // slots whose handle nobody holds any more: gone for the session
        CHECK(so.failed > 0);              // ... until the game's own cap refuses loads

        Sim sn(200);
        Linger<Sim, 64> nl;
        nl.env = &sn;
        int peakNew = 0;
        const int openNew = Replay(nl, sn, 200000, rebuild != 0, &peakNew);
        int lingerNew = 0;
        for (uintptr_t id = 1; id <= sn.e.size(); ++id) lingerNew += sn.IsEntry(id) && sn.E(id).handle != 0;
        printf("fhlinger_test: new logic (%s): open %d at the end (%d lingering), peak %d, refused opens %d, closed at refcount 0 "
               "%llu, lost %llu\n",
               rebuild ? "rebuilt entries" : "destroyed entries", openNew, nl.Count(), peakNew, sn.failed,
               (unsigned long long)nl.st.refZero.load(), (unsigned long long)nl.st.lost.load());
        CHECK(openNew == lingerNew && lingerNew == nl.Count());  // every open slot is a handle in the ring: none leaked
        CHECK(sn.failed == 0 && peakNew <= sn.cap - kValve && nl.st.lost == 0 && nl.st.refZero > 0);
        // end of session: every entry's last reference goes -> open count back to 0
        Game<Linger<Sim, 64>> g{sn, nl};
        for (uintptr_t id = 1; id <= sn.e.size(); ++id)
            if (sn.IsEntry(id) && sn.E(id).refs > 0) {
                sn.E(id).refs = 1;
                g.RefRelease(id);
            }
        CHECK(sn.open == 0 && nl.Count() == 0);
    }

    CheckDump("D:/nioh3-re/exe-dlc2-day1/Nioh3.dump.exe");
    CheckDump("D:/nioh3-re/exe-dlc2-30002/Nioh3.dump.exe");
    CheckDump("D:/nioh3-re/exe-dlc3-30101/Nioh3.dump.exe");
    printf("fhlinger_test: all passed\n");
    return 0;
}
