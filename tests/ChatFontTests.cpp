#define NOMINMAX
typedef struct IUnknown IUnknown;
#include <windows.h>

struct DpiCase { int dpi, smallHeight, mediumHeight, largeHeight; };
static constexpr DpiCase baseSizes = { 96, 11, 12, 14 };
static DpiCase dpiCase = baseSizes;

static int TestGetDeviceCaps(HDC dc, int index)
{
    return index == LOGPIXELSX ? dpiCase.dpi : GetDeviceCaps(dc, index);
}

// Exercise actual font creation with simulated Windows DPI readings, leaving
// native dialog creation and font measurements on the real Windows APIs.
#define GetDeviceCaps TestGetDeviceCaps
#include "../fkSettings/ChatFont.cpp"
#undef GetDeviceCaps
#include <array>
#include <cstdio>
#include <stdexcept>

static void Check(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}

static void ConfigurationTests()
{
    wchar_t directory[MAX_PATH] = {}, path[MAX_PATH] = {};
    Check(GetTempPathW(MAX_PATH, directory) && GetTempFileNameW(directory, L"cff", 0, path), "create temporary INI");
    Check(ChatFont::ReadPixelHeight(path) == 0, "missing key keeps native font");
    struct Setting { const wchar_t* value; int height; };
    for (const auto setting : { Setting{ L"small", baseSizes.smallHeight }, { L"medium", baseSizes.mediumHeight },
        { L"large", baseSizes.largeHeight }, { L"SMALL", baseSizes.smallHeight }, { L" medium ", baseSizes.mediumHeight },
        { L"", 0 }, { L"default", 0 }, { L"huge", 0 }, { L"14", 0 }, { L"small-extra", 0 } })
    {
        Check(WritePrivateProfileStringW(L"Enhance", L"ChatFont", setting.value, path) != FALSE, "write INI setting");
        Check(ChatFont::ReadPixelHeight(path) == setting.height, "parse only supported ChatFont values");
    }
    Check(DeleteFileW(path) != FALSE, "remove temporary INI");
}

static INT_PTR CALLBACK DialogProc(HWND, UINT, WPARAM, LPARAM) { return FALSE; }

static void CheckFont(HWND control, int height)
{
    const int expected = height == baseSizes.smallHeight ? dpiCase.smallHeight :
        height == baseSizes.mediumHeight ? dpiCase.mediumHeight : dpiCase.largeHeight;
    const HFONT font = reinterpret_cast<HFONT>(SendMessageW(control, WM_GETFONT, 0, 0));
    LOGFONTW description = {}, systemUi = {};
    Check(ChatFont::ReadSystemUiFont(systemUi), "query OS UI font via SPI_GETNONCLIENTMETRICS");
    Check(GetObjectW(font, sizeof(description), &description) != 0 && description.lfHeight == -expected,
        "chat has requested DPI-scaled font height");
    Check(wcscmp(description.lfFaceName, systemUi.lfFaceName) == 0 && description.lfOutPrecision == OUT_TT_ONLY_PRECIS,
        "chat requests OS UI font as TrueType");
    HDC dc = GetDC(control);
    Check(dc != nullptr, "acquire control DC for font metrics");
    HGDIOBJ previous = SelectObject(dc, font);
    TEXTMETRICW metrics = {};
    const BOOL measured = GetTextMetricsW(dc, &metrics);
    SelectObject(dc, previous);
    ReleaseDC(control, dc);
    Check(measured != FALSE && (metrics.tmPitchAndFamily & TMPF_TRUETYPE) != 0, "resolved chat font is TrueType");
}

static void __fastcall NativeHistoryFixture(void* object, void*, int colour)
{
    const HWND window = *reinterpret_cast<HWND*>(static_cast<BYTE*>(object) + 0x1c);
    CheckFont(window, ChatFont::pixelHeight);
    RECT bounds = {}; GetClientRect(window, &bounds);
    const int rowHeight = static_cast<int>(SendMessageW(window, LB_GETITEMHEIGHT, 0, 0));
    Check(rowHeight > 0, "list box recalculates row height for font");
    *reinterpret_cast<int*>(static_cast<BYTE*>(object) + 0x48) = bounds.bottom / rowHeight + 1;
    Check(colour == 0 || colour == 1, "preserve public/private colour argument");
}

