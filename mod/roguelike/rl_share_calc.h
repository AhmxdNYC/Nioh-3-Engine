// rl_share_calc.h - Roguelike's whole setup as a code (N3RL<version>-..., the Menu tool's service "codes": shared/abi/codes_abi.h). A Full run: who, class, start weapons, difficulty,
// run code (the rooms, arenas, enemies and doors come from it), boss rhythm. A Boss run: run code, boss rhythm, bosses, arena, difficulty, modifiers and the
// Fight options that change the fight (common/boss_run/saved_runs_calc.h). Not in it: records, the HUD, help for the player.
// Version 2: the Guardian Spirits, and more rewards at the doors than version 1 had. Version 3: other rooms, the curve of 25 December (rl_hard_calc.h).
// An older code is still read, and the page says that its run is another one (old).
// CODES ARE OUT THERE: another order or size in SetupWalk, or another k_rl_prime, makes the old ones unreadable. Then the kind's version goes up and the walk still reads version 1.
// Pure; at file scope, after rl_run_calc.h and saved_runs_calc.h. tests/rl_share_test.cpp.
#pragma once
namespace rlshare {
struct Setup {
    int play = 0;                 // kPlayFull / kPlayBoss (rl_config.h)
    int code = 0;                 // 0 = a new one for every run
    int who = 0, cls = 0, sam = 0, nin = 0, tier = 0;  // as RlCfg
    int rhythm = 0;               // as RlCfg, for both ways to play
    int spirit = 0;               // as RlCfg
    int old = 0;                  // read from a code of version 1 or 2: other rooms, other doors
    int own = 0;                  // the DLCs of who made it (RlOwns): other maps, bosses and enemies, so other rooms
    saved::Run boss;              // kPlayBoss; without a name
};
static const N3CodeKind kKind = {(uint32_t)sizeof(N3CodeKind), 3, "RL", "Roguelike", "Bosses > Roguelike > Copy or paste a setup", nullptr, nullptr};
enum { F_PLAY = 1, F_CODE, F_CODELOW, F_WHO, F_CLS, F_SAM, F_NIN, F_TIER, F_OWN, F_RHYTHM, F_SPIRIT };  // of its own: WalkRun's are not used by a full run, and here they only help to guess
inline int32_t SetupWalk(N3Coder* c, void* data) {
    Setup& s = *static_cast<Setup*>(data);
    if (c->reading) { s = Setup(); s.old = c->version < 3; }
    s.play = c->num(c, F_PLAY, s.play, 2, 0, 0);
    const int high = c->num(c, F_CODE, s.code >> 8, 9, 0, 0), low = c->num(c, F_CODELOW, s.code & 255, 8, 0, 0);
    s.code = high << 8 | low;
    if (s.play > 1 || s.code > rl::kCodeMax) return 0;
    s.rhythm = c->num(c, F_RHYTHM, s.rhythm, 1, 0, 0);
    if (s.play == 1) return saved::WalkRun(c, s.boss);
    s.who = c->num(c, F_WHO, s.who, 1, 0, 0);
    if (!s.who) {
        s.cls = c->num(c, F_CLS, s.cls, 4, 0, 0);
        s.sam = c->num(c, F_SAM, s.sam, 4, 0, 0);
        s.nin = c->num(c, F_NIN, s.nin, 4, 0, 0);
        if (s.cls >= rl::kClasses || s.sam > rl::kStartPicks || s.nin > rl::kStartPicks) return 0;
    }
    if (!s.who && c->version >= 2) { s.spirit = c->num(c, F_SPIRIT, s.spirit, 4, 0, 0); if (s.spirit >= rl::kSpirits) return 0; }
    s.tier = c->num(c, F_TIER, s.tier, 3, 0, 0);
    s.own = c->num(c, F_OWN, s.own, 2, 0, 0);
    return s.tier < 4 && !c->bad;
}
}  // namespace rlshare
