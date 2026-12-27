// run_cards_table_calc.h - the run's cards (Boss Rush "Run picks", Roguelike): the table of cards - name, words, score, how often, what it needs from the tools, what it adds to PickFx.
// Pure, no game access: common/tests/rush_picks_test.cpp, common/tests/rush_picks_weird_test.cpp. The rules of a run: run_cards_calc.h, of a fight: run_cards_fight_calc.h.
// The words are those of Boss Rush; a new card also needs a line in run_cards_rooms_calc.h (its tag, and its words where there is no boss).
#pragma once
#include <cstdint>
#include <cstring>
#include "run_cards_plain_calc.h"
#include "run_cards_step_calc.h"

namespace n3run {

enum PickKind : int { kPkBuff = 0, kPkDeal = 1, kPkCurse = 2 };
// what a card needs from the tools; a card whose part is missing on this game version is never offered
enum PickNeed : uint32_t { kPnHit = 1, kPnKi = 2, kPnTick = 4, kPnBoss = 8, kPnCancel = 16, kPnMove = 32, kPnArts = 64, kPnJudge = 128, kPnSpeed = 256,
    kPnHand = 512, kPnStance = 1024, kPnAct = 2048, kPnStyle = 4096, kPnPouch = 8192, kPnAll = 16383 };  // weapon in hand, stance, which move, style change, ninjutsu uses
// what a card is for: the offers follow how the run is played (run_cards_offer_calc.h)
enum PickTheme : int { kThSam = 1, kThNin = 2, kThSwap = 4, kThStay = 8, kThArts = 16, kThCore = 32 };
enum PickFlag : int { kPfRare = 1, kPfPlain = 2, kPfMerged = 4, kPfStyle = 8, kPfMyKi = 16 };  // elite fight or trader only; just a number: seldom offered; made from two others; holds the style; only about the player's own Ki

struct PickCard {
    const char* key;
    const char* name;  // at most 15 letters: the list on screen
    const char* text;  // at most 66: the card
    PickKind kind;
    int max;           // how often it can be taken
    bool once;         // for the next fight only
    int score;         // points on the score % while it is on
    uint32_t need;
    void (*add)(PickFx& f);
    const char* two = nullptr;    // what the card says when one is already held (the second changes the rule); nullptr = the same again
    const char* three = nullptr;  // and with two held
    int theme = 0, flags = 0;
    int weapon = -1;              // Signature: only with this one
};
inline const PickCard* PickCards(int* n) {
    static const PickCard k[] = {
        {"kibreaker", "Ki Breaker", "20% more Ki damage to bosses.", kPkBuff, 3, false, -5, kPnKi, [](PickFx& f) { f.kiDealt += 20; }, nullptr, nullptr, 0, kPfPlain},
        {"sharpedge", "Sharp Edge", "12% more damage to bosses.", kPkBuff, 3, false, -5, kPnHit, [](PickFx& f) { f.dealt += 12; }, nullptr, nullptr, 0, kPfPlain},
        {"ironskin", "Iron Skin", "You take 15% less damage.", kPkBuff, 3, false, -5, kPnHit, [](PickFx& f) { f.taken -= 15; }, nullptr, nullptr, 0, kPfPlain},
        {"livingpulse", "Living Pulse", "A perfect Ki Pulse heals 3% of your health.", kPkBuff, 3, false, -5, kPnTick, [](PickFx& f) { f.pulseHeal += 30; }, nullptr, nullptr, kThSam, 0},
        {"deepbreath", "Deep Breath", "Your Ki recovers 25% faster.", kPkBuff, 2, false, -5, kPnTick, [](PickFx& f) { f.kiRegen += 25; }, nullptr, nullptr, 0, kPfMyKi},
        {"firmguard", "Firm Guard", "Boss attacks cost you 25% less Ki.", kPkBuff, 2, false, -5, kPnKi, [](PickFx& f) { f.kiTaken -= 25; }, nullptr, nullptr, 0, kPfPlain | kPfMyKi},
        {"burstmaster", "Burst Master", "Your Burst Counter deals 50% more damage and Ki damage.", kPkBuff, 2, false, -5, kPnHit | kPnKi | kPnMove, [](PickFx& f) { f.burst += 50; }},
        {"lifethief", "Life Thief", "Each hit heals 0.4% of your health, up to 4 hits a second.", kPkBuff, 2, false, -10, kPnHit | kPnTick, [](PickFx& f) { f.hitHeal += 4; }, nullptr, nullptr, 0, kPfRare},
        {"heavyair", "Heavy Air", "Bosses are 5% slower.", kPkBuff, 2, false, -10, kPnBoss, [](PickFx& f) { f.bossSpeed -= 5; }},
        {"readyarts", "Ready Arts", "Every fight starts with Arts Proficiency full.", kPkBuff, 1, false, -10, kPnTick | kPnArts, [](PickFx& f) { f.arts = 1; }, nullptr, nullptr, kThArts, kPfRare},
        {"openstance", "Open Stance", "20% more damage both ways.", kPkDeal, 2, false, 5, kPnHit | kPnBoss, [](PickFx& f) { f.dealt += 20; f.taken += 20; }, nullptr, nullptr, 0, kPfPlain},
        {"glasscannon", "Glass Cannon", "40% more damage, but only half your health.", kPkDeal, 1, false, 10, kPnHit | kPnTick, [](PickFx& f) { f.dealt += 40; f.hpCap = f.hpCap < 50 ? f.hpCap : 50; }},
        {"bloodbargain", "Blood Bargain", "30% more damage, but you lose 0.3% health a second in fights.", kPkDeal, 1, false, 10, kPnHit | kPnTick, [](PickFx& f) { f.dealt += 30; f.drain += 30; }},
        {"thinblood", "Thin Blood", "Your Ki recovers 50% faster, but you have 25% less health.", kPkDeal, 1, false, 5, kPnTick, [](PickFx& f) { f.kiRegen += 50; f.hpCap = f.hpCap < 75 ? f.hpCap : 75; }, nullptr, nullptr, 0, kPfMyKi},
        {"allornothing", "All or Nothing", "The next fight scores double. Die in it and the score is gone.", kPkDeal, 99, true, 0, 0, [](PickFx& f) { f.twice = 1; }},
        {"nohealing", "No Healing", "You cannot heal in the next fight.", kPkCurse, 99, true, 30, kPnTick, [](PickFx& f) { f.noHeal = 1; }},
        {"fasterfoe", "Faster Foe", "Bosses are 7% faster, never above 178%.", kPkCurse, 3, false, 15, kPnBoss, [](PickFx& f) { f.bossSpeed += 7; }, nullptr, nullptr, 0, kPfPlain},
        {"thickhide", "Thick Hide", "Bosses have 20% more Ki.", kPkCurse, 3, false, 10, kPnBoss, [](PickFx& f) { f.bossKi += 20; }, nullptr, nullptr, 0, kPfPlain},
        {"heavyblows", "Heavy Blows", "Bosses deal 15% more damage.", kPkCurse, 3, false, 15, kPnHit | kPnBoss, [](PickFx& f) { f.taken += 15; }, nullptr, nullptr, 0, kPfPlain},
        {"shortbreath", "Short Breath", "Your Ki recovers 25% slower.", kPkCurse, 2, false, 10, kPnTick, [](PickFx& f) { f.kiRegen -= 25; }, nullptr, nullptr, 0, kPfMyKi},
        {"relentless", "Relentless", "Bosses recover sooner and press you harder.", kPkCurse, 2, false, 15, kPnBoss | kPnCancel, [](PickFx& f) { f.bossTaken = f.bossTaken * 75 / 100; }},
        // the odd ones: what they do depends on the fight (run_cards_fight_calc.h) or on the other cards (PickSum)
        {"snowball", "Snowball", "Each win: 10% more damage. Hit to under 25% health: lost.", kPkBuff, 2, false, -5, kPnHit, [](PickFx& f) { ++f.snow; },
         "Each win: 20% more damage. Hit to under 50% health: lost."},
        {"curseeater", "Curse Eater", "10% more damage for every curse you hold.", kPkBuff, 2, false, -5, kPnHit | kPnTick, [](PickFx& f) { ++f.eater; },
         "Now 20% a curse, and each heals 1% per perfect Ki Pulse."},
        {"deathsbargain", "Death's Bargain", "One deadly hit leaves you 1 health and takes all other cards.", kPkBuff, 2, false, -15, kPnHit | kPnTick | kPnJudge, [](PickFx& f) { ++f.lives; }, nullptr, nullptr, 0, kPfRare},
        {"perfectionist", "Perfectionist", "40% more damage until a boss hits you, then 40% less.", kPkDeal, 2, false, 10, kPnHit | kPnTick, [](PickFx& f) { ++f.clean; },
         "Now 80% more, and 5 perfect Ki Pulses in a row bring it back."},
        {"twofaces", "Two Faces", "Both sides deal half damage. Boss under half health: double.", kPkDeal, 1, false, 15, kPnHit | kPnBoss, [](PickFx& f) { ++f.faces; },
         "A third of all damage both ways. From half health: triple."},
        {"sealedscroll", "Sealed Scroll", "A secret rule for every fight. You see it when it starts.", kPkDeal, 3, false, 20, kPnHit | kPnTick | kPnBoss, [](PickFx& f) { ++f.scroll; },
         "Two secret rules for every fight.", "Three secret rules for every fight."},
        {"drunkenmonk", "Drunken Monk", "Imperfect Ki Pulse: next hit deals double. Perfect: -4% health.", kPkDeal, 2, false, 10, kPnHit | kPnTick, [](PickFx& f) { ++f.monk; },
         "Imperfect Ki Pulse: next hit deals triple. Perfect: -8% health.", nullptr, kThSam},
        {"badmedicine", "Bad Medicine", "Healing costs you health, but then 60% more damage for 20 s.", kPkDeal, 1, false, 20, kPnHit | kPnTick, [](PickFx& f) { ++f.medicine; },
         "Healing costs you health, but then 120% more damage for 20 s."},
        {"lonewolf", "Lone Wolf", "60% more damage, less 15% for every other card you hold.", kPkDeal, 1, false, 10, kPnHit, [](PickFx& f) { ++f.lone; },
         "120% more damage, less 30% for every other card you hold."},
        {"fastforward", "Fast Forward", "You and the bosses are 15% faster, they never above 178%.", kPkDeal, 2, false, 15, kPnBoss | kPnSpeed, [](PickFx& f) { f.bossSpeed += 15; f.mySpeed += 15; }},
        {"tides", "Tides", "Every 15 s it switches: you deal 50% more, then the boss does.", kPkDeal, 2, false, 10, kPnHit | kPnTick, [](PickFx& f) { ++f.tides; },
         "Every 12 s it switches: 80% more damage for you, then for them."},
        {"loadeddice", "Loaded Dice", "One hit in six deals 4x damage, the others 25% less.", kPkDeal, 2, false, 15, kPnHit, [](PickFx& f) { ++f.dice; },
         "One hit in six deals 5.5x damage. The same goes for bosses."},
        {"paperdoll", "Paper Doll", "Next fight: 1% health and 50% more damage.", kPkDeal, 99, true, 200, kPnHit | kPnTick, [](PickFx& f) { f.dealt += 50; f.hpCap = 1; }},
        {"brokenmask", "Broken Mask", "Bosses deal 20% more damage. Three pieces turn it round.", kPkCurse, 3, false, 15, kPnHit | kPnBoss, [](PickFx& f) { ++f.mask; },
         "Bosses deal 40% more damage. One more piece turns it round.", "Whole: you deal 40% more damage and take 30% less."},
        {"doomclock", "Doom Clock", "After 2 minutes the boss hits 10% harder every 10 s.", kPkCurse, 2, false, 20, kPnHit | kPnTick, [](PickFx& f) { ++f.doom; },
         "Now it starts after 1 minute."},
        // the ones that look at how the player fights (run_cards_build_calc.h)
        {"twinsouls", "Twin Souls", "The weapon put away charges: up to +100% damage for 8 s on swap.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand, [](PickFx& f) { ++f.b.twin; }, nullptr, nullptr, kThSwap, kPfRare},
        {"married", "Sworn Blade", "Each win: 12% more damage. Swap weapons in a fight: lost.", kPkBuff, 1, false, -5, kPnHit | kPnTick | kPnHand, [](PickFx& f) { ++f.b.married; }, nullptr, nullptr, kThStay},
        {"dulledge", "Dull Edge", "40% more damage, 4% less per hit. Put away for 8 s: full again.", kPkDeal, 1, false, 5, kPnHit | kPnTick | kPnHand, [](PickFx& f) { ++f.b.dull; }, nullptr, nullptr, kThSwap},
        {"numbhands", "Numb Hands", "At half boss health the weapon you hold does 90% less for 20 s.", kPkCurse, 1, false, 20, kPnHit | kPnTick | kPnHand | kPnBoss, [](PickFx& f) { ++f.b.numb; }, nullptr, nullptr, kThSwap},
        {"nevertwice", "Never Twice", "New move: +15% damage, up to 90%. One of your last 4: half, reset.", kPkDeal, 1, false, 10, kPnHit | kPnTick | kPnAct, [](PickFx& f) { ++f.b.never; }, nullptr, nullptr, kThSwap},
        {"thousandcuts", "Thousand Cuts", "Same move again: 25% more each time, to 200%. Other move: reset.", kPkDeal, 1, false, 5, kPnHit | kPnTick | kPnAct, [](PickFx& f) { ++f.b.cuts; }, nullptr, nullptr, kThStay},
        {"forbiddenart", "Forbidden Art", "Most used Martial Art: 90% less damage. All else: 40% more.", kPkDeal, 1, false, 10, kPnHit | kPnTick | kPnAct, [](PickFx& f) { ++f.b.forbid; }, nullptr, nullptr, kThArts},
        {"bloodarts", "Blood Arts", "Martial Arts deal double damage and cost 5% of your health.", kPkDeal, 1, false, 15, kPnHit | kPnTick | kPnAct, [](PickFx& f) { ++f.b.blood; }, nullptr, nullptr, kThArts},
        {"threemasks", "Three Masks", "Each stance differs: +50% damage, half damage taken or Ki x2.", kPkBuff, 1, false, -5, kPnHit | kPnTick | kPnStance, [](PickFx& f) { ++f.b.masks; }, nullptr, nullptr, kThSam},
        {"hungrycore", "Hungry Core", "Throwing a soul core costs 8% health: 50% more damage for 20 s.", kPkDeal, 1, false, 5, kPnHit | kPnTick | kPnAct, [](PickFx& f) { ++f.b.core; }, nullptr, nullptr, kThCore},
        {"endlesspouch", "Endless Pouch", "Perfect Ki Pulse: ninjutsu refilled. Weapon hits deal 30% less.", kPkDeal, 1, false, 5, kPnHit | kPnTick | kPnAct | kPnPouch, [](PickFx& f) { ++f.b.pouch; }, nullptr, nullptr, kThNin, kPfRare},
        {"roninsvow", "Ronin's Vow", "Samurai style only, in every fight. 60% more damage.", kPkDeal, 1, false, 10, kPnHit | kPnTick | kPnStyle, [](PickFx& f) { ++f.b.ronin; }, nullptr, nullptr, kThSam, kPfStyle},
        {"shadowsvow", "Shadow's Vow", "Ninja style only, in every fight. 60% more damage.", kPkDeal, 1, false, 10, kPnHit | kPnTick | kPnStyle, [](PickFx& f) { ++f.b.shadow; }, nullptr, nullptr, kThNin, kPfStyle},
        {"restless", "Restless", "Your style changes by itself every 20 s. 35% more damage.", kPkDeal, 1, false, 15, kPnHit | kPnTick | kPnStyle, [](PickFx& f) { ++f.b.restless; }, nullptr, nullptr, kThSwap, kPfStyle},
        // Signatures: one for each weapon, offered only when it was used in this run
        {"sig_spear", "First Thrust", "Spear: the first hit of each attack deals 50% more damage.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand | kPnAct, [](PickFx& f) { ++f.b.sig[0]; }, nullptr, nullptr, kThSam, kPfRare, 0},
        {"sig_sword", "Fifth Cut", "Sword: every fifth hit deals triple damage.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand, [](PickFx& f) { ++f.b.sig[1]; }, nullptr, nullptr, kThSam, kPfRare, 1},
        {"sig_glaive", "Moon Drinker", "Switchglaive: each hit heals 0.4%, up to 4 hits a second.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand, [](PickFx& f) { ++f.b.sig[2]; }, nullptr, nullptr, kThSam, kPfRare, 2},
        {"sig_duals", "Steel Rain", "Dual swords: +4% damage per hit, to 48%, until you are hit.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand, [](PickFx& f) { ++f.b.sig[3]; }, nullptr, nullptr, kThSam, kPfRare, 3},
        {"sig_axe", "Mountain Fall", "Axe: 60% more Ki damage.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand | kPnKi, [](PickFx& f) { ++f.b.sig[4]; }, nullptr, nullptr, kThSam, kPfRare, 4},
        {"sig_odachi", "Giant Step", "Odachi: 40% more damage, but you are 10% slower.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand | kPnSpeed, [](PickFx& f) { ++f.b.sig[5]; }, nullptr, nullptr, kThSam, kPfRare, 5},
        {"sig_fists", "Last Stand", "Caestus: the less health you have, the more damage, up to 80%.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand, [](PickFx& f) { ++f.b.sig[6]; }, nullptr, nullptr, kThSam, kPfRare, 6},
        {"sig_hoko", "Living Wall", "Hoko and shield: you take 30% less damage.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand, [](PickFx& f) { ++f.b.sig[7]; }, nullptr, nullptr, kThSam, kPfRare, 7},
        {"sig_ninjato", "Untouched", "Ninja sword: not hit for 10 s, you deal 50% more damage.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand, [](PickFx& f) { ++f.b.sig[8]; }, nullptr, nullptr, kThNin, kPfRare, 8},
        {"sig_ninjaduals", "Storm Step", "Ninja dual swords: you are 12% faster.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand | kPnSpeed, [](PickFx& f) { ++f.b.sig[9]; }, nullptr, nullptr, kThNin, kPfRare, 9},
        {"sig_kusari", "Soul Reaper", "Kusarigama: every eighth hit heals 3% of your health.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand, [](PickFx& f) { ++f.b.sig[10]; }, nullptr, nullptr, kThNin, kPfRare, 10},
        {"sig_tonfa", "Drum Roll", "Tonfa: 5% more Ki damage per hit, to 60%, until a boss hits you.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand | kPnKi, [](PickFx& f) { ++f.b.sig[11]; }, nullptr, nullptr, kThNin, kPfRare, 11},
        {"sig_hatchets", "Twin Fall", "Hatchets: every fourth hit deals double damage.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand, [](PickFx& f) { ++f.b.sig[12]; }, nullptr, nullptr, kThNin, kPfRare, 12},
        {"sig_staff", "New Shape", "Splitstaff: an attack unlike the last one: 40% more damage.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand | kPnAct, [](PickFx& f) { ++f.b.sig[13]; }, nullptr, nullptr, kThNin, kPfRare, 13},
        {"sig_talons", "Blood Scent", "Talons: 40% more damage once the boss is at half health.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand | kPnBoss, [](PickFx& f) { ++f.b.sig[14]; }, nullptr, nullptr, kThNin, kPfRare, 14},
        {"sig_ninjahoko", "Quiet Wall", "Ninja hoko: 15% more damage, and you take 20% less.", kPkBuff, 1, false, -10, kPnHit | kPnTick | kPnHand, [](PickFx& f) { ++f.b.sig[15]; }, nullptr, nullptr, kThNin, kPfRare, 15},
        // two cards that became one (run_cards_offer_calc.h): never offered
        {"whirlwind", "Whirlwind", "New move: +20%, up to 120%; a repeat resets. Swap in: up to +150%.", kPkBuff, 1, false, 0, 0, [](PickFx& f) { ++f.b.whirl; }, nullptr, nullptr, kThSwap, kPfMerged},
        {"lastsamurai", "Last Samurai", "Samurai style only. Damage x2, less 10% per other card you hold.", kPkBuff, 1, false, 0, 0, [](PickFx& f) { ++f.b.last; }, nullptr, nullptr, kThSam, kPfMerged | kPfStyle},
        {"eclipse", "Eclipse", "12 s you deal 2.5x and take half, 12 s it is the other way round.", kPkDeal, 1, false, 20, 0, [](PickFx& f) { ++f.b.eclipse; }, nullptr, nullptr, 0, kPfMerged},
        {"hungryghost", "Hungry Ghost", "Eats one of your cards at random and doubles another.", kPkCurse, 2, false, 20, 0, [](PickFx& f) { ++f.ghost; }},
        // from here on only in a run of rooms (PickMay): defence, enemy Ki, the health bar, soul cores, the two gauges. A Boss Rush offers what it always did, so its codes stay the same
        {"secondskin", "Second Skin", "After you are hit: take 35% less damage for 5 s.", kPkBuff, 2, false, -5, kPnHit | kPnTick, [](PickFx& f) { ++f.secondSkin; },
         "After you are hit: take 50% less damage for 7 s."},
        {"braceswarm", "Brace for Many", "Take 10% less damage, plus 8% less per extra enemy.", kPkBuff, 2, false, -5, kPnHit, [](PickFx& f) { ++f.braceSwarm; },
         "Take 20% less damage, plus 16% less per extra enemy."},
        {"stoicguard", "Stoic Guard", "Every 12 s: the next hit you take deals 40% less damage.", kPkBuff, 2, false, -5, kPnHit | kPnTick, [](PickFx& f) { ++f.stoicGuard; },
         "Every 8 s: the next hit you take deals 55% less damage."},
        {"shatter", "Shatter", "Deal 35% more damage to enemies whose Ki is broken.", kPkBuff, 2, false, -5, kPnHit | kPnKi, [](PickFx& f) { ++f.shatter; },
         "Deal 70% more damage to enemies whose Ki is broken."},
        {"windtaker", "Wind Taker", "Breaking an enemy's Ki: +4% health and +35% of your Ki.", kPkBuff, 2, false, -5, kPnKi | kPnTick, [](PickFx& f) { ++f.windTaker; },
         "Breaking an enemy's Ki: +8% health and +70% of your Ki."},
        {"heavyhands", "Heavy Hands", "Martial Arts and strong hits deal 35% more Ki damage.", kPkBuff, 2, false, -5, kPnKi | kPnAct, [](PickFx& f) { ++f.heavyHands; },
         "Martial Arts and strong hits deal 70% more Ki damage.", nullptr, kThArts},
        {"deeproots", "Deep Roots", "Your max health is 20% higher.", kPkBuff, 3, false, -5, kPnTick, [](PickFx& f) { f.hpMult += 20; },
         "Your max health is 40% higher.", "Your max health is 60% higher."},
        {"bloodfeast", "Blood Feast", "Each fight won: +6% max health for the rest of the run.", kPkBuff, 2, false, -10, kPnTick, [](PickFx& f) { ++f.feast; },
         "Each fight won: +12% max health for the rest of the run."},
        {"titansheart", "Titan's Heart", "Max health +35%, and healing gives 30% more, but 8% slower.", kPkDeal, 1, false, 5, kPnTick | kPnSpeed, [](PickFx& f) { f.hpMult += 35; f.healBonus += 30; f.mySpeed -= 8; }},
        {"yokaiecho", "Yokai Echo", "Throwing a soul core: 30% more damage and Ki damage for 10 s.", kPkBuff, 2, false, -5, kPnHit | kPnKi | kPnTick | kPnAct, [](PickFx& f) { ++f.coreEcho; },
         "Throwing a soul core: 55% more damage and Ki damage for 12 s.", nullptr, kThCore},
        {"soulharvest", "Soul Harvest", "Throwing a soul core heals 6% of your health.", kPkBuff, 2, false, -5, kPnTick | kPnAct, [](PickFx& f) { ++f.coreHarvest; },
         "Throwing a soul core heals 12% of your health.", nullptr, kThCore},
        {"corefury", "Core Fury", "Your soul core attacks deal 45% more damage and Ki damage.", kPkBuff, 2, false, -5, kPnHit | kPnKi, [](PickFx& f) { ++f.coreFury; },
         "Your soul core attacks deal 90% more damage and Ki damage.", nullptr, kThCore},
        {"spiritstart", "Awakened Spirit", "Every fight starts with 40% Spirit and Amrita gauge filled.", kPkBuff, 2, false, -5, kPnTick, [](PickFx& f) { f.spiritStart += 40; },
         "Every fight starts with 80% Spirit and Amrita gauge filled."},
        {"spiritpulse", "Spirit Pulse", "A perfect Ki Pulse fills 10% Spirit and Amrita gauge.", kPkBuff, 2, false, -5, kPnTick, [](PickFx& f) { f.spiritPulse += 10; },
         "A perfect Ki Pulse fills 20% Spirit and Amrita gauge.", nullptr, kThSam},
        {"spiritwell", "Spirit Surge", "25% more damage while Amrita or Spirit gauge is over half.", kPkBuff, 2, false, -5, kPnHit | kPnTick, [](PickFx& f) { ++f.spiritWell; },
         "50% more damage while Amrita or Spirit gauge is over half."},
        {"spiritkill", "Spirit Siphon", "Each kill fills 15% Spirit and Amrita gauge.", kPkBuff, 2, false, -5, kPnHit | kPnTick, [](PickFx& f) { f.spiritKill += 15; },
         "Each kill fills 30% Spirit and Amrita gauge."},
        {"glasscrown", "Glass Crown", "65% more damage. Under 25% health: you take double this fight.", kPkDeal, 1, false, 15, kPnHit, [](PickFx& f) { ++f.glassCrown; }},
    };
    if (n) *n = (int)(sizeof k / sizeof *k);
    return k;
}
constexpr int kPickMax = 96;  // room for cards
inline int PickCount() { int n; PickCards(&n); return n; }
inline const PickCard& PickAt(int i) { return PickCards(nullptr)[i >= 0 && i < PickCount() ? i : 0]; }
inline int PickIndex(const char* key) { for (int i = 0; i < PickCount(); ++i) if (!std::strcmp(PickAt(i).key, key)) return i; return -1; }
inline int PickBossCount() { static const int n = PickIndex("secondskin"); return n; }  // the cards a Boss Rush knows: the first so many
inline const char* PickText(const PickCard& c, int have) { return have >= 2 && c.three ? c.three : have >= 1 && c.two ? c.two : c.text; }  // have = already held
inline const char* PickKindName(int k) { return k == kPkBuff ? "Boon" : k == kPkCurse ? "Curse" : "Deal"; }

}  // namespace n3run
