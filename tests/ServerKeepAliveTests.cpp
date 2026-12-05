#include "../fkSettings/ServerKeepAlive.cpp"
#include <array>
#include <cstdio>
#include <stdexcept>

namespace SK = ServerKeepAlive;
static void Check(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}

static int loginResult = 0, pollResult = 0, closeCalls = 0, destroyCalls = 0;
static int pollCalls = 0;
static bool dispatchTimerDuringWrite = false;
static std::vector<BYTE> wire;
static void* expectedArchive = reinterpret_cast<void*>(0x1234);
static int __fastcall LoginFixture(void*, void*, void* id, void* name, HANDLE event, void* data, uint32_t length, uint32_t flags)
{
    Check(id == reinterpret_cast<void*>(1) && name == reinterpret_cast<void*>(2) && event == reinterpret_cast<HANDLE>(3) &&
        data == reinterpret_cast<void*>(4) && length == 5 && flags == 6, "preserve all six native login arguments");
    return loginResult;
}
static int __fastcall PollFixture(void*, void*) { ++pollCalls; return pollResult; }
static void __fastcall CloseFixture(void* object, void*)
{
    Check(SK::connections.empty(), "forget connection before releasing native archives");
    Check(!SK::timer, "last disconnect cancels thread timer before archive release");
    ++closeCalls;
    *reinterpret_cast<void**>(static_cast<BYTE*>(object) + 0x2064) = nullptr;
}
static void __fastcall DestroyFixture(void*, void*)
{
    Check(SK::connections.empty(), "forget connection before native destructor");
    Check(!SK::timer, "last destructor cancels thread timer");
    ++destroyCalls;
}
static void __fastcall WriteFixture(void* archive, void*, const BYTE* bytes, uint32_t length)
{
    Check(archive == expectedArchive, "use current server archive");
    wire.insert(wire.end(), bytes, bytes + length);
    if (dispatchTimerDuringWrite)
    {
        dispatchTimerDuringWrite = false;
        const size_t size = wire.size();
        SK::Timer(nullptr, WM_TIMER, SK::timer, 0);
        Check(wire.size() == size, "timer dispatched inside CArchive write must not interleave another packet");
    }
}
static void __fastcall FlushFixture(void* archive, void*) { Check(archive == expectedArchive, "flush server frame"); }
static int __fastcall FailedSend(void*, void*, void*) { return -1; }

static void Patch(BYTE* address, BYTE value)
{
    DWORD old;
    Check(VirtualProtect(address, 1, PAGE_EXECUTE_READWRITE, &old) != FALSE, "protect signature fixture");
    *address = value;
    VirtualProtect(address, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), address, 1);
}

