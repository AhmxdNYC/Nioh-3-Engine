// vpad.h - VirtualPad + InputRecord ([Debug], both 0 by default). Test-harness input without OS-level input.
//   * VirtualPad = 1: the game's XInputGetState import (IAT, like the mod menu / PadLatency) answers slot 0 with a scripted pad
//     and slots 1-3 with "not connected" (the user's real pads are hidden from the game for the session). VirtualPad = 2: merge -
//     real pads keep working, the virtual buttons / sticks / triggers are mixed into slot 0. Commands come over the named pipe
//     \\.\pipe\nioh3vpad (local clients only), one text line each, one reply line each ("ok ..." / "err ..."): press / hold /
//     release / stick / trigger / key / menu get|set (mod menu items, through the "menustate" service) / state.
//     Virtual keys go through the mod menu's DirectInput keyboard hook (needs [Menu] Enabled = 1 in Nioh3Menu.ini); while the game is not the
//     foreground window the real keyboard state is hidden from it (typing into another window never reaches the game).
//   * InputRecord = 1 (#159294): the same IAT hook (pass-through when VirtualPad = 0) records the real slot-0 reads to JSONL
//     (inrec_core.h; replay with tools\testmatrix\padrec.py). Off with VirtualPad = 1; reads carrying virtual input never recorded.
// Hook order: Hook() runs in Nioh3Mod_Init. Tools load before every mod, so this hook sits innermost and the mod menu and PadLatency
// see the virtual pad like a real one. Until Arm() it only passes calls on.
#pragma once
#include <cstddef>
#include <cstdint>

namespace vpad {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;
    uint8_t* base = nullptr;   // Nioh3.exe image base
    bool knownBuild = false;
    const char* version = "";
    // mod menu: get (set = 0) or set an item by its key; returns 0 ok, < 0 error; reply = one line (menustate remote_get / remote_set)
    int (*menuRemote)(const char* key, int set, int value, char* reply, size_t n, unsigned timeoutMs) = nullptr;
    int (*pauseReason)() = nullptr;  // gamestate reason (-1 unknown, 0 none, 1 game menu, 2 stopped, 3 loading)
    int (*menuRepeatGate)() = nullptr;  // menustate repeat_gate (bit0 gate, bit1 control-off, bit2 stick centred #140978)
    const wchar_t* pipeName = nullptr;  // tests only (default \\.\pipe\nioh3vpad)
    int (*hudIdsRemote)(const char* ids, char* reply, size_t n, unsigned timeoutMs) = nullptr;
};

bool Wanted(const StartInfo& info);  // the ini asks for VirtualPad or InputRecord
int Hook(const StartInfo& info);     // the pass-through hook: 1 = in, 0 = not wanted, -1 = no import yet, -2 = another mod was first
void Arm(const StartInfo& info);     // the ini's mode, the recorder and the pipe go live (the game code must be readable)
// true when VirtualPad is on (KeyFilter then belongs in the menu's DirectInput keyboard hook)
bool KeysWanted();
// menu.cpp DirectInput keyboard hook (256-byte reads, game input thread): hides the real keys while the game is not
// foreground (or the read failed), ORs the virtual keys in. Returns true = report success to the game.
bool KeyFilter(uint8_t* keys, bool readOk);
// UO #14 (menustate virtual_input): true when the last game read of pad slot idx (dev 0) or the keyboard (dev 1) carried virtual
// input - exclusive / realpads-off slot 0 always, merge slot 0 while a virtual input is held, keys while a virtual key is down.
bool InputVirtual(int dev, unsigned idx);

// ---- tests (tests/vpad_harness.cpp) ----
bool TestHookSlot(void** slot, uint8_t* hostBase, int mode);   // hook a fake IAT slot with VirtualPad = mode (no pipe; 0 = pass-through)
int TestExec(const char* line, char* reply, size_t n);         // run one command line synchronously (0 ok, 1 err)
bool TestStartPipe(const wchar_t* name);                      // start the pipe server under a test name
bool TestStartRecord(const wchar_t* path);                    // InputRecord: open path + start the writer (after TestHookSlot)
bool TestRecording();                                         // InputRecord on (false after a failed write)
void TestSetHost(const StartInfo& info);                      // log / menuRemote / pauseReason without Hook / Arm
}  // namespace vpad
