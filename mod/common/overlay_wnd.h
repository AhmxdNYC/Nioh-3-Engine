// overlay_wnd.h (Nioh3Training) - the click-through, top-most layered overlay window the frame meter, the style meter and the style
// result card draw into with UpdateLayeredWindow (rewrite M7: was FmProc / SmProc + the same register/create block 3 times).
#pragma once
#include <windows.h>
static LRESULT CALLBACK N3OverlayProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_PAINT) { PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps); return 0; }  // drawn by UpdateLayeredWindow
    return DefWindowProcW(h, msg, wp, lp);
}
// Registers window class `cls` (a second call for the same class fails harmlessly) and creates the hidden 100x100 overlay; 0 on failure
// (GetLastError() tells why).
static HWND N3OverlayCreate(const wchar_t* cls) {
    WNDCLASSEXW wc = {sizeof wc}; wc.lpfnWndProc = N3OverlayProc; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = cls;
    RegisterClassExW(&wc);
    return CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, cls, L"", WS_POPUP, 0, 0, 100, 100, 0, 0, wc.hInstance, 0);
}
