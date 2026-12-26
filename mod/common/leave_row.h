// leave_row.h - the "Leave" rows of Boss Match, Boss Rush and Boss Practice: the same names, the same state, the same help in every mode.
// "Return to where I was" = the Trips tool's return_home, "End stuck arena session" = its leave_arena. info = the tool's state():
// 1 spot stored, 2 boss defeated, 4 no boss, 8 swap running, 16 returning; -1 = no tool.
#pragma once
namespace n3cat {
constexpr const char* kReturnRow = "Return to where I was";
constexpr const char* kLeaveArenaRow = "End stuck arena session";
constexpr const char* kLeaveGroup = "Leave";
constexpr const char* kReturnHelp = "Ends the arena session (boss removed) and puts you back where you stood before it started, in that world. Works after a kill, with no boss, or mid-switch.";
constexpr const char* kLeaveArenaHelp = "Recovery for an empty, stuck arena: end boss mode so map and shrine travel work again.";
constexpr const char* kReturnNothing = "Nothing to return from: no Fight now arena swap since the game started (or you are already back).";
inline bool CanReturn(int info) { return info > 0 && (info & (1 | 8)) != 0; }
inline bool ReturnReady(int info) { return info > 0 && (info & (2 | 4)) && (info & 1); }  // the fight is over: this row is the next step
inline const char* ReturnTail(int info) {
    return info < 0 ? "" : (info & 16) ? "   returning..." : !CanReturn(info) ? "   (nothing to return from)" : (info & 2) ? "   <- boss defeated: A takes you back"
         : (info & 8) ? "   (cancels the arena switch)" : (info & 4) ? "   <- no boss here: A takes you back" : "";
}
}  // namespace n3cat
