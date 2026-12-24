#pragma once
#include <Windows.h>
#include <commctrl.h>
#include <string>

// Shared by the options and weapon editors. Each editor owns its state
// until its children are destroyed. The translated strings have static storage.
namespace EditorHints
{
    struct State
    {
        HWND hoveredControl = nullptr;
        HWND hintWindow = nullptr;
        const std::wstring* activeHint = nullptr;
        std::wstring shownHint;
    };

    inline HWND FindHintWindow(HWND control)
    {
        for (HWND parent = GetParent(control); parent; parent = GetParent(parent))
            if (HWND hint = GetDlgItem(parent, 1003))
            {
                wchar_t type[32]{};
                GetClassNameW(hint, type, 32);
                // Other dialogs reuse 1003 for buttons; only target the hint text.
                if (_wcsicmp(type, L"STATIC") == 0) return hint;
            }
        return nullptr;
    }

    inline std::wstring WindowText(HWND window)
    {
        std::wstring text(static_cast<size_t>(GetWindowTextLengthW(window)) + 1, L'\0');
        const int length = GetWindowTextW(window, &text[0], static_cast<int>(text.size()));
        text.resize(length);
        return text;
    }

    inline void ShowHint(State& editor, HWND control, const std::wstring& hint)
    {
        if (editor.hoveredControl != control)
        {
            TRACKMOUSEEVENT tracking{ sizeof(tracking), TME_LEAVE, control, 0 };
            TrackMouseEvent(&tracking);
        }
        editor.hoveredControl = control;
        editor.hintWindow = FindHintWindow(control);
        editor.activeHint = &hint;
        editor.shownHint = hint;
        if (editor.hintWindow && WindowText(editor.hintWindow) != hint)
            SetWindowTextW(editor.hintWindow, hint.c_str());
    }

    inline void ClearHint(State& editor)
    {
        // A native control may already have replaced our hint before the leave
        // notification arrives. Clear only text that still belongs to us.
        if (IsWindow(editor.hintWindow) && WindowText(editor.hintWindow) == editor.shownHint)
            SetWindowTextW(editor.hintWindow, L"");
        editor.hoveredControl = nullptr;
        editor.hintWindow = nullptr;
        editor.activeHint = nullptr;
        editor.shownHint.clear();
    }

    inline LRESULT CALLBACK HintProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
        UINT_PTR id, DWORD_PTR reference)
    {
        auto hint = reinterpret_cast<const std::wstring*>(reference);
        auto editor = reinterpret_cast<State*>(id);
        if (message == WM_MOUSELEAVE || message == WM_NCDESTROY)
        {
            if (editor->hoveredControl == window) ClearHint(*editor);
            if (message == WM_NCDESTROY) RemoveWindowSubclass(window, HintProc, id);
        }
        // Let the frontend cursor handler run first, then supply our custom hint.
        const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
        if (message == WM_MOUSEMOVE ||
            (message == WM_SETCURSOR && LOWORD(lParam) == HTCLIENT))
        {
            ShowHint(*editor, window, *hint);
            if (message == WM_SETCURSOR) return TRUE;
        }
        return result;
    }

    inline bool Attach(HWND control, State& state, const std::wstring& hint)
    {
        return SetWindowSubclass(control, HintProc, reinterpret_cast<UINT_PTR>(&state),
            reinterpret_cast<DWORD_PTR>(&hint)) != FALSE;
    }

    inline void Refresh(State& state)
    {
        if (state.hoveredControl && state.activeHint)
            ShowHint(state, state.hoveredControl, *state.activeHint);
    }
}
