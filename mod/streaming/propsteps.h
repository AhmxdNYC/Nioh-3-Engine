// propsteps.h - which step makes a house or a prop come late: the "PropSteps:" and "PropPlaces:" lines. Log only. No Windows, no game
// address (tests/propsteps_test.cpp runs all of it over a made-up game). proporder.cpp feeds it.
//
// The way of one prop (3.00.01 to 3.01.01), as its object (state +10Dh) and its request (object +20h) show it:
//   start   request +8 is not -1 yet: in the loader's first list (+1D8h / +1E8h), at most 10 started at a time; a start takes no file
//   line    started, +0Ch still 0: in the SECOND list (+1F8h, new ones +208h), until one of the places there (+230h) is free: 10 as well,
//           or what propplaces.h says
//   files   +0Ch = 28h: has a place; the model's files and all it needs are opened, read and unpacked. An open over the cap of 64 files
//           is refused and tried again at the next round
//   finer   +0Ch = 29h: the same for its streamed copy
//   detail  +0Ch = 2Ah: the same for the first detail level's geometry
//   stage   +0Ch = -1, or state 4: loaded; the object update has to see it and the stage has to take it over (state 5 = there)
// A prop is "late" when it was missing for over a second while the view was within 100 m of it and no loading screen was up.
// A wall in between, or standing behind the camera, makes no difference: the game asks for those as well, and so they count here too.
// Cost: Ask() on the game's threads is a few stores into a slot; everything else is a look every 50 ms from our own thread.
#pragma once
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace propsteps {

enum Step : int { kStart, kLine, kFiles, kFiner, kDetail, kStage, kSteps };
inline const char* Name(int s) {
    static const char* const n[kSteps] = {"start", "line", "files", "finer", "detail", "stage"};
    return s >= 0 && s < kSteps ? n[s] : "?";
}
constexpr float kSight = 10000.0f;      // 100 m, game units are cm
constexpr uint32_t kLateMs = 1000;      // missing in sight for longer = late
constexpr uint32_t kGiveUpMs = 120000;  // not followed for longer
constexpr int kSlots = 4096, kMaxPlaces = 64;

// object
constexpr uintptr_t kObjRequest = 0x20, kObjId = 0xD4, kObjState = 0x10D;
// loader: {begin, end} of the places, lengths of the second list and of what is new for it
constexpr uintptr_t kLdPlaces = 0x230, kLdLine = 0x200, kLdLineNew = 0x210;

// Step from the object's state and the request's two stage numbers (+8 low half, +0Ch high half); -1 = a value the game does not use
inline int StepOf(uint8_t state, bool haveRequest, uint64_t stages) {
    if (state == 4) return kStage;
    if (!haveRequest) return -1;
    const int32_t first = (int32_t)(uint32_t)stages, second = (int32_t)(uint32_t)(stages >> 32);
    if (first != -1) return kStart;
    switch (second) {
        case 0: return kLine;
        case 0x28: return kFiles;
        case 0x29: return kFiner;
        case 0x2A: return kDetail;
        case -1: return kStage;
        default: return -1;
    }
}

struct Place {  // where the thing stands; r = half of its size
    float x = 0, y = 0, z = 0, r = 0;
};
inline float Gap(const float eye[3], const Place& p) {
    const float x = p.x - eye[0], y = p.y - eye[1], z = p.z - eye[2];
    const float d = std::sqrt(x * x + y * y + z * z) - p.r;
    return d > 0.0f ? d : 0.0f;
}

struct Window {  // what the lines are made of
    uint32_t ms = 0, loadingMs = 0;
    uint32_t came = 0, late = 0, missing = 0, worstMs = 0;
    float worstGap = 0;
    int worstStep = -1;
    uint64_t lateMs = 0, lateBehindMs = 0, stepMs[kSteps] = {};  // of the late ones, from asking on
    uint32_t loadCame = 0;
    uint64_t loadStepMs[kSteps] = {};  // of those that came while a loading screen was up
    // the places of the second list
    uint32_t fullMs = 0, filesFullMs = 0, bothMs = 0, peakLine = 0, peakPlaces = 0;
    uint64_t placeMs[kSteps] = {}, otherMs = 0, pagesMs = 0;  // while every place is taken: taken by props at which step, by other things

    struct Other {  // what else is in the places: its kind (the class table in the game), places x ms, the longest stay, where it was then
        uint64_t kind = 0, ms = 0, stages = 0;
        uint32_t longestMs = 0;
    };
    static constexpr int kOthers = 16;
    Other others[kOthers];

    bool Late() const { return late || missing; }
};

struct Seen {  // what the caller knows at this look
    uintptr_t loader = 0;
    float eye[3] = {};
    bool loading = false;     // a loading screen is up
    bool filesFull = false;   // the open file limit is reached
    uint32_t pagesToRead = 0;
    int places = 10;          // how many there are now (propplaces::Now)
};

class Tracker {
public:
    // the game's threads; false = no room
    bool Ask(uintptr_t object, uint32_t id, const Place& p, bool isNear, uint32_t now) {
        const uint32_t h = (uint32_t)(object >> 4) * 2654435761u >> 20;
        for (uint32_t i = 0; i < 256; ++i) {
            Slot& s = slot_[(h + i) % kSlots];
            uintptr_t freeSlot = 0;
            if (s.object.load(std::memory_order_relaxed) || !s.object.compare_exchange_strong(freeSlot, 1, std::memory_order_acquire)) continue;
            s.id = id;
            s.t = now;
            s.isNear = isNear;
            s.at = p;
            s.object.store(object, std::memory_order_release);
            return true;
        }
        return false;
    }

    // Our thread, every 50 ms. rd(address, value&) reads the game's memory and says whether it could. done(isNear, ms) for each one that
    // is there, gone() for each one the game no longer wants.
    template <class Rd, class Done, class Gone>
    void Look(const Seen& g, uint32_t now, uint32_t dt, Rd&& rd, Done&& done, Gone&& gone) {
        w_.ms += dt;
        if (g.loading) w_.loadingMs += dt;
        for (int i = 0; i < kSlots; ++i) {
            Slot& s = slot_[i];
            const uintptr_t o = s.object.load(std::memory_order_acquire);
            if (o <= 1) continue;
            Trace& t = trace_[i];
            const uint32_t age = (int32_t)(now - s.t) > 0 ? now - s.t : 0;
            uint8_t state = 0;
            uint32_t id = 0;
            const bool there = rd(o + kObjState, state) && rd(o + kObjId, id) && id == s.id && age <= kGiveUpMs;
            if (there && state == 5) {
                Finish(t, g.loading);
                done(s.isNear, age);
            } else if (!there || (state != 3 && state != 4 && age >= 250)) {  // the state is set just after Ask(): a 0 counts only later
                Finish(t, false, true);
                gone();
            } else {
                Follow(t, s, o, state, g, dt, rd);
                continue;
            }
            t = Trace();
            s.object.store(0, std::memory_order_release);
        }
        if (g.filesFull) w_.filesFullMs += dt;
        Places(g, dt, rd);
    }

    const Window& Close() {  // the window's end: the late ones that are still missing count with what they have so far
        for (int i = 0; i < kSlots; ++i) {
            const uintptr_t o = slot_[i].object.load(std::memory_order_acquire);
            if (o <= 1 || trace_[i].sightMs <= kLateMs) continue;
            ++w_.missing;
            AddLate(trace_[i]);
        }
        return w_;
    }
    void Next() { w_ = Window(); }
    uint32_t ms() const { return w_.ms; }

private:
    struct Slot {  // object: 0 = free, 1 = being filled in
        std::atomic<uintptr_t> object{0};
        uint32_t id = 0, t = 0;
        Place at;
        bool isNear = false;
    };
    struct Trace {  // our thread's own notes about the slot
        uint32_t ms[kSteps] = {}, sightMs = 0, behindMs = 0;
        float gap = 1e9f;
    };

    template <class Rd>
    void Follow(Trace& t, const Slot& s, uintptr_t o, uint8_t state, const Seen& g, uint32_t dt, Rd&& rd) {
        uintptr_t request = 0;
        uint64_t stages = 0;
        const bool have = state == 3 && rd(o + kObjRequest, request) && request && rd(request + 8, stages);
        const int step = StepOf(state, have, stages);
        if (step >= 0) t.ms[step] += dt;
        if (have && !kind_) rd(request, kind_);  // how a prop's request is told from others in the places
        if (g.loading) {
            t.behindMs += dt;
            return;
        }
        const float gap = Gap(g.eye, s.at);
        if (gap >= kSight) return;
        t.sightMs += dt;
        if (gap < t.gap) t.gap = gap;
    }
    void AddLate(const Trace& t) {
        int most = 0;
        for (int i = 0; i < kSteps; ++i) {
            w_.stepMs[i] += t.ms[i];
            if (t.ms[i] > t.ms[most]) most = i;
        }
        w_.lateMs += t.sightMs;
        w_.lateBehindMs += t.behindMs;
        if (t.sightMs <= w_.worstMs) return;
        w_.worstMs = t.sightMs;
        w_.worstGap = t.gap;
        w_.worstStep = most;
    }
    void Finish(const Trace& t, bool loading, bool gone = false) {
        if (!gone) ++w_.came;
        if (loading) {
            ++w_.loadCame;
            for (int i = 0; i < kSteps; ++i) w_.loadStepMs[i] += t.ms[i];
        }
        if (t.sightMs <= kLateMs) return;
        ++w_.late;
        AddLate(t);
    }
    template <class Rd>
    void Others(uint64_t at, int n, uint32_t dt, Rd&& rd) {
        Stay now[kMaxPlaces];
        for (int i = 0; i < n; ++i) {
            uint64_t kind = 0, stages = 0;
            Stay& s = now[i];
            if (!rd((uintptr_t)at + (uintptr_t)i * 16, s.request) || !s.request || !rd((uintptr_t)s.request, kind) || !kind_ || kind == kind_ ||
                !rd((uintptr_t)s.request + 8, stages))
                continue;
            s.ms = dt;
            for (int k = 0; k < stays_; ++k)
                if (stay_[k].request == s.request) s.ms += stay_[k].ms;
            for (Window::Other& o : w_.others) {
                if (o.kind && o.kind != kind) continue;
                o.kind = kind;
                o.ms += dt;
                if (s.ms > o.longestMs) o.longestMs = s.ms, o.stages = stages;
                break;
            }
        }
        for (int i = 0; i < n; ++i) stay_[i] = now[i];
        stays_ = n;
    }
    template <class Rd>
    void Places(const Seen& g, uint32_t dt, Rd&& rd) {
        uint64_t v[2] = {}, line = 0, fresh = 0;
        if (!g.loader || !rd(g.loader + kLdPlaces, v[0]) || !rd(g.loader + kLdPlaces + 8, v[1]) || !rd(g.loader + kLdLine, line) ||
            !rd(g.loader + kLdLineNew, fresh) || v[1] < v[0] || line > 1000000 || fresh > 1000000)
            return;
        const uint64_t n = (v[1] - v[0]) / 16;
        if (n > (uint64_t)kMaxPlaces) return;
        if (line + fresh > w_.peakLine) w_.peakLine = (uint32_t)(line + fresh);
        if (n > w_.peakPlaces) w_.peakPlaces = (uint32_t)n;
        Others(v[0], (int)n, dt, rd);
        if (n < (uint64_t)g.places) return;
        w_.fullMs += dt;
        if (g.filesFull) w_.bothMs += dt;
        w_.pagesMs += (uint64_t)g.pagesToRead * dt;
        for (uint64_t i = 0; i < n; ++i) {
            uint64_t r = 0, kind = 0, stages = 0;
            const int step = rd((uintptr_t)v[0] + i * 16, r) && r && rd((uintptr_t)r, kind) && kind == kind_ && rd((uintptr_t)r + 8, stages)
                                 ? StepOf(3, true, stages) : -1;
            if (step >= 0) w_.placeMs[step] += dt;
            else w_.otherMs += dt;
        }
    }

    Slot slot_[kSlots];
    Trace trace_[kSlots];
    struct Stay {
        uint64_t request = 0;
        uint32_t ms = 0;
    };
    Stay stay_[kMaxPlaces];
    int stays_ = 0;
    Window w_;
    uint64_t kind_ = 0;
};

// ---- the lines: each short enough for the 240 characters a report keeps of one (the time stamp takes 15) ----------------------------
constexpr size_t kLineMax = 225;
inline double S(uint64_t ms, uint64_t n = 1) { return n ? (double)ms / 1000.0 / (double)n : 0.0; }
inline int Steps(char* out, size_t cap, const uint64_t ms[kSteps], uint64_t n) {
    return snprintf(out, cap, "start %.1f line %.1f files %.1f finer %.1f detail %.1f stage %.1f", S(ms[0], n), S(ms[1], n), S(ms[2], n), S(ms[3], n),
                    S(ms[4], n), S(ms[5], n));
}
inline void StepsLine(char* out, size_t cap, const Window& w) {
    char steps[128];
    const uint32_t n = w.late + w.missing;
    Steps(steps, sizeof steps, w.stepMs, n);
    snprintf(out, cap, "PropSteps: %u late (%u still missing), %u came; in sight without it %.1f s, worst %.1f s at %.0f m (%s); s each: %s, %.1f behind loading",
             n, w.missing, w.came, S(w.lateMs, n), S(w.worstMs), n ? w.worstGap / 100.0 : 0.0, n ? Name(w.worstStep) : "-", steps, S(w.lateBehindMs, n));
}
inline void PlacesLine(char* out, size_t cap, const Window& w) {
    const auto avg = [&](uint64_t ms) { return w.fullMs ? (double)ms / w.fullMs : 0.0; };
    snprintf(out, cap, "PropPlaces: full %.1f of %.0f s (peak %u, line %u), files full %.1f, both %.1f; when full: new %.1f files %.1f finer %.1f detail %.1f "
             "done %.1f other %.1f, %.0f pages to read",
             S(w.fullMs), S(w.ms), w.peakPlaces, w.peakLine, S(w.filesFullMs), S(w.bothMs), avg(w.placeMs[kLine]), avg(w.placeMs[kFiles]),
             avg(w.placeMs[kFiner]), avg(w.placeMs[kDetail]), avg(w.placeMs[kStage]), avg(w.otherMs), avg(w.pagesMs));
}
// The three other kinds that took the most places; false = none
inline bool OthersLine(char* out, size_t cap, const Window& w, uint64_t base) {
    int n = snprintf(out, cap, "PropOthers: places, longest stay, steps:");
    bool used[Window::kOthers] = {}, any = false;
    for (int k = 0; k < 3; ++k) {
        int best = -1;
        for (int i = 0; i < Window::kOthers; ++i)
            if (w.others[i].ms && !used[i] && (best < 0 || w.others[i].ms > w.others[best].ms)) best = i;
        if (best < 0 || n < 0 || (size_t)n >= cap) break;
        const Window::Other& o = w.others[best];
        used[best] = any = true;
        n += snprintf(out + n, cap - n, "%s %llX %.1f %.1f s %d/%d", k ? "," : "", (unsigned long long)(o.kind - base), w.ms ? (double)o.ms / w.ms : 0.0,
                      S(o.longestMs), (int)(int32_t)(uint32_t)o.stages, (int)(int32_t)(uint32_t)(o.stages >> 32));
    }
    return any;
}
inline void LoadingLine(char* out, size_t cap, const Window& w) {
    char steps[128];
    Steps(steps, sizeof steps, w.loadStepMs, w.loadCame);
    snprintf(out, cap, "PropSteps: behind the loading screen (%.1f s) %u came; s each: %s", S(w.loadingMs), w.loadCame, steps);
}

}  // namespace propsteps
