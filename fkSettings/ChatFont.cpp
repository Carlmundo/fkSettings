#define NOMINMAX
typedef struct IUnknown IUnknown;
#include <windows.h>
#include <commctrl.h>
#include <cstddef>
#include <cwchar>
#include <cstring>
#include <new>
#include <cmath>
#include "Hooks.h"
#include "ChatFont.h"
#include "DpiScale.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "gdi32.lib")

namespace ChatFont
{
namespace
{
    int pixelHeight = 0;
    using NativeHistoryInit = void (__thiscall*)(void*, int);
    NativeHistoryInit originalHistoryInit = nullptr;
    const size_t HistoryInitRva = 0x50d50;

    int ReadPixelHeight(const wchar_t* path)
    {
        wchar_t value[32] = {};
        GetPrivateProfileStringW(L"Enhance", L"ChatFont", L"", value, 32, path);
        if (!_wcsicmp(value, L"small")) return 11;
        if (!_wcsicmp(value, L"medium")) return 12;
        if (!_wcsicmp(value, L"large")) return 14;
        return 0;
    }

    struct Font
    {
        HFONT handle;
    };

    LRESULT CALLBACK FontProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam,
        UINT_PTR id, DWORD_PTR data)
    {
        Font* font = reinterpret_cast<Font*>(data);
        if (message == WM_NCDESTROY)
        {
            RemoveWindowSubclass(window, FontProc, id);
            const LRESULT result = DefSubclassProc(window, message, wparam, lparam);
            DeleteObject(font->handle);
            delete font;
            return result;
        }
        return DefSubclassProc(window, message, wparam, lparam);
    }

    bool ReadSystemUiFont(LOGFONTW& description)
    {
        NONCLIENTMETRICSW metrics = {};
        // Use the pre-Vista struct size so Windows XP accepts SPI_GETNONCLIENTMETRICS.
        metrics.cbSize = offsetof(NONCLIENTMETRICSW, lfMessageFont) + sizeof(metrics.lfMessageFont);
        if (!SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, metrics.cbSize, &metrics, 0))
        {
            metrics.cbSize = sizeof(metrics);
            if (!SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, metrics.cbSize, &metrics, 0))
                return false;
        }
        description = metrics.lfMessageFont;
        return description.lfFaceName[0] != L'\0';
    }

    void ApplyControl(HWND window, bool input)
    {
        DWORD_PTR existing = 0;
        if (!pixelHeight || !window || GetWindowSubclass(window, FontProc, 1, &existing)) return;
        LOGFONTW description = {};
        if (!ReadSystemUiFont(description))
        {
            const HFONT original = reinterpret_cast<HFONT>(SendMessageW(window, WM_GETFONT, 0, 0));
            if (!GetObjectW(original ? original : GetStockObject(DEFAULT_GUI_FONT),
                sizeof(description), &description)) return;
        }
        // Configured sizes are pixels at 96 DPI; use the frontend's DPI multiplier.
        description.lfHeight = -static_cast<LONG>(std::round(pixelHeight * GetDpiScaleFactor(window)));
        description.lfWidth = 0;
        description.lfOutPrecision = OUT_TT_ONLY_PRECIS;
        const HFONT handle = CreateFontIndirectW(&description);
        if (!handle) return;
        Font* font = new (std::nothrow) Font{ handle };
        if (!font || !SetWindowSubclass(window, FontProc, 1, reinterpret_cast<DWORD_PTR>(font)))
        {
            delete font;
            DeleteObject(handle);
            return;
        }
        SendMessageW(window, WM_SETFONT, reinterpret_cast<WPARAM>(handle), TRUE);
        if (input)
        {
            HDC dc = GetDC(window);
            if (!dc) return;
            HGDIOBJ previous = SelectObject(dc, handle);
            TEXTMETRICW metrics = {};
            const BOOL measured = GetTextMetricsW(dc, &metrics);
            SelectObject(dc, previous);
            ReleaseDC(window, dc);
            RECT bounds = {}, client = {};
            if (measured && GetWindowRect(window, &bounds) && GetClientRect(window, &client))
            {
                const int height = metrics.tmHeight + (bounds.bottom - bounds.top - client.bottom) + 2;
                if (height > bounds.bottom - bounds.top)
                    SetWindowPos(window, nullptr, 0, 0, bounds.right - bounds.left, height,
                        SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
    }

    void __fastcall InitializeHistory(void* object, void*, int colour)
    {
        // Both public/private chat lists share this initializer. Set the font
        // before native code divides the client height by LB_GETITEMHEIGHT.
        ApplyControl(*reinterpret_cast<HWND*>(static_cast<BYTE*>(object) + 0x1c), false);
        originalHistoryInit(object, colour);
    }

    bool InstallInImage(BYTE* frontend)
    {
        if (!Hooks::FrontendHeaders(frontend, 0x50dd9)) return false;
        if (memcmp(frontend + 0x50d6f, "\x8b\xc8\x8b\x45\xfc\x99\xf7\xf9\x83\xc0\x01", 11) ||
            memcmp(frontend + 0x50d7a, "\x8b\x55\xec\x89\x42\x48", 6)) return false;
        const Hooks::Site hooks[] = {
            { HistoryInitRva, "\x55\x8b\xec\x83\xec\x18\x89\x4d\xec", 9,
                reinterpret_cast<void*>(InitializeHistory), reinterpret_cast<void**>(&originalHistoryInit) }
        };
        return Hooks::Install(frontend, hooks);
    }
}

void ApplyDialog(HWND dialog, unsigned resourceId)
{
    // Room browser, host/join lobbies, and both network results pages.
    switch (resourceId)
    {
    case 198: case 203: case 205: case 245: case 246:
        ApplyControl(GetDlgItem(dialog, 1194), true);
        break;
    }
}

bool Install()
{
    wchar_t path[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!length || length >= MAX_PATH) return false;
    wchar_t* filename = wcsrchr(path, L'\\');
    if (!filename || static_cast<size_t>(filename - path) + 12 > MAX_PATH) return false;
    wcscpy_s(filename + 1, MAX_PATH - (filename + 1 - path), L"render.ini");
    pixelHeight = ReadPixelHeight(path);
    if (!pixelHeight) return true;
    if (InstallInImage(reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr)))) return true;
    pixelHeight = 0;
    return false;
}
}
