// savelib.h - native save-library operations (no Python). Ports tools/saves/{saveslot,bootstrap,live_title,real_root}.py and
// re/scripts_re/savecrypt.py to plain Win32 file APIs (CreateFileW / FindFirstFileW / MoveFileW / BCrypt), which Wine/Proton
// implement, so the Saves page works on Linux without an external interpreter. Same on-disk library format as the Python
// helpers (sandbox.json, slots/<name>/{manifest.json,data}, transactions/, request-<token>/receipt.json), so libraries made by
// either side stay usable.
//
// Every operation runs on a worker thread started by savefiles.cpp; the thread handle replaces the old helper process handle
// (exit code 0 = success). Gate: the worker never reads game memory; it asks GateFn (savefiles' fresh idle-title verdict, set by
// the present-thread Poll) before and after every mutation, like the Python helper's ReadProcessMemory gate.
//
// Layers: savecrypt.h (cipher, checksum, validation, stamp) <- savetree.h (paths, files, JSON, verified tree copy) <- savelib
// (library format, bootstrap / live import / backup, worker). savefiles.cpp only calls savelib.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include "savecrypt.h"

namespace savelib {

// Slot / transaction names: 1-48 chars, [A-Za-z0-9] first, then letters, digits, space, '_' or '-', no trailing space, no
// DOS device name. Inline so savefiles (menu slot list) and savelib (every operation) share it without a link cycle.
inline bool ValidSlotName(const char* name){
 if(!name)return false;const size_t n=strlen(name);if(!n||n>48||name[n-1]==' ')return false;
 auto alpha=[](char c){return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9');};
 if(!alpha(name[0]))return false;
 for(size_t i=1;i<n;++i)if(!alpha(name[i])&&name[i]!=' '&&name[i]!='_'&&name[i]!='-')return false;
 if(!_stricmp(name,"CON")||!_stricmp(name,"PRN")||!_stricmp(name,"AUX")||!_stricmp(name,"NUL"))return false;
 if(n==4&&(!_strnicmp(name,"COM",3)||!_strnicmp(name,"LPT",3))&&name[3]>='1'&&name[3]<='9')return false;
 return true;
}

using GateFn = bool (*)();

// Lines about what a crash left behind and what was done with it. Called on the worker thread; nullptr = no log.
using LogFn = void (*)(const char*, ...);
void SetLog(LogFn log);

// Results / errors of the last operation (thread-safe to read after the worker exited).
const char* LastResult();
bool LastIsPlain();  // LastResult is a whole sentence for the player: show it alone
bool StillLocked();  // the last operation could not remove its lock: the library works again after a restart of the game

// Starts a worker thread; returns its handle (nullptr: not started, LastResult says why). Exit code 0 = ok, 1 = refused.
void* StartBootstrap(const std::wstring& sandbox, const std::wstring& saveRoot);
void* StartLiveImport(const std::wstring& sandbox, const std::wstring& saveRoot, const std::string& slot, const std::wstring& token,
                      bool makeNewest, GateFn gate);
// Snapshot of the whole save root into a new immutable slot (real-root "backup"), at the idle title.
void* StartBackup(const std::wstring& sandbox, const std::wstring& saveRoot, const std::string& slot, const std::wstring& token, GateFn gate);
// Cancel the running operation (also honoured: the cancel-<token> marker file).
void RequestCancel();

// ---- exposed for the offline harness ----
using savecrypt::ValidateSave;
using savecrypt::SavedAt;
using savecrypt::Restamp;
using savecrypt::DecryptForTest;
using savecrypt::ChecksumForTest;
// Synchronous variants (the worker bodies). Return true on success; LastResult() holds the json/error text.
bool RunBootstrap(const std::wstring& sandbox, const std::wstring& saveRoot);
bool RunLiveImport(const std::wstring& sandbox, const std::wstring& saveRoot, const std::string& slot, const std::wstring& token,
                   bool makeNewest, GateFn gate);
bool RunBackup(const std::wstring& sandbox, const std::wstring& saveRoot, const std::string& slot, const std::wstring& token, GateFn gate);
bool VerifySlot(const std::wstring& sandbox, const std::string& slot);
// Test hook: gate settle time (ms), default 1000.
void SetSettleMs(unsigned ms);

}  // namespace savelib
