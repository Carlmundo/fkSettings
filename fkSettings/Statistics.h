#pragma once
#include <windows.h>

namespace Statistics
{
    void Attach(HWND dialog);
    void ScalePosition(HDC dc, int& x, int& y);
}
