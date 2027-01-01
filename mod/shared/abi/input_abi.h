// input_abi.h - the Input tool's service (Nioh3Input.dll, mod/tools/input; spec tools/README-tools.md). C and C++.
// One place that reads the controllers and the shortcuts, so no mod keeps a reader (or a copy of the "which pad" rules) of its own.
// It hooks nothing, and everything happens inside the call of the mod that asks, but for the search for new controllers (one thread).
//  - pad(): the controllers as the hand holds them (XInput asked directly, past every hook in the game: what the mod menu or a mod hides
//    from the game is still seen here). One reading serves everybody for 4 ms, so several mods in one game frame cost one reading. An
//    empty slot is asked on the tool's own thread (Windows searches all devices for each empty slot): a new controller shows after about a
//    second. NOT what the game gets.
//  - bind() / pressed() / state(): a shortcut as the mod's own manifest declares it ([Hotkey] with Kind=key: Section, Key, Default, When, Shift).
//    The tool reads that block and the mod's settings file, so the list of shortcuts in the menu and the real key cannot differ.
// Any thread may call anything here. A call can wait for a reading that another thread has just begun. Types only, no code that runs.
#ifndef N3_INPUT_ABI_H
#define N3_INPUT_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_INPUT_SVC "input"
#define N3_INPUT_VERSION 4

typedef struct N3InputPad {  // the bytes of XInput's XINPUT_STATE; all 0 while the slot is empty
    uint32_t packet;
    uint16_t buttons;         // XINPUT_GAMEPAD_*
    uint8_t lt, rt;           // 0..255
    int16_t lx, ly, rx, ry;   // -32768..32767
} N3InputPad;

typedef struct N3InputPads {
    uint32_t size;       // in: sizeof(N3InputPads) of the caller; at most that much is written
    uint32_t connected;  // bit i = slot i answered
    uint32_t reading;    // number of this reading: the same number = the same state
    uint32_t reserved;
    N3InputPad pad[4];
} N3InputPads;

// pad(how)
#define N3IN_PAD_SHARED 0u  // the shared reading, at most 4 ms old (20 ms when another thread is reading at this moment)
#define N3IN_PAD_NOW 1u     // ask all four slots now

// state()
#define N3IN_KEY_DOWN 1u   // the shortcut itself, with the Ctrl / Shift / Alt it needs
#define N3IN_KEY_SHIFT 2u  // these three: whether the shortcut needs them or not
#define N3IN_KEY_CTRL 4u
#define N3IN_KEY_ALT 8u

typedef struct N3InputApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3InputApi, N3_INPUT_VERSION)
    // how many controllers answered; -1 = none can be read (no XInput, or "Controller features" is off): *out is then all empty
    int32_t (*pad)(uint32_t how, N3InputPads* out);
    // mod = Name= of the caller's manifest. > 0 = the shortcut's number (the same one when asked again), 0 = refused: the tool's log says
    // why (not declared, no such mod). Call it from Nioh3Mod_Init or later.
    int32_t (*bind)(const char* mod, const char* section, const char* key);
    // How often the shortcut was pressed so far; compare with the last answer. The key is looked at inside this call, so ask in every
    // frame or loop. Counts only while the game is in front. A key that is already down when the first look happens (or the first one after a second), when the game comes
    // to the front or when the player changes the setting is no press. The settings file is looked at again once a second.
    // A tap that is over before the next call still counts (unless another program or an old mod asked Windows for the same key in between).
    // Two shortcuts on one key both count; the tool's log names them.
    uint32_t (*pressed)(int32_t shortcut);
    // v2. What is down at this moment: N3IN_KEY_* bits (none while another program is in front), and in bits 8..15 the key's Windows code
    // as the settings file has it now, 0 = the shortcut is off. For "hold to repeat", for a Shift that turns the direction, for a label.
    uint32_t (*state)(int32_t shortcut);
    // v3. For the mod menu alone, whose hook sees the keyboard the game is about to read: keys = DirectInput's 256 bytes. Takes out every
    // key that was pressed with Shift for a shortcut that needs Shift, while a mod asks for that shortcut (pressed() within the last
    // second), until it is let go. Nothing else. How many keys were newly hidden. One thread at a time; it never waits.
    int32_t (*hide_taken)(uint8_t* keys, uint32_t size);
    // v4. For the mod menu alone: shortcuts looked at for a mod that is off. Each has a count of its own, asked with pressed() / state().
    // watch: key given = a [Hotkey] of that mod (also one that is not loaded); section and key NULL = the mod's own on / off key, [ModKeys]
    // <mod> in Nioh3Engine.ini, only for a mod with LiveToggle=1. 0 = refused (the log says why).
    int32_t (*watch)(const char* mod, const char* section, const char* key);
    // Hands the press of a watched [Hotkey] on to the mod: its next look (within 3 s) finds one press. 1 = done.
    int32_t (*give)(int32_t watched);
    // ---- append below, bump N3_INPUT_VERSION ----
} N3InputApi;
N3_SVC_ASSERT_HDR(N3InputApi);
#endif
