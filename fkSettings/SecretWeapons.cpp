#define NOMINMAX
typedef struct IUnknown IUnknown;
#include <Windows.h>
#include <commctrl.h>
#include <intrin.h>
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <new>
#include <vector>
#include <climits>
#include "include/MinHook.h"
#include "SecretWeapons.h"
#include "SecretWeaponsStrings.h"
#include "ExtendedOptions.h"

#pragma comment(lib, "comctl32.lib")

namespace SecretWeapons
{
namespace Settings = SecretWeaponSettings;
namespace
{
    constexpr int NativeWeaponCount = 38;
    constexpr size_t NativeSecretWeaponCount = Settings::NativeSecretWeaponCount;
    constexpr size_t SecretWeaponCount = Settings::WeaponCount;
    constexpr size_t WeaponRecordSize = 0x8c;
    constexpr size_t NativeSchemePayloadSize = NativeWeaponCount * WeaponRecordSize;
    WeaponStrings strings = MakeWeaponStrings("en");
    HMODULE resourceModule = GetModuleHandleW(nullptr);
    struct Weapon
    {
        size_t stockOffset;
        const std::wstring* name;
    };
    constexpr std::array<Weapon, SecretWeaponCount> Weapons{{
        { 0x49e, &strings.strSalvationArmy },
        { 0x49f, &strings.strMBBomb },
        { 0x4a2, &strings.strSheepStrike },
        { 0x4a3, &strings.strCarpetBomb },
        { 0x4a6, &strings.strClonedSheep },
        { 0x4a7, &strings.strConcreteDonkey },
        { 0x4aa, &strings.strNuclearBomb },
        { 0x4ab, &strings.strMagicBullet },
        { 0, &strings.strMineStrike },
        { 0, &strings.strWormStrike },
    }};
    constexpr size_t GameObjectHeaderSize = 0x1c;
    constexpr size_t TeamStride = 0x108;
    constexpr int TeamCount = 6;
    // The native editor's cursor handler loads control ID + 500 as the hint.
    // Reuse the normal stock trackbar ID so it displays string 5501 too.
    constexpr int StockControlId = 5001;
    constexpr uint32_t MaximumStock = 99;
    constexpr wchar_t ContextProperty[] = L"fkSettings.SecretWeapons";
    BYTE* image = nullptr;
    std::array<uint32_t, SecretWeaponCount> secretStocks{}; // 0..99; 10 is unlimited.
    Settings::Bytes secretProperties = Settings::Defaults();
    std::vector<HWND> editorWindows;

    bool IsSecretSelection(int index)
    {
        return index >= NativeWeaponCount && index < NativeWeaponCount + static_cast<int>(Weapons.size());
    }

    // Use the frontend's CRT with its own FILE objects, never this DLL's CRT.
    using Read = size_t (__cdecl*)(void*, size_t, size_t, void*);
    using Write = size_t (__cdecl*)(const void*, size_t, size_t, void*);
    using Init = BOOL (__thiscall*)(void*);
    using Select = void (__thiscall*)(void*);
    using Selection = int (__thiscall*)(void*);
    using PrepareStocks = void (__thiscall*)(void*, int);
    using LoadNativeString = BOOL (__thiscall*)(void*, UINT);
    using PlayNativeSound = void (__thiscall*)(void*, int);
    using CreateFormView = BOOL (__thiscall*)(void*, LPCSTR, LPCSTR, DWORD, const RECT*, void*, UINT, void*);
    Read originalRead = nullptr;
    Write originalWrite = nullptr;
    Init originalInit = nullptr;
    Select originalSelect = nullptr;
    Select originalDefault = nullptr;
    Selection originalSelection = nullptr;
    PrepareStocks originalPrepareStocks = nullptr;
    LoadNativeString loadNativeString = nullptr;
    PlayNativeSound playSelectionSound = nullptr;
    CreateFormView originalCreateFormView = nullptr;

    struct Editor
    {
        void* object;
        HWND window;
        HWND list;
        HWND panel;
        HWND slider;
        HWND value;
        std::array<HWND, Settings::None> propertyLabels{};
        std::array<HWND, Settings::None> propertyControls{};
        std::array<HWND, Settings::None> propertyValues{};
        std::array<RECT, 3> rowRects{};
        std::array<RECT, 2> checkRects{};
        int rowHeight = 0;
        int checkHeight = 0;
        int scroll = 0;
        size_t layoutWeapon = SecretWeaponCount;
        int nativeSelection = 0;
        bool secretSelected = false;
        bool switchingPage = false;
        size_t secretIndex = 0;
        std::vector<HWND> navigationParents;
    };

    void RestoreNavigationParents(Editor& editor)
    {
        for (HWND parent : editor.navigationParents)
            if (IsWindow(parent))
                SetWindowLongPtrW(parent, GWL_EXSTYLE,
                    GetWindowLongPtrW(parent, GWL_EXSTYLE) & ~WS_EX_CONTROLPARENT);
        editor.navigationParents.clear();
    }

    bool ConfigureNavigationParents(Editor& editor)
    {
        // The stock slider must be reachable from the outer dialog. Mark every
        // intervening child container, not just our panel. Otherwise the dialog
        // manager loops forever when deactivation walks back to the focused slider.
        for (HWND parent = editor.window; parent &&
            (GetWindowLongPtrW(parent, GWL_STYLE) & WS_CHILD); parent = GetParent(parent))
        {
            const LONG_PTR style = GetWindowLongPtrW(parent, GWL_EXSTYLE);
            if (style & WS_EX_CONTROLPARENT)
                continue;
            SetWindowLongPtrW(parent, GWL_EXSTYLE, style | WS_EX_CONTROLPARENT);
            // Style notifications run window procedures which may change last
            // error even after a successful write. Check the resulting style.
            if (!(GetWindowLongPtrW(parent, GWL_EXSTYLE) & WS_EX_CONTROLPARENT))
            {
                RestoreNavigationParents(editor);
                return false;
            }
            editor.navigationParents.push_back(parent);
        }
        return true;
    }

    HWND ObjectWindow(void* object)
    {
        return *reinterpret_cast<HWND*>(static_cast<BYTE*>(object) + 0x1c);
    }

    Editor* GetEditor(HWND window)
    {
        return static_cast<Editor*>(GetPropW(window, ContextProperty));
    }

    constexpr int BouncesControlId = 52000;

    int LabelId(Settings::Property property)
    {
        static_assert(Settings::None == 20, "Update LabelId when adding properties");
        // No. bounces has no vanilla string or hint ID; use an unused range so
        // the native cursor handler's (controlId + 500) lookup cannot hit an
        // unrelated frontend resource string.
        if (property == Settings::Bounces) return BouncesControlId;
        if (property == Settings::Stock) return 5000;
        const int ids[] = {5040,5005,5010,5015,5025,5035,5045,5050,5160,5165,5075,5090,5080,5085,5095,5055,5060,2077};
        return ids[property];
    }

    std::wstring NativeText(UINT id)
    {
        // Match the native string IDs without converting through the system
        // ANSI code page or replacing intentionally blank translations.
        const wchar_t* text = nullptr;
        const int length = LoadStringW(resourceModule, id, reinterpret_cast<LPWSTR>(&text), 0);
        return length > 0 ? std::wstring(text, length) : std::wstring{};
    }

