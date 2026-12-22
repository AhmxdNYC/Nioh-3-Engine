// game_note.h - the note about the game's version for the menu's corner. Engine Fix writes it (shared/abi/efstatus_abi.h); Engine Fix
// may be missing, off, older, or not done yet: then there is none.
#pragma once
#include "../../../n3engine/src/core_api.h"  // before n3svc.h
#include "../../../shared/abi/efstatus_abi.h"

namespace gamenote {

inline void Take(const N3EfStatus* st, void (*set)(const char* text)) {
    char note[N3EFST_NOTE_MAX] = {};
    if (N3_SVC_HAS(st, N3EfStatus, game_note) && st->game_note) st->game_note(note, static_cast<int32_t>(sizeof note));
    set(note);
}

}  // namespace gamenote