static void DialogTests(const char* path)
{
    const HMODULE resources = LoadLibraryExA(path, nullptr, LOAD_LIBRARY_AS_DATAFILE);
    Check(resources != nullptr, "load actual frontend dialog resources");
    const HWND parent = CreateWindowW(L"STATIC", L"Chat font fixture", WS_OVERLAPPEDWINDOW,
        0, 0, 900, 600, nullptr, nullptr, nullptr, nullptr);
    Check(parent != nullptr, "create fixture parent");
    const auto saved = ChatFont::originalHistoryInit;
    ChatFont::originalHistoryInit = reinterpret_cast<ChatFont::NativeHistoryInit>(NativeHistoryFixture);
    for (int height : { 0, baseSizes.smallHeight, baseSizes.mediumHeight, baseSizes.largeHeight })
        for (int id : { 198, 203, 205, 245, 246 })
            for (int round = 0; round < 2; ++round)
            {
                ChatFont::pixelHeight = height;
                const HWND dialog = CreateDialogParamW(resources, MAKEINTRESOURCEW(id), parent, DialogProc, 0);
                const HWND input = GetDlgItem(dialog, 1194), players = GetDlgItem(dialog, 1187);
                Check(dialog && input && players, "create actual room/lobby/results controls");
                const HFONT nativeInput = reinterpret_cast<HFONT>(SendMessageW(input, WM_GETFONT, 0, 0));
                const HFONT nativePlayers = reinterpret_cast<HFONT>(SendMessageW(players, WM_GETFONT, 0, 0));
                RECT originalBounds = {}; GetWindowRect(input, &originalBounds);
                ChatFont::ApplyDialog(dialog, id);
                if (!height)
                    Check(reinterpret_cast<HFONT>(SendMessageW(input, WM_GETFONT, 0, 0)) == nativeInput,
                        "disabled setting preserves native input font");
                else
                {
                    CheckFont(input, height);
                    const HFONT first = reinterpret_cast<HFONT>(SendMessageW(input, WM_GETFONT, 0, 0));
                    ChatFont::ApplyDialog(dialog, id);
                    Check(reinterpret_cast<HFONT>(SendMessageW(input, WM_GETFONT, 0, 0)) == first, "repeated attachment reuses font");
                    RECT bounds = {}, client = {}; GetWindowRect(input, &bounds); GetClientRect(input, &client);
                    Check(bounds.top == originalBounds.top && bounds.left == originalBounds.left &&
                        bounds.right == originalBounds.right, "input retains position and width");
                    HDC dc = GetDC(input); HGDIOBJ previous = SelectObject(dc, first);
                    TEXTMETRICW metrics = {}; GetTextMetricsW(dc, &metrics);
                    SelectObject(dc, previous); ReleaseDC(input, dc);
                    Check(client.bottom >= metrics.tmHeight + 2, "input has enough room for enlarged text");
                }
                Check(reinterpret_cast<HFONT>(SendMessageW(players, WM_GETFONT, 0, 0)) == nativePlayers,
                    "player list font stays native");
                for (int listId : { 1185, 1191 })
                {
                    const HWND history = GetDlgItem(dialog, listId);
                    Check(history != nullptr, "both public and private history exist");
                    const HFONT native = reinterpret_cast<HFONT>(SendMessageW(history, WM_GETFONT, 0, 0));
                    HFONT custom = nullptr;
                    if (height)
                    {
                        std::array<BYTE, 0x5c> object{};
                        memcpy(object.data() + 0x1c, &history, sizeof(history));
                        ChatFont::InitializeHistory(object.data(), nullptr, listId == 1191 ? 1 : 0);
                        CheckFont(history, height);
                        Check(*reinterpret_cast<int*>(object.data() + 0x48) > 0, "native scrolling capacity computed after resizing font");
                        custom = reinterpret_cast<HFONT>(SendMessageW(history, WM_GETFONT, 0, 0));
                    }
                    else ChatFont::ApplyControl(history, false);
                    for (int line = 0; line < 40; ++line)
                        SendMessageA(history, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Incoming chat message"));
                    SendMessageW(history, LB_SETTOPINDEX, 39, 0);
                    Check(SendMessageW(history, LB_GETCOUNT, 0, 0) == 40, "new messages append and history scrolls");
                    if (!height) Check(reinterpret_cast<HFONT>(SendMessageW(history, WM_GETFONT, 0, 0)) == native,
                        "disabled setting preserves history font");
                    DestroyWindow(history);
                    LOGFONTW description = {};
                    if (custom) Check(!GetObjectW(custom, sizeof(description), &description), "history destruction releases custom font");
                }
                const HFONT customInput = reinterpret_cast<HFONT>(SendMessageW(input, WM_GETFONT, 0, 0));
                DestroyWindow(dialog);
                LOGFONTW description = {};
                if (height) Check(!GetObjectW(customInput, sizeof(description), &description), "input destruction releases custom font");
            }
    // A reused edit ID on an unrelated dialog must not enable chat formatting.
    ChatFont::pixelHeight = baseSizes.largeHeight;
    HWND other = CreateWindowW(L"EDIT", L"Other", WS_CHILD, 0, 0, 100, 20, parent,
        reinterpret_cast<HMENU>(1194), nullptr, nullptr);
    ChatFont::ApplyDialog(parent, 131);
    DWORD_PTR data = 0;
    Check(!GetWindowSubclass(other, ChatFont::FontProc, 1, &data), "unrelated dialog remains untouched");
    DestroyWindow(parent); FreeLibrary(resources);
    ChatFont::originalHistoryInit = saved;
}

static void HookTests(const char* path)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    Check(file != INVALID_HANDLE_VALUE, "open frontend");
    HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY | SEC_IMAGE, 0, 0, nullptr);
    Check(mapping != nullptr, "map frontend privately");
    BYTE* image = static_cast<BYTE*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
    Check(image != nullptr, "view frontend");
    std::array<BYTE, 16> original{};
    memcpy(original.data(), image + ChatFont::HistoryInitRva, original.size());
    Check(MH_Initialize() == MH_OK, "initialize MinHook");
    DWORD previous, ignored;
    Check(VirtualProtect(image + 0x50d7f, 1, PAGE_EXECUTE_READWRITE, &previous) != FALSE, "make signature writable");
    const BYTE saved = image[0x50d7f]; image[0x50d7f] ^= 1;
    Check(!ChatFont::InstallInImage(image), "reject unsupported chat capacity signature");
    Check(!memcmp(original.data(), image + ChatFont::HistoryInitRva, original.size()), "rejection leaves code unchanged");
    image[0x50d7f] = saved; VirtualProtect(image + 0x50d7f, 1, previous, &ignored);
    Check(ChatFont::InstallInImage(image), "install shared history hook");
    Check(image[ChatFont::HistoryInitRva] == 0xe9, "history initializer detoured");
    ChatFont::originalHistoryInit = reinterpret_cast<ChatFont::NativeHistoryInit>(NativeHistoryFixture);
    HWND history = CreateWindowW(L"LISTBOX", L"", WS_POPUP | LBS_NOINTEGRALHEIGHT, 0, 0, 300, 180,
        nullptr, nullptr, nullptr, nullptr);
    Check(history != nullptr, "create hook fixture history");
    std::array<BYTE, 0x5c> object{}; memcpy(object.data() + 0x1c, &history, sizeof(history));
    ChatFont::pixelHeight = baseSizes.largeHeight;
    reinterpret_cast<ChatFont::NativeHistoryInit>(image + ChatFont::HistoryInitRva)(object.data(), 1);
    CheckFont(history, baseSizes.largeHeight);
    DestroyWindow(history);
    Check(MH_Uninitialize() == MH_OK, "remove history hook");
    Check(!memcmp(original.data(), image + ChatFont::HistoryInitRva, original.size()), "cleanup restores native initializer");
    UnmapViewOfFile(image); CloseHandle(mapping); CloseHandle(file);
}

int main(int argc, char** argv)
{
    try
    {
        Check(argc == 2, "Usage: ChatFontTests.exe frontend.exe");
        ConfigurationTests();
        for (const auto scenario : { baseSizes, { 108, 12, 14, 16 },
            { 120, 14, 15, 18 }, { 144, 17, 18, 21 }, { 168, 19, 21, 25 }, { 192, 22, 24, 28 } })
        {
            dpiCase = scenario;
            DialogTests(argv[1]);
        }
        HookTests(argv[1]);
        puts("PASS: ChatFont INI values, 100-200% DPI scaling and rounding, actual online dialogs, history initialization/scrolling, input height, font cleanup and hook validation");
        return 0;
    }
    catch (const std::exception& error) { fprintf(stderr, "FAIL: %s\n", error.what()); return 1; }
}
