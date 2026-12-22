// savespage.h - the Saves page ("page.Saves", shared/abi/pages_abi.h): the rows, texts and two-press rules of the page Engine Fix's
// menu drew until 2.0.28 (tests/page_before.txt is the record), on top of savefiles.h. No game access of its own.
#pragma once
#include <cstdint>
#include "../shared/abi/pages_abi.h"

namespace savespage {

// on: the mod's Core flag (null = always on). clock: GetTickCount64 unless a test sets one.
void Init(volatile long* on, uint64_t (*clock)() = nullptr);
const N3PageProvider* Provider();
// savefiles.h keeps plain state; the page, the title watch and the on / off switch all take this lock around it.
void Lock();
bool TryLock();
void Unlock();
// Under the lock: the tab belongs on the strip (idle title, or an operation runs).
bool Wanted();
// Under the lock, each step of the title watch: the lines every page of the menu shows while an operation runs.
void UpdateNotes();
// The title is about to reload: the page closes and asks the host to close the menu.
void CloseMenu();
// The mod was switched off: the page closes, a pending second press is forgotten.
void Off();

}  // namespace savespage
