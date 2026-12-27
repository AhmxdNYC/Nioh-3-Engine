// rl_sim_builds.h - Roguelike simulator: per-reward fight model (damage, defence, health, Ki, enemy Ki break, speed, risk)
// and 12 goal-driven automatic players (1,000 runs each) measuring run depth, real door choices, build variety, and reward pick rates.
// Included by tests/rl_sim_test.cpp. Fight results are a ROUGH GUESS for comparing builds, never proof of the real game.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../rl_shop_calc.h"

namespace rl_sim {
using namespace rl;

// ---- playstyle profile (how a player fights in combat, used to evaluate conditional cards honestly) ----
struct StyleProfile {
    double artShare = 0.30;      // share of melee hits that are Martial Arts
    double swapRate = 0.25;      // 0 = stays on one weapon/style, 1 = swaps often
    double moveVariety = 0.60;   // 0 = spams one move, 1 = varies moves constantly
    double toolUse = 0.25;       // 0..1 willingness to throw ninjutsu tools
    double talismanUse = 0.25;   // 0..1 willingness to cast talismans
    double coreUse = 0.30;       // 0..1 willingness to throw soul cores
    double spiritUse = 0.30;     // 0..1 willingness to use Guardian Spirit / Living Artifact
    double pulseSkill = 0.55;    // 0..1 perfect Ki Pulse rate
    double cleanSkill = 0.50;    // 0..1 uptime of "not hit recently"
    double burstFreq = 0.35;     // Burst Counter frequency
    int prefStyle = -1;          // -1 = both, 0 = Samurai, 1 = Ninja
    bool wantHeavy = false;
    bool wantLight = false;
    bool refuseWeaponSwap = false;
    bool riskBlind = false;      // takes pure variance cards (Loaded Dice R2, Tides, Eclipse) without mitigating
};

// ---- combat state tracked across a run (snowball, sworn blade, hp, elixirs, deaths saved) ----
struct SimBody {
    double hp = 100.0;           // current HP (on maxHp scale)
    double maxHp = 100.0;        // effective max HP before Glass Cannon cap
    int elixir = 3;
    int snowWins = 0;            // Snowball room streak
    int swornWins = 0;           // Sworn Blade room streak
    int feastWins = 0;           // Blood Feast room streak
    int deathSavesUsed = 0;      // Death's Bargain procs
    double spiritGauge = 0.0;    // 0..100 carried/charged Amrita & Spirit Force gauge
};

// ---- per-reward evaluated build axes (every reward mapped to its own effect on damage, defence, health, Ki) ----
struct BuildEval {
    double dmg = 1.0;            // effective outgoing DPS multiplier
    double def = 1.0;            // effective incoming damage divisor (higher = tougher)
    double maxHp = 100.0;        // max HP bar (Constitution/Stamina; 100 = base class start)
    double hpCapFrac = 1.0;      // Glass Cannon caps playable HP at 0.50
    double ki = 1.0;             // player Ki sustain / recovery multiplier
    double kiBreak = 1.0;        // enemy Ki break multiplier
    double speed = 1.0;          // player action speed multiplier
    double healPerSec = 0.0;     // passive/hit/pulse healing in % of maxHp per second
    double healPerKill = 0.0;    // % of maxHp healed per enemy kill
    double healBonus = 1.0;      // multiplier on card healing (Titan's Heart)
    double healOnHitTaken = 0.0; // fraction of last hit healed back (Warrior Blood for Blood)
    double drainPerSec = 0.0;    // % of maxHp drained per second in fight (Blood Bargain, Blood Arts, Drunken Monk)
    double spikeHazard = 1.0;    // burst incoming hit multiplier (Tides, Two Faces, Eclipse, Loaded Dice R2)
    double spiritGen = 0.0;      // gauge % gained per room (Awakened Spirit, Spirit Pulse, Spirit Siphon, Armor Spirit, Core R3)
    bool badMedicine = false;    // healing deals damage instead (triggers +60% buff)
    int deathLives = 0;          // remaining Death's Bargain lives
};

inline bool IsHeavyPiece(const Item& a) {
    if (a.kind != kItArmour) return false;
    for (int s = 0; s < kArmourSets; ++s) {
        const ArmourRow& row = ArmourAt(s);
        if (a.slot >= 0 && a.slot < kSlots && row.id[a.slot] == a.gameId) return row.heavy;
    }
    return false;
}

inline int ActiveWeaponLevel(const Run& r, const StyleProfile& sp, bool samLock, bool ninLock) {
    const int l0 = std::max(r.weapon[0].level, r.second[0].level);
    const int l1 = std::max(r.weapon[1].level, r.second[1].level);
    if (samLock || sp.prefStyle == kSamurai) return l0;
    if (ninLock || sp.prefStyle == kNinja) return l1;
    return (l0 + l1) / 2;
}

inline int CountTotalCards(const Run& r) {
    int n = 0;
    for (int i = kArtDefs; i < kDefs; ++i)
        if (OtherAt(i - kArtDefs).kind == kItCard) n += r.rank[i];
    return n;
}

inline BuildEval EvalBuild(const Run& r, const SimBody& b, const StyleProfile& sp, const Room& room, double skill) {
    BuildEval e;
    const bool boss = room.type == kBoss;
    const int foes = std::max(1, RoomFoes(room));
    const double clean = std::clamp(sp.cleanSkill * (0.55 + 0.25 * skill), 0.15, 0.92);
    const double pulse = std::clamp(sp.pulseSkill * (0.65 + 0.18 * skill), 0.20, 0.95);

    static const struct CardIdx {
        int roninsvow = DefByKey("roninsvow"), lastsamurai = DefByKey("lastsamurai"), shadowsvow = DefByKey("shadowsvow");
        int endlesspouch = DefByKey("endlesspouch"), corefury = DefByKey("corefury"), spiritstart = DefByKey("spiritstart");
        int spiritpulse = DefByKey("spiritpulse"), spiritkill = DefByKey("spiritkill"), spiritwell = DefByKey("spiritwell"), glasscrown = DefByKey("glasscrown");
        int livingpulse = DefByKey("livingpulse"), drunkenmonk = DefByKey("drunkenmonk"), threemasks = DefByKey("threemasks");
        int bloodarts = DefByKey("bloodarts"), forbiddenart = DefByKey("forbiddenart"), readyarts = DefByKey("readyarts");
        int twinsouls = DefByKey("twinsouls"), nevertwice = DefByKey("nevertwice"), whirlwind = DefByKey("whirlwind");
        int restless = DefByKey("restless"), dulledge = DefByKey("dulledge"), married = DefByKey("married");
        int thousandcuts = DefByKey("thousandcuts"), lonewolf = DefByKey("lonewolf"), glasscannon = DefByKey("glasscannon");
        int bloodbargain = DefByKey("bloodbargain"), badmedicine = DefByKey("badmedicine"), lifethief = DefByKey("lifethief");
        int deathsbargain = DefByKey("deathsbargain"), perfectionist = DefByKey("perfectionist"), snowball = DefByKey("snowball");
        int burstmaster = DefByKey("burstmaster"), loadeddice = DefByKey("loadeddice"), ironskin = DefByKey("ironskin");
        int firmguard = DefByKey("firmguard"), secondskin = DefByKey("secondskin"), braceswarm = DefByKey("braceswarm");
        int stoicguard = DefByKey("stoicguard"), kibreaker = DefByKey("kibreaker"), heavyhands = DefByKey("heavyhands");
        int shatter = DefByKey("shatter"), windtaker = DefByKey("windtaker"), deeproots = DefByKey("deeproots");
        int bloodfeast = DefByKey("bloodfeast"), titansheart = DefByKey("titansheart"), hungrycore = DefByKey("hungrycore");
        int yokaiecho = DefByKey("yokaiecho"), soulharvest = DefByKey("soulharvest"), tides = DefByKey("tides");
        int twofaces = DefByKey("twofaces"), eclipse = DefByKey("eclipse");
        int sig_spear = DefByKey("sig_spear"), sig_sword = DefByKey("sig_sword"), sig_glaive = DefByKey("sig_glaive");
        int sig_duals = DefByKey("sig_duals"), sig_axe = DefByKey("sig_axe"), sig_odachi = DefByKey("sig_odachi");
        int sig_fists = DefByKey("sig_fists"), sig_hoko = DefByKey("sig_hoko"), sig_ninjato = DefByKey("sig_ninjato");
        int sig_ninjaduals = DefByKey("sig_ninjaduals"), sig_kusari = DefByKey("sig_kusari"), sig_tonfa = DefByKey("sig_tonfa");
        int sig_hatchets = DefByKey("sig_hatchets"), sig_staff = DefByKey("sig_staff"), sig_talons = DefByKey("sig_talons");
        int sig_ninjahoko = DefByKey("sig_ninjahoko");
    } cid;
    auto activeRank = [&](int d) -> int { return d >= 0 && Active(r, d) ? r.rank[d] : 0; };
#define rankOf(k) activeRank(cid.k)
    const bool samLock = rankOf(roninsvow) > 0 || rankOf(lastsamurai) > 0;
    const bool ninLock = rankOf(shadowsvow) > 0;

    // 1. Stats (7 real Nioh 3 stats, baseline class start is 5 + 10 in two main stats)
    const double con = std::max(0, r.stat[kConstitution] - 5);
    const double hrt = std::max(0, r.stat[kHeart] - 5);
    const double sta = std::max(0, r.stat[kStamina] - 5);
    const double str = std::max(0, r.stat[kStrength] - 5);
    const double skl = std::max(0, r.stat[kSkill] - 5);
    const double itl = std::max(0, r.stat[kIntellect] - 5);
    const double mag = std::max(0, r.stat[kMagic] - 5);

    e.maxHp = 100.0 * (1.0 + 0.015 * con + 0.005 * sta);
    e.ki *= (1.0 + 0.008 * hrt + 0.005 * itl);
    e.kiBreak *= (1.0 + 0.006 * str);
    const double statDmg = 1.0 + 0.0010 * con + 0.0015 * hrt + 0.0030 * str + 0.0030 * skl + 0.0015 * itl + 0.0020 * mag;
    const double toolStat = 1.0 + 0.012 * skl;
    const double talStat = 1.0 + 0.012 * mag + 0.006 * itl;

    // 2. Weapon & Armour gear levels + Heavy/Light armor tradeoff
    const int wLvl = ActiveWeaponLevel(r, sp, samLock, ninLock);
    const double wScale = std::pow(1.02, std::clamp(wLvl - room.hard.level, -40, 40));
    e.dmg *= wScale * statDmg;

    double avgArm = 0.0;
    int heavyCnt = 0;
    int armGuardPct = 0, armGuardKiPct = 0, armKiRegenPct = 0, armHpPct = 0, armKiBreakPct = 0, armSpiritPct = 0;
    for (int s = 0; s < kSlots; ++s) {
        avgArm += r.armour[s].level;
        if (IsHeavyPiece(r.armour[s])) ++heavyCnt;
        switch (r.armour[s].fx) {
            case kFxArmGuard:   armGuardPct += r.armour[s].fxValue; break;
            case kFxArmGuardKi: armGuardKiPct += r.armour[s].fxValue; break;
            case kFxArmKiRegen: armKiRegenPct += r.armour[s].fxValue; break;
            case kFxArmHp:      armHpPct += r.armour[s].fxValue; break;
            case kFxArmKiBreak: armKiBreakPct += r.armour[s].fxValue; break;
            case kFxArmSpirit:  armSpiritPct += r.armour[s].fxValue; break;
            default: break;
        }
    }
    avgArm /= kSlots;
    const double armScale = std::pow(1.02, std::clamp(avgArm - (double)room.hard.level, -40.0, 40.0));
    // Heavy armor: +5% tougher per piece, -3% Ki efficiency per piece unless offset by Stamina
    const double heavyDef = 1.0 + 0.05 * heavyCnt;
    const double heavyKiPen = std::max(0.0, 0.03 * heavyCnt - 0.0035 * sta);
    e.def *= armScale * heavyDef / (std::max(50, 100 - armGuardPct) / 100.0);
    e.ki *= std::max(0.75, 1.0 - heavyKiPen) * (1.0 + armKiRegenPct / 100.0) / (std::max(40, 100 - armGuardKiPct) / 100.0);
    e.kiBreak *= 1.0 + armKiBreakPct / 100.0;
    e.maxHp *= 1.0 + armHpPct / 100.0;
    e.spiritGen += armSpiritPct * (boss ? 1.0 : std::min(5.0, (double)foes * 0.5));

    // 3. Class Passive
    const ClassRow& cls = ClassAt(r.cls);
    double toolRefillMult = 1.0;
    double talRefillMult = 1.0;
    if (cls.fx == kFxStrongHeals) e.healOnHitTaken += 0.35;           // Blood for Blood: heals ~50% of last hit when landing strong attack
    if (cls.fx == kFxDodgeGivesUse) toolRefillMult += 0.50 * std::min(1.5, skill * 0.6);  // Empty Sleeve: Ninja evades refund tool uses
    if (cls.fx == kFxHitsGiveUse) talRefillMult += 0.55;              // Ink and Steel: every 12th hit refunds a talisman use

    // 3B. The starting power and his most Ki. The shares of the hits are a guess; who has a power leans towards it
    e.ki *= std::sqrt(KiNow(r) / 100.0);
    if (r.power >= 0) {
        const double up = PowerUp(r.power, r.powerRank) / 100.0, down = 1.0 - PowerAt(r.power).down / 100.0; const auto mix = [&](double share) { return share * (1.0 + up) + (1.0 - share) * down; };
        switch (r.power) {
            case kPwArts:   e.dmg *= mix(std::min(0.75, sp.artShare + 0.10)); break;
            case kPwSwap:   e.dmg *= mix(0.12 + 0.25 * sp.swapRate); break;
            case kPwStrong: e.dmg *= 0.42 * (1.0 + up) + 0.40 * down + 0.18; break;
            case kPwFirst:  e.dmg *= mix(boss ? 0.02 : 0.15); break;
            case kPwCrowd:  e.dmg *= boss ? down : 1.0 + up * 2.6; break;
            case kPwEdge:   e.dmg *= mix(0.32); break;
            case kPwThrown: e.dmg *= mix(0.16 + 0.35 * std::max(sp.toolUse, sp.talismanUse)); break;
            case kPwAllOut: e.dmg *= 1.0 + up; break;
            case kPwKillHeal: e.healPerKill += up * 100.0; break;
            default: break;
        }
        e.def *= 100.0 / PowerTaken(r.power, r.powerRank);
    }

    // 4. Weapon Traits on carried weapons
    int traitCount = 0;
    for (int k = 0; k < 4; ++k) {
        const Item& w = Arm(r, k);
        if (!w.kind || !w.fx) continue;
        if (samLock && (k & 1) == 1) continue;
        if (ninLock && (k & 1) == 0) continue;
        ++traitCount;
    }
    const double traitShare = traitCount > 0 ? 1.0 / std::max(1, std::min(2, traitCount)) : 0.0;
    for (int k = 0; k < 4; ++k) {
        const Item& w = Arm(r, k);
        if (!w.kind || !w.fx) continue;
        if (samLock && (k & 1) == 1) continue;
        if (ninLock && (k & 1) == 0) continue;
        const double wgt = (sp.prefStyle == (k & 1) || samLock || ninLock) ? 1.0 : traitShare;
        switch (w.fx) {
            case kFxKillKi:     e.ki *= 1.0 + 0.14 * wgt * (boss ? 0.15 : 1.0); break;
            case kFxKillHeal:   e.healPerKill += 5.0 * wgt; break;
            case kFxCrowd:      e.dmg *= 1.0 + (boss ? 0.03 : 0.08 * std::min(4, foes - 1) * 0.45) * wgt; break;
            case kFxFirstBlood: e.dmg *= 1.0 + (boss ? 0.03 : 0.14) * wgt; break;
            case kFxSwapHit:    e.dmg *= 1.0 + 0.20 * sp.swapRate * wgt; break;
            case kFxLowHealth:  e.dmg *= 1.0 + (b.hp < e.maxHp * 0.5 ? 0.24 : 0.08) * wgt; break;
            case kFxRepeatKi:   e.ki *= 1.0 + 0.20 * sp.moveVariety * wgt; break;
            default: break;
        }
    }

    // 5. Martial Arts (48 weapon arts: R1 unlock, R2 +8% Ki/hit, R3 +1 use/kill, R4+ +15%/rank MA dmg)
    int activeArts = 0;
    int artR2 = 0, artR3 = 0, artDmgBonusPct = 0;
    for (int d = 0; d < kArtDefs; ++d) {
        if (!Active(r, d)) continue;
        if (samLock && StyleOf(DefAt(d).weapon) != kSamurai) continue;
        if (ninLock && StyleOf(DefAt(d).weapon) != kNinja) continue;
        ++activeArts;
        const int rk = r.rank[d];
        if (rk >= 2) ++artR2;
        if (rk >= 3) ++artR3;
        if (rk >= 4) artDmgBonusPct += (rk - 3) * 15;
    }
    if (activeArts > 0) {
        const double unlockBonus = std::min(0.14, 0.045 * activeArts);
        const double avgArtDmgPct = (double)artDmgBonusPct / std::max(1, std::min(activeArts, 3));
        e.dmg *= 1.0 + unlockBonus + (avgArtDmgPct / 100.0) * sp.artShare;
        if (artR2 > 0) e.ki *= 1.0 + std::min(0.24, 0.08 * artR2) * sp.artShare * 1.5;
        if (artR3 > 0 && !boss) {
            toolRefillMult += 0.25 * std::min(3, artR3);
            talRefillMult += 0.25 * std::min(3, artR3);
        }
    }

    // 6. Ninjutsu Tools (10 tools: now scale through R3+! R3 marks target for +25% MA dmg, R4+ +15%/rank tool dmg!)
    const bool hasEndless = rankOf(endlesspouch) > 0;
    if (hasEndless) {
        toolRefillMult += 1.25 * pulse;  // Endless Pouch refills ninjutsu on perfect Ki Pulse
    }
    double toolOffense = 0.0;
    double toolCcDef = 0.0;
    double toolMarkBonus = 0.0;
    for (int i = 0; i < 10; ++i) {
        const int def = kArtDefs + i;
        if (!Active(r, def)) continue;
        const Def d = DefAt(def);
        const int rk = r.rank[def];
        const double uses = (double)UsesOf(d, rk) * toolRefillMult;
        const double r4Mult = rk >= 4 ? (1.0 + 0.15 * (rk - 3)) : 1.0;
        const double scale = (0.35 + 0.65 * sp.toolUse) * toolStat * r4Mult;
        if (rk >= 3) toolMarkBonus = std::max(toolMarkBonus, 0.25 * sp.artShare * (0.25 + 0.75 * sp.toolUse));
        // Direct throw / DoT vs crowd-control traps (Caltrops idx 6, Paralytic Groundfire idx 9)
        if (i == 6 || i == 9) {
            toolCcDef += std::min(0.18, 0.016 * uses) * scale;
            toolOffense += std::min(0.10, 0.008 * uses) * scale;
        } else if (i == 4 || i == 5) {  // Pinwheel / Storm Kunai (higher burst)
            toolOffense += std::min(0.32, 0.022 * uses) * scale;
        } else if (i == 2 || i == 3 || i == 7 || i == 8) {  // Fire/Poison Shuriken & Groundfire (burn/poison DoT)
            toolOffense += std::min(0.28, 0.018 * uses) * scale;
        } else {  // Shuriken / Kunai
            toolOffense += std::min(0.20, 0.012 * uses) * scale;
        }
    }
    e.dmg *= (1.0 + toolMarkBonus);
    e.def *= 1.0 + std::min(0.30, toolCcDef);

    // 7. Talismans & Offensive Onmyo Shots (20 total: 10 classic + 6 base shots/familiar + 4 DLC1/2 spells; R3+ grants +25% + 15%/rank weapon dmg for 10s!)
    double talDmgAdd = 0.0;
    double talDefAdd = 0.0;
    double talKiAdd = 0.0;
    double talHealAdd = 0.0;
    double talKiBrkAdd = 0.0;
    double bestTalEdge = 0.0;
    for (int i = 10; i < 30; ++i) {
        const int def = kArtDefs + i;
        if (!Active(r, def)) continue;
        const Def d = DefAt(def);
        const int rk = r.rank[def];
        const double uses = (double)UsesOf(d, rk) * talRefillMult;
        const double uptime = std::min(0.90, 0.22 * uses * (0.5 + 0.5 * sp.talismanUse)) * std::min(1.6, 0.75 + 0.25 * talStat);
        if (rk >= 3) bestTalEdge = std::max(bestTalEdge, (0.25 + 0.15 * (rk - 3)) * uptime * 0.55);
        switch (i) {
            case 10: talDmgAdd += 0.14 * uptime; break;                  // Fire Talisman (imbue + burn)
            case 11: talDmgAdd += 0.20 * uptime; break;                  // Water Talisman (imbue + Saturated)
            case 12: talDmgAdd += 0.11 * uptime; talDefAdd += 0.14 * uptime; break; // Lightning (slows enemy)
            case 13: talDmgAdd += 0.11 * uptime; talDefAdd += 0.11 * uptime; break; // Wind (weakens enemy atk)
            case 14: talDefAdd += 0.26 * uptime; talDmgAdd += 0.06 * uptime; break; // Sloth (major slow)
            case 15: talKiAdd  += 0.45 * uptime; talDefAdd += 0.08 * uptime; break; // Barrier (fast Ki + guard)
            case 16: talDmgAdd += 0.22 * uptime; break;                  // Power Talisman
            case 17: talDefAdd += 0.28 * uptime; break;                  // Steel Talisman (hardens defence)
            case 18: talHealAdd += 1.40 * uptime; break;                 // Life Leech Talisman (lifesteal)
            case 19: talDmgAdd += 0.24 * uptime; break;                  // Weakness Talisman (foe def down)
            case 20: talDmgAdd += 0.24 * uptime; break;                  // Fire Shot (direct spell + Scorch)
            case 21: talDmgAdd += 0.26 * uptime; break;                  // Water Shot (direct spell + Saturated)
            case 22: talDmgAdd += 0.20 * uptime; talDefAdd += 0.12 * uptime; break; // Lightning Shot (spell + slow)
            case 23: talDmgAdd += 0.20 * uptime; talDefAdd += 0.10 * uptime; break; // Wind Shot (spell + weaken)
            case 24: talDmgAdd += (boss ? 0.24 : 0.34) * uptime; break;  // Explosive Shot (AoE fireball burst)
            case 25: talDmgAdd += 0.30 * uptime; break;                  // Fire Familiar (orbiting melee-caster scorch)
            case 26: talKiBrkAdd += 0.32 * uptime; talDmgAdd += 0.08 * uptime; break; // Ki-Carving Talisman (DLC1)
            case 27: talDmgAdd += 0.26 * uptime; break;                  // Grudge Shot (DLC2)
            case 28: talDefAdd += 0.24 * uptime; talDmgAdd += 0.08 * uptime; break; // Binding Talisman (DLC2)
            case 29: talDmgAdd += 0.22 * uptime; break;                  // Poisonfield Talisman (DLC2)
            default: break;
        }
    }
    e.dmg *= (1.0 + std::min(1.10, bestTalEdge));
    e.def *= 1.0 + std::min(0.65, talDefAdd);
    e.ki *= 1.0 + std::min(0.50, talKiAdd);
    e.kiBreak *= 1.0 + std::min(0.45, talKiBrkAdd);
    e.healPerSec += talHealAdd;

    // 7B. Soul Cores (10 verified base-game cores, Yang slots 0..1; R2 +25% dmg, R3 +20% Spirit/Amrita on throw, R4+ +15%/rank)
    int ownedCores = 0;
    double coreDmg = 0.0, coreKiBrk = 0.0;
    const double coreFuryMult = 1.0 + 0.45 * std::min(2, rankOf(corefury));
    for (int i = 0; i < kOtherDefs; ++i) {
        const int def = kArtDefs + i;
        if (OtherAt(i).kind != kItCore || !Active(r, def)) continue;
        ++ownedCores;
        const int rk = r.rank[def];
        const double rMult = (rk >= 2 ? 1.25 + (rk > 3 ? 0.15 * (rk - 3) : 0.0) : 1.0) * coreFuryMult;
        coreDmg += 0.14 * rMult * (0.25 + 0.75 * sp.coreUse);
        coreKiBrk += 0.12 * rMult * (0.25 + 0.75 * sp.coreUse);
        if (rk >= 3) e.spiritGen += 16.0 * (0.3 + 0.7 * sp.coreUse);
    }
    // Active attack sources (tools, offensive/buff talismans, soul cores) share combat cast time: additive bucket rather than 3x compounded multipliers
    e.dmg *= 1.0 + std::min(1.75, std::min(1.40, toolOffense) + std::min(1.15, talDmgAdd) + std::min(1.10, coreDmg));
    e.kiBreak *= 1.0 + std::min(0.95, coreKiBrk);

    // 7B2. Samurai, Ninja & Spirit core skills (8 auto-active) + 8 Skill Management passives (f84 > 0)
    static const int idDeflect = DefByName("Deflect"), idFlux = DefByName("Flux"), idFlux2 = DefByName("Flux II"), idFlash = DefByName("Flash Attack");
    static const int idEvade = DefByName("Evade"), idMistFlash = DefByName("Mist Flash"), idAirDodge = DefByName("Mid-Air Dodge"), idBurstBrk = DefByName("Burst Break");
    static const int idRunWater = DefByName("Running Water"), idVersat = DefByName("Versatility"), idUnshak = DefByName("Unshakable"), idYokBan = DefByName("Yokai Banisher");
    static const int idBackSip = DefByName("Backstab Life Siphon"), idPolish = DefByName("Polished Form"), idRecoup = DefByName("Recoup"), idThrown = DefByName("Thrown Blade Counter");
    if (activeRank(idDeflect))   { e.def *= 1.08; e.ki *= 1.06; e.dmg *= 1.03; }
    if (activeRank(idFlux))      { e.ki *= 1.0 + 0.12 * pulse; }
    if (activeRank(idFlux2))     { e.ki *= 1.0 + 0.10 * pulse; }
    if (activeRank(idFlash))     { e.dmg *= 1.0 + 0.12 * sp.swapRate; }
    if (activeRank(idEvade))     { e.def *= 1.07; e.ki *= 1.06; toolRefillMult += 0.25 * sp.toolUse; }
    if (activeRank(idMistFlash)) { e.dmg *= 1.0 + 0.10 * sp.swapRate; }
    if (activeRank(idAirDodge))  { e.def *= 1.04; }
    if (activeRank(idBurstBrk))  { e.kiBreak *= 1.0 + 0.15 * sp.burstFreq; e.spiritGen += 10.0 * sp.burstFreq; }
    if (activeRank(idRunWater))  { e.ki *= 1.12; e.def *= 1.05; }
    if (activeRank(idVersat))    { e.dmg *= 1.0 + 0.24 * sp.moveVariety * (0.4 + 0.6 * sp.artShare); }
    if (activeRank(idUnshak))    { e.def *= 1.10; e.ki *= 1.08; }
    if (activeRank(idYokBan))    { e.kiBreak *= 1.14; }
    if (activeRank(idBackSip))   { e.healPerSec += 0.55; }
    if (activeRank(idPolish))    { e.dmg *= 1.0 + 0.14 * clean; }
    if (activeRank(idRecoup))    { e.healPerSec += 0.65 * pulse; }
    if (activeRank(idThrown))    { e.dmg *= 1.0 + 0.10 * sp.toolUse; e.def *= 1.04; }

    // 7B3. Ranged Weapons (slot 13) & Accessories (slots 9..10)
    for (int i = 0; i < kOtherDefs; ++i) {
        const int def = kArtDefs + i;
        if (!Active(r, def)) continue;
        const Def d = OtherAt(i);
        const int rk = r.rank[def];
        const int sc = std::min(3, rk);
        if (d.kind == kItRanged) {
            const double rm = 1.0 + 0.08 * std::min(4, rk - 1);
            if (d.gameId == 0x1A69)      { e.dmg *= 1.0 + 0.10 * rm; e.kiBreak *= 1.0 + 0.14 * rm; }  // Dragon's Roar
            else if (d.gameId == 0x10C9) { e.dmg *= 1.0 + 0.09 * rm; e.kiBreak *= 1.0 + 0.10 * rm; }  // Matchlock
            else if (d.gameId == 0x364D) { e.dmg *= 1.0 + 0.08 * rm; e.kiBreak *= 1.0 + 0.12 * rm; }  // Ryomen Bow
            else                         { e.dmg *= 1.0 + 0.09 * rm; e.def *= 1.04; }                 // Seer's Bow
        } else if (d.kind == kItAccessory) {
            e.def *= 1.0 + 0.03 * sc;  // physical accessory defence
            if (d.gameId == 0xD4C8)      { e.dmg *= 1.0 + (0.04 + 0.02 * sc) * sp.coreUse; e.spiritGen += (7 + 3 * sc) * (boss ? 1.0 : std::min(5.0, foes * 0.5)); }
            else if (d.gameId == 0x4987) { e.dmg *= 1.0 + (0.07 + 0.03 * sc) * sp.artShare; e.ki *= 1.0 + (0.05 + 0.03 * sc); }
            else if (d.gameId == 0x5C5F) { e.def /= (100.0 - (5 + 3 * sc)) / 100.0; e.ki /= (100.0 - (8 + 4 * sc)) / 100.0; }
            else if (d.gameId == 0x2B98) { e.maxHp *= 1.0 + (6 + 4 * sc) / 100.0; e.kiBreak *= 1.0 + (6 + 4 * sc) / 100.0; }
            else if (d.gameId == 0x31BA) { e.dmg *= 1.0 + (0.06 + 0.03 * sc) * sp.talismanUse; e.spiritGen += (5 + 3 * sc) * (boss ? 1.0 : std::min(5.0, foes * 0.5)); }
            else if (d.gameId == 0x3A40) { e.maxHp *= 1.0 + (5 + 3 * sc) / 100.0; e.healPerKill += (2 + 2 * sc); }
        }
    }

    // 7C. Guardian Spirit pair + Spirit/Amrita gauge burst value
    if (const int rk = rankOf(spiritstart)) e.spiritGen += 40.0 * rk;
    if (const int rk = rankOf(spiritpulse)) e.spiritGen += (10.0 * rk) * 3.0 * pulse;
    if (const int rk = rankOf(spiritkill))  e.spiritGen += (15.0 * rk) * (boss ? 1.0 : std::min(5.0, (double)foes * 0.5));
    const double avgSpirit = std::min(100.0, b.spiritGauge * 0.65 + e.spiritGen * 0.65);
    if (avgSpirit > 25.0) {
        const double spiritPower = (avgSpirit / 100.0) * (0.20 + 0.80 * sp.spiritUse);
        e.dmg *= 1.0 + 0.24 * spiritPower;
        e.def *= 1.0 + 0.14 * spiritPower;
        e.kiBreak *= 1.0 + 0.16 * spiritPower;
    }
    if (const int rk = rankOf(spiritwell)) {
        const double highUp = avgSpirit >= 50.0 ? 0.85 : avgSpirit >= 30.0 ? 0.40 : 0.10;
        e.dmg *= 1.0 + (0.25 * rk) * highUp;
    }

    // 8. Every General Card & Merged Card (exact mechanics from run_cards_table/fight/build_calc.h)
    const int totalCards = CountTotalCards(r);
    double cardDealtPct = 100.0;
    double cardTakenPct = 100.0;

    if (const int rk = rankOf(livingpulse)) {
        e.healPerSec += 0.22 * pulse * (3.0 * rk);  // ~1 Ki pulse every 4.5s * 3/6/9% max HP
    }
    if (hasEndless) {
        // -30% body weapon damage (ranged tools unaffected)
        const double bodyShare = 1.0 - 0.35 * sp.toolUse;
        e.dmg *= (1.0 - 0.30 * bodyShare);
    }
    if (const int rk = rankOf(drunkenmonk)) {
        // Imperfect pulse: next hit x2/x3; Perfect pulse: -4%/-8% max HP
        const double impRate = 1.0 - pulse;
        e.dmg *= 1.0 + impRate * (rk >= 2 ? 0.38 : 0.22);
        e.drainPerSec += 0.16 * pulse * (rk >= 2 ? 8.0 : 4.0);
    }
    if (rankOf(threemasks)) {
        // 3 Samurai stances: +50% dmg / -50% taken / 2x Ki regen (player leans into best stance ~45% time)
        if (!ninLock) {
            e.dmg *= 1.16;
            cardTakenPct *= 0.84;
            e.ki *= 1.25;
        }
    }
    if (rankOf(bloodarts)) {
        // Martial Arts x2 (+100% dmg), costs 5% max HP per MA cast
        e.dmg *= 1.0 + 1.00 * sp.artShare;
        e.drainPerSec += 0.90 * sp.artShare;  // ~0.18 MA casts/s * 5% HP
    }
    if (rankOf(forbiddenart)) {
        // Most used MA -90%, everything else +40% (player adapts slightly if diverse, hurt if spamming 1 move)
        const double bannedShare = 0.08 + 0.16 * (1.0 - sp.moveVariety) * sp.artShare;
        e.dmg *= (1.0 - bannedShare) * 1.40 + bannedShare * 0.10;
    }
    if (rankOf(readyarts)) {
        // Full Arts Proficiency at room start
        e.dmg *= 1.0 + 0.14 * (0.4 + 0.6 * sp.artShare);
    }
    if (rankOf(twinsouls)) {
        // Holstered weapon charges 0..20s -> up to +100% for 8s on swap
        e.dmg *= 1.0 + 0.42 * sp.swapRate;
    }
    if (rankOf(nevertwice)) {
        // New move +15% up to +90%, repeat of last 4 = -50% & reset
        const double net = -0.18 + 0.68 * sp.moveVariety;
        e.dmg *= std::max(0.65, 1.0 + net);
    }
    if (rankOf(whirlwind)) {
        // Merged (twinsouls + nevertwice): +20%/new move up to +120% (no -50% penalty!) * up to +150% on swap
        e.dmg *= (1.0 + 0.65 * sp.moveVariety) * (1.0 + 0.58 * sp.swapRate);
    }
    if (rankOf(restless)) {
        // +35% dmg, forces style flip every 20s (hurts one-style builds slightly, great for swappers)
        e.dmg *= 1.35 * (sp.refuseWeaponSwap ? 0.90 : 1.0);
        e.spikeHazard *= 1.06;  // involuntary mid-combat flip risk
    }
    if (rankOf(dulledge)) {
        // +40% dmg, -4%/hit; 8s on back sharpens -> positive for swappers, negative for stay-on-one!
        const double net = sp.swapRate >= 0.45 ? (0.14 + 0.16 * sp.swapRate) : (-0.18 + 0.45 * sp.swapRate);
        e.dmg *= std::max(0.75, 1.0 + net);
    }
    if (rankOf(married)) {
        // Sworn Blade: +12%/room cleared without swapping
        e.dmg *= 1.0 + 0.12 * b.swornWins;
    }
    if (rankOf(thousandcuts)) {
        // Repeat exact move +25% up to +200%; another resets -> shines for low-variety / one-weapon spam
        const double spam = 1.0 - sp.moveVariety;
        e.dmg *= 1.0 + 0.10 + 0.85 * spam * spam;
    }
    if (rankOf(roninsvow)) {
        e.dmg *= 1.60;
    }
    if (rankOf(shadowsvow)) {
        e.dmg *= 1.60;
    }
    if (rankOf(lonewolf)) {
        const int others = std::max(0, totalCards - 1);
        cardDealtPct += (60 - 15 * others);  // can go negative at 5+ other cards!
    }
    if (rankOf(lastsamurai)) {
        const int others = std::max(0, totalCards - 1);
        e.dmg *= 1.0 + std::max(0, 100 - 10 * others) / 100.0;
    }
    if (rankOf(glasscannon)) {
        cardDealtPct += 40.0;
        e.hpCapFrac = std::min(e.hpCapFrac, 0.50);
    }
    if (rankOf(glasscrown)) {
        e.dmg *= 1.65;
        cardTakenPct *= 1.25;
        e.spikeHazard *= 1.60;
    }
    if (rankOf(bloodbargain)) {
        cardDealtPct += 30.0;
        e.drainPerSec += 0.30;
    }
    if (rankOf(badmedicine)) {
        e.badMedicine = true;
        // Triggers +60% dmg for 20s when any healing is reversed; huge risk since elixirs hurt you!
        e.dmg *= 1.38;
    }
    if (const int rk = rankOf(lifethief)) {
        e.healPerSec += (rk >= 2 ? 2.2 : 1.1);  // 0.4/0.8% per hit, ~2.75 hits/s
    }
    if (const int rk = rankOf(deathsbargain)) {
        e.deathLives = rk;
    }
    if (const int rk = rankOf(perfectionist)) {
        // Unhit: +40%/+80%, hit: -40%; R2 recovers after 5 perfect pulses
        const double up = rk >= 2 ? std::min(0.95, clean + 0.25 * pulse) : clean * 0.78;
        const double mult = up * (1.0 + 0.40 * rk) + (1.0 - up) * 0.60;
        e.dmg *= mult;
    }
    if (const int rk = rankOf(snowball)) {
        cardDealtPct += (rk >= 2 ? 20.0 : 10.0) * b.snowWins;
    }
    if (const int rk = rankOf(burstmaster)) {
        e.dmg *= 1.0 + 0.06 * rk * sp.burstFreq;
        e.kiBreak *= 1.0 + 0.16 * rk * sp.burstFreq;
    }
    if (const int rk = rankOf(loadeddice)) {
        // R1: (1/6)*4 + (5/6)*0.75 = 1.2917; R2: (1/6)*5.5 + (5/6)*0.75 = 1.5417 vs enemy 1.2917!
        e.dmg *= rk >= 2 ? 1.5417 : 1.2917;
        if (rk >= 2) {
            cardTakenPct *= 1.2917;
            e.spikeHazard *= 1.80;
        }
    }
    // Newly enabled + 16 new cards (Defence, Ki Break, Max-HP Bar, Soul Cores)
    if (const int rk = rankOf(ironskin)) cardTakenPct -= 15.0 * rk;
    if (const int rk = rankOf(firmguard)) e.ki *= 1.0 + 0.22 * rk;
    if (const int rk = rankOf(secondskin)) cardTakenPct *= (rk >= 2 ? 0.78 : 0.86);  // first hit full dmg, follow-ups within 5/7s reduced
    if (const int rk = rankOf(braceswarm)) {
        const int extra = boss ? 0 : std::min(4, foes - 1);
        const double cut = std::min(65.0, (8.0 + 6.0 * extra) * rk);
        cardTakenPct *= (100.0 - cut) / 100.0;
    }
    if (const int rk = rankOf(stoicguard)) cardTakenPct *= (rk >= 2 ? 0.86 : 0.91);  // reduces 1 hit every 12s
    if (const int rk = rankOf(kibreaker)) e.kiBreak *= 1.0 + 0.20 * rk;
    if (const int rk = rankOf(heavyhands)) e.kiBreak *= 1.0 + (0.35 * rk) * (0.35 + 0.65 * sp.artShare);
    if (const int rk = rankOf(shatter)) {
        const double brokenUp = std::clamp(0.18 * e.kiBreak, 0.14, 0.48);
        e.dmg *= 1.0 + (0.35 * rk) * brokenUp;
    }
    if (const int rk = rankOf(windtaker)) {
        const double breaksPerSec = 0.07 * e.kiBreak;
        e.healPerSec += breaksPerSec * (4.0 * rk);
        e.ki *= 1.0 + 0.20 * rk * std::min(1.8, e.kiBreak);
    }
    int hpMultPct = 100;
    if (const int rk = rankOf(deeproots)) hpMultPct += 20 * rk;
    if (const int rk = rankOf(bloodfeast)) hpMultPct += (rk >= 2 ? 12 : 6) * b.feastWins;
    if (rankOf(titansheart)) { hpMultPct += 35; e.healBonus += 0.30; e.speed *= 0.92; }
    e.maxHp *= std::min(300, hpMultPct) / 100.0;
    if (ownedCores > 0) {
        const double throwUp = 0.45 + 0.40 * sp.coreUse;
        if (rankOf(hungrycore)) { e.dmg *= 1.0 + 0.50 * throwUp; e.drainPerSec += 0.35 * throwUp; }
        if (const int rk = rankOf(yokaiecho)) {
            const double bon = (rk >= 2 ? 0.55 : 0.30) * throwUp;
            e.dmg *= 1.0 + bon; e.kiBreak *= 1.0 + bon;
        }
        if (const int rk = rankOf(soulharvest)) e.healPerSec += (0.09 * throwUp) * (6.0 * rk);
    }
    if (const int rk = rankOf(tides)) {
        // 50% time player +50%/+80%, 50% time enemy +50%/+80%
        const double amp = rk >= 2 ? 0.80 : 0.50;
        e.dmg *= 1.0 + 0.50 * amp;
        cardTakenPct *= 1.0 + 0.50 * amp;
        e.spikeHazard *= 1.0 + amp;
    }
    if (rankOf(twofaces) && boss) {
        // Boss-only: >50% HP = 0.5x both ways, <=50% HP = 2.0x both ways (mean ~1.0x time-weighted, lethal phase-2 spikes!)
        e.dmg *= 0.92;
        cardTakenPct *= 1.15;
        e.spikeHazard *= 2.0;
    }
    if (rankOf(eclipse)) {
        // Merged (tides + twofaces): works in ALL rooms! 12s 2.5x dealt & 0.5x taken <-> 12s 0.5x dealt & 2.5x taken
        e.dmg *= 1.50;
        cardTakenPct *= 1.50;
        e.spikeHazard *= 2.30;
    }

    // 9. 16 Weapon Signature Cards (only active when that weapon is carried & in active style)
    auto sigShare = [&](int w) -> double {
        if (!Carries(r, w)) return 0.0;
        const int st = StyleOf(w);
        if (samLock && st != kSamurai) return 0.0;
        if (ninLock && st != kNinja) return 0.0;
        if (sp.prefStyle == st || samLock || ninLock) return r.second[st].kind ? 0.65 : 1.0;
        return r.second[st].kind ? 0.35 : 0.55;
    };
    if (rankOf(sig_spear))      e.dmg *= 1.0 + 0.24 * sigShare(kSpear);
    if (rankOf(sig_sword))      e.dmg *= 1.0 + 0.40 * sigShare(kSword);
    if (rankOf(sig_glaive))     e.healPerSec += 1.1 * sigShare(kSwitchglaive);
    if (rankOf(sig_duals))      e.dmg *= 1.0 + 0.36 * clean * sigShare(kDualSwords);
    if (rankOf(sig_axe))        e.kiBreak *= 1.0 + 0.60 * sigShare(kAxe);
    if (rankOf(sig_odachi))     { const double s = sigShare(kOdachi); e.dmg *= 1.0 + 0.40 * s; e.speed *= 1.0 - 0.10 * s; }
    if (rankOf(sig_fists))      e.dmg *= 1.0 + 0.32 * sigShare(kFists);  // avg ~40% missing HP in risky fights -> +32%
    if (rankOf(sig_hoko))       cardTakenPct *= 1.0 - 0.30 * sigShare(kHoko);
    if (rankOf(sig_ninjato))    e.dmg *= 1.0 + 0.45 * clean * sigShare(kNinjaSword);
    if (rankOf(sig_ninjaduals)) e.speed *= 1.0 + 0.12 * sigShare(kNinjaDuals);
    if (rankOf(sig_kusari))     e.healPerSec += 1.0 * sigShare(kKusarigama);
    if (rankOf(sig_tonfa))      e.kiBreak *= 1.0 + 0.48 * clean * sigShare(kTonfa);
    if (rankOf(sig_hatchets))   e.dmg *= 1.0 + 0.25 * sigShare(kHatchets);
    if (rankOf(sig_staff))      e.dmg *= 1.0 + 0.40 * sp.moveVariety * sigShare(kSplitstaff);
    if (rankOf(sig_talons) && boss) e.dmg *= 1.0 + 0.20 * sigShare(kTalons);
    if (rankOf(sig_ninjahoko))  { const double s = sigShare(kNinjaHoko); e.dmg *= 1.0 + 0.15 * s; cardTakenPct *= 1.0 - 0.20 * s; }

    // Apply clamps matching PickSum (dealt >= 20%, taken >= 40%)
    cardDealtPct = std::clamp(cardDealtPct, 20.0, 5000.0);
    cardTakenPct = std::clamp(cardTakenPct, 40.0, 2000.0);
    e.dmg *= cardDealtPct / 100.0;
    e.def /= cardTakenPct / 100.0;

    // Speed, Ki sustain, and Enemy Ki Break convert cleanly into real combat DPS & safety!
    // - Higher Ki sustain = fewer winded pauses (+up to 25% DPS) and better blocking (+up to 22% defence).
    // - Higher Enemy Ki Break = more grapples/out-of-Ki staggers (+up to 28% DPS and +25% defence).
    // - Higher Speed = faster kills & cleaner dodges.
    const double kiEff = std::clamp(e.ki, 0.55, 2.20);
    const double kbEff = std::clamp(e.kiBreak, 0.70, 2.40);
    const double spdEff = std::clamp(e.speed, 0.70, 1.50);
    e.dmg *= (0.82 + 0.18 * kiEff) * (0.80 + 0.20 * kbEff) * (0.35 + 0.65 * spdEff);
    e.def *= (0.84 + 0.16 * kiEff) * (0.82 + 0.18 * kbEff) * (0.50 + 0.50 * spdEff);
#undef rankOf

    return e;
}

// ---- rough fight resolution using the per-reward BuildEval (NOT proof of the real game!) ----
struct FightParams {
    double roomHealth = 0;
    double crowd = 1.0;
    int hitPct = 120;
    int speedPct = 100;
    int hitTop = 70;
    double skill = 1.0;
};

struct FightOutcome {
    bool alive = true;
    double seconds = 0.0;
    bool snowMelted = false;
    bool deathSaved = false;
};

inline FightOutcome ResolveFight(Run& r, SimBody& b, const StyleProfile& sp, const FightParams& fp, Dice& d) {
    FightOutcome out;
    const BuildEval ev = EvalBuild(r, b, sp, r.now, fp.skill);
    const bool boss = r.now.type == kBoss;
    const int foes = std::max(1, RoomFoes(r.now));

    // Preserve previous maxHp ratio if maxHp grew, enforce Glass Cannon cap
    const double capHp = ev.maxHp * ev.hpCapFrac;
    if (ev.maxHp > b.maxHp) b.hp += (ev.maxHp - b.maxHp);
    b.maxHp = ev.maxHp;
    if (b.hp > capHp) b.hp = capHp;

    // Room duration (rough model calibrated so Act 2-3 bosses last ~50-65s with the expanded reward pool)
    const double baseDps = boss ? 66.0 : 132.0;
    out.seconds = fp.roomHealth / std::max(15.0, baseDps * ev.dmg) + 6.0 * r.now.nGroups;

    // Incoming raw damage over the fight
    double hurt = out.seconds * (boss ? 1.92 : 1.22) * fp.crowd * (fp.hitPct / 100.0) * (fp.speedPct / 100.0)
                / std::max(0.25, ev.def) / std::max(0.3, fp.skill) * (0.60 + d.Roll(80) / 100.0);

    // Self-drain over fight (respects 10% max HP floor)
    const double floorHp = ev.maxHp * 0.10;
    const double drainTotal = (ev.drainPerSec / 100.0) * ev.maxHp * out.seconds;
    // Net passive + kill healing over fight (boosted by Titan's Heart healBonus)
    double healTotal = ((ev.healPerSec / 100.0) * out.seconds + (ev.healPerKill / 100.0) * foes) * ev.maxHp * ev.healBonus;

    if (ev.badMedicine) {
        // Bad Medicine reverses healing into self-damage (to 10% floor)!
        const double rev = std::min(std::max(0.0, b.hp - floorHp), healTotal * 0.35 + drainTotal);
        b.hp -= rev;
        healTotal = 0.0;
    } else {
        // Net drain vs passive heal applied gradually with each hit chunk
        const double netPassive = healTotal - drainTotal;
        if (netPassive < 0.0) {
            b.hp = std::max(std::min(b.hp, floorHp), b.hp + netPassive);
        }
    }

    const double baseTop = 20.0 * (fp.hitPct / 100.0) / std::max(0.25, ev.def) * ev.spikeHazard;
    const double hitCap = (!boss && fp.hitTop > 0) ? std::min(baseTop, ev.maxHp * fp.hitTop / 100.0) : baseTop;
    const int nSteps = std::max(1, (int)std::ceil(hurt / std::max(5.0, hitCap)));
    const double healPerStep = (!ev.badMedicine && healTotal > drainTotal) ? (healTotal - drainTotal) / nSteps : 0.0;
    static const int idSnow = DefByKey("snowball"), idMarried = DefByKey("married"), idFeast = DefByKey("bloodfeast");
    const int snowRk = idSnow >= 0 ? r.rank[idSnow] : 0;

    while (hurt > 0.0) {
        const double h = std::min(hurt, std::max(4.0, hitCap));
        hurt -= h;
        b.hp -= h;
        if (b.hp <= 0.0) {
            if (ev.deathLives > 0) {
                b.hp = 1.0;
                RunLoseCards(r);
                b.snowWins = 0;
                b.swornWins = 0;
                b.feastWins = 0;
                ++b.deathSavesUsed;
                out.deathSaved = true;
                break;  // 1.5s grace lets player finish/escape the burst
            }
            out.alive = false;
            return out;
        }
        // Snowball melt check (<25% R1 / <50% R2)
        if (snowRk > 0 && b.hp < ev.maxHp * (snowRk >= 2 ? 0.50 : 0.25)) {
            b.snowWins = 0;
            out.snowMelted = true;
        }
        // Warrior Blood for Blood + passive heal between hits
        if (!ev.badMedicine) {
            b.hp = std::min(capHp, b.hp + h * ev.healOnHitTaken + healPerStep);
            if (b.hp < capHp * 0.50 && b.elixir > 0) {
                --b.elixir;
                b.hp = std::min(capHp, b.hp + ev.maxHp * 0.60);
            }
        }
    }

    // Room cleared: increment room-streak cards if intact and carry spirit gauge forward
    if (idSnow >= 0 && r.rank[idSnow] > 0 && !out.snowMelted) ++b.snowWins;
    if (idMarried >= 0 && r.rank[idMarried] > 0) ++b.swornWins;
    if (idFeast >= 0 && r.rank[idFeast] > 0) ++b.feastWins;
    b.spiritGauge = std::min(100.0, b.spiritGauge * 0.45 + ev.spiritGen * 0.55);
    return out;
}

// ---- 12 Player Build Goals ----
enum Goal : int {
    kGoalGear = 0,
    kGoalTank,       // hard to kill
    kGoalHealth,     // health bar & healing
    kGoalKi,         // Ki & breaking enemy Ki
    kGoalOneWeapon,  // one weapon
    kGoalSamSkills,  // samurai skills (Martial Arts)
    kGoalNinja,      // ninja (ninjutsu)
    kGoalTalismans,  // talismans (Onmyo)
    kGoalRiskReward, // risky with high reward
    kGoalJustRisky,  // just risky (chaos/variance)
    kGoalSoulCores,  // soul cores (missing today)
    kGoalSpirit,     // guardian spirit & gauge (missing today)
    kGoals
};

static const char* const kGoalName[kGoals] = {
    "gear",
    "hard to kill",
    "health",
    "Ki",
    "one weapon",
    "samurai skills",
    "ninja",
    "talismans",
    "risky+reward",
    "just risky",
    "soul cores",
    "spirit/gauge",
};

inline int GoalClass(int goal, int seed) {
    switch (goal) {
        case kGoalGear:       return seed % 3;
        case kGoalTank:       return kWarrior;
        case kGoalHealth:     return kWarrior;
        case kGoalKi:         return seed % 2 == 0 ? kWarrior : kMage;
        case kGoalOneWeapon:  return seed % 2 == 0 ? kWarrior : kShinobi;
        case kGoalSamSkills:  return kWarrior;
        case kGoalNinja:      return kShinobi;
        case kGoalTalismans:  return kMage;
        case kGoalRiskReward: return seed % 2 == 0 ? kWarrior : kShinobi;
        case kGoalJustRisky:  return seed % 3;
        case kGoalSoulCores:  return seed % 3;
        case kGoalSpirit:     return seed % 3;
        default:              return kWarrior;
    }
}

inline void GoalWeapons(int goal, int cls, int seed, int& samPick, int& ninPick) {
    // Picks are indices 0..7 into StartWeapon(cls, style, idx). Class picks 0..2 are its preferred weapons.
    (void)cls;
    switch (goal) {
        case kGoalTank:       samPick = 2; ninPick = 0; break;  // Warrior: Hoko & Shield (2), Ninja Hoko (0)
        case kGoalHealth:     samPick = (seed % 2 == 0) ? 3 : 0; ninPick = (seed % 2 == 0) ? 4 : 1; break;  // Switchglaive/Kusari mix
        case kGoalKi:         samPick = 0; ninPick = 1; break;  // Warrior: Axe (0), Tonfa (1)
        case kGoalOneWeapon:  samPick = seed % 3; ninPick = seed % 3; break;
        case kGoalSamSkills:  samPick = seed % 3; ninPick = seed % 3; break;
        case kGoalNinja:      samPick = seed % 3; ninPick = seed % 3; break;
        case kGoalTalismans:  samPick = seed % 3; ninPick = seed % 3; break;
        default:              samPick = seed % 3; ninPick = (seed / 3) % 3; break;
    }
}

inline StyleProfile GoalStyle(int goal) {
    StyleProfile sp;
    switch (goal) {
        case kGoalGear:       sp.artShare = 0.35; sp.swapRate = 0.40; sp.moveVariety = 0.65; break;
        case kGoalTank:       sp.artShare = 0.25; sp.swapRate = 0.20; sp.moveVariety = 0.55; sp.talismanUse = 0.60; sp.wantHeavy = true; break;
        case kGoalHealth:     sp.artShare = 0.30; sp.swapRate = 0.20; sp.moveVariety = 0.55; sp.pulseSkill = 0.70; sp.talismanUse = 0.50; break;
        case kGoalKi:         sp.artShare = 0.40; sp.swapRate = 0.30; sp.moveVariety = 0.75; sp.pulseSkill = 0.80; sp.burstFreq = 0.70; sp.wantLight = true; break;
        case kGoalOneWeapon:  sp.artShare = 0.45; sp.swapRate = 0.00; sp.moveVariety = 0.25; sp.prefStyle = kSamurai; sp.refuseWeaponSwap = true; break;
        case kGoalSamSkills:  sp.artShare = 0.62; sp.swapRate = 0.15; sp.moveVariety = 0.70; sp.prefStyle = kSamurai; break;
        case kGoalNinja:      sp.artShare = 0.20; sp.swapRate = 0.35; sp.moveVariety = 0.65; sp.toolUse = 0.95; sp.prefStyle = kNinja; sp.cleanSkill = 0.65; break;
        case kGoalTalismans:  sp.artShare = 0.25; sp.swapRate = 0.30; sp.moveVariety = 0.60; sp.talismanUse = 0.95; break;
        case kGoalRiskReward: sp.artShare = 0.45; sp.swapRate = 0.35; sp.moveVariety = 0.65; sp.cleanSkill = 0.65; sp.pulseSkill = 0.65; break;
        case kGoalJustRisky:  sp.artShare = 0.35; sp.swapRate = 0.55; sp.moveVariety = 0.50; sp.riskBlind = true; break;
        case kGoalSoulCores:  sp.coreUse = 0.95; sp.artShare = 0.35; sp.spiritUse = 0.55; break;
        case kGoalSpirit:     sp.spiritUse = 0.95; sp.pulseSkill = 0.75; sp.coreUse = 0.55; break;
        default: break;
    }
    return sp;
}

// How strongly a single Offer matches a goal: 0 = off-goal, 10..100 = on-goal affinity
inline int OfferGoalAffinity(const Run& r, const Offer& o, int goal) {
    const int id = o.id;
    const bool isStat = id >= kOffStat && id < kOffReforge;
    const bool isWepReforge = id >= kOffReforge && id < kOffArmReforge;
    const bool isArmReforge = id >= kOffArmReforge && id < kOffSupply;
    const bool isReforge = isWepReforge || isArmReforge;
    const bool isSupply = id >= kOffSupply && !BigIs(id);
    if (BigIs(id)) {  // the big ones of the first rooms
        const int b = id - kOffBig;
        if (b < kBigArmour) return goal == kGoalGear ? 100 : goal == kGoalOneWeapon && b < 2 ? 75 : 20;
        if (b == kBigArmour) return goal == kGoalGear || goal == kGoalTank ? 95 : 20;
        if (b == kBigKi) return goal == kGoalKi ? 100 : 20;
        if (b == kBigElixir) return goal == kGoalHealth ? 60 : 10;
        return b == kBigPower ? 40 : 15;
    }
    const Def d = (id >= 0 && id < kDefs) ? DefAt(id) : Def{};
    const char* k = (id >= 0 && id < kDefs) ? d.key : "";
    auto isKey = [&](const char* s) { return k[0] && std::strcmp(k, s) == 0; };

    switch (goal) {
        case kGoalGear:
            if (isWepReforge) return 100;
            if (isArmReforge) return 95;
            if (id >= kArtDefs && (d.kind == kItRanged || d.kind == kItAccessory)) return 90;
            if (isKey("twinsouls") || isKey("dulledge") || isKey("whirlwind")) return 45;
            if (id >= 0 && id < kDefs && d.weapon >= 0 && d.kind == kItCard) return 55;
            return 0;

        case kGoalTank:
            if (isKey("ironskin") || isKey("secondskin") || isKey("braceswarm") || isKey("stoicguard") || isKey("firmguard")) return 100;
            if (isKey("sig_hoko") || isKey("sig_ninjahoko")) return 100;
            if (isArmReforge && (o.item.fx == kFxArmGuard || o.item.fx == kFxArmGuardKi || o.item.fx == kFxArmHp)) return 90;
            if (isArmReforge) return 65;
            if (id >= kArtDefs && d.kind == kItAccessory && (d.gameId == 0x5C5F || d.gameId == 0x2B98)) return 90;
            if (id >= kArtDefs && d.kind == kItSkill && (!std::strcmp(d.name, "Deflect") || !std::strcmp(d.name, "Evade") || !std::strcmp(d.name, "Mid-Air Dodge") || !std::strcmp(d.name, "Unshakable") || !std::strcmp(d.name, "Running Water"))) return 80;
            if (isKey("threemasks") || isKey("deathsbargain")) return 75;
            if (id >= kArtDefs && d.kind == kItTalisman && (!std::strcmp(d.name, "Steel Talisman") || !std::strcmp(d.name, "Barrier Talisman") || !std::strcmp(d.name, "Sloth Talisman") || !std::strcmp(d.name, "Wind Talisman") || !std::strcmp(d.name, "Lightning Talisman") || !std::strcmp(d.name, "Binding Talisman"))) return 80;
            if (isStat && (o.item.stat == kConstitution || o.item.stat == kStamina)) return 55;
            return 0;

        case kGoalHealth:
            if (isKey("deeproots") || isKey("bloodfeast") || isKey("titansheart")) return 100;
            if (isKey("livingpulse") || isKey("lifethief") || isKey("sig_glaive") || isKey("sig_kusari") || isKey("soulharvest")) return 95;
            if (id >= kArtDefs && d.kind == kItAccessory && (d.gameId == 0x3A40 || d.gameId == 0x2B98)) return 95;
            if (id >= kArtDefs && d.kind == kItSkill && (!std::strcmp(d.name, "Recoup") || !std::strcmp(d.name, "Backstab Life Siphon") || !std::strcmp(d.name, "Polished Form"))) return 85;
            if (isArmReforge && o.item.fx == kFxArmHp) return 90;
            if (id >= kArtDefs && d.kind == kItTalisman && !std::strcmp(d.name, "Life Leech Talisman")) return 95;
            if (isStat && o.item.stat == kConstitution) return 85;
            if (isStat && o.item.stat == kStamina) return 45;
            if (isKey("deathsbargain")) return 60;
            if (isSupply && (o.item.supply == kSupElixir || o.item.supply == kSupHealth)) return 50;
            return 0;

        case kGoalKi:
            if (isKey("kibreaker") || isKey("shatter") || isKey("windtaker") || isKey("heavyhands") || isKey("firmguard")) return 100;
            if (isKey("sig_axe") || isKey("sig_tonfa") || isKey("burstmaster")) return 100;
            if (isArmReforge && (o.item.fx == kFxArmKiBreak || o.item.fx == kFxArmKiRegen || o.item.fx == kFxArmGuardKi)) return 85;
            if (id >= kArtDefs && d.kind == kItSkill && (!std::strcmp(d.name, "Flux") || !std::strcmp(d.name, "Flux II") || !std::strcmp(d.name, "Deflect") || !std::strcmp(d.name, "Burst Break") || !std::strcmp(d.name, "Running Water") || !std::strcmp(d.name, "Yokai Banisher"))) return 90;
            if (id >= kArtDefs && d.kind == kItAccessory && (d.gameId == 0x4987 || d.gameId == 0x2B98)) return 85;
            if (id >= kArtDefs && d.kind == kItRanged && (d.gameId == 0x364D || d.gameId == 0x1A69)) return 70;
            if (isKey("livingpulse") || isKey("drunkenmonk") || isKey("threemasks") || isKey("endlesspouch")) return 65;
            if (id >= kArtDefs && d.kind == kItTalisman && (!std::strcmp(d.name, "Barrier Talisman") || !std::strcmp(d.name, "Ki-Carving Talisman"))) return 90;
            if (id >= 0 && id < kArtDefs && o.op == kOpRaise && r.rank[id] == 1) return 65;
            if (isStat && (o.item.stat == kHeart || o.item.stat == kStrength || o.item.stat == kIntellect)) return 60;
            return 0;

        case kGoalOneWeapon:
            if (isKey("married") || isKey("thousandcuts") || isKey("roninsvow") || isKey("shadowsvow") || isKey("lonewolf")) return 100;
            if (o.makes >= 0 && !std::strcmp(DefAt(o.makes).key, "lastsamurai")) return 110;
            if (id >= 0 && id < kDefs && d.weapon >= 0 && d.kind == kItCard) return 85;
            if (id >= kArtDefs && d.kind == kItAccessory && d.gameId == 0x4987) return 80;
            if (id >= kArtDefs && d.kind == kItSkill && (!std::strcmp(d.name, "Polished Form") || !std::strcmp(d.name, "Unshakable"))) return 75;
            if (isWepReforge && (id - kOffReforge) < 2) return 75;
            if (id >= 0 && id < kArtDefs && StyleOf(d.weapon) == kSamurai) return 45;
            return 0;

        case kGoalSamSkills:
            if (id >= 0 && id < kArtDefs && StyleOf(d.weapon) == kSamurai) return o.op == kOpRaise ? 95 : 80;
            if (id >= kArtDefs && d.kind == kItSkill && (!std::strcmp(d.name, "Deflect") || !std::strcmp(d.name, "Flux") || !std::strcmp(d.name, "Flux II") || !std::strcmp(d.name, "Flash Attack") || !std::strcmp(d.name, "Versatility") || !std::strcmp(d.name, "Yokai Banisher"))) return 95;
            if (id >= kArtDefs && d.kind == kItAccessory && d.gameId == 0x4987) return 90;
            if (isKey("bloodarts") || isKey("readyarts") || isKey("forbiddenart") || isKey("roninsvow") || isKey("heavyhands")) return 90;
            if (isKey("thousandcuts")) return 55;
            if (isStat && (o.item.stat == kStrength || o.item.stat == kSkill || o.item.stat == kHeart)) return 45;
            return 0;

        case kGoalNinja:
            if (id >= kArtDefs && d.kind == kItTool) return o.op == kOpRaise ? 95 : 90;
            if (id >= kArtDefs && d.kind == kItSkill && (!std::strcmp(d.name, "Evade") || !std::strcmp(d.name, "Mist Flash") || !std::strcmp(d.name, "Mid-Air Dodge") || !std::strcmp(d.name, "Thrown Blade Counter") || !std::strcmp(d.name, "Backstab Life Siphon"))) return 90;
            if (id >= kArtDefs && d.kind == kItRanged) return 85;
            if (isKey("endlesspouch") || isKey("shadowsvow")) return 100;
            if (isKey("sig_ninjato") || isKey("sig_ninjaduals") || isKey("sig_kusari") || isKey("sig_hatchets") || isKey("sig_talons")) return 60;
            if (isStat && o.item.stat == kSkill) return 55;
            return 0;

        case kGoalTalismans:
            if (id >= kArtDefs && d.kind == kItTalisman) return o.op == kOpRaise ? 95 : 90;
            if (id >= kArtDefs && d.kind == kItAccessory && d.gameId == 0x31BA) return 90;
            if (isKey("endlesspouch")) return 75;
            if (isStat && (o.item.stat == kMagic || o.item.stat == kIntellect)) return 60;
            return 0;

        case kGoalRiskReward:
            if (isKey("glasscannon") || isKey("glasscrown") || isKey("bloodbargain") || isKey("bloodarts") || isKey("badmedicine") || isKey("perfectionist") || isKey("snowball") || isKey("drunkenmonk") || isKey("sig_fists")) return 95;
            if (id >= kArtDefs && d.kind == kItSkill && (!std::strcmp(d.name, "Polished Form") || !std::strcmp(d.name, "Versatility"))) return 75;
            if (id >= kArtDefs && d.kind == kItRanged && d.gameId == 0x1A69) return 70;
            if (isKey("lifethief") || isKey("livingpulse") || isKey("deathsbargain") || isKey("sig_glaive") || isKey("sig_kusari")) return 55;
            if (id >= kArtDefs && d.kind == kItTalisman && !std::strcmp(d.name, "Life Leech Talisman")) return 55;
            return 0;

        case kGoalJustRisky:
            if (isKey("loadeddice") || isKey("glasscrown") || isKey("tides") || isKey("twofaces") || isKey("restless") || isKey("dulledge") || isKey("nevertwice")) return 100;
            if (o.makes >= 0 && !std::strcmp(DefAt(o.makes).key, "eclipse")) return 120;
            if (isKey("glasscannon") || isKey("bloodbargain") || isKey("badmedicine") || isKey("drunkenmonk") || isKey("perfectionist") || isKey("bloodarts") || isKey("titansheart")) return 70;
            return 0;

        case kGoalSoulCores:
            if (id >= kArtDefs && d.kind == kItCore) return o.op == kOpRaise ? 95 : 100;
            if (id >= kArtDefs && d.kind == kItAccessory && d.gameId == 0xD4C8) return 95;
            if (isKey("hungrycore") || isKey("yokaiecho") || isKey("soulharvest") || isKey("corefury")) return 100;
            if (isKey("spiritstart") || isKey("spiritkill") || isKey("spiritpulse")) return 55;
            if (isArmReforge && o.item.fx == kFxArmSpirit) return 60;
            return 0;

        case kGoalSpirit:
            if (isKey("spiritstart") || isKey("spiritpulse") || isKey("spiritwell") || isKey("spiritkill")) return 100;
            if (id >= kArtDefs && d.kind == kItAccessory && (d.gameId == 0xD4C8 || d.gameId == 0x31BA)) return 90;
            if (id >= kArtDefs && d.kind == kItSkill && !std::strcmp(d.name, "Burst Break")) return 95;
            if (isSupply && o.item.supply == kSupGauge) return 90;
            if (isArmReforge && o.item.fx == kFxArmSpirit) return 85;
            if (id >= kArtDefs && d.kind == kItCore) return o.op == kOpRaise ? 75 : 70;
            if (isStat && (o.item.stat == kHeart || o.item.stat == kMagic)) return 55;
            return 0;

        default:
            (void)isReforge;
            return 0;
    }
}

// Fallback generic value (used only to break ties or pick among 0-affinity dry doors)
inline double FallbackOfferValue(const Run& r, const Offer& o) {
    const int id = o.id;
    if (o.makes >= 0) return 22.0;
    if (id >= kOffReforge && id < kOffSupply) return 14.0;
    if (id >= kOffStat && id < kOffReforge) return 10.0;
    if (id >= kOffSupply) return 6.0;
    if (id >= 0 && id < kArtDefs) return o.op == kOpRaise ? 12.0 : 9.0;
    if (id >= kArtDefs && id < kDefs) {
        const Def d = DefAt(id);
        double v = d.kind == kItCard ? 14.0 : 10.0;
        if (o.partner >= 0) v += 5.0;
        if (o.op == kOpRaise) v += 3.0;
        if (!std::strcmp(d.key, "lonewolf") && CountTotalCards(r) >= 3) v = 1.0;
        return v;
    }
    return 1.0;
}

inline int PickDoorForGoal(const Run& r, int goal, Dice& d, bool& anyOnGoal, bool& realChoice, bool& forcedChoice) {
    double goalScore[kDoors] = {};
    double totalScore[kDoors] = {};
    int onGoalDoors = 0;
    for (int i = 0; i < kDoors; ++i) {
        double g = 0.0, fb = 0.0;
        for (int k = 0; k < r.door[i].nRewards; ++k) {
            const Offer& o = r.door[i].reward[k];
            const int aff = OfferGoalAffinity(r, o, goal);
            g += aff;
            fb += FallbackOfferValue(r, o);
        }
        // Weapon vs Heavy/Light Armour door preview bonus for gear/tank/Ki goals!
        if (r.door[i].dropKind != kItNone) {
            if (goal == kGoalGear) g += 35;
            else if (goal == kGoalTank && r.door[i].dropKind == kItArmour && r.door[i].dropHeavy) g += 35;
            else if (goal == kGoalKi && r.door[i].dropKind == kItArmour && !r.door[i].dropHeavy) g += 25;
        }
        goalScore[i] = g;
        if (g > 0.0) ++onGoalDoors;
        // Total score: strong goal priority + small tiebreaker from fallback & tiny RNG jitter
        totalScore[i] = g * 10.0 + fb + (d.Roll(100) * 0.001);
    }
    anyOnGoal = onGoalDoors > 0;
    forcedChoice = (onGoalDoors == 1);
    // A door screen is a "real choice" when 2+ doors offer competing on-goal rewards (genuine build tension)
    int best = 0, second = 1;
    if (totalScore[1] > totalScore[0]) { best = 1; second = 0; }
    if (totalScore[2] > totalScore[best]) { second = best; best = 2; }
    else if (totalScore[2] > totalScore[second]) { second = 2; }
    if (onGoalDoors >= 2) {
        realChoice = (goalScore[second] >= goalScore[best] * 0.50);
    } else {
        realChoice = false;
    }
    return best;
}

inline bool TakeGearForGoal(const Run& r, int goal, const StyleProfile& sp, bool& secondSlot) {
    const Item& drop = r.drop;
    if (drop.kind == kItArmour) {
        const Item& worn = r.armour[drop.slot];
        const bool dropHeavy = IsHeavyPiece(drop), wornHeavy = IsHeavyPiece(worn);
        int bonus = (drop.fx && !worn.fx) ? 5 : 0;
        if (goal == kGoalTank && (drop.fx == kFxArmGuard || drop.fx == kFxArmGuardKi || drop.fx == kFxArmHp)) bonus += 6;
        if (goal == kGoalHealth && drop.fx == kFxArmHp) bonus += 8;
        if (goal == kGoalKi && (drop.fx == kFxArmKiBreak || drop.fx == kFxArmKiRegen || drop.fx == kFxArmGuardKi)) bonus += 7;
        if ((goal == kGoalSpirit || goal == kGoalSoulCores) && drop.fx == kFxArmSpirit) bonus += 7;
        if (sp.wantHeavy) {
            if (dropHeavy && !wornHeavy) return drop.level + bonus >= worn.level - 4;
            if (!dropHeavy && wornHeavy) return drop.level + bonus >= worn.level + 8;
        }
        if (sp.wantLight) {
            if (!dropHeavy && wornHeavy) return drop.level + bonus >= worn.level - 4;
            if (dropHeavy && !wornHeavy) return drop.level + bonus >= worn.level + 8;
        }
        return drop.level + bonus > worn.level;
    }
    const int style = StyleOf(drop.weapon);
    const Item& a = r.weapon[style];
    const Item& b = r.second[style];
    secondSlot = GearRows(r) == 3 && b.level < a.level;
    const Item& worn = (drop.place == 1 || secondSlot) ? b : a;
    if (!worn.kind) {
        // One-weapon stays pure; everyone else fills empty second slot
        return !sp.refuseWeaponSwap;
    }
    const bool sameType = drop.weapon == worn.weapon;
    if (sp.refuseWeaponSwap && !sameType) return false;
    // Tank/Ki prefer keeping signature weapons (Hoko/Axe/Tonfa)
    if (goal == kGoalTank && (worn.weapon == kHoko || worn.weapon == kNinjaHoko) && !sameType) return false;
    if (goal == kGoalKi && (worn.weapon == kAxe || worn.weapon == kTonfa) && !sameType) return false;
    int bonus = (drop.fx && !worn.fx) ? 6 : 0;
    if (goal == kGoalHealth && drop.fx == kFxKillHeal) bonus += 8;
    if (goal == kGoalKi && (drop.fx == kFxKillKi || drop.fx == kFxRepeatKi)) bonus += 8;
    if (goal == kGoalRiskReward && (drop.fx == kFxLowHealth || drop.fx == kFxCrowd)) bonus += 6;
    const int swapPen = sameType ? 0 : (goal == kGoalGear ? 3 : 8);
    return drop.level + bonus > worn.level + swapPen;
}

// Reward telemetry bucket id: 0..kDefs-1 = Defs, kDefs+0..6 = Stats, kDefs+7 = Reforge weapon, kDefs+8 = Reforge armour, kDefs+9..12 = Supply
constexpr int kTelemetryN = kDefs + 13;
inline int TelemetrySlot(int offerId) {
    if (offerId >= 0 && offerId < kDefs) return offerId;
    if (offerId >= kOffStat && offerId < kOffStat + kStats) return kDefs + (offerId - kOffStat);
    if (offerId >= kOffReforge && offerId < kOffArmReforge) return kDefs + kStats;
    if (offerId >= kOffArmReforge && offerId < kOffSupply) return kDefs + kStats + 1;
    if (offerId >= kOffSupply && offerId < kOffSupply + 4) return kDefs + kStats + 2 + (offerId - kOffSupply);
    return -1;
}
inline std::string TelemetryName(int slot) {
    if (slot >= 0 && slot < kArtDefs) return std::string("Art: ") + DefAt(slot).name;
    if (slot >= kArtDefs && slot < kDefs) return DefAt(slot).name;
    if (slot >= kDefs && slot < kDefs + kStats) return std::string("Stat: ") + StatName(slot - kDefs);
    if (slot == kDefs + kStats) return "Reforge weapon";
    if (slot == kDefs + kStats + 1) return "Reforge armour";
    if (slot == kDefs + kStats + 2) return "Supply: 3 Elixirs";
    if (slot == kDefs + kStats + 3) return "Supply: Full ninjutsu and talismans";
    if (slot == kDefs + kStats + 4) return "Supply: Full Health";
    if (slot == kDefs + kStats + 5) return "Supply: Full Spirit and Amrita";
    return "?";
}

// Compact build fingerprint for Jaccard build-variety comparison (cards + tools + talismans + cores + skills + ranged + accessories + weapons + traits + armour traits + spirit)
struct BuildSig {
    uint64_t bits[5] = {};  // 320 bits
    void Set(int idx) { if (idx >= 0 && idx < 320) bits[idx / 64] |= 1ull << (idx % 64); }
};

inline BuildSig MakeBuildSig(const Run& r) {
    BuildSig s;
    for (int i = 0; i < kOtherDefs; ++i)
        if (r.rank[kArtDefs + i] > 0) s.Set(i);
    for (int k = 0; k < 4; ++k) {
        const Item& w = Arm(r, k);
        if (!w.kind) continue;
        s.Set(160 + w.weapon);
        const int t = TraitOf(w);
        if (t >= 0) s.Set(176 + t);
    }
    int heavy = 0;
    for (int i = 0; i < kSlots; ++i) {
        if (IsHeavyPiece(r.armour[i])) ++heavy;
        const int at = ArmourTraitOf(r.armour[i]);
        if (at >= 0) s.Set(184 + at);
    }
    if (heavy >= 4) s.Set(192);
    else if (heavy <= 1) s.Set(193);
    s.Set(196 + (r.spirit % kSpirits));
    return s;
}

inline int PopCount64(uint64_t x) {
    int c = 0;
    while (x) { x &= x - 1; ++c; }
    return c;
}
inline double JaccardDist(const BuildSig& a, const BuildSig& b) {
    int inter = 0, uni = 0;
    for (int i = 0; i < 5; ++i) {
        inter += PopCount64(a.bits[i] & b.bits[i]);
        uni += PopCount64(a.bits[i] | b.bits[i]);
    }
    return uni > 0 ? 1.0 - (double)inter / (double)uni : 0.0;
}

// Global benchmark runner: 12 goals x 1,000 runs each, reporting all 4 required dimensions
template <typename RoomHealthFn, typename CrowdFn, typename HitPctFn, typename SpeedPctFn, typename HitTopFn>
inline void RunBuildVarietyReport(RoomHealthFn roomHealthFn, CrowdFn crowdFn, HitPctFn hitPctFn, SpeedPctFn speedPctFn, HitTopFn hitTopFn, int runsPerGoal = 1000) {
    std::printf("\n========================================================================================================\n");
    std::printf("NIOH 3 ROGUELIKE — 12-GOAL BUILD VARIETY & DECISION SIMULATOR (%d runs/goal = %d total runs)\n", runsPerGoal, runsPerGoal * kGoals);
    std::printf("NOTE: Door offers, shop rerolls, and gear drops use the EXACT real mod rules.\n");
    std::printf("      Fight outcomes below are a ROUGH GUESS (per-reward combat model), NOT proof of the real game.\n");
    std::printf("========================================================================================================\n");

    struct GoalStats {
        std::vector<int> roomsSkill2;
        std::vector<int> roomsSkill1;
        int actClears[3] = {};
        double sumDmg = 0, sumDef = 0, sumMaxHp = 0, sumKi = 0, sumKiBrk = 0;
        long long totalScreens = 0, onGoalScreens = 0, realChoiceScreens = 0, forcedScreens = 0, dryScreens = 0;
        long long shopRerolls = 0, shopStats = 0, shopElixirs = 0;
        double sumOnGoalOwned = 0;
        long long goalOffered[kTelemetryN] = {};
        long long goalTaken[kTelemetryN] = {};
        std::vector<BuildSig> sigs;
    };
    std::vector<GoalStats> gs(kGoals);
    long long globalOffered[kTelemetryN] = {};
    long long globalTaken[kTelemetryN] = {};
    long long globalEndedWith[kDefs] = {};

    auto runOne = [&](int goal, int i, double skill, bool recordTelemetry) -> int {
        const int code = 1 + ((i * 97 + goal * 131 + 17) % kCodeMax);
        const int cls = GoalClass(goal, i);
        int sam = 0, nin = 0;
        GoalWeapons(goal, cls, i, sam, nin);
        const StyleProfile sp = GoalStyle(goal);

        Run r; Orders o; SimBody body; Shop shop;
        Dice d(code, cls * 100 + goal, 900);
        const int spirit = (goal == kGoalSpirit) ? 5 : (goal == kGoalTank) ? 2 : (goal == kGoalHealth) ? 4 : (goal == kGoalKi) ? 3 : (goal == kGoalNinja) ? 1 : (i % kSpirits);
        RunStart(r, code, cls, sam, nin, o, 120, spirit);
        body.elixir = 3;
        const BuildEval e0 = EvalBuild(r, body, sp, r.door[0].room, skill);
        body.maxHp = e0.maxHp;
        body.hp = e0.maxHp;
        int64_t earned = 0;

        while (r.room < 60) {
            ShopSee(shop, r.room, earned);
            // Try up to 2 shop rerolls if doors are completely dry for this goal
            bool anyOn = false, realCh = false, forcedCh = false;
            int chosen = PickDoorForGoal(r, goal, d, anyOn, realCh, forcedCh);

            if (r.room >= 1) {
                // Emergency elixir purchase when hurt
                if (body.elixir <= 1 && ShopMay(shop, kShElixir, earned - shop.spent, body.elixir < 8) == kShOk) {
                    const int64_t p = ShopPrice(shop, kShElixir);
                    ShopBought(shop, p); ShopTake(r, kShElixir, o);
                    body.elixir = std::min(8, body.elixir + 1);
                    if (recordTelemetry) ++gs[goal].shopElixirs;
                }
                // Reroll dry doors up to 2 times if affordable
                for (int rr = 0; rr < 2 && !anyOn; ++rr) {
                    if (ShopMay(shop, kShDoors, earned - shop.spent, true) != kShOk) break;
                    const int64_t p = ShopPrice(shop, kShDoors);
                    ShopBought(shop, p); ShopTake(r, kShDoors, o);
                    if (recordTelemetry) ++gs[goal].shopRerolls;
                    chosen = PickDoorForGoal(r, goal, d, anyOn, realCh, forcedCh);
                }
                // Buy main stat step when flush with Amrita
                if (LowStat(r) >= 0 && ShopMay(shop, kShStat, earned - shop.spent, true) == kShOk && (earned - shop.spent) >= ShopPrice(shop, kShStat) * 2) {
                    const int64_t p = ShopPrice(shop, kShStat);
                    ShopBought(shop, p); ShopTake(r, kShStat, o);
                    if (recordTelemetry) ++gs[goal].shopStats;
                    chosen = PickDoorForGoal(r, goal, d, anyOn, realCh, forcedCh);
                }
            }

            if (recordTelemetry) {
                ++gs[goal].totalScreens;
                if (anyOn) ++gs[goal].onGoalScreens; else ++gs[goal].dryScreens;
                if (realCh) ++gs[goal].realChoiceScreens;
                if (forcedCh) ++gs[goal].forcedScreens;
                for (int di = 0; di < kDoors; ++di) {
                    for (int k = 0; k < r.door[di].nRewards; ++k) {
                        const int slot = TelemetrySlot(r.door[di].reward[k].id);
                        if (slot >= 0) {
                            ++globalOffered[slot];
                            ++gs[goal].goalOffered[slot];
                            if (di == chosen) {
                                ++globalTaken[slot];
                                ++gs[goal].goalTaken[slot];
                            }
                        }
                    }
                }
            }

            RunEnter(r, chosen);
            FightParams fp;
            fp.roomHealth = roomHealthFn(r.now);
            fp.crowd = crowdFn(r.now);
            fp.hitPct = hitPctFn(r.now.hard);
            fp.speedPct = speedPctFn(r.now.hard);
            fp.hitTop = hitTopFn();
            fp.skill = skill;
            const FightOutcome fo = ResolveFight(r, body, sp, fp, d);
            if (!fo.alive) break;

            // Amrita earned ("like the levels" model from rl_shop_test.cpp)
            const int rt = r.now.type;
            earned += (int64_t)(100.0 * (1.0 + 0.30 * r.room) * (rt == kBoss ? 4.0 : rt == kElite ? 1.8 : 1.0) * (75 + d.Roll(51)) / 100.0);

            RunClear(r, o);
            for (int oi = 0; oi < o.n; ++oi) {
                if (o.o[oi].item.kind == kItSupply) {
                    if (o.o[oi].item.supply == kSupElixir) body.elixir = std::min(8, body.elixir + o.o[oi].item.amount);
                    if (o.o[oi].item.supply == kSupHealth) body.hp = body.maxHp * EvalBuild(r, body, sp, r.now, skill).hpCapFrac;
                    if (o.o[oi].item.supply == kSupGauge) body.spiritGauge = 100.0;
                }
            }
            bool sec = false;
            const bool take = TakeGearForGoal(r, goal, sp, sec);
            RunGear(r, take, o, sec);
        }

        if (recordTelemetry) {
            const BuildEval ef = EvalBuild(r, body, sp, r.now, skill);
            gs[goal].sumDmg += ef.dmg;
            gs[goal].sumDef += ef.def;
            gs[goal].sumMaxHp += ef.maxHp * ef.hpCapFrac;
            gs[goal].sumKi += ef.ki;
            gs[goal].sumKiBrk += ef.kiBreak;
            for (int k = 0; k < 3; ++k) gs[goal].actClears[k] += (r.room >= LoopStart(k + 1));
            int onOwned = 0;
            for (int def = 0; def < kDefs; ++def) {
                if (!r.rank[def]) continue;
                ++globalEndedWith[def];
                Offer probe; probe.id = def; probe.op = kOpGive; probe.item = DefItem(def, 1);
                if (OfferGoalAffinity(r, probe, goal) > 0) ++onOwned;
            }
            gs[goal].sumOnGoalOwned += onOwned;
            gs[goal].sigs.push_back(MakeBuildSig(r));
        }
        return r.room;
    };

    for (int g = 0; g < kGoals; ++g) {
        gs[g].roomsSkill2.reserve((size_t)runsPerGoal);
        gs[g].roomsSkill1.reserve((size_t)runsPerGoal);
        gs[g].sigs.reserve((size_t)runsPerGoal);
        for (int i = 0; i < runsPerGoal; ++i) {
            gs[g].roomsSkill2.push_back(runOne(g, i, 2.0, true));
            gs[g].roomsSkill1.push_back(runOne(g, i, 1.0, false));
        }
    }

    // ---- TABLE 1: How far each goal goes (ROUGH GUESS) ----
    std::printf("\n[1] HOW FAR EACH GOAL GOES (rough guess, NOT proof — Default tier, 1000 runs each)\n");
    std::printf("%-14s | s=1 med | s=2 p10/med/p90 | Act1/2/3%%    | Avg End: Dmg   Def  MaxHP   Ki  KiBrk | OnGoalItems\n", "Goal");
    std::printf("---------------+---------+-----------------+--------------+----------------------------------------+------------\n");
    for (int g = 0; g < kGoals; ++g) {
        auto v2 = gs[g].roomsSkill2; std::sort(v2.begin(), v2.end());
        auto v1 = gs[g].roomsSkill1; std::sort(v1.begin(), v1.end());
        const int p10 = v2[v2.size() / 10], med = v2[v2.size() / 2], p90 = v2[v2.size() * 9 / 10];
        const int med1 = v1[v1.size() / 2];
        const double inv = 1.0 / (double)runsPerGoal;
        std::printf("%-14s | %7d |  %3d / %3d / %2d | %3d/%3d/%3d%% |         %4.2fx %4.2fx  %4.0f  %4.2fx %4.2fx | %6.1f\n",
                    kGoalName[g], med1, p10, med, p90,
                    gs[g].actClears[0] * 100 / runsPerGoal, gs[g].actClears[1] * 100 / runsPerGoal, gs[g].actClears[2] * 100 / runsPerGoal,
                    gs[g].sumDmg * inv, gs[g].sumDef * inv, gs[g].sumMaxHp * inv, gs[g].sumKi * inv, gs[g].sumKiBrk * inv,
                    gs[g].sumOnGoalOwned * inv);
    }

    // ---- TABLE 2: How often a door is a REAL choice ----
    std::printf("\n[2] DOOR DECISIONS (exact offer rules across all door screens, s=2.0)\n");
    std::printf("%-14s | Screens | On-Goal%% | RealChoice%% | Forced(1)%% | Dry(0)%% | Shop Rerolls / Stats / Elixirs (per run)\n", "Goal");
    std::printf("---------------+---------+----------+-------------+------------+---------+-----------------------------------------\n");
    for (int g = 0; g < kGoals; ++g) {
        const double sc = (double)std::max(1ll, gs[g].totalScreens);
        const double inv = 1.0 / (double)runsPerGoal;
        std::printf("%-14s | %7lld |   %5.1f%% |      %5.1f%% |     %5.1f%% |  %5.1f%% |   %4.2f rerolls / %4.2f stats / %4.2f elixirs\n",
                    kGoalName[g], gs[g].totalScreens,
                    100.0 * gs[g].onGoalScreens / sc,
                    100.0 * gs[g].realChoiceScreens / sc,
                    100.0 * gs[g].forcedScreens / sc,
                    100.0 * gs[g].dryScreens / sc,
                    gs[g].shopRerolls * inv, gs[g].shopStats * inv, gs[g].shopElixirs * inv);
    }

    // ---- TABLE 3: Build Variety (Within-Goal & Cross-Goal Jaccard Distance) ----
    std::printf("\n[3] BUILD VARIETY (Jaccard distance on cards+tools+talismans+weapons+traits: 0%%=identical, 100%%=unique)\n");
    std::printf("%-14s | Within-Goal | Avg Cross-Goal | Closest Other Goal (dist)      | Top 3 Picked Rewards (pick%% when offered)\n", "Goal");
    std::printf("---------------+-------------+----------------+--------------------------------+-------------------------------------------\n");
    const int samplePairs = 250;
    for (int g = 0; g < kGoals; ++g) {
        double within = 0.0;
        const int n = (int)gs[g].sigs.size();
        for (int k = 0; k < samplePairs; ++k) {
            const int a = (k * 37) % n;
            const int b = (k * 37 + 1 + (k % 19)) % n;
            within += JaccardDist(gs[g].sigs[a], gs[g].sigs[b]);
        }
        within /= samplePairs;

        double crossSum = 0.0, bestDist = 2.0;
        int closest = -1;
        for (int h = 0; h < kGoals; ++h) {
            if (h == g) continue;
            double dgh = 0.0;
            for (int k = 0; k < 150; ++k) {
                dgh += JaccardDist(gs[g].sigs[(k * 29) % n], gs[h].sigs[(k * 43) % (int)gs[h].sigs.size()]);
            }
            dgh /= 150.0;
            crossSum += dgh;
            if (dgh < bestDist) { bestDist = dgh; closest = h; }
        }
        const double crossAvg = crossSum / (kGoals - 1);

        // Top 3 taken rewards for this goal (excluding generic arts unless samurai skills)
        struct TopR { int slot; long long taken; double rate; };
        std::vector<TopR> tr;
        for (int s = 0; s < kTelemetryN; ++s) {
            if (gs[g].goalTaken[s] < 20) continue;
            if (s < kArtDefs && g != kGoalSamSkills) continue;
            tr.push_back({s, gs[g].goalTaken[s], 100.0 * gs[g].goalTaken[s] / std::max(1ll, gs[g].goalOffered[s])});
        }
        std::sort(tr.begin(), tr.end(), [](const TopR& a, const TopR& b) { return a.taken > b.taken; });
        std::string top3;
        for (int k = 0; k < 3 && k < (int)tr.size(); ++k) {
            if (k) top3 += ", ";
            char buf[80];
            std::snprintf(buf, sizeof buf, "%s(%.0f%%)", TelemetryName(tr[k].slot).c_str(), tr[k].rate);
            top3 += buf;
        }
        std::printf("%-14s |      %5.1f%% |         %5.1f%% | %-14s (%4.1f%%)        | %s\n",
                    kGoalName[g], within * 100.0, crossAvg * 100.0,
                    closest >= 0 ? kGoalName[closest] : "-", bestDist * 100.0, top3.c_str());
    }

    // ---- TABLE 4: Rewards EVERYBODY takes vs NOBODY takes (across all 12,000 runs) ----
    struct RowPick { int slot; long long off, tak; double rate; double runPct; };
    std::vector<RowPick> rows;
    const double totalRuns = (double)(runsPerGoal * kGoals);
    for (int s = kArtDefs; s < kTelemetryN; ++s) {  // all cards, tools, talismans, stats, reforge, supplies
        if (s < kDefs && (DefAt(s).flags & (kFlMerged | kFlMine))) continue;
        if (globalOffered[s] < 100) continue;
        const double rp = s < kDefs ? (100.0 * globalEndedWith[s] / totalRuns) : 0.0;
        rows.push_back({s, globalOffered[s], globalTaken[s], 100.0 * globalTaken[s] / globalOffered[s], rp});
    }
    std::sort(rows.begin(), rows.end(), [](const RowPick& a, const RowPick& b) { return a.rate > b.rate; });

    std::printf("\n[4A] TOP 15 MOST-TAKEN REWARDS (across all %d runs — highest pick%% when offered)\n", runsPerGoal * kGoals);
    std::printf("  %-26s | Offered |   Taken | Pick%% | End-of-Run%%\n", "Reward");
    std::printf("  ---------------------------+---------+---------+-------+------------\n");
    for (int i = 0; i < 15 && i < (int)rows.size(); ++i) {
        std::printf("  %-26s | %7lld | %7lld | %4.1f%% | %6.1f%%\n",
                    TelemetryName(rows[i].slot).c_str(), rows[i].off, rows[i].tak, rows[i].rate, rows[i].runPct);
    }

    std::printf("\n[4B] BOTTOM 15 LEAST-TAKEN REWARDS (all kinds, offered >= 100 times — lowest pick%%)\n");
    std::printf("  %-26s | Offered |   Taken | Pick%% | End-of-Run%%\n", "Reward");
    std::printf("  ---------------------------+---------+---------+-------+------------\n");
    for (int i = (int)rows.size() - 1, c = 0; i >= 0 && c < 15; --i, ++c) {
        std::printf("  %-26s | %7lld | %7lld | %4.1f%% | %6.1f%%\n",
                    TelemetryName(rows[i].slot).c_str(), rows[i].off, rows[i].tak, rows[i].rate, rows[i].runPct);
    }

    // Separate CARDS ONLY view (general + weapon signature cards, excluding tools/talismans/stats)
    std::vector<RowPick> cardRows;
    for (const RowPick& rp : rows) {
        if (rp.slot >= kArtDefs && rp.slot < kDefs && DefAt(rp.slot).kind == kItCard)
            cardRows.push_back(rp);
    }
    std::printf("\n[4C] CARDS ONLY — BOTTOM 12 LEAST-TAKEN CARDS (offered >= 100 times)\n");
    std::printf("  %-26s | Offered |   Taken | Pick%% | End-of-Run%%\n", "Card");
    std::printf("  ---------------------------+---------+---------+-------+------------\n");
    for (int i = (int)cardRows.size() - 1, c = 0; i >= 0 && c < 12; --i, ++c) {
        std::printf("  %-26s | %7lld | %7lld | %4.1f%% | %6.1f%%\n",
                    TelemetryName(cardRows[i].slot).c_str(), cardRows[i].off, cardRows[i].tak, cardRows[i].rate, cardRows[i].runPct);
    }

    std::printf("\n[4D] NEVER OFFERED IN CLASS RUNS (0 offers across %d runs)\n", runsPerGoal * kGoals);
    int unoffered = 0;
    for (int s = kArtDefs; s < kDefs; ++s) {
        const Def d = DefAt(s);
        if (d.flags & kFlMerged) continue;
        if (globalOffered[s] == 0) {
            ++unoffered;
            std::printf("  - %-24s (%s)\n", d.name, (d.flags & kFlMine) ? "My-build only (kFlMine)" : "unoffered");
        }
    }
    if (!unoffered) std::printf("  (none!)\n");
}

}  // namespace rl_sim
