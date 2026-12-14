#ifndef WINVER
#define WINVER 0x0501
#endif

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0501
#endif

#ifndef NTDDI_VERSION
#define NTDDI_VERSION 0x05010300
#endif

#define NOMINMAX
typedef struct IUnknown IUnknown;
#include <Windows.h>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include "DirectPlayCompat.h"
#include "FrontendDialogs.h"
#include "Language.h"
#include "VideoOptions.h"
#include "Hooks.h"
#include "SecretWeapons.h"
#include "FrontendNetwork.h"
#include "NetworkTeams.h"
#include "GameSetup.h"
#include "OfflineAlliances.h"
#include "Alliances.h"
#include "OnlineAlliances.h"
#include "ExtendedOptions.h"
#include "ColourMaps.h"
#include "WaterFix.h"
#include "WeaponTabOrder.h"
#include "FrontendFocus.h"
#include "ServerKeepAlive.h"
#include "Credits.h"
#include "ChatFont.h"
#include "DpiScale.h"

#pragma comment(lib,"user32.lib")
#pragma comment(lib,"libs\\libMinHook.x86.lib")

bool PatchCall(void* callAddr, void* newFunc) {
    if (!callAddr || !newFunc)
        return false;

    BYTE* p = static_cast<BYTE*>(callAddr);

    if (*p != 0xE8) return false;

    DWORD oldProtect = 0;

    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &oldProtect))
    {
        return false;
    }

    DWORD src = reinterpret_cast<DWORD>(p) + 5;
    DWORD dst = reinterpret_cast<DWORD>(newFunc);
    *reinterpret_cast<DWORD*>(p + 1) = dst - src;
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    DWORD ignored;

    VirtualProtect(p, 5, oldProtect, &ignored);
    return true;
}

static TabOrder::Batch weaponTabOrder;
using WeaponSetScrollSizes = void (__thiscall*)(void*, int, SIZE, const SIZE&, const SIZE&);
WeaponSetScrollSizes originalWeaponSetScrollSizes = nullptr;

void __fastcall WeaponsSetScrollSizes(void* object, void*, int mapMode, SIZE total, const SIZE& page, const SIZE& line)
{
    originalWeaponSetScrollSizes(object, mapMode, total, page, line);
    weaponTabOrder.Apply(*reinterpret_cast<HWND*>(static_cast<BYTE*>(object) + 28));
}
/*
int __fastcall WeaponsSetWindowPos_Label(int hWnd, void* lol, HWND hWndInsertAfter, int X, int Y, int cx, int cy, UINT uFlags)
{
    HWND hwnd = *(HWND*)(hWnd + 28);
    double scale = GetDpiScaleFactor(hwnd);

    return SetWindowPos(hwnd, hWndInsertAfter, X, Y, cx, cy, uFlags);
}
*/
int __fastcall WeaponsSetWindowPos_Input(int hWnd, void* lol, HWND hWndInsertAfter, int X, int Y, int cx, int cy, UINT uFlags)
{
    HWND hwnd = *(HWND*)(hWnd + 28);
    DWORD style = (DWORD)GetWindowLongPtr(hwnd, GWL_STYLE);
    double scale = GetDpiScaleFactor(hwnd);

    if (style == 1342242821) { //Trackbar with tabstop
        weaponTabOrder.Add(hwnd);
    }

    if(scale > 1)
        Y = (int)std::round(Y + (13 * (scale - 1))); //13 = Height of text

    return SetWindowPos(hwnd, hWndInsertAfter, X, Y, cx, cy, uFlags);
}

int __fastcall WeaponsSetWindowPos_Button(int hWnd, void* lol, HWND hWndInsertAfter, int X, int Y, int cx, int cy, UINT uFlags)
{
    HWND hwnd = *(HWND*)(hWnd + 28);
    DWORD style = (DWORD)GetWindowLongPtr(hwnd, GWL_STYLE);
    double scale = GetDpiScaleFactor(hwnd);

    if (style == 1342242819) { //Checkbox with tabstop
        weaponTabOrder.Add(hwnd);
    }
    else {
        if (scale > 1)
            X = (int)std::round(X + (18 * (scale - 1)));
    }
    return SetWindowPos(hwnd, hWndInsertAfter, X, Y, cx, cy, uFlags);
}

