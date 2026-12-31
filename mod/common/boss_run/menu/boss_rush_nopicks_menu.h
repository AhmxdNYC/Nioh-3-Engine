// boss_rush_nopicks_menu.h - the page of a run of bosses without cards (BR_CARDS 0): no row of menu/boss_rush_picks_menu.h.
// Included by the mod's .cpp inside namespace bossrush, in the place of that file.
constexpr int uRushPicks = 987;
void PicksOpenItems(ItemAdd&) {}
void PicksItems(ItemAdd&) {}
void PicksRootItems(ItemAdd&) {}
void PlayRootItems(ItemAdd&) {}
void PlayCursor() {}
const char* PicksGroup(int) { return nullptr; }
bool PicksRowText(int, bool, const char*, char*, size_t, uint32_t*) { return false; }
const char* PicksFooter(int) { return nullptr; }
int PicksAct(int) { return 0; }
bool PicksChange(int, int) { return false; }
