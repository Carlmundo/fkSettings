#define NOMINMAX
typedef struct IUnknown IUnknown;
#include <windows.h>
#include <commctrl.h>
#include "Statistics.h"

#pragma comment(lib, "comctl32.lib")

namespace Statistics
{
namespace
{
    // Mark the lifetime of the dialog itself so a recycled HWND is never scaled.
    LRESULT CALLBACK DialogProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam,
        UINT_PTR id, DWORD_PTR)
    {
        if (message == WM_NCDESTROY) RemoveWindowSubclass(dialog, DialogProc, id);
        return DefSubclassProc(dialog, message, wparam, lparam);
    }
}

void Attach(HWND dialog)
{
    SetWindowSubclass(dialog, DialogProc, 1, 0);
}

void ScalePosition(HDC dc, int& x, int& y)
{
    const HWND window = WindowFromDC(dc);
    DWORD_PTR unused;
    if (!window || !GetWindowSubclass(window, DialogProc, 1, &unused)) return;
    const int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    if (dpi <= 0 || dpi == 96) return;
    const double scale = dpi / 96.0;
    x = static_cast<int>(x * scale);
    y = static_cast<int>(y * scale);
}
}
