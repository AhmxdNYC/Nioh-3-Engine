// run_cards_rooms_calc.h - the run's cards in a run of rooms (Roguelike): which of them do anything there, and what they say. A Boss Rush run (PickRun::rooms = 0)
// never asks here. Every card has one tag:
//   kTagGroups  works against any enemy as it is: hits, health, Ki, weapons, moves
//   kTagBoss    does nothing without a boss: it changes the boss itself (speed, health, recovery) or waits for the boss's half health
//   kTagRule    works in groups by another rule: damage above 100 % counts at the hit instead of in the boss's settings (PickTakenNow), Doom Clock counts
//               rooms, a Sealed Scroll has no rule about the boss's speed
// A card without a line here is never offered in a run of rooms. Pure: common/tests/run_cards_rooms_test.cpp. The cards: run_cards_table_calc.h.
#pragma once
#include <cstring>
#include "run_cards_table_calc.h"

namespace n3run {

enum PickTag : int { kTagNone = 0, kTagGroups = 1, kTagBoss = 2, kTagRule = 3 };
enum PickFoe : int { kFoeGroup = 1, kFoeBoss = 2 };  // who a room is against; an elite is one of a group. Bits: PickRun::ahead can hold both

struct PickRoomCard {
    const char* key;
    PickTag tag;
    const char* text = nullptr;  // what the card says in a run of rooms, at most 66; nullptr = its own words are right there too
    const char *two = nullptr, *three = nullptr;
};
inline const PickRoomCard* PickRoomCards(int* n) {
    static const PickRoomCard k[] = {
        {"kibreaker", kTagGroups, "20% more Ki damage to enemies."},
        {"sharpedge", kTagGroups, "12% more damage to enemies."},
        {"ironskin", kTagGroups}, {"livingpulse", kTagGroups}, {"deepbreath", kTagGroups},
        {"firmguard", kTagGroups, "Enemy attacks cost you 25% less Ki."},
        {"burstmaster", kTagGroups}, {"lifethief", kTagGroups},
        {"heavyair", kTagBoss},
        {"readyarts", kTagGroups, "Every room starts with Arts Proficiency full."},
        {"openstance", kTagRule}, {"glasscannon", kTagGroups}, {"bloodbargain", kTagGroups}, {"thinblood", kTagGroups},
        {"allornothing", kTagGroups, "The next room scores double. Die in it and the score is gone."},
        {"nohealing", kTagGroups, "You cannot heal in the next room."},
        {"fasterfoe", kTagBoss}, {"thickhide", kTagBoss},
        {"heavyblows", kTagRule, "Enemies deal 15% more damage."},
        {"shortbreath", kTagGroups}, {"relentless", kTagBoss},
        {"snowball", kTagGroups, "Each room cleared: 10% more damage. Hit to under 25% health: lost.", "Each room cleared: 20% more damage. Hit to under 50% health: lost."},
        {"curseeater", kTagGroups}, {"deathsbargain", kTagGroups},
        {"perfectionist", kTagGroups, "40% more damage until an enemy hits you, then 40% less."},
        {"twofaces", kTagBoss},
        {"sealedscroll", kTagRule, "A secret rule for every room. You see it when it starts.", "Two secret rules for every room.", "Three secret rules for every room."},
        {"drunkenmonk", kTagGroups}, {"badmedicine", kTagGroups}, {"lonewolf", kTagGroups},
        {"fastforward", kTagBoss},  // in a group only the player would be faster
        {"tides", kTagGroups, "Every 15 s it switches: you deal 50% more, then enemies do."},
        {"loadeddice", kTagGroups, nullptr, "One hit in six deals 5.5x damage. The same goes for enemies."},
        {"paperdoll", kTagGroups, "Next room: 1% health and 50% more damage."},
        {"brokenmask", kTagRule, "Enemies deal 20% more damage. Three pieces turn it round.", "Enemies deal 40% more damage. One more piece turns it round."},
        {"doomclock", kTagRule, "Every room you clear, enemies hit 5% harder.", "Now 10% harder for every room you clear."},
        {"twinsouls", kTagGroups},
        {"married", kTagGroups, "Each room cleared: 12% more damage. Swap weapons in a fight: lost."},
        {"dulledge", kTagGroups}, {"numbhands", kTagBoss}, {"nevertwice", kTagGroups}, {"thousandcuts", kTagGroups}, {"forbiddenart", kTagGroups},
        {"bloodarts", kTagGroups}, {"threemasks", kTagGroups}, {"hungrycore", kTagGroups}, {"endlesspouch", kTagGroups},
        {"roninsvow", kTagGroups}, {"shadowsvow", kTagGroups}, {"restless", kTagGroups},
        {"sig_spear", kTagGroups}, {"sig_sword", kTagGroups}, {"sig_glaive", kTagGroups},
        {"sig_duals", kTagGroups, "Dual swords: +4% damage per hit, to 48%, until you are hit."},
        {"sig_axe", kTagGroups}, {"sig_odachi", kTagGroups}, {"sig_fists", kTagGroups}, {"sig_hoko", kTagGroups}, {"sig_ninjato", kTagGroups},
        {"sig_ninjaduals", kTagGroups}, {"sig_kusari", kTagGroups},
        {"sig_tonfa", kTagGroups, "Tonfa: 5% more Ki damage per hit, to 60%, until you are hit."},
        {"sig_hatchets", kTagGroups}, {"sig_staff", kTagGroups}, {"sig_talons", kTagBoss}, {"sig_ninjahoko", kTagGroups},
        {"whirlwind", kTagGroups}, {"lastsamurai", kTagGroups}, {"eclipse", kTagGroups}, {"hungryghost", kTagGroups},
        {"secondskin", kTagGroups}, {"braceswarm", kTagGroups}, {"stoicguard", kTagGroups},
        {"shatter", kTagGroups}, {"windtaker", kTagGroups}, {"heavyhands", kTagGroups},
        {"deeproots", kTagGroups},
        {"bloodfeast", kTagGroups, "Each room cleared: +6% max health for the rest of the run.", "Each room cleared: +12% max health for the rest of the run."},
        {"titansheart", kTagGroups},
        {"yokaiecho", kTagGroups}, {"soulharvest", kTagGroups}, {"corefury", kTagGroups},
        {"spiritstart", kTagGroups, "Every room starts with 40% Spirit and Amrita gauge filled.", "Every room starts with 80% Spirit and Amrita gauge filled."},
        {"spiritpulse", kTagGroups}, {"spiritwell", kTagGroups}, {"spiritkill", kTagGroups},
        {"glasscrown", kTagGroups, "65% more damage. Under 25% health: enemies deal double this room."},
    };
    if (n) *n = (int)(sizeof k / sizeof *k);
    return k;
}
inline const PickRoomCard* PickRoomOf(int card) {  // nullptr = the card has no line
    int n;
    const PickRoomCard* const k = PickRoomCards(&n);
    for (int i = 0; i < n; ++i) if (!std::strcmp(k[i].key, PickAt(card).key)) return &k[i];
    return nullptr;
}
inline PickTag PickTagOf(int card) { const PickRoomCard* r = PickRoomOf(card); return r ? r->tag : kTagNone; }
// does the card do something in every one of these rooms (PickFoe bits)
inline bool PickWorksIn(int card, int foes) { const PickTag t = PickTagOf(card); return t == kTagGroups || t == kTagRule || (t == kTagBoss && !(foes & kFoeGroup)); }
// what it needs from the tools: a card whose rule is another one does not need the boss's settings
inline uint32_t PickRoomNeed(int card) { return PickAt(card).need & (PickTagOf(card) == kTagRule ? ~(uint32_t)kPnBoss : ~0u); }
inline const char* PickRoomText(int card, int have) {  // have = already held
    const PickCard& c = PickAt(card);
    const PickRoomCard* r = PickRoomOf(card);
    const char *one = r && r->text ? r->text : c.text, *two = r && r->two ? r->two : c.two, *three = r && r->three ? r->three : c.three;
    return have >= 2 && three ? three : have >= 1 && two ? two : one;
}
constexpr int kDoomRoomPct = 5, kDoomRoomMost = 200;  // Doom Clock: for every cleared room and card held

}  // namespace n3run
