// cf_hud.h - what the C part (ew_hud.h) and the drawing part (cf_hud.cpp) of the weapon picture say to each other. C and C++.
#ifndef N3_CF_HUD_H
#define N3_CF_HUD_H
#include "ew_hud_calc.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { const void *overlay, *menuState, *gameState; void (*log)(const char* fmt, ...); } CfHudLinks;  // the tools' tables, null = not there
// One thread calls all three.
void CfHudShow(const CfHudLinks* l, const EwHudModel* m, int corner, int changed);  // m null = hidden
void CfHudDrop(void);                                                               // everything away
int CfHudPaintTest(uint32_t* px, int cap, const EwHudModel* m, int pictureH, int pad, int* w, int* h);  // the same pixels, for the test
#ifdef __cplusplus
}
#endif
#endif
