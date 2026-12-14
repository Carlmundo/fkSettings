#define NOMINMAX
typedef struct IUnknown IUnknown;
#include <windows.h>
#include <cmath>
#include <cwchar>
#include "ChatFont.h"
#include "DpiScale.h"
#include "FrontendDialogs.h"
#include "Hooks.h"
#include "SpeechPreview.h"
#include "Statistics.h"
#include "VideoOptions.h"
#include "WeaponTabOrder.h"

namespace FrontendDialogs
{
namespace
{
    decltype(&FindResourceA) originalFindResource = nullptr;
    decltype(&CreateDialogIndirectParamA) originalCreateDialog = nullptr;
    decltype(&TextOutA) originalTextOut = nullptr;
    TabOrder::Batch* tabOrder = nullptr;
    DWORD dialogIdSlot = TLS_OUT_OF_INDEXES;

    HRSRC WINAPI FindDialogResource(HMODULE module, LPCSTR name, LPCSTR type)
    {
        const HRSRC resource = originalFindResource(module, name, type);
        if (type == MAKEINTRESOURCEA(5))
        {
            const DWORD error = GetLastError();
            TlsSetValue(dialogIdSlot, resource && IS_INTRESOURCE(name) ? const_cast<char*>(name) : nullptr);
            SetLastError(error);
        }
        return resource;
    }

    void AdjustMainMenu(HWND dialog, double scale)
    {
        if (scale <= 1) return;
        if (scale == 2)
        {
            HWND hint = GetDlgItem(dialog, 1003);
            RECT bounds{};
            if (hint && GetWindowRect(hint, &bounds))
            {
                SetWindowPos(hint, nullptr, 0, 0, bounds.right - bounds.left, bounds.bottom - bounds.top + 4,
                    SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
        HWND exitButton = GetDlgItem(dialog, 1248);
        HWND landingStart = GetDlgItem(dialog, 1216);
        wchar_t title[32]{};
        RECT exitRect{}, landing{};
        if (!exitButton || !landingStart || !GetWindowTextW(dialog, title, _countof(title)) ||
            wcscmp(title, L"Worms2") || !GetWindowRect(exitButton, &exitRect) ||
            !GetWindowRect(landingStart, &landing)) return;
        MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT*>(&exitRect), 2);
        MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT*>(&landing), 2);
        // Original control dimensions: 27x24, top: 0
        const int bottom = static_cast<int>(24 + landing.top * scale + (landing.top - 4) * 2);
        const int left = static_cast<int>(exitRect.right - 27 * (bottom / 24.0));
        MoveWindow(exitButton, left, exitRect.top, exitRect.right - left, bottom - exitRect.top, TRUE);
    }

    void AdjustMusicList(HWND dialog, double scale)
    {
        HWND trackList = GetDlgItem(dialog, 2092);
        if (!trackList || scale <= 1) return;
        const LRESULT height = SendMessageA(trackList, LB_GETITEMHEIGHT, 0, 0);
        if (height <= 0) return;
        // LB_SETITEMHEIGHT accepts heights up to 255 pixels.
        int scaled = static_cast<int>(std::round(height * scale));
        if (scaled > 255) scaled = 255;
        SendMessageA(trackList, LB_SETITEMHEIGHT, 0, scaled);
        InvalidateRect(trackList, nullptr, TRUE);
    }

    void Apply(HWND dialog, unsigned resourceId)
    {
        ChatFont::ApplyDialog(dialog, resourceId);
        switch (resourceId)
        {
        // Only the main menu uses 1003 as a hint. Other dialogs use it for buttons.
        case 102: AdjustMainMenu(dialog, GetDpiScaleFactor(dialog)); break;
        case 131: SpeechPreview::Attach(dialog); break;
        case 195: VideoOptions::Attach(dialog); break;
        case 208: AdjustMusicList(dialog, GetDpiScaleFactor(dialog)); break;
        case 292: Statistics::Attach(dialog); break;
        default:
            if (resourceId >= 4900 && resourceId <= 4937 && !GetWindowTextLengthW(dialog))
                tabOrder->Reset(dialog);
            break;
        }
    }

    HWND WINAPI CreateFrontendDialog(HINSTANCE instance, LPCDLGTEMPLATEA layout, HWND parent,
        DLGPROC proc, LPARAM param)
    {
        // Consume the lookup on this thread before native initialization can
        // create nested dialogs. All features use this same snapshot.
        const DWORD previousError = GetLastError();
        const auto resourceId = static_cast<unsigned>(reinterpret_cast<ULONG_PTR>(TlsGetValue(dialogIdSlot)));
        TlsSetValue(dialogIdSlot, nullptr);
        SetLastError(previousError);
        HWND dialog = originalCreateDialog(instance, layout, parent, proc, param);
        if (dialog)
        {
            const DWORD error = GetLastError();
            Apply(dialog, resourceId);
            SetLastError(error);
        }
        return dialog;
    }

    BOOL WINAPI DrawFrontendText(HDC dc, int x, int y, LPCSTR text, int length)
    {
        const DWORD error = GetLastError();
        Statistics::ScalePosition(dc, x, y);
        SetLastError(error);
        return originalTextOut(dc, x, y, text, length);
    }

    bool InstallHooks()
    {
        // Finish any rollback before releasing the per-thread dialog state.
        Hooks::Batch<3> hooks;
        return hooks.AddApi(L"user32", "CreateDialogIndirectParamA", reinterpret_cast<void*>(CreateFrontendDialog),
                   reinterpret_cast<void**>(&originalCreateDialog)) &&
            hooks.AddApi(L"kernel32", "FindResourceA", reinterpret_cast<void*>(FindDialogResource),
                reinterpret_cast<void**>(&originalFindResource)) &&
            hooks.AddApi(L"gdi32", "TextOutA", reinterpret_cast<void*>(DrawFrontendText),
                reinterpret_cast<void**>(&originalTextOut)) && hooks.Commit();
    }
}

bool Install(TabOrder::Batch& order)
{
    if (dialogIdSlot != TLS_OUT_OF_INDEXES) return false;
    dialogIdSlot = TlsAlloc();
    if (dialogIdSlot == TLS_OUT_OF_INDEXES) return false;
    tabOrder = &order;

    if (InstallHooks()) return true;
    Shutdown();
    return false;
}

void Shutdown()
{
    if (dialogIdSlot != TLS_OUT_OF_INDEXES) TlsFree(dialogIdSlot);
    dialogIdSlot = TLS_OUT_OF_INDEXES;
    tabOrder = nullptr;
}
}
