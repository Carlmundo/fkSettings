#define NOMINMAX
typedef struct IUnknown IUnknown;
#include <windows.h>
#include <commctrl.h>
#include <mmsystem.h>
#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <stdexcept>
#include <string>

static void Check(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}

static int dpi = 144, launches = 0, acquired = 0, released = 0;
static bool settingsPresent = true, samplePresent = true;
static std::wstring sample;
static int TestCaps(HDC dc, int index) { return index == LOGPIXELSX ? dpi : GetDeviceCaps(dc, index); }
static HDC Acquire(HWND control) { ++acquired; return GetDC(control); }
static int Release(HWND control, HDC dc) { ++released; return ReleaseDC(control, dc); }
static DWORD Attributes(LPCWSTR name)
{
    const bool exists = !wcscmp(name, L"settings.exe") ? settingsPresent : samplePresent;
    return exists ? FILE_ATTRIBUTE_NORMAL : INVALID_FILE_ATTRIBUTES;
}
static BOOL Launch(LPCWSTR name, LPWSTR, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL,
    DWORD, LPVOID, LPCWSTR, LPSTARTUPINFOW, LPPROCESS_INFORMATION)
{
    if (!wcscmp(name, L"settings.exe")) ++launches;
    return FALSE; // No process or handles on the failure path.
}
static BOOL PlaySample(LPCWSTR path, HMODULE, DWORD) { sample = path; return TRUE; }

// Exercise the real controls and hooks without opening settings.exe or playing sound.
#define GetDeviceCaps TestCaps
#include "../fkSettings/DpiScale.h"
#include "../fkSettings/Statistics.cpp"
#define GetDC Acquire
#define ReleaseDC Release
#define GetFileAttributesW Attributes
#define CreateProcessW Launch
#include "../fkSettings/VideoOptions.cpp"
#undef CreateProcessW
#undef ReleaseDC
#undef GetDC
#define PlaySoundW PlaySample
#include "../fkSettings/SpeechPreview.cpp"
#undef PlaySoundW
#undef GetFileAttributesW
#include "../fkSettings/FrontendDialogs.cpp"
#undef GetDeviceCaps

namespace FD = FrontendDialogs;
static HMODULE resources;
static HWND nested;
static int forwarded = 0;

static HWND CreatePage(int id, HWND parent, int nestedId = 0);
static INT_PTR CALLBACK PageProc(HWND page, UINT message, WPARAM, LPARAM param)
{
    if (message == WM_INITDIALOG && GetDlgItem(page, 1216) && GetDlgItem(page, 1248))
        SetWindowTextW(page, L"Worms2");
    if (message == WM_INITDIALOG && param) nested = CreatePage(static_cast<int>(param), page);
    if (message == WM_COMMAND) { ++forwarded; return TRUE; }
    return FALSE;
}

static HWND CreatePage(int id, HWND parent, int nestedId)
{
    const HRSRC resource = FindResourceA(resources, MAKEINTRESOURCEA(id), MAKEINTRESOURCEA(5));
    const auto layout = static_cast<LPCDLGTEMPLATEA>(LockResource(LoadResource(resources, resource)));
    return layout ? CreateDialogIndirectParamA(resources, layout, parent, PageProc, nestedId) : nullptr;
}

// Exercise the native room tree in a private image without starting the game.
// Supply the two missing SendMessage imports and rebase the CRT format strings.
static BYTE* roomImage;
static int __cdecl FormatRoom(char* output, DWORD format, ...)
{
    va_list args;
    va_start(args, format);
    const int length = vsprintf_s(output, 40, reinterpret_cast<char*>(roomImage + (format - 0x400000)), args);
    va_end(args);
    return length;
}

