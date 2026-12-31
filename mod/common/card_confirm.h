// card_confirm.h - the result cards' confirm button: A on any pad (from the Input tool: the pad as the hand holds it, so a card still sees a
// button that is hidden from the game; Steam Input presents PlayStation pads as XInput, so Cross works through it), or Enter on the
// keyboard. Style Meter's result card and Boss Rush's end card (shared/result_card.h) both use it. The caller polls it only while the
// game window is in front. Needs Uses=Input. pad = the buttons the card may use now (card_fight.h); Enter always works, and always reaches
// the game too.
#pragma once
#include <windows.h>
#include <stdint.h>
#include "input_link.h"
static int N3CardConfirmDown(uint16_t pad) { return (GetAsyncKeyState(VK_RETURN) & 0x8000) || (pad & 0x1000); }  // XINPUT_GAMEPAD_A