    std::wstring PropertyLabel(Settings::Property property)
    {
        if (property == Settings::Bounces) return strings.strNoBounces;
        return NativeText(LabelId(property));
    }

    template<size_t N>
    void PropertyText(Settings::Property property, int value, wchar_t (&text)[N])
    {
        if (property == Settings::Retreat && value <= 0)
        {
            wcsncpy_s(text, NativeText(value == -1 ? 4951 : 99).c_str(), _TRUNCATE);
        }
        else if (property == Settings::HomingDelay || property == Settings::HomingTime)
        {
            // Native formatter uses the millisecond remainder with %d.%02d.
            swprintf_s(text, L"%d.%02d %s", value / 1000, value % 1000,
                NativeText(value == 1000 ? 192 : 188).c_str());
        }
        else if (property == Settings::LandSinkRate)
        {
            swprintf_s(text, L"%d %s", value, NativeText(191).c_str());
        }
        else if (property == Settings::Damage)
        {
            swprintf_s(text, L"%d %s", value, NativeText(value == 1 ? 194 : 190).c_str());
        }
        else if (property == Settings::ClusterPower || property == Settings::CrateWeight || property == Settings::BlastPower || property == Settings::ExplosionBias)
            swprintf_s(text, L"%d %%", value);
        else if (property == Settings::ClusterAngle)
            swprintf_s(text, L"%d \x00BA", value); // Native angle suffix (frontend byte 0xBA).
        else swprintf_s(text, L"%d", value);
    }

    int UnitReadoutWidth(HWND control, Settings::Property property)
    {
        HDC dc = GetDC(control);
        if (!dc) return 0;
        const auto font = reinterpret_cast<HFONT>(SendMessageW(control, WM_GETFONT, 0, 0));
        const auto previous = font ? SelectObject(dc, font) : nullptr;
        int width = 0;
        const bool pixels = property == Settings::LandSinkRate;
        for (int value : {pixels ? 0 : 1000, pixels ? 1 : 9999, pixels ? 255 : 10000})
        {
            wchar_t text[256];
            PropertyText(property, value, text);
            SIZE extent{};
            if (GetTextExtentPoint32W(dc, text, static_cast<int>(wcslen(text)), &extent))
                width = (std::max)(width, static_cast<int>(extent.cx) + 4);
        }
        if (previous) SelectObject(dc, previous);
        ReleaseDC(control, dc);
        return width;
    }

    void SetTextIfChanged(HWND control, const wchar_t* text)
    {
        const int length = GetWindowTextLengthW(control);
        std::wstring current(static_cast<size_t>(length) + 1, L'\0');
        const int copied = GetWindowTextW(control, &current[0], length + 1);
        current.resize(copied >= 0 ? static_cast<size_t>(copied) : 0);
        if (current != text)
            SetWindowTextW(control, text);
    }

    void SetBoundsIfChanged(HWND panel, HWND control, const RECT& bounds)
    {
        RECT current{};
        GetWindowRect(control, &current);
        MapWindowPoints(nullptr, panel, reinterpret_cast<POINT*>(&current), 2);
        if (!EqualRect(&current, &bounds))
            MoveWindow(control, bounds.left, bounds.top,
                bounds.right - bounds.left, bounds.bottom - bounds.top, TRUE);
    }

    void SetVisibleIfChanged(HWND control, bool visible)
    {
        const bool isVisible = (GetWindowLongW(control, GWL_STYLE) & WS_VISIBLE) != 0;
        if (isVisible != visible)
            ShowWindow(control, visible ? SW_SHOW : SW_HIDE);
    }