static void RoomLabelTests(HWND parent, const char* path)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    Check(file != INVALID_HANDLE_VALUE, "open frontend image");
    HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY | SEC_IMAGE, 0, 0, nullptr);
    Check(mapping != nullptr, "map frontend image");
    roomImage = static_cast<BYTE*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
    Check(Hooks::FrontendHeaders(roomImage, 0x118f90) != nullptr, "supported frontend image");
    auto patch = [](BYTE* address, const auto& value) {
        DWORD previous, ignored;
        Check(VirtualProtect(address, sizeof(value), PAGE_EXECUTE_READWRITE, &previous) != FALSE, "prepare fixture");
        memcpy(address, &value, sizeof(value));
        FlushInstructionCache(GetCurrentProcess(), address, sizeof(value));
        VirtualProtect(address, sizeof(value), previous, &ignored);
    };
    const BYTE last = roomImage[0x700b8];
    patch(roomImage + 0x700b8, BYTE(0x90));
    Check(!FD::HideRoomCounts(roomImage) && roomImage[0x6c1d2] == 0x75, "reject a partial room patch");
    patch(roomImage + 0x700b8, last);
    Check(FD::HideRoomCounts(roomImage), "hide room counts");
    Check(roomImage[0x700b8] == 0xeb && roomImage[0x700b9] == 0x47, "keep the full name on entry");
    static auto send = SendMessageA;
    patch(roomImage + 0x94ab7, &send);
    patch(roomImage + 0x94a63, &send);
    auto format = roomImage + 0x96600;
    Check(MH_CreateHook(format, reinterpret_cast<void*>(FormatRoom), nullptr) == MH_OK &&
        MH_EnableHook(format) == MH_OK, "supply mapped format routine");

    HWND page = CreatePage(223, parent);
    HWND tree = GetDlgItem(page, 1244);
    Check(page && tree, "create real room directory");
    alignas(DWORD) BYTE dialog[0x570]{};
    BYTE* object = dialog + 0x33c;
    memcpy(object + 0x1c, &tree, sizeof(tree));
    object[0x3c] = 1; // Show flag icons.
    using Add = int (__thiscall*)(void*, DWORD, const char*, const BYTE*, DWORD);
    using Notify = void (__thiscall*)(void*, const DWORD*);
    const auto add = reinterpret_cast<Add>(roomImage + 0x6c085);
    const auto notify = reinterpret_cast<Notify>(roomImage + 0x6f861);
    BYTE tag[50] = { 0x17, 0x17, 0x17, 0x17, 1, 1, 1, 2, 1, 49, 49, 1, 1, 1 };
    auto checkRow = [&](const char* name, DWORD group) {
        TreeView_DeleteAllItems(tree);
        Check(!add(object, group, name, tag, 10), "insert native row");
        char text[64]{};
        TVITEMA item{};
        item.mask = TVIF_TEXT | TVIF_IMAGE | TVIF_PARAM;
        item.hItem = TreeView_GetRoot(tree);
        item.pszText = text;
        item.cchTextMax = sizeof(text);
        auto verify = [&]() {
            Check(SendMessageA(tree, TVM_GETITEMA, 0, reinterpret_cast<LPARAM>(&item)) &&
                !strcmp(text, name) && item.lParam == 10 && (group || item.iImage == 43), "keep name, ID and flag");
        };
        verify();
        if (group) return;
        for (DWORD type : { 33u, 7u, 7u, 33u })
        {
            const DWORD event[] = { type, 10, 11 };
            notify(dialog, event);
            verify();
        }
    };
    checkRow("Lobby", 0);
    tag[13] = 5;
    checkRow("League [UK]", 0);
    checkRow("League [ 3 ]", 0);
    tag[11] = 4;
    object[0x40] = 10;
    checkRow("Game [ 3 ]", 10);
    DestroyWindow(page);
    Check(MH_RemoveHook(format) == MH_OK, "release format fixture");
    UnmapViewOfFile(roomImage);
    roomImage = nullptr;
    CloseHandle(mapping);
    CloseHandle(file);
}

static DWORD WINAPI LookupOnWorker(void*)
{
    return FindResourceA(resources, MAKEINTRESOURCEA(131), MAKEINTRESOURCEA(5)) ? 1 : 0;
}

