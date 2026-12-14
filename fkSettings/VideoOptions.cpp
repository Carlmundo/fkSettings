#define NOMINMAX
typedef struct IUnknown IUnknown;
#include <windows.h>
#include <commctrl.h>
#include <cmath>
#include <cwchar>
#include "DpiScale.h"
#include "Language.h"
#include "VideoOptions.h"

#pragma comment(lib, "comctl32.lib")

namespace VideoOptions
{
namespace
{
    constexpr int ButtonId = 50002;
    constexpr wchar_t SettingsExe[] = L"settings.exe";
    Language::ButtonLabel label = { L"Advanced options" };

    bool SettingsAvailable()
    {
        const DWORD attributes = GetFileAttributesW(SettingsExe);
        return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
    }

    void LaunchSettings()
    {
        if (!SettingsAvailable()) return;
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(SettingsExe, nullptr, nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE,
            nullptr, nullptr, &startup, &process))
        {
            OutputDebugStringA("fkSettings: could not launch settings.exe.\n");
            return;
        }
        CloseHandle(process.hProcess);
        CloseHandle(process.hThread);
    }

    LRESULT CALLBACK DialogProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam,
        UINT_PTR id, DWORD_PTR button)
    {
        if (message == WM_COMMAND && LOWORD(wparam) == ButtonId && HIWORD(wparam) == BN_CLICKED &&
            reinterpret_cast<HWND>(lparam) == reinterpret_cast<HWND>(button))
        {
            LaunchSettings();
            return 0;
        }
        if (message == WM_NCDESTROY) RemoveWindowSubclass(dialog, DialogProc, id);
        return DefSubclassProc(dialog, message, wparam, lparam);
    }

    int LabelWidth(HWND control, HFONT font)
    {
        HDC dc = GetDC(control);
        if (!dc) return 0;
        const auto previous = font ? SelectObject(dc, font) : nullptr;
        SIZE size{};
        const BOOL measured = GetTextExtentPoint32W(dc, label.text, static_cast<int>(wcslen(label.text)), &size);
        if (previous) SelectObject(dc, previous);
        ReleaseDC(control, dc);
        return measured ? size.cx : 0;
    }
}

void SetLanguage(const std::string& language)
{
    label = Language::AdvancedOptions(language);
}

void Attach(HWND dialog)
{
    if (!SettingsAvailable() || GetDlgItem(dialog, ButtonId)) return;
    const HWND preview = GetDlgItem(dialog, 1258);
    const HWND checkbox = GetDlgItem(dialog, 2002);
    RECT bounds{};
    if (!preview || !checkbox || !GetWindowRect(preview, &bounds)) return;
    MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT*>(&bounds), 2);

    // Match the font of the native Video options checkbox.
    const HFONT font = reinterpret_cast<HFONT>(SendMessageW(checkbox, WM_GETFONT, 0, 0));
    const int textWidth = LabelWidth(checkbox, font);
    if (!textWidth) return;
    const double scale = GetDpiScaleFactor(dialog);
    const int width = textWidth + static_cast<int>(std::round((label.leftAlign ? 8 : 13) * scale));
    const int height = static_cast<int>(std::round(25 * scale));
    const DWORD style = WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | (label.leftAlign ? BS_LEFT : 0);
    HWND button = CreateWindowExW(0, L"BUTTON", label.text, style,
        bounds.left + (bounds.right - bounds.left) / 2 - width / 2, bounds.top / 2 - height / 2, width, height,
        dialog, reinterpret_cast<HMENU>(ButtonId), GetModuleHandleW(nullptr), nullptr);
    if (!button) return;
    if (font) SendMessageW(button, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    if (!SetWindowSubclass(dialog, DialogProc, 1, reinterpret_cast<DWORD_PTR>(button)))
        DestroyWindow(button);
}
}