    void Scroll(Editor& editor, int position)
    {
        SCROLLINFO info{sizeof(info), SIF_RANGE | SIF_PAGE | SIF_POS};
        GetScrollInfo(editor.panel, SB_VERT, &info);
        const int maximum = (std::max)(0, info.nMax - static_cast<int>(info.nPage) + 1);
        position = (std::max)(0, (std::min)(position, maximum));
        const int old = editor.scroll;
        editor.scroll = position;
        if (old != position)
        {
            // BitBlt the visible client area and move every child atomically,
            // including off-screen rows, matching MFC CScrollView::ScrollWindow.
            ScrollWindowEx(editor.panel, 0, old - position, nullptr, nullptr, nullptr, nullptr,
                SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
        }
        if (info.nPos != position)
        {
            SCROLLINFO update{sizeof(update), SIF_POS};
            update.nPos = position;
            SetScrollInfo(editor.panel, SB_VERT, &update, TRUE);
        }
        if (old != position && IsWindowVisible(editor.panel))
            RedrawWindow(editor.panel, nullptr, nullptr, RDW_UPDATENOW | RDW_ALLCHILDREN);
    }

    void RefreshProperties(Editor& editor)
    {
        const bool switchingWeapon = editor.layoutWeapon != editor.secretIndex;
        const auto& weapon = Settings::Weapons[editor.secretIndex];
        RECT client{};
        GetClientRect(editor.panel, &client);
        int contentBottom = editor.rowRects[1].bottom;
        int rowOffset = editor.rowHeight;
        for (size_t field = 0; field < weapon.count; ++field)
        {
            const auto property = weapon.properties[field];
            if (property == Settings::Stock) continue;
            for (size_t part = 0; part < 3; ++part)
            {
                if (property == Settings::Remembered && part == 2) continue;
                RECT bounds = property == Settings::Remembered && part < 2 ? editor.checkRects[part] : editor.rowRects[part];
                if (property == Settings::Remembered && part < 2)
                    OffsetRect(&bounds, 0, editor.rowRects[0].top);
                OffsetRect(&bounds, 0, rowOffset);
                contentBottom = (std::max)(contentBottom, static_cast<int>(bounds.bottom));
            }
            rowOffset += property == Settings::Remembered ? 2 * editor.checkHeight : editor.rowHeight;
        }
        const int scrollMax = contentBottom + 16 - 1; // Native form view's bottom padding.
        const int maxScroll = (std::max)(0, scrollMax - static_cast<int>(client.bottom) + 1);
        const int targetScroll = switchingWeapon ? 0 : (std::max)(0, (std::min)(editor.scroll, maxScroll));
        const bool suppressRedraw = switchingWeapon && (GetWindowLongW(editor.panel, GWL_STYLE) & WS_VISIBLE) != 0;
        if (suppressRedraw)
            SendMessageW(editor.panel, WM_SETREDRAW, FALSE, 0);
        if (switchingWeapon)
            for (size_t p = 0; p < Settings::None; ++p)
                for (HWND control : {editor.propertyLabels[p], editor.propertyControls[p], editor.propertyValues[p]})
                    if (control) SetVisibleIfChanged(control, false);
        editor.layoutWeapon = editor.secretIndex;
        editor.scroll = targetScroll;
        const HWND stockControls[] = {GetDlgItem(editor.panel, 5000), editor.slider, editor.value};
        for (size_t part = 0; part < 3; ++part)
        {
            RECT bounds = editor.rowRects[part];
            OffsetRect(&bounds, 0, -targetScroll);
            if (stockControls[part])
                SetBoundsIfChanged(editor.panel, stockControls[part], bounds);
        }
        HWND previous = editor.slider;
        rowOffset = editor.rowHeight;
        // The shared contract defines both the visual order and byte order.
        for (size_t field = 0; field < weapon.count; ++field)
        {
            const auto property = weapon.properties[field];
            if (property == Settings::Stock) continue;
            const int value = Settings::Get(secretProperties, editor.secretIndex, property);
            const HWND label = editor.propertyLabels[property];
            const HWND control = editor.propertyControls[property];
            const HWND readout = editor.propertyValues[property];
            wchar_t text[256]{};
            SetTextIfChanged(label, PropertyLabel(property).c_str());
            const HWND rows[] = {label, control, readout};
            const bool unitReadout = property == Settings::HomingDelay || property == Settings::HomingTime || property == Settings::LandSinkRate;
            const int readoutRight = (std::min)(editor.rowRects[2].right, client.right - 4);
            const int readoutLeft = unitReadout ? readoutRight - (std::max)(
                static_cast<int>(editor.rowRects[2].right - editor.rowRects[2].left), UnitReadoutWidth(readout, property)) : 0;
            for (size_t part = 0; part < 3; ++part)
            {
                RECT bounds = editor.rowRects[part];
                if (unitReadout && part == 1)
                    bounds.right = readoutLeft - (editor.rowRects[2].left - editor.rowRects[1].right);
                if (unitReadout && part == 2) { bounds.left = readoutLeft; bounds.right = readoutRight; }
                if (property == Settings::Remembered && part < 2)
                {
                    bounds = editor.checkRects[part];
                    OffsetRect(&bounds, 0, editor.rowRects[0].top);
                }
                OffsetRect(&bounds, 0, rowOffset - targetScroll);
                SetBoundsIfChanged(editor.panel, rows[part], bounds);
                const bool visible = property != Settings::Remembered || part != 2;
                SetVisibleIfChanged(rows[part], visible);
            }
            if (GetWindow(previous, GW_HWNDNEXT) != control)
                SetWindowPos(control, previous, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            previous = control;
            if (property == Settings::Remembered)
            {
                const LRESULT desired = value ? BST_CHECKED : BST_UNCHECKED;
                if (SendMessageW(control, BM_GETCHECK, 0, 0) != desired)
                    SendMessageW(control, BM_SETCHECK, desired, 0);
            }
            else
            {
                const int minVal = Settings::Minimum(property);
                const int maxVal = Settings::Maximum(property);
                if (SendMessageW(control, TBM_GETRANGEMIN, 0, 0) != minVal)
                    SendMessageW(control, TBM_SETRANGEMIN, FALSE, minVal);
                if (SendMessageW(control, TBM_GETRANGEMAX, 0, 0) != maxVal)
                    SendMessageW(control, TBM_SETRANGEMAX, FALSE, maxVal);
                if (switchingWeapon)
                    SendMessageW(control, TBM_SETTICFREQ, Settings::Width(property) == 2 ? 500 : 10, 0);
                if (SendMessageW(control, TBM_GETPOS, 0, 0) != value)
                    SendMessageW(control, TBM_SETPOS, TRUE, value);
                PropertyText(property, value, text);
                SetTextIfChanged(readout, text);
            }
            rowOffset += property == Settings::Remembered ? 2 * editor.checkHeight : editor.rowHeight;
        }
        SCROLLINFO current{sizeof(current), SIF_RANGE | SIF_PAGE | SIF_POS};
        GetScrollInfo(editor.panel, SB_VERT, &current);
        if (current.nMin != 0 || current.nMax != scrollMax ||
            current.nPage != static_cast<UINT>(client.bottom) || current.nPos != targetScroll)
        {
            SCROLLINFO info{sizeof(info), SIF_RANGE | SIF_PAGE | SIF_POS};
            info.nMax = scrollMax;
            info.nPage = client.bottom;
            info.nPos = targetScroll;
            SetScrollInfo(editor.panel, SB_VERT, &info, !suppressRedraw);
        }
        if (suppressRedraw)
        {
            SendMessageW(editor.panel, WM_SETREDRAW, TRUE, 0);
            RedrawWindow(editor.panel, nullptr, nullptr,
                RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_UPDATENOW | RDW_ALLCHILDREN);
        }
    }

    LRESULT CALLBACK PropertyFocus(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
        UINT_PTR subclassId, DWORD_PTR reference)
    {
        if (message == WM_NCDESTROY) RemoveWindowSubclass(window, PropertyFocus, subclassId);
        if (message == WM_SETFOCUS)
        {
            auto& editor = *reinterpret_cast<Editor*>(reference);
            RECT bounds, client;
            GetWindowRect(window, &bounds);
            MapWindowPoints(nullptr, editor.panel, reinterpret_cast<POINT*>(&bounds), 2);
            GetClientRect(editor.panel, &client);
            if (bounds.top < 0) Scroll(editor, editor.scroll + bounds.top - editor.rowHeight / 2);
            else if (bounds.bottom > client.bottom)
                Scroll(editor, editor.scroll + bounds.bottom - client.bottom + editor.rowHeight / 2);
        }
        return DefSubclassProc(window, message, wParam, lParam);
    }

    void Refresh(Editor& editor)
    {
        const auto stock = secretStocks[editor.secretIndex];
        if (SendMessageW(editor.slider, TBM_GETPOS, 0, 0) != static_cast<LRESULT>(stock))
            SendMessageW(editor.slider, TBM_SETPOS, TRUE, stock);
        SetTextIfChanged(GetDlgItem(editor.panel, 5000), NativeText(5000).c_str());
        const auto text = stock == 10 ? NativeText(4950) : std::to_wstring(stock);
        SetTextIfChanged(editor.value, text.c_str());
        RefreshProperties(editor);
    }

    struct SwitchGuard
    {
        bool& flag;
        bool previous;
        explicit SwitchGuard(bool& value) : flag(value), previous(value) { flag = true; }
        ~SwitchGuard() { flag = previous; }
    };

    HWND ActiveNativePage(const Editor& editor)
    {
        const int index = *reinterpret_cast<int*>(static_cast<BYTE*>(editor.object) + 0x9c);
        if (index < 0 || index >= NativeWeaponCount)
            return nullptr;
        auto page = *reinterpret_cast<void**>(static_cast<BYTE*>(editor.object) + 0xa4 + index * 4);
        return page ? ObjectWindow(page) : nullptr;
    }

    void ShowNativePage(Editor& editor, bool show)
    {
        HWND page = ActiveNativePage(editor);
        if (page && IsWindow(page))
            ShowWindow(page, show ? SW_SHOW : SW_HIDE);
    }

    void PresentPage(HWND dialog, HWND page)
    {
        if (!IsWindow(dialog) || !IsWindow(page) || !IsWindowVisible(page))
            return;
        RECT screenRect{};
        if (!GetWindowRect(page, &screenRect))
            return;
        RECT dialogRect = screenRect;
        MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT*>(&dialogRect), 2);
        ValidateRect(dialog, &dialogRect);
        for (HWND sibling = GetWindow(dialog, GW_CHILD); sibling; sibling = GetWindow(sibling, GW_HWNDNEXT))
        {
            if (sibling == page || !IsWindowVisible(sibling))
                continue;
            RECT siblingRect{}, overlap{};
            if (!GetWindowRect(sibling, &siblingRect) || !IntersectRect(&overlap, &siblingRect, &screenRect))
                continue;
            MapWindowPoints(nullptr, sibling, reinterpret_cast<POINT*>(&overlap), 2);
            ValidateRect(sibling, &overlap);
        }
        RedrawWindow(page, nullptr, nullptr,
            RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_UPDATENOW | RDW_ALLCHILDREN);
    }

    BOOL CreateNativePageForCaller(void* object, LPCSTR className, LPCSTR windowName,
        DWORD style, const RECT* rect, void* parent, UINT id, void* context, const void* caller)
    {
        const bool nativeWeaponPage = caller == image + 0x2fb8f;
        if (nativeWeaponPage)
            style &= ~WS_VISIBLE;
        const BOOL created = originalCreateFormView(object, className, windowName,
            style, rect, parent, id, context);
        if (created && nativeWeaponPage)
        {
            HWND page = ObjectWindow(object);
            if (IsWindow(page))
                SetWindowLongPtrW(page, GWL_STYLE, GetWindowLongPtrW(page, GWL_STYLE) | WS_CLIPCHILDREN);
        }
        return created;
    }

    BOOL __fastcall CreateNativePage(void* object, void*, LPCSTR className, LPCSTR windowName,
        DWORD style, const RECT* rect, void* parent, UINT id, void* context)
    {
        return CreateNativePageForCaller(object, className, windowName,
            style, rect, parent, id, context, _ReturnAddress());
    }

    void RefreshEditors()
    {
        // Scheme loading can originate on Game controls while this editor is hidden.
        for (HWND window : editorWindows)
            if (auto editor = GetEditor(window))
            {
                Refresh(*editor);
                if (editor->secretSelected)
                    ShowNativePage(*editor, false);
            }
    }

    void MarkUserDefined(Editor& editor)
    {
        // The scheme name is a CString owned by the frontend's MFC runtime.
        // Use its string loader so the native game-controls page sees the edit too.
        loadNativeString(image + 0x187644, 138);
        // Native edits retain the editor's selected scheme as the Save As source.
        EnableWindow(GetDlgItem(editor.window, 1002), TRUE); // Save As
        EnableWindow(GetDlgItem(editor.window, 1003), TRUE); // Default
        SendMessageW(GetAncestor(editor.window, GA_ROOT), WM_USER + 23, 0, 0);
    }

    LRESULT CALLBACK PanelProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
        UINT_PTR, DWORD_PTR reference)
    {
        auto& editor = *reinterpret_cast<Editor*>(reference);
        if (message == WM_VSCROLL || message == WM_MOUSEWHEEL)
        {
            int position = editor.scroll;
            if (message == WM_MOUSEWHEEL) position -= MulDiv(GET_WHEEL_DELTA_WPARAM(wParam), editor.rowHeight, WHEEL_DELTA);
            else switch (LOWORD(wParam))
            {
            case SB_LINEUP: position -= editor.rowHeight / 2; break;
            case SB_LINEDOWN: position += editor.rowHeight / 2; break;
            case SB_PAGEUP: position -= editor.rowHeight * 3; break;
            case SB_PAGEDOWN: position += editor.rowHeight * 3; break;
            case SB_TOP: position = 0; break;
            case SB_BOTTOM: position = INT_MAX; break;
            case SB_THUMBTRACK: case SB_THUMBPOSITION:
            {
                SCROLLINFO info{sizeof(info), SIF_TRACKPOS};
                position = GetScrollInfo(editor.panel, SB_VERT, &info) ? info.nTrackPos : HIWORD(wParam);
                break;
            }
            }
            Scroll(editor, position);
            return 0;
        }
        if (message == WM_HSCROLL || (message == WM_COMMAND && HIWORD(wParam) == BN_CLICKED))
        {
            for (size_t p = 0; p < Settings::None; ++p)
                if (editor.propertyControls[p] && reinterpret_cast<HWND>(lParam) == editor.propertyControls[p])
                {
                    const auto property = static_cast<Settings::Property>(p);
                    const auto& weapon = Settings::Weapons[editor.secretIndex];
                    for (size_t i = 0; i < weapon.count; ++i)
                        if (weapon.properties[i] == property)
                        {
                            const int value = property == Settings::Remembered
                                ? SendMessageW(editor.propertyControls[p], BM_GETCHECK, 0, 0) == BST_CHECKED
                                : static_cast<int>(SendMessageW(editor.propertyControls[p], TBM_GETPOS, 0, 0));
                            if (Settings::Get(secretProperties, editor.secretIndex, property) != value)
                            {
                                Settings::Set(secretProperties, editor.secretIndex, property, value);
                                wchar_t text[128];
                                PropertyText(property, value, text);
                                SetWindowTextW(editor.propertyValues[p], text);
                                MarkUserDefined(editor);
                            }
                            break;
                        }
                    return 0;
                }
        }
        if (message == WM_ERASEBKGND)
        {
            RECT rect;
            GetClientRect(window, &rect);
            FillRect(reinterpret_cast<HDC>(wParam), &rect, GetSysColorBrush(COLOR_BTNFACE));
            return 1;
        }
        if (message == WM_CTLCOLORSTATIC)
        {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
            SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
            SetBkMode(dc, TRANSPARENT);
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
        }
        if (message == WM_HSCROLL && reinterpret_cast<HWND>(lParam) == editor.slider)
        {
            const auto stock = static_cast<uint32_t>(SendMessageW(editor.slider, TBM_GETPOS, 0, 0));
            if (stock != secretStocks[editor.secretIndex])
            {
                secretStocks[editor.secretIndex] = stock;
                if (editor.secretIndex >= NativeSecretWeaponCount)
                    Settings::Set(secretProperties, editor.secretIndex, Settings::Stock, static_cast<int>(stock));
                const auto text = stock == 10 ? NativeText(4950) : std::to_wstring(stock);
                SetTextIfChanged(editor.value, text.c_str());
                // Stock is already in our backing state. The native dirty flag
                // means a native page has controls to commit on WM_SHOWWINDOW
                // (including Alt+Tab); it must not be set for this Win32 panel.
                MarkUserDefined(editor);
            }
            return 0;
        }
        return DefSubclassProc(window, message, wParam, lParam);
    }

