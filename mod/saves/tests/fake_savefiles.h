// fake_savefiles.h - savefiles.h's functions with made-up answers, for page_test.cpp. No file or folder is touched.
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
namespace savefiles {
inline bool fAllowed = true, fPending = false, fLive = false, fNative = true, fLiveOk = true;
inline int fProgress = -1, fActive = 1;
inline std::string fStage, fNote = "3 named saves. Pick a save to view switch options.";
inline std::vector<std::string> fSlots = {"Backup-20261221-101112-123", "My current save", "Yoritomo Practice"}, fCalls;
inline void Configure(uint8_t*, bool, const wchar_t*, void (*)(const char*, ...)) {}
inline void Poll() {}
inline bool Allowed() { return fAllowed; }
inline const char* fBlocked = nullptr;
inline const char* Blocked() { return fBlocked; }
inline bool ActionAllowed(const char*) { return fAllowed; }
inline void RefreshSlots() { fCalls.push_back("refresh"); }
inline int SlotCount() { return (int)fSlots.size(); }
inline const char* SlotName(int i) { return i >= 0 && i < SlotCount() ? fSlots[(size_t)i].c_str() : ""; }
inline bool IsActive(int i) { return i == fActive; }
inline bool QueueNamed(const char* n, bool b) { fCalls.push_back(std::string(b ? "backup " : "switch ") + n); return true; }
inline bool Queue(int, bool) { return false; }
inline bool QueueNewBackup() { fCalls.push_back("new backup"); return true; }
inline bool QueueLive(const char* n) { fCalls.push_back(std::string("import ") + n); return true; }
inline bool LiveAvailable() { return fLiveOk; }
inline bool Native() { return fNative; }
inline void OpenFolder() { fCalls.push_back("open folder"); }
inline int Progress(char* s, size_t n) { if (fProgress >= 0) snprintf(s, n, "%s", fStage.c_str()); return fProgress; }
inline bool Pending() { return fPending; }
inline bool LivePending() { return fPending && fLive; }
inline bool TakeMenuCloseRequest() { return false; }
inline void CancelPending() { fCalls.push_back("cancel"); fPending = false; }
inline const char* Note() { return fNote.c_str(); }
}  // namespace savefiles
