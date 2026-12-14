#define NOMINMAX
typedef struct IUnknown IUnknown;
#include <windows.h>
#include <commctrl.h>
#include <mmsystem.h>
#include <cmath>
#include <cwchar>
#include <string>
#include "DpiScale.h"
#include "SpeechPreview.h"

#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "comctl32.lib")

namespace SpeechPreview
{
namespace
{
    constexpr int PlayButtonId = 50001;
    constexpr int SpeechComboId = 1027;

    DWORD speechRandomState = 0;
    DWORD NextSpeechRandom(HWND combo)
    {
        if (speechRandomState == 0)
        {
            LARGE_INTEGER counter = {};
            DWORD seed =
                GetTickCount() ^
                GetCurrentProcessId() ^
                GetCurrentThreadId() ^
                static_cast<DWORD>(GetMessageTime());

            if (QueryPerformanceCounter(&counter))
            {
                seed ^= counter.LowPart;
                seed ^= counter.HighPart;
            }
            seed ^= static_cast<DWORD>(
                reinterpret_cast<ULONG_PTR>(combo)
                );
            // Xorshift cannot use zero as its state.
            if (seed == 0)
                seed = 0xA341316C;
            speechRandomState = seed;
        }

        // xorshift32
        DWORD x = speechRandomState;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        speechRandomState = x;

        return x;
    }

    std::wstring SpeechPath(const wchar_t* bank, const wchar_t* defaultBank, const wchar_t* file)
    {
        wchar_t path[MAX_PATH]{};
        const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
        if (!length || length >= MAX_PATH) return {};
        wchar_t* slash = wcsrchr(path, L'\\');
        if (!slash) return {};
        std::wstring result(path, slash + 1);
        result += L"Data\\Wav\\Speech\\";
        if (_wcsicmp(bank, defaultBank)) result += std::wstring(bank) + L"\\";
        result += file;
        return result.size() < MAX_PATH ? result : std::wstring{};
    }

    void Play(HWND combo)
    {
        if (!combo) return;
        const LRESULT index = SendMessageW(combo, CB_GETCURSEL, 0, 0);
        if (index == CB_ERR) return;
        const LRESULT length = SendMessageW(combo, CB_GETLBTEXTLEN, index, 0);
        if (length <= 0 || length >= MAX_PATH) return;
        std::wstring bank(length + 1, L'\0');
        if (SendMessageW(combo, CB_GETLBTEXT, index, reinterpret_cast<LPARAM>(&bank[0])) == CB_ERR) return;

        // String table entry 99 is the translated name of the default soundbank.
        wchar_t defaultBank[256]{};
        LoadStringW(GetModuleHandleW(nullptr), 99, defaultBank, _countof(defaultBank));
        static const wchar_t* const files[] = {
            L"amazing.wav",
            L"boring.wav",
            L"brilliant.wav",
            L"bummer.wav",
            L"bungee.wav",
            L"byebye.wav",
            L"collect.wav",
            L"comeonthen.wav",
            L"coward.wav",
            L"dragonpunch.wav",
            L"drop.wav",
            L"excellent.wav",
            L"fatality.wav",
            L"fire.wav",
            L"fireball.wav",
            L"firstblood.wav",
            L"flawless.wav",
            L"goaway.wav",
            L"grenade.wav",
            L"hello.wav",
            L"hurry.wav",
            L"illgetyou.wav",
            L"incoming.wav",
            L"jump1.wav",
            L"jump2.wav",
            L"justyouwait.wav",
            L"kamikaze.wav",
            L"laugh.wav",
            L"leavemealone.wav",
            L"missed.wav",
            L"nooo.wav",
            L"OHDEAR.WAV",
            L"oinutter.wav",
            L"ooff1.wav",
            L"ooff2.wav",
            L"ooff3.wav",
            L"oops.wav",
            L"orders.wav",
            L"ouch.wav",
            L"ow1.wav",
            L"ow2.wav",
            L"ow3.wav",
            L"perfect.wav",
            L"revenge.wav",
            L"runaway.wav",
            L"stupid.wav",
            L"takecover.wav",
            L"traitor.wav",
            L"victory.wav",
            L"watchthis.wav",
            L"whatthe.wav",
            L"youllregretthat.wav"
        };
        const auto path = SpeechPath(bank.c_str(), defaultBank, files[NextSpeechRandom(combo) % _countof(files)]);
        if (path.empty()) return;
        const DWORD attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) return;
        PlaySoundW(path.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
    }

    LRESULT CALLBACK DialogProc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam,
        UINT_PTR id, DWORD_PTR button)
    {
        if (message == WM_COMMAND && LOWORD(wparam) == PlayButtonId && HIWORD(wparam) == BN_CLICKED &&
            reinterpret_cast<HWND>(lparam) == reinterpret_cast<HWND>(button))
        {
            Play(GetDlgItem(dialog, SpeechComboId));
            return 0;
        }
        if (message == WM_NCDESTROY) RemoveWindowSubclass(dialog, DialogProc, id);
        return DefSubclassProc(dialog, message, wparam, lparam);
    }
}

void Attach(HWND dialog)
{
    const HWND combo = GetDlgItem(dialog, SpeechComboId);
    RECT bounds{};
    if (!combo || GetDlgItem(dialog, PlayButtonId) || !GetWindowRect(combo, &bounds)) return;
    MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT*>(&bounds), 2);
    const double scale = GetDpiScaleFactor(dialog);
    wchar_t text[256]{};
    HMODULE module = GetModuleHandleW(nullptr);
    if (!LoadStringW(module, 2011, text, _countof(text))) wcscpy_s(text, L"Play");
    HWND button = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        bounds.right + static_cast<int>(std::round(10 * scale)), bounds.top,
        static_cast<int>(std::round(56 * scale)), bounds.bottom - bounds.top,
        dialog, reinterpret_cast<HMENU>(PlayButtonId), module, nullptr);
    if (!button) return;
    const auto font = SendMessageW(combo, WM_GETFONT, 0, 0);
    if (font) SendMessageW(button, WM_SETFONT, font, TRUE);
    if (!SetWindowSubclass(dialog, DialogProc, 1, reinterpret_cast<DWORD_PTR>(button)))
        DestroyWindow(button);
}
}
