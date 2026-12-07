#pragma once
#include <windows.h>

inline double GetDpiScaleFactor(HWND hwnd)
{
    HDC hdc = GetDC(hwnd);
    if (!hdc) return 1.0;
    const int dpi = GetDeviceCaps(hdc, LOGPIXELSX);
    ReleaseDC(hwnd, hdc);
    return dpi > 0 ? dpi / 96.0 : 1.0;
}
