// gdi_dib.h (Nioh3Training) - the top-down 32-bit DIB section every overlay / text mask draws into (rewrite M7: was the same
// BITMAPINFO block written out 9 times in frame_meter_game.h, style_meter_game.h, style_meter_draw.h and style_result_draw.h).
#pragma once
#include <windows.h>
#include <string.h>
static HBITMAP N3Dib32(HDC dc, int w, int h, void** px) {
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = (LONG)w; bi.bmiHeader.biHeight = -(LONG)h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    return CreateDIBSection(dc, &bi, DIB_RGB_COLORS, px, 0, 0);
}
