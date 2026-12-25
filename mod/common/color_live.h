// color_live.h - a mod's colours from its own ini, live. One ColorSlot per colour, one ColorLive call where it draws:
//     static ColorSlot s_text = COLOR_SLOT("MyMod", "TextColor", 1, 0);
//     uint32_t c = ColorRgb(ColorLive(&s_text, g_ini), 0xFFFFFFFF);   // the last number = as it is without a pick
// and one [Row] Type=color with the same Section and Key in manifest.ini. More in COLORS.md.
#ifndef N3_COLOR_LIVE_H
#define N3_COLOR_LIVE_H
#include <windows.h>
#include <stdio.h>
#include "color_calc.h"
typedef struct ColorSlot {
    const char *section, *key; int front, def, hue;  // as in the manifest: how many Items= the mod has of its own, Default=, Hue=
    volatile LONG word, asked, seen;                 // the colour word; when the file was looked at; which state of the file it is from
} ColorSlot;
#define COLOR_SLOT(section, key, front, def) {section, key, front, def, COLOR_HUE, 0, 0, 0}
#define COLOR_SLOT_HUE(section, key, front, def, hue) {section, key, front, def, hue, 0, 0, 0}
static inline uint32_t ColorRead(const ColorSlot* s, const char* ini) {  // now, from the file; RGB as its word, ColorNow makes a colour of it
    char k[3][80]; const char* stem = ColorKeyStem(s->key);
    const int pick = (int)GetPrivateProfileIntA(s->section, s->key, s->def, ini), own = ColorKind(s->front, pick) == COLOR_OWN;
    if (!own) return ColorWord(s->front, pick, 0, 0, 0);
    snprintf(k[0], sizeof k[0], "%sHue", stem); snprintf(k[1], sizeof k[1], "%sSaturation", stem); snprintf(k[2], sizeof k[2], "%sBrightness", stem);
    return ColorWord(s->front, pick, (int)GetPrivateProfileIntA(s->section, k[0], s->hue, ini), (int)GetPrivateProfileIntA(s->section, k[1], COLOR_SAT, ini), (int)GetPrivateProfileIntA(s->section, k[2], COLOR_BRI, ini));
}
// Any thread, as often as you like: looks at the file at most four times a second and reads it only when it changed.
static inline uint32_t ColorLive(ColorSlot* s, const char* ini) {
    const LONG now = (LONG)(GetTickCount() | 1), was = s->asked;
    if ((!was || (DWORD)(now - was) >= 250) && InterlockedCompareExchange(&s->asked, now, was) == was) {
        WIN32_FILE_ATTRIBUTE_DATA a; LONG mark = 1;
        if (ini[0] && GetFileAttributesExA(ini, GetFileExInfoStandard, &a)) mark = (LONG)((a.ftLastWriteTime.dwLowDateTime ^ a.ftLastWriteTime.dwHighDateTime * 31u ^ a.nFileSizeLow * 131u) | 1);
        if (mark != s->seen) { InterlockedExchange(&s->word, (LONG)ColorRead(s, ini)); InterlockedExchange(&s->seen, mark); }
    }
    return ColorNow((uint32_t)s->word, (uint32_t)now);
}
#endif
