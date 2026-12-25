// rm_menu_rows.h - the menu's rows: which rows a page has, their texts and footers.
// UI worker only.
#pragma once
#include "rm_base.h"
#include "rm_rows.h"

namespace addon {
namespace rematch {
// Favourites: Left / Right on a row. One list with Boss Rush and Boss Practice, in the Bosses tool (../common/boss_favs.h).
// M12 #159652: UiFill row writer (was a lambda) and the row / footer text split out of UiFill
struct UiAdd {
    UiRow* rows;
    int cap;
    int k;
    void operator()(uint32_t c, bool sel, const char* fmt, ...) {
        if (k >= cap) return;
        va_list a;
        va_start(a, fmt);
        vsnprintf(rows[k].text, sizeof(rows[k].text), fmt, a);
        va_end(a);
        rows[k].color = c;
        rows[k].sel = sel;
        ++k;
    }
};

bool NoBossesTool();  // no boss list because the Bosses tool is missing or did not start
bool FavHas(const char* id);
std::string FavSet(const char* id, const char* name, int dir);  // the line for the player
int FavRowOfItem(int item);
int Items(int* out, int cap);
const char* PageTitle(const char* movesTitle);
const char* ItemGroup(int item);
void UiFillRow(UiAdd& add, const int* it, int i, bool sel, const char* mk);
void UiFillFooter(char* footer, size_t nf, const int (&it)[kMaxRows + 4], int n);
bool FightChange(int item, int dir, char* msg, size_t n);  // a row of the page "Fight options" (menu/sub_pages_menu.h). false = not one
bool FightReset();
}  // namespace rematch
}  // namespace addon
