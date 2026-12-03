#ifndef NIOH3_FRAME_METER_POSITION_H
#define NIOH3_FRAME_METER_POSITION_H
/* Client-relative placement. Automatic mode keeps the whole meter above the
   lower player HUD; extra rows grow upward. Explicit Y remains a top percent. */
static int FmPositionY(int height, int meterHeight, int percent) {
    int y = percent < 0 ? height * 82 / 100 - height * 8 / 1080 - meterHeight
                        : height * percent / 100;
    int maxY = height > meterHeight ? height - meterHeight : 0;
    if (y < 0) y = 0;
    if (y > maxY) y = maxY;
    return y;
}
/* Keep the complete strip (labels and padding included) in the central 60%.
   Integer cell widths round inward; the transparent overlay itself stays full-client. */
static int FmPositionX(int width) { (void)width; return 0; }
/* human #156704: whole-meter placement. The meter is drawn into a window scale % of the game window (refH = the height its
   sizes follow); meterH / contentW are that drawing's height and centred content width. X = content centre in % of the
   window width (-1 = centred), Y = FmPositionY's percent (-1 = above the player HUD). The content stays on screen. */
typedef struct { int x, y, w, h, refH; } FmPlace;
static int FmScaleClamp(int s) { return s < 50 ? 50 : s > 150 ? 150 : s; }
static FmPlace FmPlaceRect(int W, int H, int scale, int px, int py, int meterH, int contentW) {
    FmPlace p; const int s = FmScaleClamp(scale);
    p.w = W * s / 100; if (p.w < 1) p.w = 1;
    p.refH = H * s / 100; p.h = meterH;
    int half = contentW / 2; if (half * 2 > W) half = W / 2;
    int cx = px < 0 ? W / 2 : W * (px > 100 ? 100 : px) / 100;
    if (cx < half) cx = half;
    if (cx > W - half) cx = W - half;
    p.x = cx - p.w / 2;
    p.y = FmPositionY(H, meterH, py);
    return p;
}
static int FmCellWidth(int width,int gutter,int pad,int cells) {
    int available=width*60/100-gutter-pad*2;
    int cw=cells>0?available/cells:1;
    return cw>0?cw:1;
}
#endif
