// rm_menu_rows.h - the menu's rows: which rows a page has, their texts and footers, the favourites.
// Owns: the favourites. UI worker only.
#pragma once
#include "rm_base.h"
#include "rm_rows.h"

namespace addon {
namespace rematch {
// ---- #79069 favorites: Left / Right on a row (no new button, works on every menu input). The file is ours, beside the mod; the game save is never touched. ----
constexpr char kFavBoss = 'B', kFavTrain = 'T';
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

bool FavHas(char list, const char* id);
bool FavSet(char list, const char* id, bool on);
int FavRowOfItem(int item);
bool TrainingTabPresent();
bool IsGateJumpItem(int item);
int Items(int* out, int cap);
const char* PageTitle(const char* movesTitle);
const char* ItemGroup(int item);
void UiFillRow(UiAdd& add, const int* it, int i, bool sel, const char* mk);
void UiFillFooter(char* footer, size_t nf, const int (&it)[kMaxRows + 4], int n);
bool SubOpenChange(int item, int dir);  // menu/sub_pages_menu.h
}  // namespace rematch
}  // namespace addon
