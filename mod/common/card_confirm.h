// card_confirm.h - the result cards' confirm button: XInput A on any pad (xinput1_4 directly, like SmPadNow; Steam Input presents
// PlayStation pads as XInput, so Cross works through it), or Enter on the keyboard. Style Meter's result card and Boss Rush's end card
// (shared/result_card.h) both read it. The caller polls it only while the game window is in front.
#pragma once
#include <windows.h>
#include <stdint.h>
#include "xinput_raw.h"
static int N3CardConfirmDown(void) {
    const N3XInputGetStateFn xgs = N3XInputRaw();
    if (GetAsyncKeyState(VK_RETURN) & 0x8000) return 1;
    if (xgs) for (DWORD i = 0; i < 4; ++i) { uint8_t st[16] = {0}; if (xgs(i, st) == 0 && (*(uint16_t*)(st + 4) & 0x1000)) return 1; }  // XINPUT_GAMEPAD_A
    return 0;
}
