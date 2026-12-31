// mu_layout.h - turns one N3MenuView into shapes (mu_draw.h) and hit boxes.
#ifndef MU_LAYOUT_H
#define MU_LAYOUT_H
#include "../../shared/abi/menuui_abi.h"
#include "mu_draw.h"
int32_t MuPaint(const N3MenuView* view, N3MenuPicture* out);  // no fault guard, no lock (menuui.c adds both)
void MuPaintForget(void);                                     // after a fault: the next paint starts from nothing
extern int g_muPainted;                                       // tests: pixels painted by the last MuPaint
extern int g_muToastCut;                                      // tests: 1 = the last message did not fit
#endif
