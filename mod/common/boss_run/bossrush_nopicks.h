// bossrush_nopicks.h - a run of bosses without cards (Boss Rush, BR_CARDS 0): what bossrush_picks.h and menu/boss_rush_picks_menu.h answer then. The settings picks= and
// pick_code= of an older version stay in the file untouched, and its records with cards stay on the Records page.
// Included by the mod's .cpp inside namespace bossrush, in the place of bossrush_picks.h.
bool RushRhythmWant() { return true; }  // it comes with the difficulty
void RushRhythmSet(bool) {}
const char* RushRhythmHelp() { return N3_RHYTHM_BETA "On Veteran and above bosses fight in faster and slower stretches with openings to use. It comes with the difficulty."; }
uint32_t RushPickShuffle() { return 0; }
void RushPickArm(int) {}
void RushPickArmAgain() {}
int RushPickCode() { return 0; }
std::string RushPickTag() { return std::string(); }
std::string RushPickEnd(const char* style) { return style ? style : ""; }
std::string RushPickList() { return std::string(); }
bool RushPickUp() { return false; }
void RushPickTick(uint64_t) {}
void RushPickWon(int, uint64_t) {}
void RushPickDied(int) {}
void RushPickOnBoss(N3RushCfg&) {}
void RushPickClose() {}
bool RushPickHold(uint64_t) { return false; }
bool RushActsOn() { return false; }  // the whole run in one arena
bool RushActsRun() { return false; }
void RushActsBegin() {}
void RushActsTick(uint64_t) {}
bool RushActsBack(uint64_t, const char*) { return false; }
void RushPickBegin() {}
