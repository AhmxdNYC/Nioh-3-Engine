// assist_calc.h - what counts as help in a run whose result is kept (Boss Rush, Roguelike): infinite health, practice stats, a frozen fight. Pure; what is read
// into AssistIn comes from the assists' Core ctx keys (shared/assist_ctx.h, common/assist_read.h). Tests: bossrush/tests/rush_records_test.cpp.
#pragma once
#include <cstdint>
#include <string>

namespace n3assist {

// ---- assists: any of these during the run makes it assisted ----
enum AssistBit : uint32_t {
    kAsInfHp = 1u << 0,       // infinite health / can't die (Player settings)
    kAsInfKi = 1u << 1,       // infinite Ki (stamina)
    kAsInfNin = 1u << 2,      // infinite ninjutsu
    kAsInfSoul = 1u << 3,     // infinite soul core uses
    kAsDmgUp = 1u << 4,       // damage I deal above stock
    kAsKiUp = 1u << 5,        // Ki damage I deal above stock
    kAsDmgTaken = 1u << 6,    // damage the boss deals below stock
    kAsBossKi = 1u << 7,      // boss Ki drain / one-hit Ki break / hold Ki break / a deeper Ki floor
    kAsSpeed = 1u << 8,       // boss slower or player faster than stock
    kAsFreeze = 1u << 9,      // the fight was frozen / stepped
    kAsChanged = 1u << 10,    // the difficulty or the arena changed during the run
    kAsBossInf = 1u << 11,    // the boss has infinite health
};
// what the glue reads (-1 = not readable: never counts)
struct AssistIn {
    int cantDie = -1;                       // 0 off, 1 infinite health, 2 can't die
    int infKi = -1, infNin = -1, infSoul = -1;
    int dmgDealtPct = -1, kiDealtPct = -1, dmgTakenPct = -1;
    int bossKiDrain = -1, oneHitKi = -1, holdKi = -1, kiFloorPct = -1;
    int bossSpeedPct = -1, playerSpeedPct = -1;
    int frozen = -1;
    int bossInf = -1;
};
inline uint32_t AssistMask(const AssistIn& a) {
    uint32_t m = 0;
    if (a.cantDie > 0) m |= kAsInfHp;
    if (a.infKi > 0) m |= kAsInfKi;
    if (a.infNin > 0) m |= kAsInfNin;
    if (a.infSoul > 0) m |= kAsInfSoul;
    if (a.dmgDealtPct > 100) m |= kAsDmgUp;
    if (a.kiDealtPct > 100) m |= kAsKiUp;
    if (a.dmgTakenPct >= 0 && a.dmgTakenPct < 100) m |= kAsDmgTaken;
    if (a.bossKiDrain > 0 || a.oneHitKi > 0 || a.holdKi > 0 || a.kiFloorPct > 100) m |= kAsBossKi;
    if ((a.bossSpeedPct >= 0 && a.bossSpeedPct < 100) || a.playerSpeedPct > 100) m |= kAsSpeed;
    if (a.frozen > 0) m |= kAsFreeze;
    if (a.bossInf > 0) m |= kAsBossInf;
    return m;
}
// the first few assists, for the log / the menu ("infinite health, damage up")
inline std::string AssistText(uint32_t m) {
    static const char* const n[] = {"infinite health", "infinite Ki", "infinite ninjutsu", "infinite soul cores", "damage up", "Ki damage up",
                                    "less damage taken", "boss Ki assist", "speed assist", "frozen fight", "settings changed mid-run", "infinite boss health"};
    std::string s;
    for (int i = 0; i < (int)(sizeof n / sizeof n[0]); ++i)
        if (m & (1u << i)) { if (!s.empty()) s += ", "; s += n[i]; }
    return s;
}

}  // namespace n3assist
