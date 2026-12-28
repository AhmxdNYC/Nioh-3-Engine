// rl_learn_calc.h - Roguelike: which Martial Arts a run teaches, and when. A weapon comes with three (rl_classes_calc.h ArtAt); the others are learned one at a time:
// every few rooms each door has a move of its own on top of its reward, so choosing the door chooses the move. Each art lies on the one button the game's table has for it,
// so what the player learned in one run is right in the next. "My build" learns nothing: its arts are the player's own.
// Included by rl_run_calc.h. Pure. Tests: tests/rl_learn_test.cpp.
#pragma once
#include "rl_run_calc.h"

namespace rl {

// ---- the pace, all of it. Rooms count from 0; the first act has five, the later ones up to six. A run that goes well ends around room 8 to 20: that is 4 to 8 new moves
// on top of the six of the start, and a longer one still finds something ----
constexpr int kMoveEvery = 2;        // a new move with every second room ...
constexpr int kMoveSlowFrom = 12;    // ... and from here on
constexpr int kMoveEverySlow = 3;    // with every third
inline bool MoveRoom(int room) { return room < kMoveSlowFrom ? room % kMoveEvery == kMoveEvery - 1 : (room - kMoveSlowFrom) % kMoveEverySlow == kMoveEverySlow - 1; }
constexpr int kRollMove = 80;        // a roll of its own (rl_classes_calc.h What), so that the rest of a run code stays what it was

// ---- how easily an input comes up in play: 0 = whenever he likes, 1 = out of an attack, a dodge or a stance change, 2 = only in the air, at a guard, on a fallen enemy ... ----
inline int MoveEase(int command) {
    switch (command) {
        case 3: case 5: case 6: case 40: case 49: return 0;
        case 1: case 2: case 7: case 14: case 17: case 18: case 23: case 24: case 27: case 35: case 36: case 44: case 46: case 47: case 48: case 60: case 61: return 1;
        default: return 2;
    }
}
inline const char* MoveName(uint16_t id) { for (const AoSkillName& s : k_ao_skills) if (s.id == id) return s.name; return ""; }
inline int MainNo(int weapon, uint16_t id) { for (int i = 0; i < kArtsEach; ++i) if (ArtAt(weapon, i).skill == id) return i; return -1; }  // which of the three, -1 = none
struct MoveFact { int8_t group, main; bool named; };  // group: the weapon, or kFullSamurai; main: which of the three, -1 = none
struct MoveFacts { MoveFact of[kFullArts]; MoveFacts() { for (int g = 0; g < kFullGroups; ++g) for (int i = kFullAt[g]; i < kFullAt[g + 1]; ++i) of[i] = {(int8_t)g, (int8_t)(g < kWeapons ? MainNo(g, kFull[i].id) : -1), MoveName(kFull[i].id)[0] != 0}; } };
inline const MoveFact& FactOf(int line) { static const MoveFacts k; return k.of[line]; }  // looked up once: a run asks for them all the time
inline int MoveGroup(int line) { return FactOf(line).group; }
inline bool MoveBit(const uint8_t (&b)[kMoveBytes], int line) { return b[line >> 3] >> (line & 7) & 1; }
inline bool Learned(const Run& r, int line) {  // the art itself, not its levels: they come with it
    const MoveFact& f = FactOf(line);
    return f.main >= 0 ? r.rank[f.group * kArtsEach + f.main] > 0 : MoveBit(r.moves, line);
}
inline bool HoldsFor(const Run& r, int group) {
    if (group < kWeapons) return Carries(r, group);
    for (int w = 0; w < 8; ++w) if (Carries(r, w)) return true;
    return false;
}
inline int MovesOf(const Run& r, int group) { int n = 0; for (int i = kFullAt[group]; i < kFullAt[group + 1]; ++i) n += Learned(r, i); return n; }
inline uint8_t PagesFree(const Run& r, int line) {  // the stances in which its button is still empty
    const int g = MoveGroup(line); uint8_t left = kFull[line].pages;
    for (int i = kFullAt[g]; i < kFullAt[g + 1]; ++i) if (i != line && kFull[i].command == kFull[line].command && Learned(r, i)) left &= (uint8_t)~kFull[i].pages;
    return left;
}
// may he learn it now: an art of its own, of a weapon he holds, not known, of no DLC that is missing. A weapon of a DLC was handed out by the game, so its arts are there
inline bool MayLearn(const Run& r, int line) {
    const FullArt& a = kFull[line]; const MoveFact& f = FactOf(line);
    return a.command && !a.root && f.main < 0 && f.named && !MoveBit(r.moves, line) && !MoveBit(r.noMove, line) && !(a.dlc & ~(r.can.own | kFull[kFullAt[f.group]].dlc)) && HoldsFor(r, f.group);
}
// The next move: one with an empty button first, then the easy inputs, then for the weapon that knows the fewest, then for a stance that is thin. Among the equally good
// ones the run code decides. got: what the other doors have. -1 = there is nothing left
inline int PickMove(const Run& r, Dice& d, const int* got, int nGot) {
    int best[kFullArts], n = 0, low = 0x7FFFFFFF;
    for (int g = 0; g < kFullGroups; ++g) {
        if (!HoldsFor(r, g)) continue;
        int stance[4] = {}, count = 0; uint8_t taken[64] = {};
        for (int i = kFullAt[g]; i < kFullAt[g + 1]; ++i) if (Learned(r, i)) { ++count; taken[kFull[i].command & 63] |= kFull[i].pages; for (int p = 0; p < 4; ++p) stance[p] += kFull[i].pages >> p & 1; }
        const int known = g < kWeapons ? count : kArtsEach + count * 4;
        const int few = stance[0] < stance[1] ? (stance[0] < stance[2] ? stance[0] : stance[2]) : (stance[1] < stance[2] ? stance[1] : stance[2]);
        for (int i = kFullAt[g]; i < kFullAt[g + 1]; ++i) {
            if (!MayLearn(r, i)) continue;
            bool twice = false; for (int k = 0; k < nGot; ++k) twice = twice || got[k] == i || (kFull[got[k]].command == kFull[i].command && MoveGroup(got[k]) == g);  // three doors, three different things to press
            const uint8_t open = (uint8_t)(kFull[i].pages & ~taken[kFull[i].command & 63]); bool thin = g >= kNinjaSword && g < kWeapons; for (int p = 0; p < 3; ++p) thin = thin || ((open >> p & 1) && stance[p] == few);
            const int score = (open ? 0 : 1000) + (twice ? 300 : 0) + 40 * MoveEase(kFull[i].command) + 6 * known + (thin ? 0 : 3);
            if (score > low) continue;
            if (score < low) { low = score; n = 0; }
            best[n++] = i;
        }
    }
    return n ? best[d.Roll(n)] : -1;
}
inline void DoorMoves(Run& r) {  // what the three doors teach on top
    for (Door& o : r.door) o.move = -1;
    if (r.Mine() || !MoveRoom(r.room)) return;
    Dice d(r.code, r.room, kRollMove + kRollRedo * r.redo); int got[kDoors], n = 0;
    for (Door& o : r.door) { o.move = PickMove(r, d, got, n); if (o.move < 0) return; got[n++] = o.move; }
}
inline Item MoveItem(const Run& r, int line) {
    Item it; const FullArt& a = kFull[line]; const int g = MoveGroup(line);
    it.kind = kItArt; it.weapon = (int16_t)(g < kWeapons ? g : r.weapon[0].weapon); it.skillId = a.id; it.proof = kFromTable;
    SetText(it.name, sizeof it.name, MoveName(a.id)); SetText(it.text, sizeof it.text, "New move");
    return it;
}
inline bool LearnMove(Run& r, int line) {
    if (line < 0 || line >= kFullArts || r.Mine() || Learned(r, line)) return false;
    r.moves[line >> 3] |= (uint8_t)(1 << (line & 7));
    return true;
}
inline void MoveFailed(Run& r, uint16_t id) {
    for (int i = 0; i < kFullArts; ++i) if (kFull[i].id == id) { r.moves[i >> 3] &= (uint8_t)~(1 << (i & 7)); r.noMove[i >> 3] |= (uint8_t)(1 << (i & 7)); }
}

}  // namespace rl
