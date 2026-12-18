// human 2026-12-15: Ki Pulse trainer panel (GDI, magenta key like the other Training panels; no game reads, so the offline preview
// tools/kp_preview.c draws the very same picture). Rows: header / live bar ("now") / last result / last 10 pulses on one bar / counts.
// The bar is the window timer from its start (left) to its end (right); green = the perfect part (timer <= 4 + 1 slop).
#ifndef KI_PULSE_TRAINER_DRAW_H
#define KI_PULSE_TRAINER_DRAW_H
#include "ki_pulse.h"
#define KPT_TEXT_COLS 8
#define KPT_BAR_COLS 40
#define KPT_TOTAL_COLS 56
#define KPT_KEY RGB(255, 0, 255)
static void KptRect(HDC dc, int x0, int y0, int x1, int y1, COLORREF c) { if (x1 <= x0) x1 = x0 + 1; RECT r = {x0, y0, x1, y1}; HBRUSH b = CreateSolidBrush(c); FillRect(dc, &r, b); DeleteObject(b); }
static void KptPaintAt(HDC dc, int w, int h, const KptTrain* k, int fontPx, int pitch) {
    const int adv = N3StrokeWidth(fontPx);
    KptRect(dc, 0, 0, w, h, KPT_KEY);
    char l[KPT_LINES][64]; KptLines(k, l);
    for (int i = 0; i < KPT_LINES; ++i) {
        COLORREF col = RGB(235, 230, 225);
        if (i == 0) col = RGB(120, 200, 255);
        else if (i == 2) col = k->last.grade == KPT_G_PERFECT ? RGB(255, 215, 80) : k->last.grade == KPT_G_EARLY ? RGB(255, 200, 90) : k->last.grade == KPT_G_MISSED ? RGB(170, 170, 170) : col;
        else if (i == 4) col = RGB(190, 190, 190);
        SetTextColor(dc, col); N3StrokeText(dc, 0, i * pitch, l[i], (int)strlen(l[i]), fontPx, adv);
    }
    const int x0 = adv * KPT_TEXT_COLS, bw = adv * KPT_BAR_COLS, bh = pitch * 7 / 10 > 5 ? pitch * 7 / 10 : 5;
    #define KX(f) (x0 + (int)((f) * bw))
    const float pz = KptPos(KPT_PERFECT_MAX + KPT_SLOP);  // perfect part starts here (fixed: the bar never rescales)
    for (int row = 1; row <= 3; row += 2) {
        const int y0 = row * pitch + (pitch - bh) / 2, y1 = y0 + bh;
        const int live = row == 1 && k->liveT74 >= 0.f;
        const float lp = live ? KptPos(k->liveT74) : -1.f, in = live && lp >= pz;
        KptRect(dc, x0, y0, x0 + bw, y1, live ? RGB(55, 55, 66) : RGB(36, 36, 42));
        if (live) KptRect(dc, x0, y0, KX(lp), y1, RGB(80, 80, 96));
        KptRect(dc, KX(pz), y0, x0 + bw, y1, in ? RGB(120, 255, 130) : live ? RGB(40, 190, 70) : RGB(35, 140, 55));
        if (live) KptRect(dc, KX(lp) - 1, y0 - 4, KX(lp) + 2, y1 + 4, RGB(255, 255, 255));
        if (row == 1 && !live && k->last.grade && k->last.grade != KPT_G_MISSED) {  // the last pulse stays on the bar until the next window
            const COLORREF pc = k->last.grade == KPT_G_PERFECT ? RGB(255, 255, 255) : RGB(255, 200, 70);  // white reads on the green zone
            KptRect(dc, KX(KptPos(k->last.t74)) - 2, y0 - 4, KX(KptPos(k->last.t74)) + 3, y1 + 4, pc);
        }
        if (row == 3) for (int i = k->nh - 1; i >= 0; --i) {  // oldest first, the newest on top and taller
            const KptShot* s = &k->hist[i]; if (s->grade == KPT_G_MISSED) continue;
            const int ext = i == 0 ? 4 : 1;
            const COLORREF pc = s->grade == KPT_G_PERFECT ? (i == 0 ? RGB(255, 255, 255) : RGB(185, 215, 190)) : (i == 0 ? RGB(255, 200, 70) : RGB(190, 140, 50));
            KptRect(dc, KX(KptPos(s->t74)) - 1, y0 - ext, KX(KptPos(s->t74)) + 2, y1 + ext, pc);
        }
    }
    #undef KX
    (void)h;
}
#endif
