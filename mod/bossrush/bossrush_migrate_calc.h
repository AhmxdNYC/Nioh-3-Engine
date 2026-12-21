// bossrush_migrate_calc.h - the one-time move of Boss Rush's data from Boss Rematch's files to its own (tools plan section 5 / batch E).
// Pure (no Windows): tests in bossrush/tests/boss_rush_test.cpp. The file work is bossrush_migrate.h.
// Before the split Boss Rush lived in Nioh3BossRematch.dll and kept, beside that DLL (Mods\BossRematch\, or the game root on layout 1):
//   Nioh3BossRematch_bossrush.txt       its settings and lists           -> Nioh3BossRush_lists.txt
//   Nioh3BossRematch_rush_records.tsv   its best runs                    -> Nioh3BossRush_records.tsv
//   Nioh3BossRematch_favorites.txt      'T <id>' lines: the arena picker's favorites (shared with Training's arena list then)
//                                                                         -> Nioh3BossRush_favorites.txt (the T lines only)
//   Nioh3BossRematch.ini [BossRush] HudX / HudY / HudScale / ResultShowMs  -> Nioh3BossRush.ini [BossRush] (same keys)
//   Nioh3Training.ini [BossAI] RushMoveCancel (Training held Boss Rush's move-cancel switch then; its folder, then the game root)
//                                                                         -> Nioh3BossRush.ini [BossRush] MoveCancel
// Rules: the old files are copied, never moved or changed (an older Boss Rematch still reads them; a downgrade keeps working). A new
// file that is already there always wins. The whole move runs once: [BossRush] Migrated=1 in Nioh3BossRush.ini marks it, so a player
// who later deletes a new file does not get the old one back.
#pragma once
#include <set>
#include <string>
#include "../common/list_pick_calc.h"  // rcore::FavParse / FavText / FavKey (the favorites file format)

namespace brush {

// where the old copy of a file is: the Boss Rematch folder first, then the game root (Boss Rematch's own DataPath order)
enum MigSrc { kMigNone = 0, kMigOwn = 1, kMigRoot = 2 };
inline MigSrc MigPick(bool newThere, bool oldOwn, bool oldRoot) {
    if (newThere) return kMigNone;
    return oldOwn ? kMigOwn : oldRoot ? kMigRoot : kMigNone;
}
// the arena picker's favorites: Boss Rush keeps the Training list's marks ('T <id>') it used to share; Boss Matches' ('B') stay behind
inline std::string MigFavorites(const std::string& oldText) {
    std::set<std::string> all, keep;
    rcore::FavParse(oldText, all);
    for (const auto& f : all) if (!f.empty() && f[0] == 'T') keep.insert(f);
    return rcore::FavText(keep);
}
// one [BossRush] key: copied when the new ini lacks it and the old one has it
inline bool MigIniKey(bool newHas, bool oldHas) { return !newHas && oldHas; }

struct MigFile { const wchar_t* oldName; const wchar_t* newName; bool favorites; };
inline constexpr MigFile kMigFiles[] = {
    {L"Nioh3BossRematch_bossrush.txt", L"Nioh3BossRush_lists.txt", false},
    {L"Nioh3BossRematch_rush_records.tsv", L"Nioh3BossRush_records.tsv", false},
    {L"Nioh3BossRematch_favorites.txt", L"Nioh3BossRush_favorites.txt", true},
};
inline constexpr const wchar_t* kMigIniKeys[] = {L"HudX", L"HudY", L"HudScale", L"ResultShowMs"};
inline constexpr const wchar_t* kMigOldIni = L"Nioh3BossRematch.ini";
inline constexpr const wchar_t* kMigNewIni = L"Nioh3BossRush.ini";
inline constexpr const wchar_t* kMigSection = L"BossRush";
inline constexpr const wchar_t* kMigMarker = L"Migrated";
// move cancelling: Boss Rush's own switch ([BossRush] MoveCancel, 1 = default), published as Core ctx "rush.move_cancel" for the Combat
// tool (it arms its decide-frame hook at stock when 1). Old place: Training's ini [BossAI] RushMoveCancel.
inline constexpr const wchar_t* kMoveCancelKey = L"MoveCancel";
inline constexpr const char* kMoveCancelCtx = "rush.move_cancel";
inline constexpr const wchar_t* kMigTrIni = L"Nioh3Training.ini";
inline constexpr const wchar_t* kMigTrDir = L"Mods\\Training\\";
inline constexpr const wchar_t* kMigTrSection = L"BossAI";
inline constexpr const wchar_t* kMigTrKey = L"RushMoveCancel";
// the value Boss Rush publishes: its ini switch while [Mods] BossRush is on, else 0 (off = no early arm for Boss Rush)
inline int MoveCancelPub(bool on, int ini) { return on && ini != 0 ? 1 : 0; }

}  // namespace brush
