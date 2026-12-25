// one_boss_calc.h - Boss Rush's One boss: its difficulty steps, and one fight followed from its first moment to a win or a loss, with its record.
// Pure, no game access: bossrush/tests/one_boss_test.cpp. Glue: one_boss.h.
#pragma once
#include <cstdint>
#include <string>
#include "../common/boss_run/bossrush_run_calc.h"
#include "../common/boss_run/bossrush_records_calc.h"
#include "../common/bossrush_difficulty_calc.h"

namespace brush {

// a fight from the shrine is another record than one in the arena (you come with what the way cost you), and so is another Journey (0 = not known)
inline std::string OneRecKey(const std::string& id, int tier, bool shrine, int journey) {
    return RecKey("one-" + (ValidId(id) ? id : std::string("-")) + (shrine ? "-shrine" : "-arena"), RecDiffPart(tier, DiffMods(tier)) + "-j" + std::to_string(journey), id);
}
inline std::string OneRecName(const std::string& name, int tier, bool shrine, const char* journey) {
    return name + ", " + DiffName(tier) + (shrine ? ", from the shrine" : "") + (journey && *journey ? std::string(", ") + journey : std::string());
}

struct OneFight {
    Run run;           // one entry
    WinWatch win;
    std::string key, name;
    int tier = kDiffDefault;
    bool ended = false;     // the boss mode closed, a win or a loss is not sure yet
    uint64_t endAt = 0;     // when: the fight's time stops there
};
inline bool OneBegin(OneFight& f, const std::string& id, const std::string& name, int tier, bool shrine, int journey, const char* journeyName, long ends, uint64_t now) {
    f = OneFight{};
    Entry e;
    e.id = id; e.name = name;
    if (!Begin(f.run, {e}, "One boss", now)) return false;
    Posted(f.run, now);
    Started(f.run);
    f.tier = tier;
    f.run.diff = DiffName(tier);
    f.key = OneRecKey(id, tier, shrine, journey);
    f.name = OneRecName(name, tier, shrine, journeyName);
    f.win.Arm(ends);
    return true;
}
enum OneEvent { kOneNone, kOneWon, kOneLost };
// ours = the fight's mission still runs. ends counts wins only, so a boss mode that closed without one is a death or a way out.
// A next phase closes and opens it again inside kWinSettleMs: then the fight goes on and so does its time.
inline OneEvent OneStep(OneFight& f, bool ours, long ends, long fights, bool active, uint64_t now) {
    if (!f.run.Active()) return kOneNone;
    active = active && ours;
    if (active) f.ended = false;
    else if (!f.ended) { f.ended = true; f.endAt = now; }
    const bool counted = ends != f.win.ends0 || f.win.endAt;  // the win is in, it only settles
    if (f.win.Step(ends, fights, active, now) || (!ours && counted && f.ended)) {
        Won(f.run, f.endAt);
        return kOneWon;
    }
    if (f.ended && !counted && (!ours || now - f.endAt >= kWinSettleMs)) {
        Died(f.run, f.endAt);
        return kOneLost;
    }
    return kOneNone;
}
inline RushResult OneResult(const OneFight& f, bool won, bool assisted) {
    RushResult x;
    x.key = f.key; x.name = f.name;
    x.assisted = assisted;
    x.cleared = won;
    x.beaten = won ? 1 : 0; x.total = 1;
    x.deaths = 0;
    x.runMs = (uint32_t)f.run.Elapsed(f.endAt);
    return x;
}

}  // namespace brush
