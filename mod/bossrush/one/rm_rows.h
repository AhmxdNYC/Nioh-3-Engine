// rm_rows.h - the boss list: the catalogue rows, what this save has cleared, DLC locks, the hidden duels' un-hide.
// Owns: the rows, their status and the scan request.
#pragma once
#include "rm_base.h"
#include "rm_attempt.h"

namespace addon {
namespace rematch {
constexpr int kMaxRows = 512;

// what other files may read
const std::vector<Row>& Rows();
const std::atomic<uint8_t>* RowStatus();
uint32_t ScanGen();

// what other files may call
void ScanWant();
bool ScanTake();
const char* RowName(int row);
int OwnsDlcBit(int index);
int MissionEra(uint32_t id);
const char* DlcLockMission(uint32_t id);
const char* DlcLockForRow(int row);
int UnhideApply();
void UnhideRestore(const char* why);
void DoScan(const Snap& s);
bool ReadText(const std::wstring& p, std::string& out);
std::wstring ArenaPath();
bool PrepareCatalogue(int& nv);
}  // namespace rematch
}  // namespace addon
