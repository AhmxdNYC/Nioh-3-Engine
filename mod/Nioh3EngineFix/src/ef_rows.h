// ef_rows.h - Engine Fix's own rows (switches, levels, next-launch options) as a page section (shared/abi/sections_abi.h v3), so the
// menu reads rows only and knows nothing about Engine Fix (PLAN-MENU-OVERLAY.md step 8). Service: "section.EngineFix.Game.EngineFix".
// One section holds the rows of every page: each row stands at its place "item.<id>" of the menu, a catalog row at "<Section>.<Key>".
//
// ef_rows.cpp        the provider: one lock (try-only), presses, reset, saving when the menu closes, Mod Forge edits while the game runs
// ef_rows_game.cpp   the rows of the Game page (one file per page), ef_rows_cpu.cpp, ef_rows_exp.cpp (experimental switches), ef_rows_fg.cpp,
//                    ef_rows_gpu.cpp and ef_rows_vrs.cpp (its World shading)
// ef_rows_stats.cpp  the live numbers under the pages (ef_rows_stats_calc.h: the pure part)
// ef_rows_catalog.cpp every other key of the ini (the catalog's rows, for the "All config" pages and the fixes without a row of their own)
// ef_rows_calc.h     texts and steps (pure)
#pragma once
#include <string>
#include <vector>
#include "ef_rows_calc.h"
#include "../../shared/ef/row_host.h"

struct N3SectionProvider;

namespace efrows {

// Copies the host description and reads the ini once. Call it after the patches are applied, like menu::Configure.
void Start(const RowHost& host);
// Publishes the section in Core v4 (retried on a thread while Core is not up). Start() does this itself; the tests call Table().
const N3SectionProvider* Table();

// ---- between ef_rows.cpp and the page files -----------------------------------------------------------------------------------
using Sink = std::vector<std::wstring>;  // section, key, value triples (common/save_diff_calc.h)
struct Row {  // every function gets its row: one function can serve many (arg tells them apart)
    Words w;
    const char* section;  // where the ini holds it
    const char* key;
    bool (*shown)(const Row& r);                    // nullptr = always
    const char* (*missing)(const Row& r, bool full);  // why it cannot be used now, nullptr = usable (also when there is no function);
                                                      // full = the text for the help, else the short one shown as the value
    Now (*now)(const Row& r);                       // only called while usable
    int (*next)(const Row& r, int cur, int dir);    // a press: -1 / +1 = Left / Right, 0 = A
    void (*set)(const Row& r, int v);               // clamps
    void (*reset)(const Row& r, int v);             // the shipped default; -1 = automatic
    void (*save)(const Row& r, Sink& out);
    void (*file)(const Row& r, int v);              // Mod Forge wrote this value (any thread); nullptr = from the next launch only
    int arg = 0;
    void (*press)(const Row& r, int dir) = nullptr;  // does a press itself, instead of next + set
    bool key_only = false;        // no row in the menu: the key is saved and taken from the file with the rows
    bool saved_unusable = false;  // saved also while it cannot be used
    bool percent = false;         // the ini holds the value / 100 with two decimals ("0.75")
};
struct Page {
    const Row* rows;
    int n;
};
Page GameRows();
Page CpuRows();
Page ExpRows();
Page FgRows();
Page GpuRows();
Page VrsRows();

const RowHost& Host();
void Put(Sink& out, const char* section, const char* key, int v);
// for the tables of the page files
int Flip(const Row& r, int cur, int dir);     // a switch: any press turns it over
void ResetSwitch(const Row& r, int v);        // on for 1 only ("-1" and "2" are not on)
void SaveNow(const Row& r, Sink& out);        // the value it shows
void PutText(Sink& out, const char* section, const char* key, const std::wstring& v);
bool Saving();                                // this Collect is for a write to the file (else: only what memory holds; no file reads)
const wchar_t* IniPath();
const char* HookMissing();                    // why a switch without its patch cannot be used
void StatsTick();                             // counts the last second (one thread, at least once a second)
void StatsLines(N3SectionStatus& o);          // any thread
// Page files read their launch values here (Start, before the section is published).
void GameStart();
void CpuStart(const wchar_t* ini);
void ExpStart(const wchar_t* ini);
void FgStart(const wchar_t* ini);
void VrsStart();
void GpuPoll();  // the watch thread, every half second
void VrsForPreset(int preset);  // a preset was picked: the Handheld ones include World shading

}  // namespace efrows