    LRESULT CALLBACK EditorProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam,
        UINT_PTR subclassId, DWORD_PTR reference)
    {
        auto editor = reinterpret_cast<Editor*>(reference);
        if (message == WM_ERASEBKGND && editor->switchingPage)
        {
            HDC dc = reinterpret_cast<HDC>(wParam);
            RECT clip{}, pageRect{};
            if (GetWindowRect(editor->panel, &pageRect))
            {
                MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&pageRect), 2);
                const int box = GetClipBox(dc, &clip);
                if (box != ERROR &&
                    clip.left >= pageRect.left && clip.top >= pageRect.top &&
                    clip.right <= pageRect.right && clip.bottom <= pageRect.bottom)
                    return 1;
                ExcludeClipRect(dc, pageRect.left, pageRect.top, pageRect.right, pageRect.bottom);
            }
        }
        if (message == WM_CTLCOLORSTATIC && reinterpret_cast<HWND>(lParam) == editor->panel)
        {
            SetBkColor(reinterpret_cast<HDC>(wParam), GetSysColor(COLOR_BTNFACE));
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
        }
        if (message == WM_NCDESTROY)
        {
            RemovePropW(window, ContextProperty);
            editorWindows.erase(std::remove(editorWindows.begin(), editorWindows.end(), window), editorWindows.end());
            RemoveWindowSubclass(window, EditorProc, subclassId);
            RestoreNavigationParents(*editor);
            const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
            delete editor;
            return result;
        }
        const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
        // Scheme changes/defaults can run from nested messages. Read current state.
        if (message == WM_COMMAND && GetEditor(window) == editor)
        {
            Refresh(*editor);
            if (editor->secretSelected)
                ShowNativePage(*editor, false);
        }
        return result;
    }

    void Attach(void* object)
    {
        HWND window = ObjectWindow(object);
        HWND list = GetDlgItem(window, 2014);
        HWND frame = GetDlgItem(window, 1004);
        // The native object has exactly 38 page pointers. Never enlarge that array.
        if (!list || !frame || GetEditor(window) || SendMessageW(list, LB_GETCOUNT, 0, 0) != NativeWeaponCount)
            return;
        Editor* editor = new (std::nothrow) Editor();
        if (!editor)
            return;
        editor->object = object;
        editor->window = window;
        editor->list = list;
        editor->nativeSelection = static_cast<int>(SendMessageW(list, LB_GETCURSEL, 0, 0));
        RECT rect;
        GetWindowRect(frame, &rect);
        MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&rect), 2);
        HFONT font = reinterpret_cast<HFONT>(SendMessageW(list, WM_GETFONT, 0, 0));
        HINSTANCE instance = GetModuleHandleW(nullptr);
        // STATIC returns HTTRANSPARENT for its non-client scrollbar too.
        // Use DefWindowProc so scrollbar hit testing and mouse tracking work.
        constexpr wchar_t PanelClass[] = L"fkSettings.SecretWeaponPanel";
        WNDCLASSW panelClass{};
        if (!GetClassInfoW(instance, PanelClass, &panelClass))
        {
            panelClass.lpfnWndProc = DefWindowProcW;
            panelClass.hInstance = instance;
            panelClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
            panelClass.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
            panelClass.lpszClassName = PanelClass;
            if (!RegisterClassW(&panelClass)) { delete editor; return; }
        }
        editor->panel = CreateWindowExW(WS_EX_CONTROLPARENT, PanelClass, L"",
            WS_CHILD | WS_CLIPCHILDREN | WS_VSCROLL, rect.left, rect.top, rect.right - rect.left,
            rect.bottom - rect.top, window, nullptr, instance, nullptr);
        // These fallback rectangles are the native stock row's dialog units.
        // Prefer the live native controls: their page origin and font scaling
        // have already been applied by the frontend's layout code.
        std::array<RECT, 3> stockRects{{ { 7, 0, 129, 8 }, { 7, 12, 169, 34 }, { 175, 14, 225, 22 } }};
        for (auto& stockRect : stockRects) MapDialogRect(window, &stockRect);
        std::array<RECT, 2> checkRects{};
        bool foundStock = false, foundCheck = false;
        for (int i = 0; i < NativeWeaponCount; ++i)
        {
            auto page = *reinterpret_cast<void**>(static_cast<BYTE*>(object) + 0xa4 + i * 4);
            if (!page) continue;
            HWND pageWindow = ObjectWindow(page);
            const std::array<HWND, 3> controls{
                GetDlgItem(pageWindow, 5000), GetDlgItem(pageWindow, 5001), GetDlgItem(pageWindow, 5002) };
            if (!foundStock && std::all_of(controls.begin(), controls.end(), [](HWND control) { return control != nullptr; }))
            {
                for (size_t control = 0; control < controls.size(); ++control)
                {
                    GetWindowRect(controls[control], &stockRects[control]);
                    MapWindowPoints(nullptr, editor->panel, reinterpret_cast<POINT*>(&stockRects[control]), 2);
                }
                foundStock = true;
            }
            const HWND checkLabel = GetDlgItem(pageWindow, 5015), check = GetDlgItem(pageWindow, 5016);
            if (!foundCheck && checkLabel && check)
            {
                GetWindowRect(checkLabel, &checkRects[0]); GetWindowRect(check, &checkRects[1]);
                MapWindowPoints(nullptr, editor->panel, reinterpret_cast<POINT*>(checkRects.data()), 4);
                const int top = checkRects[1].top;
                for (auto& bounds : checkRects) OffsetRect(&bounds, 0, 4 - top);
                foundCheck = true;
            }
            if (foundStock && foundCheck) break;
        }
        auto create = [&](const wchar_t* type, const wchar_t* text, DWORD style,
            const RECT& bounds, int id)
        {
            HWND control = CreateWindowExW(0, type, text,
                WS_CHILD | WS_VISIBLE | style, bounds.left, bounds.top,
                bounds.right - bounds.left, bounds.bottom - bounds.top, editor->panel,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
            if (control)
                SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
            return control;
        };
        create(L"STATIC", L"", 0, stockRects[0], 5000);
        editor->slider = create(TRACKBAR_CLASSW, L"", WS_TABSTOP | TBS_AUTOTICKS | TBS_TOP,
            stockRects[1], StockControlId);
        editor->value = create(L"STATIC", L"", 0, stockRects[2], 5002);
        editor->rowRects = stockRects;
        // Native CFormView layout at 0x42FC9F: slider height + readout height
        // + four pixels; checkbox rows advance by twice the checkbox height.
        editor->rowHeight = stockRects[1].bottom - stockRects[1].top + stockRects[2].bottom - stockRects[2].top + 4;
        if (!foundCheck)
        {
            const int height = stockRects[0].bottom - stockRects[0].top;
            checkRects = {{ {stockRects[0].left + 32, 4, stockRects[2].right, 4 + height},
                {stockRects[1].left, 4, stockRects[1].left + height, 4 + height} }};
        }
        editor->checkRects = checkRects;
        editor->checkHeight = checkRects[1].bottom - checkRects[1].top;
        bool propertiesCreated = true;
        for (size_t p = 0; p < Settings::None; ++p)
        {
            const auto property = static_cast<Settings::Property>(p);
            if (property == Settings::Stock) continue;
            const int id = LabelId(property);
            editor->propertyLabels[p] = create(L"STATIC", L"", 0, stockRects[0], id);
            editor->propertyControls[p] = create(property == Settings::Remembered ? L"BUTTON" : TRACKBAR_CLASSW,
                L"", WS_TABSTOP | (property == Settings::Remembered ? BS_AUTOCHECKBOX : TBS_AUTOTICKS | TBS_TOP), stockRects[1], id + 1);
            editor->propertyValues[p] = create(L"STATIC", L"", 0, stockRects[2], id + 2);
            propertiesCreated &= editor->propertyLabels[p] && editor->propertyControls[p] && editor->propertyValues[p];
            if (editor->propertyControls[p]) propertiesCreated &= SetWindowSubclass(editor->propertyControls[p],
                PropertyFocus, 1, reinterpret_cast<DWORD_PTR>(editor)) != FALSE;
        }
        if (editor->slider) propertiesCreated &= SetWindowSubclass(editor->slider, PropertyFocus, 1,
            reinterpret_cast<DWORD_PTR>(editor)) != FALSE;
        if (!editor->panel || !editor->slider || !editor->value || !propertiesCreated ||
            !SetPropW(window, ContextProperty, editor) ||
            !SetWindowSubclass(editor->panel, PanelProc, 1, reinterpret_cast<DWORD_PTR>(editor)) ||
            !SetWindowSubclass(window, EditorProc, 1, reinterpret_cast<DWORD_PTR>(editor)))
        {
            RemovePropW(window, ContextProperty);
            if (editor->panel) DestroyWindow(editor->panel);
            delete editor;
            return;
        }
        SendMessageW(editor->slider, TBM_SETRANGE, TRUE, MAKELPARAM(0, MaximumStock));
        SendMessageW(editor->slider, TBM_SETTICFREQ, 10, 0);
        Refresh(*editor);
        bool appended = true;
        for (size_t i = 0; i < Weapons.size(); ++i)
        {
            if (SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Weapons[i].name->c_str())) !=
                NativeWeaponCount + static_cast<LRESULT>(i))
            {
                appended = false;
                break;
            }
        }
        if (!appended || !ConfigureNavigationParents(*editor))
        {
            while (SendMessageW(list, LB_GETCOUNT, 0, 0) > NativeWeaponCount)
                SendMessageW(list, LB_DELETESTRING, NativeWeaponCount, 0);
            RemoveWindowSubclass(window, EditorProc, 1);
            RemovePropW(window, ContextProperty);
            DestroyWindow(editor->panel);
            delete editor;
            return;
        }
        editorWindows.push_back(window);
    }

    BOOL __fastcall InitEditor(void* object, void*)
    {
        const BOOL result = originalInit(object);
        Attach(object);
        return result;
    }

    int __fastcall GetSelection(void* listObject, void*)
    {
        HWND list = ObjectWindow(listObject);
        auto editor = GetEditor(GetParent(list));
        // Save, load, Apply, and keyboard handlers also index the native page array.
        if (editor && editor->list == list &&
            IsSecretSelection(static_cast<int>(SendMessageW(list, LB_GETCURSEL, 0, 0))))
            return editor->nativeSelection;
        return originalSelection(listObject);
    }

    void PlaySelectionSound()
    {
        if (playSelectionSound)
            playSelectionSound(image + 0x176a40, 0x18);
    }

    void __fastcall SelectWeapon(void* object, void*)
    {
        auto editor = GetEditor(ObjectWindow(object));
        if (!editor)
        {
            originalSelect(object);
            return;
        }
        const int index = static_cast<int>(SendMessageW(editor->list, LB_GETCURSEL, 0, 0));
        if (IsSecretSelection(index))
        {
            SwitchGuard switching(editor->switchingPage);
            const bool wasSecret = editor->secretSelected;
            const size_t secretIndex = static_cast<size_t>(index - NativeWeaponCount);
            if (!wasSecret || editor->secretIndex != secretIndex)
                PlaySelectionSound();
            if (!wasSecret)
            {
                // Keep the native handler's last valid page selection intact.
                originalSelect(object);
                ShowNativePage(*editor, false);
            }
            editor->secretSelected = true;
            editor->secretIndex = secretIndex;
            Refresh(*editor);
            if (!wasSecret)
            {
                ShowWindow(editor->panel, SW_SHOW);
                PresentPage(editor->window, editor->panel);
            }
            return;
        }
        SwitchGuard switching(editor->switchingPage);
        const bool wasSecret = editor->secretSelected;
        const bool returningToSameNative = wasSecret && index == editor->nativeSelection;
        if (returningToSameNative)
            PlaySelectionSound();
        if (wasSecret)
        {
            editor->secretSelected = false;
            if (IsChild(editor->panel, GetFocus()))
                SetFocus(editor->list);
            ShowWindow(editor->panel, SW_HIDE);
            if (returningToSameNative)
                ShowNativePage(*editor, true);
        }
        const bool nativeChanged = index >= 0 && index < NativeWeaponCount && index != editor->nativeSelection;
        if (index >= 0 && index < NativeWeaponCount)
            editor->nativeSelection = index;
        originalSelect(object);
        if (wasSecret || nativeChanged)
            PresentPage(editor->window, ActiveNativePage(*editor));
    }

    void __fastcall LoadDefault(void* object, void*)
    {
        originalDefault(object);
        secretStocks.fill(0);
        secretProperties = Settings::Defaults();
        RefreshEditors();
    }

    bool IsSchemePayload(const void* buffer, size_t size, size_t count)
    {
        return buffer == image + 0x187648 &&
            ((size == WeaponRecordSize && count == NativeWeaponCount) ||
                (size == 1 && count == NativeSchemePayloadSize));
    }

    void SyncCustomStocksToProperties()
    {
        for (size_t i = NativeSecretWeaponCount; i < SecretWeaponCount; ++i)
            Settings::Set(secretProperties, i, Settings::Stock, static_cast<int>(secretStocks[i]));
    }

    void SyncCustomStocksFromProperties()
    {
        for (size_t i = NativeSecretWeaponCount; i < SecretWeaponCount; ++i)
            secretStocks[i] = static_cast<uint32_t>(Settings::Get(secretProperties, i, Settings::Stock));
    }

    // .wep values are grouped by weapon: one stock byte, then its properties.
    // Custom weapons (IDs 49+) already carry Stock as their first property byte.
    using SchemeValues = std::array<BYTE, NativeSecretWeaponCount + Settings::ByteCount>;
    size_t SchemeGroupOffset(size_t weapon)
    {
        return Settings::Weapons[weapon].offset + (weapon < NativeSecretWeaponCount ? weapon : NativeSecretWeaponCount);
    }
    size_t PropertyGroupSize(size_t weapon)
    {
        return (weapon + 1 < Settings::WeaponCount ? Settings::Weapons[weapon + 1].offset : Settings::ByteCount)
            - Settings::Weapons[weapon].offset;
    }
    SchemeValues EncodeSchemeValues(const std::array<uint32_t, SecretWeaponCount>& stocks,
        const Settings::Bytes& properties)
    {
        SchemeValues bytes{};
        for (size_t i = 0; i < SecretWeaponCount; ++i)
        {
            const size_t offset = SchemeGroupOffset(i);
            if (i < NativeSecretWeaponCount)
            {
                bytes[offset] = static_cast<BYTE>(stocks[i]);
                memcpy(bytes.data() + offset + 1, properties.data() + Settings::Weapons[i].offset, PropertyGroupSize(i));
            }
            else
            {
                memcpy(bytes.data() + offset, properties.data() + Settings::Weapons[i].offset, PropertyGroupSize(i));
                bytes[offset] = static_cast<BYTE>(stocks[i]);
            }
        }
        return bytes;
    }
    #pragma pack(push, 1)
    struct SchemeExtension171
    {
        char magic[4];
        std::array<uint32_t, NativeSecretWeaponCount> stocks;
    };
    struct SchemeExtension
    {
        char magic[4] = {'P','L','U','S'};
        SchemeValues values = EncodeSchemeValues({}, Settings::Defaults());
    };
    // Lobby packets retain their existing format independently of .wep files:
    // the 8 native secret stock DWORDs precede the complete property block,
    // which includes custom weapons (Mine Strike, Worm Strike) with their stock bytes.
    struct NetworkExtension
    {
        char magic[4];
        std::array<uint32_t, NativeSecretWeaponCount> stocks;
        Settings::Bytes properties = Settings::Defaults();
    };
    #pragma pack(pop)
    static_assert(sizeof(SchemeExtension171) == 36, "1.7.1 is PLUS and eight stock DWORDs");
    static_assert(sizeof(SchemeExtension) == 103, "Current .wep is PLUS and 99 grouped value bytes");
    static_assert(sizeof(NetworkExtension) == 127, "Lobby extension carries stocks and all weapon properties");

    bool ValidNetworkExtension(const NetworkExtension& extension)
    {
        return Settings::Valid(extension.properties) && memcmp(extension.magic, "PLUS", 4) == 0 &&
            std::all_of(extension.stocks.begin(), extension.stocks.end(), [](uint32_t stock) { return stock <= MaximumStock; });
    }
    void ApplySchemeValues(const SchemeValues& values)
    {
        Settings::Bytes properties{};
        for (size_t i = 0; i < SecretWeaponCount; ++i)
        {
            const size_t offset = SchemeGroupOffset(i);
            if (i < NativeSecretWeaponCount)
            {
                if (values[offset] <= MaximumStock) secretStocks[i] = values[offset];
                memcpy(properties.data() + Settings::Weapons[i].offset, values.data() + offset + 1, PropertyGroupSize(i));
            }
            else
            {
                memcpy(properties.data() + Settings::Weapons[i].offset, values.data() + offset, PropertyGroupSize(i));
            }
        }
        for (const auto& weapon : Settings::Weapons)
            for (size_t field = 0; field < weapon.count; ++field)
            {
                const auto property = weapon.properties[field];
                const auto offset = Settings::FieldOffset(weapon, field);
                const int value = Settings::Read(properties, offset, property);
                if (value >= Settings::Minimum(property) && value <= Settings::Maximum(property))
                    Settings::Write(secretProperties, offset, property, value);
            }
        SyncCustomStocksFromProperties();
    }

    constexpr uint32_t WeaponSchemePacketType = 0x18;
    constexpr size_t NativeWeaponPacketSize = 4 + NativeWeaponCount * 0x2a; // 0x640
    using ExtendedWeaponPacket = NetworkPacket;
    static_assert(sizeof(NetworkPacket) == NativeWeaponPacketSize + sizeof(NetworkExtension), "Weapon packet must preserve its wire size");

    bool IsWeaponPacket(const void* packet, uint32_t length)
    {
        uint32_t type = 0;
        if (!packet || length < sizeof(type)) return false;
        memcpy(&type, packet, sizeof(type));
        return type == WeaponSchemePacketType;
    }

    bool ExtendWeaponPacket(const void* packet, uint32_t length, ExtendedWeaponPacket& extended)
    {
        if (length != NativeWeaponPacketSize || !IsWeaponPacket(packet, length)) return false;
        SyncCustomStocksToProperties();
        memcpy(extended.data(), packet, NativeWeaponPacketSize);
        NetworkExtension extension = {};
        memcpy(extension.magic, "PLUS", 4);
        std::copy_n(secretStocks.begin(), NativeSecretWeaponCount, extension.stocks.begin());
        extension.properties = secretProperties;
        memcpy(extended.data() + NativeWeaponPacketSize, &extension, sizeof(extension));
        return true;
    }

    void ReceiveWeaponNetworkPacket(void* object, uint32_t sender, uint32_t host,
        const void* packet, uint32_t payloadLength, NetworkReceive receive)
    {
        // This lobby dispatcher runs on the UI thread and receives the real
        // transport length. The native weapon decoder itself has no length.
        if (payloadLength < NativeWeaponPacketSize) return;
        if (sender == host)
        {
            secretStocks.fill(0);
            secretProperties = Settings::Defaults();
            if (payloadLength == std::tuple_size<ExtendedWeaponPacket>::value)
            {
                NetworkExtension extension{};
                memcpy(&extension, static_cast<const BYTE*>(packet) + NativeWeaponPacketSize, payloadLength - NativeWeaponPacketSize);
                if (ValidNetworkExtension(extension))
                {
                    std::copy_n(extension.stocks.begin(), NativeSecretWeaponCount, secretStocks.begin());
                    secretProperties = extension.properties;
                    SyncCustomStocksFromProperties();
                }
            }
        }
        receive(object, sender, packet, static_cast<uint32_t>(NativeWeaponPacketSize));
        if (sender == host) RefreshEditors();
    }

    size_t __cdecl ReadFile(void* buffer, size_t size, size_t count, void* stream)
    {
        const size_t result = originalRead(buffer, size, count, stream);
        ExtendedOptions::ReadScheme(buffer, size, count, stream, result, originalRead);
        if (IsSchemePayload(buffer, size, count))
        {
            secretStocks.fill(0); // Missing bytes always start from defaults, never previous scheme state.
            secretProperties = Settings::Defaults();
            if (result == count)
            {
                // The native reader consumed its fixed 24-byte header and
                // 5,320-byte payload. Reading up to the larger current trailer
                // means a 36-byte result at EOF identifies exact-size 1.7.1.
                std::array<BYTE, sizeof(SchemeExtension)> bytes{};
                const size_t length = originalRead(bytes.data(), 1, bytes.size(), stream);
                if (length >= 4 && !memcmp(bytes.data(), "PLUS", 4))
                {
                    if (length == sizeof(SchemeExtension171))
                    {
                        SchemeExtension171 legacy{};
                        memcpy(&legacy, bytes.data(), sizeof(legacy));
                        for (size_t i = 0; i < legacy.stocks.size(); ++i)
                            if (legacy.stocks[i] <= MaximumStock) secretStocks[i] = legacy.stocks[i];
                    }
                    else
                    {
                        SchemeExtension extension{};
                        extension.values = EncodeSchemeValues(secretStocks, secretProperties);
                        // Preserve default bytes when the compact trailer is short (e.g. legacy 8-weapon .wep).
                        memcpy(&extension, bytes.data(), (std::min)(length, sizeof(extension)));
                        ApplySchemeValues(extension.values);
                    }
                }
            }
            RefreshEditors();
        }
        return result;
    }

    size_t __cdecl WriteFile(const void* buffer, size_t size, size_t count, void* stream)
    {
        const size_t result = originalWrite(buffer, size, count, stream);
        if (!ExtendedOptions::WriteScheme(buffer, size, count, stream, result, originalWrite) ||
            !ExtendedOptions::WriteLaunchData(stream, size, count, result))
            return 0;
        if (result == count && IsSchemePayload(buffer, size, count))
        {
            SyncCustomStocksToProperties();
            SchemeExtension extension = {};
            memcpy(extension.magic, "PLUS", 4);
            extension.values = EncodeSchemeValues(secretStocks, secretProperties);
            if (originalWrite(&extension, 1, sizeof(extension), stream) != sizeof(extension))
            {
                OutputDebugStringA("fkSettings: failed to save secret weapon scheme extension.\n");
                return 0;
            }
        }
        return result;
    }

    void __fastcall PrepareWeaponStocks(void* object, void*, int mode)
    {
        originalPrepareStocks(object, mode);
        for (size_t weapon = 0; weapon < NativeSecretWeaponCount; ++weapon)
        {
            const BYTE stock = secretStocks[weapon] == 10 ? 0xff : static_cast<BYTE>(secretStocks[weapon]);
            for (int team = 0; team < TeamCount; ++team)
            {
                BYTE& current = *(static_cast<BYTE*>(object) + GameObjectHeaderSize + Weapons[weapon].stockOffset + team * TeamStride);
                // The native all-weapons cheat fills every slot with unlimited stock.
                if (mode == 0 || mode == -23)
                {
                    if (current != 0xff)
                        current = stock;
                }
                else if (current == 0xff || stock == 0xff)
                    current = 0xff;
                else
                    current = static_cast<BYTE>(current + stock); // Native replenishment semantics.
            }
        }
    }