static void LookupTests(HWND parent)
{
    const HRSRC resource = FindResourceA(resources, MAKEINTRESOURCEA(195), MAKEINTRESOURCEA(5));
    const auto layout = static_cast<LPCDLGTEMPLATEA>(LockResource(LoadResource(resources, resource)));
    Check(layout != nullptr, "load video dialog template");
    HANDLE worker = CreateThread(nullptr, 0, LookupOnWorker, nullptr, 0, nullptr);
    DWORD result = 0;
    Check(worker && WaitForSingleObject(worker, 5000) == WAIT_OBJECT_0 && GetExitCodeThread(worker, &result) && result,
        "look up the team editor on a different thread");
    CloseHandle(worker);
    HWND video = CreateDialogIndirectParamA(resources, layout, parent, PageProc, 0);
    Check(video && GetDlgItem(video, VideoOptions::ButtonId), "worker lookup preserves the main thread's pending dialog");
    DestroyWindow(video);
    video = CreateDialogIndirectParamA(resources, layout, parent, PageProc, 0);
    Check(video && !GetDlgItem(video, VideoOptions::ButtonId), "a resource lookup is consumed exactly once");
    DestroyWindow(video);
    FindResourceA(resources, MAKEINTRESOURCEA(195), MAKEINTRESOURCEA(5));
    Check(!FindResourceA(resources, MAKEINTRESOURCEA(65535), MAKEINTRESOURCEA(5)), "lookup fails on missing resource");
    video = CreateDialogIndirectParamA(resources, layout, parent, PageProc, 0);
    Check(video && !GetDlgItem(video, VideoOptions::ButtonId), "a failed lookup clears the pending dialog ID");
    DestroyWindow(video);
}

static void DialogTests(HWND parent)
{
    VideoOptions::SetLanguage("\xEF\xBB\xBF" "fr\r\n");
    HWND video = CreatePage(195, parent, 131);
    Check(video && nested, "create real Video Options with nested Team Editor");
    HWND button = GetDlgItem(video, VideoOptions::ButtonId);
    HWND play = GetDlgItem(nested, SpeechPreview::PlayButtonId);
    Check(button && play && !GetDlgItem(nested, VideoOptions::ButtonId) && !GetDlgItem(video, SpeechPreview::PlayButtonId),
        "nested dialog creation preserves each resource ID");
    wchar_t label[128]{};
    GetWindowTextW(button, label, _countof(label));
    Check(!wcscmp(label, L"Options avanc\u00e9es") && !(GetWindowLongW(button, GWL_STYLE) & BS_LEFT),
        "French advanced label handles BOM and CRLF");
    Check(acquired == 1 && released == 1, "video label measurement releases its DC");
    VideoOptions::Attach(video);
    Check(GetDlgItem(video, VideoOptions::ButtonId) == button && acquired == 1, "repeated attachment is harmless");
    const HWND checkbox = GetDlgItem(video, 2002);
    const int before = forwarded;
    SendMessageW(video, WM_COMMAND, MAKEWPARAM(2002, BN_CLICKED), reinterpret_cast<LPARAM>(checkbox));
    SendMessageW(video, WM_COMMAND, MAKEWPARAM(VideoOptions::ButtonId, BN_CLICKED), reinterpret_cast<LPARAM>(checkbox));
    SendMessageW(video, WM_COMMAND, MAKEWPARAM(VideoOptions::ButtonId, BN_SETFOCUS), reinterpret_cast<LPARAM>(button));
    SendMessageW(video, WM_COMMAND, MAKEWPARAM(VideoOptions::ButtonId, BN_CLICKED), 0);
    Check(forwarded == before + 4 && !launches, "unrelated clicks, notifications and menu commands reach the frontend");
    SendMessageW(button, BM_CLICK, 0, 0);
    Check(launches == 1 && forwarded == before + 4, "only the real advanced button click is consumed");
    settingsPresent = false;
    SendMessageW(button, BM_CLICK, 0, 0);
    Check(launches == 1, "skip launch if settings.exe was removed while the dialog was open");
    settingsPresent = true;

    const HWND combo = GetDlgItem(nested, SpeechPreview::SpeechComboId);
    SendMessageW(play, BM_CLICK, 0, 0);
    Check(sample.empty(), "no preview without a selected bank");
    const auto index = SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"French"));
    SendMessageW(combo, CB_SETCURSEL, index, 0);
    samplePresent = false;
    SendMessageW(play, BM_CLICK, 0, 0);
    Check(sample.empty(), "ignore missing samples");
    samplePresent = true;
    SendMessageW(play, BM_CLICK, 0, 0);
    Check(sample.find(L"\\Data\\Wav\\Speech\\French\\") != std::wstring::npos, "play uses this editor's selected bank");
    Check(SpeechPreview::SpeechPath(L"Default", L"default", L"hello.wav").find(L"\\Speech\\hello.wav") != std::wstring::npos,
        "the default bank has no extra subdirectory");
    DestroyWindow(video);

    VideoOptions::SetLanguage(" \tru\n");
    video = CreatePage(195, parent);
    button = GetDlgItem(video, VideoOptions::ButtonId);
    Check(button && (GetWindowLongW(button, GWL_STYLE) & BS_LEFT), "Russian label uses left alignment");
    DestroyWindow(video);
    VideoOptions::SetLanguage("unknown");
    video = CreatePage(195, parent);
    button = GetDlgItem(video, VideoOptions::ButtonId);
    Check(button && GetWindowTextW(button, label, _countof(label)) && !wcscmp(label, L"Advanced options") &&
        !(GetWindowLongW(button, GWL_STYLE) & BS_LEFT),
        "unknown language resets text and alignment");
    DestroyWindow(video);
    settingsPresent = false;
    video = CreatePage(195, parent);
    Check(video && !GetDlgItem(video, VideoOptions::ButtonId), "missing settings.exe leaves video options unchanged");
    DestroyWindow(video);
    settingsPresent = true;
    FD::Apply(parent, 195);
    FD::Apply(parent, 131);
    Check(!GetDlgItem(parent, VideoOptions::ButtonId) && !GetDlgItem(parent, SpeechPreview::PlayButtonId),
        "missing native controls skip the corresponding addition");
    Check(acquired == released, "no device contexts left after opening and closing dialogs");
}

