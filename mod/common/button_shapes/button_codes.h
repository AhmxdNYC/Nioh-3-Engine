// button_codes.h - one number per button, and its name: 0..15 = the bit in XInput's buttons (the two triggers use bits 10 and 11, which XInput leaves free),
// 0x100 | key code = a key or mouse button. Shared by Combo Trials and the Roguelike's moves; button_pic.h draws them. Pure.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CT_KEY 0x100u
#define CT_NONE 0xFFFFu
enum { CTB_UP = 0, CTB_DOWN = 1, CTB_LEFT = 2, CTB_RIGHT = 3, CTB_L3 = 6, CTB_R3 = 7, CTB_LB = 8, CTB_RB = 9, CTB_LT = 10, CTB_RT = 11, CTB_A = 12, CTB_B = 13, CTB_X = 14, CTB_Y = 15 };
// ---- button names (the caps on the strip, the ini's list of learned buttons, the log)
struct CtName { uint16_t code; const char* name; };
static const CtName k_ct_names[] = {
    {CTB_LB, "LB"}, {CTB_RB, "RB"}, {CTB_LT, "LT"}, {CTB_RT, "RT"}, {CTB_L3, "L3"}, {CTB_R3, "R3"}, {CTB_UP, "Up"}, {CTB_DOWN, "Down"}, {CTB_LEFT, "Left"},
    {CTB_RIGHT, "Right"}, {CTB_A, "A"}, {CTB_B, "B"}, {CTB_X, "X"}, {CTB_Y, "Y"},
    {CT_KEY | 1, "Mouse1"}, {CT_KEY | 2, "Mouse2"}, {CT_KEY | 4, "Mouse3"}, {CT_KEY | 5, "Mouse4"}, {CT_KEY | 6, "Mouse5"},
    {CT_KEY | 0xA0, "Key-LShift"}, {CT_KEY | 0xA1, "Key-RShift"}, {CT_KEY | 0xA2, "Key-LCtrl"}, {CT_KEY | 0xA3, "Key-RCtrl"}, {CT_KEY | 0xA4, "Key-LAlt"}, {CT_KEY | 0xA5, "Key-RAlt"},
    {CT_KEY | 0x20, "Key-Space"}, {CT_KEY | 0x09, "Key-Tab"}, {CT_KEY | 0x14, "Key-Caps"},
    {CT_KEY | 0xBA, "Key-Semicolon"}, {CT_KEY | 0xBB, "Key-Equals"}, {CT_KEY | 0xBC, "Key-Comma"}, {CT_KEY | 0xBD, "Key-Minus"}, {CT_KEY | 0xBE, "Key-Period"},
    {CT_KEY | 0xBF, "Key-Slash"}, {CT_KEY | 0xC0, "Key-Grave"}, {CT_KEY | 0xDB, "Key-LBracket"}, {CT_KEY | 0xDC, "Key-Backslash"}, {CT_KEY | 0xDD, "Key-RBracket"}, {CT_KEY | 0xDE, "Key-Quote"}};
#define CT_NAMES_N ((int)(sizeof k_ct_names / sizeof *k_ct_names))
static inline const char* CtTableName(uint16_t code) { for (int i = 0; i < CT_NAMES_N; ++i) if (k_ct_names[i].code == code) return k_ct_names[i].name; return 0; }
static inline int CtPlainKey(int vk) { return (vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z'); }
static inline int CtNumKey(int vk) { return vk >= 0x60 && vk <= 0x69; }
// "LB", "Mouse1", "Key-R", "Key-Num4". Returns the characters written; 0 = no such button.
static inline int CtButtonName(uint16_t code, char* out, size_t n) {
    const char* t = CtTableName(code);
    const int vk = code & 0xFF;
    if (t) return snprintf(out, n, "%s", t);
    if ((code & ~0xFFu) == CT_KEY && CtPlainKey(vk)) return snprintf(out, n, "Key-%c", vk);
    if ((code & ~0xFFu) == CT_KEY && CtNumKey(vk)) return snprintf(out, n, "Key-Num%d", vk - 0x60);
    if (n) *out = 0;
    return 0;
}