bool InstallInImage(BYTE* frontendImage)
{
    image = frontendImage;
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return false;
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        nt->FileHeader.TimeDateStamp != 0x3587be19)
        return false;

    struct Hook
    {
        size_t rva;
        const char* signature;
        size_t signatureLength;
        void* detour;
        void** original;
    };
    const Hook hooks[] = {
        { 0x89243, "\x55\x8b\xec\x6a\xff\x68\x3a\x04\x4f\x00", 6, reinterpret_cast<void*>(InitEditor), reinterpret_cast<void**>(&originalInit) },
        { 0x89475, "\x55\x8b\xec\x6a\xff\x68\x4e\x04\x4f\x00", 6, reinterpret_cast<void*>(SelectWeapon), reinterpret_cast<void**>(&originalSelect) },
        { 0xd760, "\x55\x8b\xec\x51\x89\x4d\xfc\x6a\x00\x6a\x00\x68\x88\x01\x00\x00", 16, reinterpret_cast<void*>(GetSelection), reinterpret_cast<void**>(&originalSelection) },
        { 0x1e698, "\x55\x8b\xec\x83\xec\x0c\x89\x4d\xf4", 9, reinterpret_cast<void*>(LoadDefault), reinterpret_cast<void**>(&originalDefault) },
        { 0x97bd0, "\x56\x8b\x74\x24\x14\x57\x56\xe8\x54\x6b\x00\x00", 12, reinterpret_cast<void*>(ReadFile), reinterpret_cast<void**>(&originalRead) },
        { 0x975b0, "\x56\x8b\x74\x24\x14\x57\x56\xe8\x74\x71\x00\x00", 12, reinterpret_cast<void*>(WriteFile), reinterpret_cast<void**>(&originalWrite) },
        { 0x2882f, "\x55\x8b\xec\x6a\xff\x68", 6, reinterpret_cast<void*>(PrepareWeaponStocks), reinterpret_cast<void**>(&originalPrepareStocks) },
        { 0xce9ac, "\x55\x8b\xec\x83\xec\x40\x8b\x45\x20\x53\x56\x8b\xf1", 13, reinterpret_cast<void*>(CreateNativePage), reinterpret_cast<void**>(&originalCreateFormView) },
    };
    if (memcmp(image + 0xc5b02, "\x55\x8b\xec\x81\xec\x04\x01\x00\x00", 9) != 0 ||
        memcmp(image + 0x2fb7e, "\x68\x00\x00\x00\x50\x6a\x00\x6a\x00\x8b\x4d\xa0\xe8\x1d\xee\x09\x00", 17) != 0 ||
        memcmp(image + 0x894b7, "\x6a\x18\xb9", 3) != 0 ||
        memcmp(image + 0x894be, "\xe8\x11\x98\xf7\xff", 5) != 0 ||
        memcmp(image + 0x2cd4, "\xe9\xf0\xcb\x01\x00", 5) != 0 ||
        memcmp(image + 0x1f8c9, "\x55\x8b\xec\x6a\xff\x68", 6) != 0)
        return false;
    // Check every site before creating any hook; addresses are relative to this executable.
    for (const auto& hook : hooks)
        if (memcmp(image + hook.rva, hook.signature, hook.signatureLength) != 0)
            return false;
    loadNativeString = reinterpret_cast<LoadNativeString>(image + 0xc5b02);
    playSelectionSound = reinterpret_cast<PlayNativeSound>(image + 0x1f8c9);
    size_t created = 0;
    for (const auto& hook : hooks)
    {
        if (MH_CreateHook(image + hook.rva, hook.detour, hook.original) != MH_OK)
            break;
        ++created;
    }
    const size_t hookCount = sizeof(hooks) / sizeof(hooks[0]);
    bool success = created == hookCount;
    if (success)
        for (const auto& hook : hooks)
            if (MH_QueueEnableHook(image + hook.rva) != MH_OK)
            {
                success = false;
                break;
            }
    if (success)
        success = MH_ApplyQueued() == MH_OK;
    if (!success)
        for (size_t i = 0; i < created; ++i)
        {
            MH_DisableHook(image + hooks[i].rva);
            MH_RemoveHook(image + hooks[i].rva);
        }
    return success;
}
}

