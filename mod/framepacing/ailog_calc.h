// ailog_calc.h - AiLog ([Report] AiLog = 1 by default; GH #256 / #257, human #188803). Pure logic, no game access:
// tests/ailog_test.cpp runs it.
//
// Why: players report enemies that jump back / circle and never attack (GH #219, #256, #257) and our runs do not
// reproduce it. The EngineFix log rides in every player report, so it now says what each nearby enemy's AI decided.
//
// What (read only, never writes the game). On the AI thread, inside the per-character AI step getter 27EC38 (the same
// call AiStepReal replaces; aitimer120.cpp), at most every kSampleMs per character:
//   act   = current action id, [[ctrl+E8h]] (ctrl = [[char+3B0h]+8], the getter 358528, notes/boss-action-record.md)
//   req   = AI request [ctrl+2E4h]      plan = AI plan index (short) [C+1426h]   (C = [[char+3B0h]+50h])
//   cls   = approach class [C+FFCh] that 273EC6 sets from the per-step distance rate (aistepreal_calc.h):
//           0x732 closing fast, 0x6F8B closing, 0x798B leaving, 0x7B21 steady. A stuck "leaving"/"closing fast" with
//           no attack is the GH #219 back-off pattern.
//   atk   = AI attack timer [C+F9Ch] (integer, counts down to the next attack pick)
//   dist  = distance character -> player (pos +110h), dd = change since this character's previous line
//   step  = the AI step in 1/60 s units: stock (27EC38), real (AiStepReal), n (whole units) and frames (1 / 2)
//   rate  = GH #290: the approach-rate divide of the previous step: v = the per-step speed the class code compared, was = the
//           same distance change over the old per-frame estimate, the class thresholds [C+194h/198h/19Ch] + approach mode
//           [C+1AECh], len = the length divided by (src qpc = measured, else the fallback), raw = measured, est = 2 x [char+8FCh]
//   fps / TG ticks / TG cap: the measured fps and the engine's logic ticks/s at that moment.
// One line per character when its action, request, plan or class changes, and one per kBeatMs while it stays within
// kNearDist of the player. Global budget kLinesPerMin; the lines dropped are counted on the next line.
// #189073: a steady <-> leaving class flip with the same action/request/plan is counted ("flips N" on the next line)
// instead of logged; a session stops logging after kCapBytes of AILOG text (one "AILOG capped" line). The AI thread only
// queues lines; aitimer120.cpp's writer thread hands them to the log (its fputs + fflush) every kFlushMs.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace ailog {

constexpr uint32_t kSampleMs = 100;     // reads per character at most every 100 ms (10 Hz)
constexpr uint32_t kBeatMs = 1000;      // heartbeat line per nearby character
constexpr float kNearDist = 30.0f;      // meters from the player (positions are in cm, Dist() converts)
constexpr uint32_t kLinesPerMin = 600;  // global line budget (10/s average)
constexpr uint64_t kCapBytes = 20ull << 20;  // AILOG text per session (#189073); then one "AILOG capped" line, no more
constexpr uint32_t kFlushMs = 250;       // writer thread period: AILOG lines reach the log file at most this late