/*
std::string GetWindowTextAsString(HWND hWnd) {
    // Get the text length first
    int length = GetWindowTextLengthA(hWnd);
    if (length == 0) return ""; // No text or error

    // Allocate a buffer (including null terminator)
    std::string text(length + 1, '\0');

    // Retrieve the text
    GetWindowTextA(hWnd, &text[0], length + 1);

    // Remove excess null characters (optional)
    text.resize(length);

    return text;
}
*/

//int lastWeaponParamID = 0;
//int ObtainWeaponParamIDAddrRet = 0;
//DWORD CWndGetDlgItemTarget = 0;
//__declspec(naked) void ObtainWeaponParamID() {
//
//    __asm {
//        mov lastWeaponParamID, eax
//
//        call dword ptr[CWndGetDlgItemTarget]
//
//        mov[ebp - 38h], eax
//
//        jmp ObtainWeaponParamIDAddrRet
//    }
//}

static bool initialized = false;
static bool moduleEnabled = false;

BOOL APIENTRY DllMain( HMODULE hModule,
                       DWORD  ul_reason_for_call,
                       LPVOID lpReserved
                     )
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
    {
        wchar_t modulePath[MAX_PATH] = {};
        const DWORD length = GetModuleFileNameW(hModule, modulePath, MAX_PATH);
        if (!length || length >= MAX_PATH)
            return TRUE;
        const wchar_t* filename = wcsrchr(modulePath, L'\\');
        filename = filename ? filename + 1 : modulePath;
        if (_wcsicmp(filename, L"fkSettings.dll") != 0)
            return TRUE; // Renamed copies stay inactive without a loader error.
        moduleEnabled = true;

        ColourMaps::BeginDiagnostics(hModule);
        if (MH_Initialize() != MH_OK) return FALSE;
        if (!FrontendDialogs::Install(weaponTabOrder))
        {
            MH_Uninitialize();
            return TRUE;
        }

        if (!DirectPlayCompat::Install())
            OutputDebugStringA("fkSettings: IPX provider compatibility fix is unavailable.\n");

        if (!FrontendFocus::Install())
            OutputDebugStringA("fkSettings: frontend focus restoration fix is unavailable.\n");

        if (!Credits::Install())
            OutputDebugStringA("fkSettings: credits automatic selection fix is unavailable.\n");

        if (!ChatFont::Install())
            OutputDebugStringA("fkSettings: online chat font setting is unavailable.\n");

        DWORD CFormViewSetWindowPos4Addr = Hooks::scanPattern2("CFormViewSetWindowPos4", "E8 55 4E 09 00 8B 45 F0 83 C0");
        DWORD CFormViewSetWindowPos5Addr = Hooks::scanPattern2("CFormViewSetWindowPos5", "E8 06 4E 09 00 8D 4D A4 E8 13 3C");

        DWORD CFormViewSetWindowPos6Addr = Hooks::scanPattern2("CFormViewSetWindowPos6", "E8 E6 4E 09 00 6A 00 8D 4D A4 E8 F1");
        DWORD CFormViewSetWindowPos7Addr = Hooks::scanPattern2("CFormViewSetWindowPos7", "E8 BF 4E 09 00 8D 4D A4 E8 CC");

        DWORD weaponLayoutEnd = Hooks::scanPattern2("WeaponLayoutEnd", TabOrder::LayoutEndPattern);
        if (weaponLayoutEnd)
        {
            originalWeaponSetScrollSizes = reinterpret_cast<WeaponSetScrollSizes>(
                weaponLayoutEnd + 5 + *reinterpret_cast<int32_t*>(weaponLayoutEnd + 1));
            weaponTabOrder.Enable(PatchCall(reinterpret_cast<void*>(weaponLayoutEnd), WeaponsSetScrollSizes));
        }

        PatchCall((void*)CFormViewSetWindowPos5Addr, WeaponsSetWindowPos_Input); //Labels adjacent to trackbars
        PatchCall((void*)CFormViewSetWindowPos4Addr, WeaponsSetWindowPos_Input); //Trackbars

        PatchCall((void*)CFormViewSetWindowPos6Addr, WeaponsSetWindowPos_Button); //Checkbox label
        PatchCall((void*)CFormViewSetWindowPos7Addr, WeaponsSetWindowPos_Button); //Checkbox

        //DWORD CFromViewGetDlgItemCall = Hooks::scanPattern2("CFromViewGetDlgItemCall", "E8 B1 4B 09 00 89 45 C8");
        //CWndGetDlgItemTarget = CFromViewGetDlgItemCall + 5 + *(DWORD*)(CFromViewGetDlgItemCall + 1);
        //ObtainWeaponParamIDAddrRet = CFromViewGetDlgItemCall + 8;

		//Hooks::hookAsm(CFromViewGetDlgItemCall, (DWORD)ObtainWeaponParamID);

        if (!WaterFix::Install())
            OutputDebugStringA("fkSettings: water colour preview fix is unavailable.\n");

        if (!GameSetup::Install())
            OutputDebugStringA("fkSettings: 48-worm game setup is unavailable.\n");

        const bool allianceHooks = Alliances::Install();
        const bool offlineAllianceHooks = allianceHooks && OfflineAlliances::Install();
        if (!offlineAllianceHooks)
            OutputDebugStringA("fkSettings: Offline alliances are unavailable.\n");

        const bool weaponHooks = SecretWeapons::Install();
        if (!ServerKeepAlive::Install())
            OutputDebugStringA("fkSettings: Room server keepalive is unavailable.\n");
        else
            FrontendFocus::SetEngineWaitCallback(ServerKeepAlive::MaintainConnections);
        const bool lobbyNetworkHooks = weaponHooks && FrontendNetwork::Install();
        bool roundNetworkHooks = false;
        if (!weaponHooks)
            OutputDebugStringA("fkSettings: Secret weapon editor is unavailable.\n");
        else if (!lobbyNetworkHooks)
            OutputDebugStringA("fkSettings: Frontend network hooks are unavailable.\n");
        if (lobbyNetworkHooks)
        {
            if (!ExtendedOptions::Install())
                OutputDebugStringA("fkSettings: Extended Options are unavailable.\n");
            roundNetworkHooks = NetworkTeams::Install();
            if (!roundNetworkHooks)
                OutputDebugStringA("fkSettings: Network computer teams are unavailable.\n");
        }

        ColourMaps::ReportNetworkHooks(lobbyNetworkHooks, roundNetworkHooks);
        const bool colourMapHooks = ColourMaps::Install();
        if (!colourMapHooks)
            OutputDebugStringA("fkSettings: Colour map importer is unavailable.\n");
        if (offlineAllianceHooks && lobbyNetworkHooks && roundNetworkHooks && colourMapHooks && !OnlineAlliances::Install())
            OutputDebugStringA("fkSettings: Online alliances are unavailable.\n");

        const auto language = Language::Read();
        SecretWeapons::SetLanguage(language);
        ExtendedOptions::SetLanguage(language);
        ColourMaps::SetLanguage(language);
        VideoOptions::SetLanguage(language);
        initialized = true;
    }
        break;
    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
        break;
    case DLL_PROCESS_DETACH:
        // Renamed copies never initialized any features and need no cleanup.
        if (!moduleEnabled)
            break;
        ColourMaps::Shutdown();
        if (initialized && lpReserved)
        {
            MH_Uninitialize();
            FrontendDialogs::Shutdown();
        }
        break;
    }
    return TRUE;
}

