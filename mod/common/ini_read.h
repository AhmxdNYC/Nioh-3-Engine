// Ini readers shared by the boss-logic headers (rewrite M8 problem 4, docs/dev/rewrite-m8.md).
// Two clamp styles, named: IniClamp* = out-of-range values snap to the nearest bound (BossInsert, Training RepeatGapMs);
// IniRangeOr = out-of-range values fall back to the default (Practice NegKiMeterY/W).
#pragma once
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
static int IniInt(const char* sec, const char* key, int def, const char* ini) { return (int)GetPrivateProfileIntA(sec, key, def, ini); }
static int IniBool(const char* sec, const char* key, int def, const char* ini) { return IniInt(sec, key, def, ini) != 0; }
// Numeric strings (0x... allowed for integers), read through a 64-byte buffer as before.
static uint32_t IniU32(const char* sec, const char* key, const char* def, const char* ini) {
    char v[64]; GetPrivateProfileStringA(sec, key, def, v, sizeof v, ini); return (uint32_t)strtoul(v, 0, 0);
}
static float IniF32(const char* sec, const char* key, const char* def, const char* ini) {
    char v[64]; GetPrivateProfileStringA(sec, key, def, v, sizeof v, ini); return strtof(v, 0);
}
static int IniClampI(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static float IniClampF(float v, float lo, float hi) { if (!(v >= lo)) v = lo; if (v > hi) v = hi; return v; }  // NaN -> lo
static int IniRangeOr(int v, int lo, int hi, int def) { return v < lo || v > hi ? def : v; }