int main(int argc, char** argv)
{
    try
    {
        Check(argc == 2, "Usage: ServerKeepAliveTests.exe frontend.exe");
        const HANDLE file = CreateFileA(argv[1], GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        Check(file != INVALID_HANDLE_VALUE, "open frontend fixture");
        const HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY | SEC_IMAGE, 0, 0, nullptr);
        Check(mapping != nullptr, "map frontend without executing it");
        BYTE* image = static_cast<BYTE*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
        Check(image != nullptr, "view frontend image");
        Check(MH_Initialize() == MH_OK, "initialize hooks");
        Check(!SK::InstallInImage(nullptr), "reject absent frontend");
        for (size_t rva : { SK::LoginRva, SK::PollRva, SK::CloseRva, SK::DestroyRva, SK::SendRva, size_t(0x168a9), size_t(0x4f706), size_t(0xe4a73) })
        {
            const BYTE original = image[rva]; Patch(image + rva, original ^ 1);
            Check(!SK::InstallInImage(image), "reject changed signature before installing any hook");
            Patch(image + rva, original);
        }
        Check(SK::InstallInImage(image), "install real native login/poll/close/destructor hooks");
        SK::originalLogin = reinterpret_cast<SK::Login>(LoginFixture);
        SK::originalPoll = reinterpret_cast<SK::Poll>(PollFixture);
        SK::originalClose = reinterpret_cast<SK::Close>(CloseFixture);
        SK::originalDestroy = reinterpret_cast<SK::Close>(DestroyFixture);

        // Execute the real serializer, replacing only its archive writes and
        // flush. This proves the on-wire frame has no optional body or chat.
        Check(MH_CreateHook(image + 0xce5aa, reinterpret_cast<void*>(WriteFixture), nullptr) == MH_OK &&
            MH_CreateHook(image + 0xce63a, reinterpret_cast<void*>(FlushFixture), nullptr) == MH_OK,
            "isolate native archive I/O");
        Check(MH_EnableHook(image + 0xce5aa) == MH_OK && MH_EnableHook(image + 0xce63a) == MH_OK, "enable archive fixture");
        const auto login = reinterpret_cast<SK::Login>(image + SK::LoginRva);
        const auto poll = reinterpret_cast<SK::Poll>(image + SK::PollRva);
        const auto close = reinterpret_cast<SK::Close>(image + SK::CloseRva);
        const auto destroy = reinterpret_cast<SK::Close>(image + SK::DestroyRva);
        std::array<BYTE, 0x2090> object{};
        auto& state = *reinterpret_cast<uint32_t*>(object.data() + 0x2080);
        auto& archive = *reinterpret_cast<void**>(object.data() + 0x2064);
        auto& socketHandle = *reinterpret_cast<uint32_t*>(object.data() + 4);
        socketHandle = 7;
        state = 0x66; archive = expectedArchive;
        auto logIn = [&]() { return login(object.data(), reinterpret_cast<void*>(1), reinterpret_cast<void*>(2),
            reinterpret_cast<HANDLE>(3), reinterpret_cast<void*>(4), 5, 6); };
        Check(poll(object.data()) == 0 && wire.empty(), "never send before login");
        loginResult = 1;
        Check(logIn() == 1 && SK::connections.empty() && !SK::timer, "failed login never activates keepalive or timer");
        loginResult = 0;
        Check(logIn() == 0 && SK::connections.size() == 1 && SK::timer, "successful login activates keepalive and thread timer");
        Check(poll(object.data()) == 0 && wire.empty(), "no immediate packet after login");
        SK::connections[0].lastSent = 100;
        SK::KeepAlive(object.data(), 60099);
        Check(wire.empty(), "wait a full minute");
        SK::KeepAlive(object.data(), 60100);
        const BYTE expected[] = { 200, 0, 0, 0, 0, 0, 0, 0 };
        Check(wire.size() == sizeof(expected) && !memcmp(wire.data(), expected, sizeof(expected)), "actual native serializer emits exactly the eight-byte keepalive");
        SK::KeepAlive(object.data(), 60101);
        Check(wire.size() == 8, "rapid polling cannot flood server");
        for (DWORD minute = 2; minute <= 31; ++minute) SK::KeepAlive(object.data(), 100 + minute * 60000);
        Check(wire.size() == 31 * 8, "keep room alive beyond ten minutes without a fixed room lifetime");
        SK::connections[0].lastSent = 0xfffff000;
        const DWORD wrappedNow = static_cast<DWORD>((uint64_t(0xfffff000) + SK::Interval) & 0xffffffffULL);
        SK::KeepAlive(object.data(), wrappedNow);
        Check(wire.size() == 32 * 8, "interval survives GetTickCount wraparound");
        SK::connections[0].lastSent = GetTickCount() - SK::Interval;
        Check(poll(object.data()) == 0 && wire.size() == 33 * 8, "actual installed poll hook sends due keepalive and preserves result");
        SK::connections[0].lastSent = GetTickCount() - SK::Interval;
        SK::MaintainConnections();
        Check(wire.size() == 34 * 8, "engine wait callback keeps the server connection active without UI polling");

        // Reproduce a host dialog's modal loop: no room-browser polls occur.
        // Dispatch a real thread timer and verify it alone renews the socket.
        SK::connections[0].lastSent = GetTickCount() - SK::Interval;
        const int beforePolls = pollCalls;
        const DWORD waiting = GetTickCount();
        while (wire.size() == 34 * 8 && GetTickCount() - waiting < 3000)
        {
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_TIMER);
            MSG message;
            while (PeekMessageW(&message, nullptr, WM_TIMER, WM_TIMER, PM_REMOVE)) DispatchMessageW(&message);
        }
        Check(wire.size() == 35 * 8 && pollCalls == beforePolls,
            "modal host lobby sends keepalive with no native room polling");

        // MFC CSocket can pump messages while a native packet is being flushed.
        // Inject the timer between the real serializer's two header writes.
        SK::connections[0].lastSent = GetTickCount() - SK::Interval;
        dispatchTimerDuringWrite = true;
        alignas(uint32_t) BYTE nativePacket[0x78]{};
        const uint32_t listRooms = 200; memcpy(nativePacket + 8, &listRooms, 4);
        Check(reinterpret_cast<SK::Send>(image + SK::SendRva)(nativePacket, archive) == 0 &&
            !dispatchTimerDuringWrite && wire.size() == 36 * 8 && !SK::nativeDepth,
            "actual serializer guard preserves packet framing under reentrant timer dispatch");
        SK::Timer(nullptr, WM_TIMER, SK::timer, 0);
        Check(wire.size() == 37 * 8, "deferred keepalive runs after native serializer completes");
        close(object.data());
        Check(closeCalls == 1 && SK::connections.empty(), "explicit close cancels keepalive");
        wire.clear(); Check(poll(object.data()) == 0 && wire.empty(), "no sends after close");
        SK::MaintainConnections(); Check(wire.empty(), "engine wait callback cannot revive closed room");
        archive = expectedArchive; logIn(); destroy(object.data());
        Check(destroyCalls == 1 && SK::connections.empty(), "destruction cancels keepalive");
        logIn(); pollResult = -1;
        Check(poll(object.data()) == -1 && SK::connections.empty(), "receive failure cancels keepalive and preserves error");
        pollResult = 0; logIn(); state = 0x65;
        poll(object.data()); Check(SK::connections.empty(), "remote disconnect state cancels keepalive");
        state = 0x66; logIn(); archive = nullptr;
        poll(object.data()); Check(SK::connections.empty(), "missing archive cancels keepalive");
        archive = expectedArchive; logIn(); socketHandle = 0xffffffff;
        SK::MaintainConnections(); Check(SK::connections.empty(), "base MFC socket close cancels keepalive even before derived state changes");
        socketHandle = 7;
        archive = expectedArchive; logIn();
        const SK::Send nativeSend = SK::send;
        SK::send = reinterpret_cast<SK::Send>(FailedSend);
        SK::KeepAlive(object.data(), SK::connections[0].lastSent + SK::Interval);
        Check(state == 0x65 && SK::connections.empty(), "failed keepalive takes native disconnected path");
        SK::send = nativeSend;
        state = 0x66; logIn(); loginResult = 1;
        Check(logIn() == 1 && SK::connections.empty(), "failed re-login cannot inherit old authentication");
        Check(MH_Uninitialize() == MH_OK, "remove all hooks");
        Check(image[SK::LoginRva] == 0x55 && image[SK::PollRva] == 0x55, "restore native code");
        UnmapViewOfFile(image); CloseHandle(mapping); CloseHandle(file);
        puts("PASS: modal host timer without browser polling, reentrant serializer guard, native hooks, simulated 31-minute cadence, lifecycle and failures");
        return 0;
    }
    catch (const std::exception& error) { fprintf(stderr, "FAIL: %s\n", error.what()); return 1; }
}
