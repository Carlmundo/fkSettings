#pragma once
#include <windows.h>

namespace ChatFont
{
    bool Install();
    void ApplyDialog(HWND dialog, unsigned resourceId);
}
