// inrec_core.h - InputRecord ([Debug] InputRecord, default 0; cx-pc #159294, UO open #7): pure logic of the in-mod pad recorder.
// The game's own slot-0 XInputGetState reads (vpad.cpp hook, innermost) are offered here; a read that differs from the last
// recorded one (pad, connected, game state tag) becomes one event. Events wait in a fixed ring (no allocation, no I/O on the
// game's input thread); vpad.cpp's writer thread drains them to JSONL in the nioh3-padrec v1 format that
// tools/testmatrix/padrec.py loads and replays ('padrec.py replay FILE' -> VirtualPad 'pad' commands on the recorded clock).
// Not thread-safe on its own: vpad.cpp serialises Offer / Drain under one lock. Offline-tested by tests/inrec_harness.cpp.
#pragma once
#include <cstdint>
#include <cstdio>

#include "vpad_core.h"

namespace vpad {

// game state tag; names and rules match padrec.py state_tag() (field / loading / menu / paused / unknown)
enum : uint8_t { kTagUnknown = 0, kTagField, kTagLoading, kTagMenu, kTagPaused };
inline const char* TagName(uint8_t t) {
    switch (t) {
        case kTagField: return "field";
        case kTagLoading: return "loading";
        case kTagMenu: return "menu";
        case kTagPaused: return "paused";
        default: return "unknown";
    }
}
// ok = GameMain readable; menuPause = menu::GamePauseReason (-1 = not available)
inline uint8_t TagFrom(bool ok, bool player, uint8_t loading, bool paused, int menuPause) {
    if (!ok) return kTagUnknown;
    if (player && !loading && !paused && menuPause == 0) return kTagField;
    if (loading) return kTagLoading;
    if (menuPause != 0 && menuPause != -1) return kTagMenu;
    if (paused) return kTagPaused;
    return kTagUnknown;
}

struct RecEvent {
    int64_t us = 0;       // caller's clock (QueryPerformanceCounter in microseconds)
    uint32_t frame = 0;   // GameMain frame counter at the read (0 = not readable)
    Pad pad;
    bool connected = false;
    uint8_t tag = kTagUnknown;
};

class Recorder {
public:
    static constexpr int kCap = 16384;  // ~4 min of a stick moving every 60 Hz frame; the writer drains every 50 ms
    // one game read of slot 0; true = recorded (it differs from the last recorded read)
    bool Offer(int64_t us, uint32_t frame, bool connected, const Pad& p, uint8_t tag) {
        ++reads_;
        const Pad q = connected ? p : Pad{};
        if (have_ && connected == lastConn_ && q == last_ && tag == lastTag_) return false;
        if (count_ == kCap) {  // writer stalled: keep the last state so the next change is recorded, count the loss
            ++dropped_;
            return false;
        }
        have_ = true, lastConn_ = connected, last_ = q, lastTag_ = tag;
        RecEvent& e = ring_[(head_ + count_) % kCap];
        e.us = us, e.frame = frame, e.pad = q, e.connected = connected, e.tag = tag;
        ++count_;
        return true;
    }
    // moves up to max events out, oldest first
    int Drain(RecEvent* out, int max) {
        int n = 0;
        while (count_ && n < max) {
            out[n++] = ring_[head_];
            head_ = (head_ + 1) % kCap;
            --count_;
        }
        return n;
    }
    uint64_t Reads() const { return reads_; }
    uint64_t Dropped() const { return dropped_; }
    int Pending() const { return count_; }

private:
    RecEvent ring_[kCap];
    int head_ = 0, count_ = 0;
    bool have_ = false, lastConn_ = false;
    Pad last_;
    uint8_t lastTag_ = 0;
    uint64_t reads_ = 0, dropped_ = 0;
};

// JSONL lines (nioh3-padrec v1, tools/testmatrix/padrec.py load()); return the length written (0 = buffer too small)
inline int FormatHeader(char* b, size_t n, const char* modVersion, const char* started) {
    const int r = snprintf(b, n,
                           "{\"type\": \"header\", \"format\": \"nioh3-padrec\", \"version\": 1, \"slot\": 0, \"poll_ms\": 0, "
                           "\"source\": \"enginefix\", \"mod\": \"%s\", \"started\": \"%s\", \"clock\": \"qpc\"}\n",
                           modVersion ? modVersion : "", started ? started : "");
    return r > 0 && (size_t)r < n ? r : 0;
}
// t = ms since the recorder started (3 decimals, like padrec.py)
inline int FormatEvent(char* b, size_t n, const RecEvent& e, int64_t t0us) {
    const int64_t d = e.us - t0us < 0 ? 0 : e.us - t0us;
    int r;
    if (e.connected)
        r = snprintf(b, n, "{\"t\": %lld.%03lld, \"frame\": %u, \"pad\": [%u, %u, %u, %d, %d, %d, %d], \"state\": \"%s\"}\n",
                     (long long)(d / 1000), (long long)(d % 1000), e.frame, e.pad.buttons, e.pad.lt, e.pad.rt, e.pad.lx, e.pad.ly,
                     e.pad.rx, e.pad.ry, TagName(e.tag));
    else
        r = snprintf(b, n, "{\"t\": %lld.%03lld, \"frame\": %u, \"pad\": null, \"state\": \"%s\"}\n", (long long)(d / 1000),
                     (long long)(d % 1000), e.frame, TagName(e.tag));
    return r > 0 && (size_t)r < n ? r : 0;
}

// ---- game lines (#170464): what the game was doing while the pad was read ----------------------------------------------
// mission = the running mission id (0 = none), player HP (int64 cur / max) and Ki (stamina, float cur / max). The writer reads
// them every 50 ms and writes a {"t", "frame", "game": {...}} line when one changed (SnapGate); padrec.py loads them as the
// session's game timeline (replay ignores them; 'info' / 'annotate' show them). Boss ids come from the Training log
// (padrec.py annotate / record --training-log): the bosses live in Training's slots, not in EngineFix.
struct GameSnap {
    bool missionOk = false;
    uint32_t mission = 0;
    bool vitals = false;
    int64_t hp = 0, hpMax = 0;
    float ki = 0, kiMax = 0;
};
// sanity bounds: a status read during load / teardown can be garbage; such a read counts as "no vitals"
inline void SetVitals(GameSnap* o, int64_t hp, int64_t hpMax, float ki, float kiMax) {
    const bool ok = hpMax > 0 && hpMax < 100000000 && hp >= 0 && hp <= hpMax && kiMax > 0 && kiMax < 1e6f && ki > -1e6f && ki <= kiMax + 1;
    o->vitals = ok;
    if (ok) o->hp = hp, o->hpMax = hpMax, o->ki = ki, o->kiMax = kiMax;
}
// Ki compares in whole points (regen moves it every frame); HP, max values, mission and presence exactly. Ki-only changes are
// written at most every kKiMinUs so a regenerating bar does not write a line per 50 ms tick for long.
class SnapGate {
public:
    static constexpr int64_t kKiMinUs = 250000;
    bool Changed(const GameSnap& s, int64_t nowUs) {
        const long ki = s.vitals ? (long)(s.ki + (s.ki >= 0 ? 0.5f : -0.5f)) : 0;
        const long km = s.vitals ? (long)(s.kiMax + 0.5f) : 0;
        const bool hard = !have_ || s.missionOk != last_.missionOk || s.mission != last_.mission || s.vitals != last_.vitals ||
                          (s.vitals && (s.hp != last_.hp || s.hpMax != last_.hpMax || km != lastKm_));
        const bool soft = s.vitals && ki != lastKi_ && nowUs - lastUs_ >= kKiMinUs;
        if (!hard && !soft) return false;
        have_ = true, last_ = s, lastKi_ = ki, lastKm_ = km, lastUs_ = nowUs;
        return true;
    }

private:
    bool have_ = false;
    GameSnap last_;
    long lastKi_ = 0, lastKm_ = 0;
    int64_t lastUs_ = 0;
};
// "mission": id or null, "hp": [cur, max] or null, "ki": [cur, max] (1 decimal) or null
inline int FormatSnapBody(char* b, size_t n, const GameSnap& s) {
    char m[24] = "null", v[120] = "\"hp\": null, \"ki\": null";
    if (s.missionOk) snprintf(m, sizeof(m), "%u", s.mission);
    if (s.vitals)
        snprintf(v, sizeof(v), "\"hp\": [%lld, %lld], \"ki\": [%.1f, %.1f]", (long long)s.hp, (long long)s.hpMax, (double)s.ki,
                 (double)s.kiMax);
    const int r = snprintf(b, n, "{\"mission\": %s, %s}", m, v);
    return r > 0 && (size_t)r < n ? r : 0;
}
inline int FormatSnap(char* b, size_t n, int64_t us, uint32_t frame, const GameSnap& s, int64_t t0us) {
    char body[200];
    if (!FormatSnapBody(body, sizeof(body), s)) return 0;
    const int64_t d = us - t0us < 0 ? 0 : us - t0us;
    const int r = snprintf(b, n, "{\"t\": %lld.%03lld, \"frame\": %u, \"game\": %s}\n", (long long)(d / 1000), (long long)(d % 1000),
                           frame, body);
    return r > 0 && (size_t)r < n ? r : 0;
}
// pipe 'state' suffix: " hp=cur/max ki=cur/max mission=0xID" (absent parts say "-")
inline int FormatSnapState(char* b, size_t n, const GameSnap& s) {
    char m[24] = "-", v[100] = "hp=- ki=-";
    if (s.missionOk) snprintf(m, sizeof(m), "0x%X", s.mission);
    if (s.vitals) snprintf(v, sizeof(v), "hp=%lld/%lld ki=%.1f/%.1f", (long long)s.hp, (long long)s.hpMax, (double)s.ki, (double)s.kiMax);
    const int r = snprintf(b, n, " %s mission=%s", v, m);
    return r > 0 && (size_t)r < n ? r : 0;
}

}  // namespace vpad