struct Snap {
    bool ok = false;
    uint32_t act = 0xFFFFFFFF;
    int req = -1, plan = -1;
    uint32_t cls = 0;
    int atk = 0;
    float dist = -1.0f;  // < 0 = no player position
    // GH #244 (TASK #193329): the attack-timer countdown 2757A8 (rcx = C) only subtracts n * mul when none of its holds
    // apply. Read raw so a report shows which one held a frozen atk (player report #244: atk 583 for 60 s at 1-17 m):
    //   mode = [C+1AA4h] picks mul = [C+140h] (mode 1) / [C+144h] (mode 2) / [C+148h] (else); mul 0 = never counts down
    //   f25f = byte [C+25Fh] (non-zero skips the countdown), f3b5 = byte [C+3B5h] (set by the re-roll branches)
    //   #196781 (static, 2757A8 + 2732B8): f25f is NOT a separate pause flag. 2732B8 starts every AI tick by copying the
    //   condition cache [C+3AEh..] to [C+258h..], so [C+25Fh] = [C+258h+7] = last tick's condition 7 = want-to-attack
    //   [C+3B5h] (= f3b5). 27582F `cmp [C+25Fh],0 ; jne 2758A1`: while the enemy already wants to attack the countdown never
    //   runs; 2758A1 only re-rolls (want = 0, atk = roll + rand) when cond 1A is true, else atk stays as it is. So
    //   "f25f 1 f3b5 1 c1a 0, atk frozen" = a pending attack want that the behavior tree does not spend (stock path; the
    //   step n that AiStepReal / AiTimer120 change is used only by the imul on the count path, never reached there).
    //   eq   = [C+130h]: atk == eq re-rolls atk = roll + rand(range) ([C+134h] + rand [C+13Ch]); range 0 = the same value
    //   fire = [C+14Ch]: atk <= 0 sets atk = fire (the attack pick)
    // Conditions 0x1A / 0x1B (25C510(C, id), TASK #193496; RE cx-pc #193542 ded512ed, reports-pc #193471): true skips the
    // countdown with f25f = 0. 1A = (flag(1, 0xF) || flag(1, 0x10)) && !2768A8(C, 1, 0x48); 1B = flag(1, 0xA), evaluated only
    // when 1A = 0. 25C510 stores each result in the cache byte [C+3AEh+id] and sets valid [C+504h+id] = 1; the AI tick 2732B8
    // clears every valid byte first and copies the previous values to [C+258h+id]. Plain reads (25C510 is never called: its
    // force arg clears the cache):
    //   c1a / c1b = [C+3AEh+1Ah/1Bh]; v = valid [C+504h+1Ah/1Bh] (1 = computed this tick, else c1x is stale: trust c1b only
    //   with v1b = 1); prev = [C+258h+1Ah/1Bh] (last tick's values).
    bool tm = false;
    int mode = 0, mul = 0, eq = 0, roll = 0, range = 0, fire = 0;
    int f25f = 0, f3b5 = 0;
    bool cOk = false;  // the condition-cache bytes below were read
    int c1a = 0, c1b = 0, v1a = 0, v1b = 0, p1a = 0, p1b = 0;
    // #196781: what the AI's distance checks see while it holds a want (f25f 1). 274C04(C, id) caches its value in
    // [C+65Ch + id*4] (valid byte [C+868h + id]); plain reads, 274C04 is never called:
    //   d4 = value 4 = (int) distance to the target (274D72, ad984(C, 1, 2))
    //   d5 = value 5 = d4 - spacing offset of the approach class (274D29: cls 0x732 -> [C+1A0h], 0x6F8B -> [C+1A4h],
    //        0x798B -> [C+1A8h], steady -> 0): the distance the spacing / range checks use
    //   d6 = value 6 (the approach-rate input, 273EA4), pd6 = [C+1000h] (its value one AI step ago, 275ADC)
    //   off = [C+1A0h]/[C+1A4h]/[C+1A8h]
    // If d5 sits far above d4 (or above the attack range) for the whole frozen stretch, the class offset keeps the enemy out
    // of range (GH #219 path, AiStepReal RealRate +273EBE feeds cls); if d5 ~= d4, the class is exonerated.
    bool spOk = false;
    int d4 = 0, d5 = 0, d6 = 0, pd6 = 0, off0 = 0, off1 = 0, off2 = 0;
    // GH #333: the behaviour clock C+1AB8h (v2.02) / C+1AF8h (DLC2): 1/60 s units the AI spent in its current behaviour
    // (reset on every behaviour change; move / strafe / wait behaviours end when it passes data constants). -1 = not read.
    // AiClock120 makes it count real time at the 120 fps cap; stock it gains fps / 2 per second there.
    int clk = -1;
    // GH #290: the class thresholds the approach-rate speed is compared with and the approach mode, at the field offsets
    // decoded from the class code (aisteptime_calc.h ClassSite): closing-fast above thr0 [C+194h], closing above thr1
    // [C+198h], leaving below thr2 [C+19Ch]; am = [C+1AECh] (0x12 / 0x13 / 0x18: below thr1 is already "leaving").
    bool thrOk = false;
    int thr0 = 0, thr1 = 0, thr2 = 0, am = 0;
};

struct Step {
    float stock = 0, real = 0;
    int n = 0, frames = 0;  // frames 0 = not set
    // the stock step of every AI step this character ran since its previous line (#188858: does it alternate?)
    float min = 0, max = 0, mean = 0;
    uint32_t count = 0;
    // GH #290: the approach-rate divide of this character's last AI step (AiStepReal / AiStepTime): len = the length the
    // divide used (1/60 s units), est = the old per-frame estimate 2 x [char+8FCh], raw = the QPC-measured length (0 = none),
    // src = aisteptime::Src of len; v = the per-step speed the class code compared (trunc(d / len) or the game's d / n), was =
    // the same d over the old estimate; vmin / vmax over vn steps since the previous line. rate = false: none of this.
    bool rate = false;
    float len = 0, est = 0, raw = 0;
    int src = 0;
    int v = 0, was = 0, vmin = 0, vmax = 0;
    uint32_t vn = 0;
};

// Running min / max / sum of a character's stock AI step between two lines.
struct StepStats {
    float min = 0, max = 0;
    double sum = 0;
    uint32_t count = 0;
    void Add(float v) {
        if (!count || v < min) min = v;
        if (!count || v > max) max = v;
        sum += v;
        ++count;
    }
    void Fill(Step& st) const {
        st.min = min;
        st.max = max;
        st.mean = count ? (float)(sum / count) : 0.0f;
        st.count = count;
    }
};