static int Height(HWND dialog, int control)
{
    RECT bounds{};
    Check(dialog && GetWindowRect(GetDlgItem(dialog, control), &bounds), "read native control dimensions");
    return bounds.bottom - bounds.top;
}

static void ScalingTests(HWND parent)
{
    dpi = 96;
    HWND menu = CreatePage(102, parent);
    const int hintHeight = Height(menu, 1003);
    DestroyWindow(menu);
    HWND stats = CreatePage(292, parent);
    const int buttonHeight = Height(stats, 1003);
    DestroyWindow(stats);
    HWND music = CreatePage(208, parent);
    const LRESULT row = SendDlgItemMessageW(music, 2092, LB_GETITEMHEIGHT, 0, 0);
    Check(row > 0, "read native track row height");
    DestroyWindow(music);

    dpi = 192;
    stats = CreatePage(292, parent);
    Check(Height(stats, 1003) == buttonHeight, "statistics button sharing the hint ID retains its height");
    DestroyWindow(stats);
    for (int i = 0; i < 2; ++i)
    {
        menu = CreatePage(102, parent, 292);
        Check(Height(menu, 1003) == hintHeight + 4 && Height(nested, 1003) == buttonHeight,
            "only the main menu hint grows at 200 percent, including when reopened");
        Check(Height(menu, 1248) > 0, "scaled exit control has visible height");
        DestroyWindow(menu);
    }
    for (int scale : { 144, 192 })
    {
        dpi = scale;
        music = CreatePage(208, parent, 131);
        Check(music && nested && SendDlgItemMessageW(music, 2092, LB_GETITEMHEIGHT, 0, 0) ==
            static_cast<int>(std::round(row * dpi / 96.0)), "scale music rows after nested initialization");
        DestroyWindow(music);
    }
}

