#define NOMINMAX
typedef struct IUnknown IUnknown;
#include <windows.h>
#include <commctrl.h>
#include <cstring>
#include "Hooks.h"
#include "Credits.h"

#pragma comment(lib, "comctl32.lib")

namespace Credits
{
namespace
{
    using NativeInitialize = void (__thiscall*)(void*);
    NativeInitialize originalInitialize = nullptr;
    const size_t InitializeRva = 0x71ba;

    LRESULT CALLBACK TextProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam,
        UINT_PTR id, DWORD_PTR)
    {
        if (message == WM_NCDESTROY)
            RemoveWindowSubclass(window, TextProc, id);
        const LRESULT result = DefSubclassProc(window, message, wparam, lparam);
        // The dialog manager uses this flag to select all text when assigning
        // focus, including after WM_INITDIALOG. Keep all other keyboard behavior
        // and explicit selections (mouse, Shift+arrows, Ctrl+A) unchanged.
        return message == WM_GETDLGCODE ? result & ~DLGC_HASSETSEL : result;
    }

    bool Attach(HWND text)
    {
        if (!text || !SetWindowSubclass(text, TextProc, 1, 0)) return false;
        SendMessageA(text, EM_SETSEL, 0, 0);
        return true;
    }

    void __fastcall Initialize(void* object, void*)
    {
        originalInitialize(object);
        const HWND dialog = *reinterpret_cast<HWND*>(static_cast<BYTE*>(object) + 0x1c);
        // Native initialization creates control 1000 and streams About.rtf.
        // Subclass before OnInitDialog returns and Windows assigns focus.
        if (!Attach(GetDlgItem(dialog, 1000)))
            OutputDebugStringA("fkSettings: could not prevent credits automatic selection.\n");
    }

    bool InstallInImage(BYTE* frontend)
    {
        if (!Hooks::FrontendHeaders(frontend, 0x73ab)) return false;
        // Validate the function prologue and its credits-specific control setup.
        // Skip the relocated SEH address in the prologue.
        if (memcmp(frontend + 0x71d2, "\x81\xec\xac\x00\x00\x00\x89\x8d\x50\xff\xff\xff", 12) ||
            memcmp(frontend + 0x7234, "\x68\xe8\x03\x00\x00", 5) ||
            memcmp(frontend + 0x7244, "\x68\x04\x00\xa0\x40", 5)) return false;

        const Hooks::Site hooks[] = {
            { InitializeRva, "\x55\x8b\xec\x6a\xff\x68", 6,
                reinterpret_cast<void*>(Initialize), reinterpret_cast<void**>(&originalInitialize) }
        };
        return Hooks::Install(frontend, hooks);
    }
}

bool Install()
{
    return InstallInImage(reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr)));
}
}
