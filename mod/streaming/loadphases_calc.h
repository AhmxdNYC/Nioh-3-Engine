// loadphases_calc.h - which phase a sample of the game's state belongs to, and the summary of a run of phases (pure, tests/loadphases_test.cpp).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace loadphases {

struct Sample {
    char mode[32] = "";     // the game's current screen: the class name under Game::Mode, "" = none yet
    uint32_t step = 0;      // that screen's own step number
    uint32_t mission = 0;   // mission / world load sequence (1..15 = running)
    uint32_t travel = 0;    // fast travel / respawn sequence (2..7 = running)
    bool flag = false;      // the game's level-load flag
};

enum class Kind { kIdle, kPlayer, kWork };  // nothing loads / the game waits for a button / the player waits for the game

inline bool Is(const Sample& s, const char* m) { return !std::strcmp(s.mode, m); }

inline const char* MissionStep(uint32_t n) {
    switch (n) {
        case 1: case 2: case 3: return "fade out";
        case 4: return "world switch";
        case 5: return "map, props";
        case 6: return "characters";
        case 8: return "second pass";
        case 12: case 13: case 14: return "tip page";
        case 15: return "last fixed wait";
        default: return "step";
    }
}
inline const char* TravelStep(uint32_t n) {
    switch (n) {
        case 2: case 3: case 4: return "fade out";
        case 5: return "map";
        case 6: return "map, props";
        case 7: return "pop-in wait";
        default: return "step";
    }
}

inline bool MissionRuns(uint32_t step) { return step >= 1 && step <= 15; }
inline bool TravelRuns(uint32_t step) { return step >= 2 && step <= 7; }
// A load runs: its flag, or the steps before and after it, with the picture still dark
inline bool Dark(bool flag, uint32_t mission, uint32_t travel) { return flag || MissionRuns(mission) || TravelRuns(travel); }

inline Kind Classify(const Sample& s, char* out, size_t cap) {
    if (MissionRuns(s.mission)) {
        std::snprintf(out, cap, "mission %u (%s)", s.mission, MissionStep(s.mission));
        return s.mission >= 12 && s.mission <= 14 ? Kind::kPlayer : Kind::kWork;
    }
    if (TravelRuns(s.travel)) {
        std::snprintf(out, cap, "travel %u (%s)", s.travel, TravelStep(s.travel));
        return Kind::kWork;
    }
    if (s.flag) {
        std::snprintf(out, cap, "load flag only");
        return Kind::kWork;
    }
    if (!s.mode[0]) {
        std::snprintf(out, cap, "before the first screen");
        return Kind::kWork;
    }
    if (Is(s, "TitleMenuMode") && s.step == 3) {
        std::snprintf(out, cap, "title menu");
        return Kind::kIdle;
    }
    if (Is(s, "TitleMode") && s.step == 5) {  // the autosave notice and the like, until each is confirmed
        std::snprintf(out, cap, "notice to confirm");
        return Kind::kPlayer;
    }
    if (Is(s, "TitleMode") && s.step == 16) {
        std::snprintf(out, cap, "press any button");
        return Kind::kPlayer;
    }
    // Only the screens of the start and of a restart are work. Any other one (playing, character creation, a movie) must end the run.
    static const char* const kWorks[] = {"BootMode", "FirstInitializeMode", "SystemDataLoadMode", "TitleCampanyLogoMode", "PreloadPSOMode",
                                         "TitleMode", "TitleMenuMode", "SoftResetMode", "RestartWorldMode"};
    bool works = false;
    for (const char* m : kWorks) works = works || Is(s, m);
    if (!works) {
        std::snprintf(out, cap, "no load running");
        return Kind::kIdle;
    }
    std::snprintf(out, cap, "%s %u", s.mode, s.step);
    return Kind::kWork;
}

// "...core_typeid_<class Game::Mode::TitleMode>::..." -> "TitleMode". false = no such name in it.
inline bool ModeName(const char* text, char* out, size_t cap) {
    const char* p = std::strstr(text, "Game::Mode::");
    if (!p) return false;
    p += 12;
    size_t n = 0;
    while (p[n] && p[n] != '>' && p[n] != ':' && n + 1 < cap) out[n] = p[n], ++n;
    out[n] = 0;
    return n > 0 && p[n] == '>';
}

// One start or load: from the first sample that is not idle until kQuietMs without any (a load can pause between two sequences).
constexpr uint32_t kQuietMs = 4000, kMinMs = 300;
class Run {
public:
    static constexpr int kMax = 48;
    struct Step { char name[48]; Kind kind; uint32_t ms; };

    // t: ms on one clock. Returns true when a run just ended: Text() describes it.
    bool Add(uint64_t t, const Sample& s) {
        char name[48];
        const Kind k = Classify(s, name, sizeof name);
        if (done_) Reset();
        if (!open_) {
            if (k == Kind::kIdle) return false;
            Open(t);
        }
        if (cur_ >= 0) step_[cur_].ms += (uint32_t)(t - last_);
        last_ = t;
        if (k != Kind::kIdle) busy_ = t;
        if (cur_ < 0 || std::strcmp(step_[cur_].name, name)) Enter(name, k);
        if (t - busy_ < kQuietMs) return false;
        while (n_ > 0 && step_[n_ - 1].kind == Kind::kIdle) --n_;
        done_ = true;
        return Work() + Player() >= kMinMs;
    }
    void Open(uint64_t t) {
        Reset();
        open_ = true;
        start_ = last_ = busy_ = t;
    }
    void OpenAtProcessStart(uint64_t t) {
        Open(t);
        Enter("before the first screen", Kind::kWork);
    }
    uint64_t start() const { return start_; }
    uint32_t Work() const { return Sum(Kind::kWork); }
    uint32_t Player() const { return Sum(Kind::kPlayer); }
    int count() const { return n_; }
    const Step& at(int i) const { return step_[i]; }
    void Text(char* out, size_t cap) const {
        int o = std::snprintf(out, cap, "%.2f s", Work() / 1000.0);
        if (Player()) o += std::snprintf(out + o, cap - o, " + %.2f s waiting for a button", Player() / 1000.0);
        const char* sep = ": ";
        for (int i = 0; i < n_ && o > 0 && (size_t)o + 64 < cap; ++i) {
            if (step_[i].ms < 20) continue;
            o += std::snprintf(out + o, cap - o, "%s%s %.2f", sep, step_[i].name, step_[i].ms / 1000.0);
            sep = " | ";
        }
    }

private:
    void Reset() { n_ = 0; cur_ = -1; open_ = done_ = false; }
    void Enter(const char* name, Kind k) {
        if (n_ == kMax) {  // more steps than fit: the last one takes the rest, whatever it is
            std::snprintf(step_[n_ - 1].name, sizeof step_[0].name, "the rest");
            step_[n_ - 1].kind = Kind::kWork;
            cur_ = n_ - 1;
            return;
        }
        cur_ = n_++;
        std::snprintf(step_[cur_].name, sizeof step_[0].name, "%s", name);
        step_[cur_].kind = k;
        step_[cur_].ms = 0;
    }
    uint32_t Sum(Kind k) const {
        uint32_t s = 0;
        for (int i = 0; i < n_; ++i)
            if (step_[i].kind == k) s += step_[i].ms;
        return s;
    }
    Step step_[kMax] = {};
    int n_ = 0, cur_ = -1;
    bool open_ = false, done_ = false;
    uint64_t start_ = 0, last_ = 0, busy_ = 0;
};

}  // namespace loadphases