// GH #290: per-step approach speed of one character. The AI step k reads [C+1018h] = value 6 stored at the end of step k-1,
// so at step k the previous step's d = pd6(k-1) - pd6(k) and its length / whole units are the ones that step used.
// (Approximate when the class code was skipped for a step: the same field then just repeats.)
struct RateTrack {
    bool have = false;
    int pd6 = 0, n = 0;
    float len = 0, est = 0;
    int v = 0, was = 0, vmin = 0, vmax = 0;
    uint32_t vn = 0;
    // pd6 = this step's [C+1018h]; n / len / est = this step's whole units, divide length and old estimate. divide = the
    // approach-rate site is patched (else the game's own d / n). Returns true when a speed was added.
    template <class RateFn, class StockFn>
    bool Add(int nowPd6, int nowN, float nowLen, float nowEst, bool divide, RateFn realRate, StockFn stockRate) {
        bool got = false;
        if (have) {
            const int d = pd6 - nowPd6;
            v = divide ? realRate(d, n, len) : stockRate(d, n);
            was = divide ? realRate(d, n, est) : v;
            if (!vn || v < vmin) vmin = v;
            if (!vn || v > vmax) vmax = v;
            ++vn;
            got = true;
        }
        have = true;
        pd6 = nowPd6;
        n = nowN;
        len = nowLen;
        est = nowEst;
        return got;
    }
    void Fill(Step& st) const {
        st.v = v;
        st.was = was;
        st.vmin = vmin;
        st.vmax = vmax;
        st.vn = vn;
    }
    void Reset() { vn = 0; }
};

struct Rates {
    double fps = 0, tgTicks = 0, tgRendered = 0;
    uint32_t tgCap = 0;
    long tgState = 0;
    bool tgKnown = false;  // false = EngineFix publishes no governor rates (off, missing, or no stats window yet)
};

// Per-character state kept between samples.
struct Slot {
    void* key = nullptr;
    uint32_t lastRead = 0, lastLine = 0, used = 0;
    Snap prev;
    bool seen = false;
    float lastDist = -1.0f;
    uint32_t flips = 0;  // steady <-> leaving flips not logged since this character's previous line
    StepStats steps;
    RateTrack rate;      // GH #290
};

// aisteptime::Src names (fps120/aisteptime_calc.h; the same order)
inline const char* SrcName(int s) {
    static const char* const n[] = {"game", "qpc", "first", "range", "scale", "cadence", "noslot"};
    return s >= 0 && s < (int)(sizeof n / sizeof n[0]) ? n[s] : "?";
}

inline const char* ClsName(uint32_t c) {
    switch (c) {
        case 0x732: return "closing-fast";
        case 0x6F8B: return "closing";
        case 0x798B: return "leaving";
        case 0x7B21: return "steady";
        default: return "?";
    }
}

inline bool Near(const Snap& s) { return s.dist >= 0.0f && s.dist <= kNearDist; }

inline bool SteadyLeaving(uint32_t c) { return c == 0x7B21 || c == 0x798B; }
// Only the approach class changed, between steady and leaving (#189010: most lines were these flips): counted, not logged.
inline bool IsFlip(const Snap& p, const Snap& now) {
    return now.act == p.act && now.req == p.req && now.plan == p.plan && now.cls != p.cls && SteadyLeaving(now.cls) &&
           SteadyLeaving(p.cls);
}

// 0 = no line, 1 = decision change, 2 = heartbeat. Only characters near the player log.
inline int Want(const Slot& sl, const Snap& now, uint32_t ms) {
    if (!now.ok || !Near(now)) return 0;
    if (!sl.seen) return 1;
    const Snap& p = sl.prev;
    if (now.act != p.act || now.req != p.req || now.plan != p.plan) return 1;
    if (now.cls != p.cls && !IsFlip(p, now)) return 1;
    if (ms - sl.lastLine >= kBeatMs) return 2;
    return 0;
}

// Session size cap: 1 = log it, 2 = this line crosses the cap (log it, then "AILOG capped"), 0 = capped, drop.
struct Cap {
    uint64_t bytes = 0;
    bool capped = false;
    int Take(size_t n, uint64_t cap = kCapBytes) {
        if (capped) return 0;
        bytes += n;
        if (bytes < cap) return 1;
        capped = true;
        return 2;
    }
};

// Fixed-window budget: true = may log. dropped counts the refused lines since the last allowed one.
struct Budget {
    uint32_t winStart = 0, used = 0, dropped = 0;
    bool Take(uint32_t ms) {
        if (ms - winStart >= 60000) {
            winStart = ms;
            used = 0;
        }
        if (used >= kLinesPerMin) {
            ++dropped;
            return false;
        }
        ++used;
        return true;
    }
};