static int drawnX, drawnY, drawnCount, draws;
static LPCSTR drawnText;
static BOOL WINAPI CaptureText(HDC, int x, int y, LPCSTR text, int count)
{
    ++draws;
    drawnX = x; drawnY = y; drawnText = text; drawnCount = count;
    SetLastError(ERROR_INVALID_HANDLE);
    return FALSE;
}

static void CheckText(HDC dc, int x, int y)
{
    const char text[] = { 'A', '&', 'B' };
    const int previous = draws;
    Check(!TextOutA(dc, 12, 20, text, sizeof(text)) && GetLastError() == ERROR_INVALID_HANDLE,
        "preserve native TextOutA error and result");
    Check(draws == previous + 1 && drawnX == x && drawnY == y && drawnText == text && drawnCount == sizeof(text),
        "forward the original counted text, scaling only statistics coordinates");
}

static void StatisticsTests(HWND parent)
{
    const auto original = FD::originalTextOut;
    HDC memory = CreateCompatibleDC(nullptr);
    HDC ordinary = GetDC(parent);
    Check(memory && ordinary, "create off-screen and ordinary drawing contexts");
    FD::originalTextOut = CaptureText;
    CheckText(memory, 12, 20);
    CheckText(ordinary, 12, 20);
    FD::originalTextOut = original;
    HWND stats = CreatePage(292, parent, 195);
    Check(stats && nested, "create statistics with a nested video resource lookup");
    HDC dc = GetDC(stats);
    Check(dc && WindowFromDC(dc) == stats, "get the statistics dialog DC");
    FD::originalTextOut = CaptureText;
    for (int scale : { 96, 144, 192 })
    {
        dpi = scale;
        CheckText(dc, 12 * dpi / 96, 20 * dpi / 96);
        CheckText(ordinary, 12, 20);
        CheckText(memory, 12, 20);
    }
    FD::originalTextOut = original;
    ReleaseDC(stats, dc);
    DestroyWindow(stats);
    ReleaseDC(parent, ordinary);
    DeleteDC(memory);
}

int main(int argc, char** argv)
{
    try
    {
        Check(argc == 2, "Usage: FrontendDialogsTests.exe frontend.exe");
        resources = LoadLibraryExA(argv[1], nullptr, LOAD_LIBRARY_AS_DATAFILE);
        Check(resources != nullptr, "load frontend dialog resources without executing the game");
        INITCOMMONCONTROLSEX controls{ sizeof(controls), ICC_WIN95_CLASSES };
        InitCommonControlsEx(&controls);
        HWND parent = CreateWindowW(L"STATIC", L"Dialog fixture", WS_OVERLAPPEDWINDOW, 0, 0, 900, 600,
            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        Check(parent != nullptr, "create fixture parent");
        TabOrder::Batch order;
        void* existing = nullptr;
        Check(MH_Initialize() == MH_OK && MH_CreateHookApiEx(L"gdi32", "TextOutA",
            reinterpret_cast<void*>(CaptureText), nullptr, &existing) == MH_OK, "reserve the last hook target");
        Check(!FD::Install(order) && MH_RemoveHook(existing) == MH_OK, "a failed install leaves existing hooks alone");
        Check(FD::Install(order), "retry the whole group after a partial install");
        Check(!FD::Install(order), "a second install leaves the active group intact");
        DialogTests(parent);
        LookupTests(parent);
        ScalingTests(parent);
        StatisticsTests(parent);
        RoomLabelTests(parent, argv[1]);
        Check(acquired == released, "all video dialog measurements released their DC");
        DestroyWindow(parent);
        Check(MH_Uninitialize() == MH_OK, "restore native dialog and text APIs");
        FD::Shutdown();
        FreeLibrary(resources);
        puts("PASS: room labels, nested and cross-thread dialog lookups, hook rollback, menu and music scaling, localized video options, command forwarding, soundbank selection, DC cleanup and statistics text");
        return 0;
    }
    catch (const std::exception& error)
    {
        fprintf(stderr, "FAIL: %s\n", error.what());
        return 1;
    }
}
