#pragma once
#include <windows.h>
#include <string>

namespace VideoOptions
{
    void SetLanguage(const std::string& language);
    void Attach(HWND dialog);
}