inline int Format(char* out, size_t cap, int why, uintptr_t chr, const Snap& s, float dd, const Step& st, const Rates& r,
                  uint32_t dropped, uint32_t flips = 0) {
    char act[16], req[16], plan[16], step[288], drop[32] = "", flip[24] = "", tmr[340] = "";
    if (s.act != 0xFFFFFFFF) snprintf(act, sizeof act, "0x%X", s.act); else snprintf(act, sizeof act, "none");
    if (s.req >= 0) snprintf(req, sizeof req, "%d", s.req); else snprintf(req, sizeof req, "none");
    if (s.plan >= 0) snprintf(plan, sizeof plan, "%d", s.plan); else snprintf(plan, sizeof plan, "none");
    int k = st.frames > 0 ? snprintf(step, sizeof step, "%.3f real %.3f n %d x%d", st.stock, st.real, st.n, st.frames)
                          : snprintf(step, sizeof step, "%.3f real %.3f n %d", st.stock, st.real, st.n);
    if (st.count && k > 0 && (size_t)k < sizeof step)
        snprintf(step + k, sizeof step - k, " (%u steps min %.3f max %.3f mean %.3f)", st.count, st.min, st.max, st.mean);
    if (st.rate && k > 0) {  // GH #290: the approach-rate divide, right after the step so the report's line cut keeps it
        const size_t sk = strlen(step);
        char thr[48] = "";
        if (s.thrOk) snprintf(thr, sizeof thr, " thr %d/%d/%d am 0x%X", s.thr0, s.thr1, s.thr2, s.am);
        if (st.vn)
            snprintf(step + sk, sizeof step - sk, " | rate v %d was %d (%u steps %d..%d)%s len %.3f %s raw %.3f est %.3f", st.v, st.was,
                     st.vn, st.vmin, st.vmax, thr, st.len, SrcName(st.src), st.raw, st.est);
        else
            snprintf(step + sk, sizeof step - sk, " | rate%s len %.3f %s raw %.3f est %.3f", thr, st.len, SrcName(st.src), st.raw,
                     st.est);
    }
    if (dropped) snprintf(drop, sizeof drop, " (+%u lines dropped)", dropped);
    if (flips) snprintf(flip, sizeof flip, " flips %u", flips);
    if (s.tm)  // GH #244: attack-timer holds, appended so the existing fields keep their places
        snprintf(tmr, sizeof tmr, " | tmr mode %d mul %d f25f %d f3b5 %d eq %d roll %d+%d fire %d", s.mode, s.mul, s.f25f,
                 s.f3b5, s.eq, s.roll, s.range, s.fire);
    if (s.tm && s.cOk) {  // GH #244 (#193496): the two condition holds, appended to the tmr tail
        const size_t tk = strlen(tmr);
        snprintf(tmr + tk, sizeof tmr - tk, " c1a %d c1b %d v %d/%d prev %d/%d", s.c1a, s.c1b, s.v1a, s.v1b, s.p1a, s.p1b);
    }
    if (s.tm && s.spOk) {  // #196781: the distance values the AI's spacing checks read
        const size_t tk = strlen(tmr);
        snprintf(tmr + tk, sizeof tmr - tk, " sp d4 %d d5 %d d6 %d pd6 %d off %d/%d/%d", s.d4, s.d5, s.d6, s.pd6, s.off0,
                 s.off1, s.off2);
    }
    if (s.tm && s.clk >= 0) {  // GH #333: behaviour clock, last so every older field keeps its place
        const size_t tk = strlen(tmr);
        snprintf(tmr + tk, sizeof tmr - tk, " clk %d", s.clk);
    }
    char tg[96] = "TG unknown";
    if (r.tgKnown)
        snprintf(tg, sizeof tg, "TG ticks %.0f/rendered %.0f cap %u st %ld", r.tgTicks, r.tgRendered, r.tgCap, r.tgState);
    return snprintf(out, cap,
                    "AILOG %s chr %llX act %s req %s plan %s cls 0x%X %s atk %d dist %.1f dd %+.2f%s | step %s | fps %.0f "
                    "%s%s%s",
                    why == 1 ? "chg" : "beat", (unsigned long long)chr, act, req, plan, s.cls,
                    ClsName(s.cls), s.atk, s.dist, dd, flip, step, r.fps, tg, drop, tmr);
}

inline float Dist(const float a[3], const float b[3]) {
    const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    const float d = std::sqrt(dx * dx + dy * dy + dz * dz) / 100.0f;  // game positions are cm (Training BOSSMON)
    return std::isfinite(d) && d < 1.0e6f ? d : -1.0f;
}

}  // namespace ailog