bool Install()
{
    return InstallInImage(reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr)));
}

const Settings::Bytes& Properties()
{
    SyncCustomStocksToProperties();
    return secretProperties;
}

bool ExtendNetworkPacket(const void* packet, uint32_t length, NetworkPacket& extended)
{
    return ExtendWeaponPacket(packet, length, extended);
}

bool IsNetworkPacket(const void* packet, uint32_t length)
{
    return IsWeaponPacket(packet, length);
}

void ReceiveNetworkPacket(void* object, uint32_t sender, uint32_t host,
    const void* packet, uint32_t length, NetworkReceive receive)
{
    ReceiveWeaponNetworkPacket(object, sender, host, packet, length, receive);
}

void SetLanguage(const std::string& language)
{
    strings = MakeWeaponStrings(language);
    for (HWND window : editorWindows)
        if (auto editor = GetEditor(window))
        {
            const LRESULT selection = SendMessageW(editor->list, LB_GETCURSEL, 0, 0);
            const LRESULT top = SendMessageW(editor->list, LB_GETTOPINDEX, 0, 0);
            for (size_t i = 0; i < Weapons.size(); ++i)
            {
                const WPARAM index = NativeWeaponCount + i;
                SendMessageW(editor->list, LB_DELETESTRING, index, 0);
                SendMessageW(editor->list, LB_INSERTSTRING, index,
                    reinterpret_cast<LPARAM>(Weapons[i].name->c_str()));
            }
            SendMessageW(editor->list, LB_SETCURSEL, selection, 0);
            SendMessageW(editor->list, LB_SETTOPINDEX, top, 0);
            Refresh(*editor);
        }
}
}
