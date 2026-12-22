// mu_draw.h - the MenuUi canvas. A frame is a list of shapes; the canvas is cut into cells, each cell remembers a hash of the
// shapes that touched it, and only cells whose hash changed are painted again.
#ifndef MU_DRAW_H
#define MU_DRAW_H
#include "mu_text.h"

typedef uint32_t MuCol;  // 0xAARRGGBB, straight alpha

int MuBegin(int w, int h);                 // 0 = no memory. Starts an empty list.
void MuClip(const MuR* r);                 // NULL = whole canvas
void MuFill(int x, int y, int w, int h, MuCol c);
void MuGrad(int x, int y, int w, int h, float rad, MuCol left, MuCol right);
void MuRound(int x, int y, int w, int h, float rad, MuCol c);
void MuFrame(int x, int y, int w, int h, float rad, int border, MuCol bc, MuCol fill);  // border drawn inside the box
void MuImage(int x, int y, int w, int h, const uint32_t* px, uint64_t id);  // opaque, w*h pixels, stays valid until MuEnd
// text on a baseline; bytes [0, n) of s. Returns the width.
float MuText(float x, int base, const char* s, int n, int weight, float size, MuCol c);
float MuIcon(float x, int base, int icon, float size, MuCol c);
extern int g_muDirtyY0, g_muDirtyY1;       // lines the last MuEnd changed, [y0, y1)
int MuEnd(void);                           // paints what changed; returns the number of pixels painted (0 = nothing)
void MuDrawForget(void);                   // next MuEnd paints everything
const uint32_t* MuPixels(int* w, int* h, int* stride);
#endif
