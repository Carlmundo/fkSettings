#define NOMINMAX
typedef struct IUnknown IUnknown;
#include <Windows.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>
#include "include/MinHook.h"
#include "ServerKeepAlive.h"

namespace ServerKeepAlive
{
namespace
{
    constexpr size_t LoginRva = 0x15677;
    constexpr size_t PollRva = 0x1687d;
    constexpr size_t CloseRva = 0x178da;
    constexpr size_t DestroyRva = 0x14f3a;
    constexpr size_t SendRva = 0x4f6d0;
    constexpr DWORD Interval = 60000;

    // The server login implements the native CreatePlayer argument layout.
    using Login = int (__thiscall*)(void*, void*, void*, HANDLE, void*, uint32_t, uint32_t);
    using Poll = int (__thiscall*)(void*);
    using Close = void (__thiscall*)(void*);
    using Send = int (__thiscall*)(void*, void*);
    Login originalLogin = nullptr;
    Poll originalPoll = nullptr;
    Close originalClose = nullptr, originalDestroy = nullptr;
    Send send = nullptr;
    UINT_PTR timer = 0;
    unsigned nativeDepth = 0;

    struct NativeCall
    {
        NativeCall() { ++nativeDepth; }
        ~NativeCall() { --nativeDepth; }
    };

    void CALLBACK Timer(HWND, UINT, UINT_PTR, DWORD)
    {
        MaintainConnections();
    }

    struct Connection { void* object; DWORD lastSent; };
    // These native CSocket methods, the thread timer and the engine wait
    // callback all run on the frontend thread. A modal host lobby stops the
    // room browser's polling timer, so Poll alone cannot schedule keepalives.
    std::vector<Connection> connections;

    void Forget(void* object)
    {
        connections.erase(std::remove_if(connections.begin(), connections.end(),
            [object](const Connection& entry) { return entry.object == object; }), connections.end());
        if (connections.empty() && timer)
        {
            KillTimer(nullptr, timer);
            timer = 0;
        }
    }

    int __fastcall LogIn(void* object, void*, void* playerId, void* name, HANDLE event,
        void* data, uint32_t length, uint32_t flags)
    {
        NativeCall call;
        Forget(object);
        const int result = originalLogin(object, playerId, name, event, data, length, flags);
        if (result == 0)
        {
            connections.push_back({ object, GetTickCount() });
            // A thread timer continues through the host dialog's modal loop.
            // CSocket's own blocking message pump may dispatch it too; the
            // native-call guards below prevent reentrant archive I/O there.
            if (!timer) timer = SetTimer(nullptr, 0, 1000, Timer);
            if (!timer) OutputDebugStringA("fkSettings: Could not create room-server keepalive timer.\n");
        }
        return result;
    }

    int __fastcall Serialize(void* packet, void*, void* archive)
    {
        NativeCall call;
        return send(packet, archive);
    }

    void KeepAlive(void* object, DWORD now)
    {
        if (nativeDepth) return;
        const auto entry = std::find_if(connections.begin(), connections.end(),
            [object](const Connection& value) { return value.object == object; });
        if (entry == connections.end()) return;
        BYTE* socket = static_cast<BYTE*>(object);
        auto& state = *reinterpret_cast<uint32_t*>(socket + 0x2080);
        void* archive = *reinterpret_cast<void**>(socket + 0x2064);
        // MFC's base Close also invalidates m_hSocket at +4. A local close
        // need not invoke the derived OnClose that changes state at +0x2080.
        const uint32_t handle = *reinterpret_cast<uint32_t*>(socket + 4);
        if (state != 0x66 || !archive || handle == 0xffffffff) { Forget(object); return; }
        if (now - entry->lastSent < Interval) return;
        entry->lastSent = now;

        // Native packet object: code at +8, optional-field mask at +0xc.
        // A ListRooms (200) header with no optional fields is a complete,
        // eight-byte protocol frame. The room server reads it (renewing its
        // inactivity timeout), but ignores the query without Value4 == 0.
        // There is no list response to mix with a real enumeration, and no
        // visible chat, room creation, or repeated join notification.
        alignas(uint32_t) BYTE packet[0x78]{};
        const uint32_t code = 200;
        memcpy(packet + 8, &code, sizeof(code));
        if (Serialize(packet, nullptr, archive) == -1)
        {
            // Same failure state as the native Send wrapper at RVA 0x16837.
            state = 0x65;
            Forget(object);
        }
    }

    int __fastcall Receive(void* object, void*)
    {
        int result;
        {
            NativeCall call;
            result = originalPoll(object);
        }
        if (result == -1) Forget(object);
        else KeepAlive(object, GetTickCount());
        return result;
    }

    void __fastcall Disconnect(void* object, void*)
    {
        NativeCall call;
        Forget(object);
        originalClose(object);
    }

    void __fastcall Destroy(void* object, void*)
    {
        NativeCall call;
        Forget(object);
        originalDestroy(object);
    }

    bool InstallInImage(BYTE* image)
    {
        if (!image) return false;
        const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(image + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
            nt->FileHeader.TimeDateStamp != 0x3587be19 || nt->OptionalHeader.SizeOfImage < 0xe4a94)
            return false;

        struct Hook { size_t rva; const char* signature; size_t length; void* detour; void** original; };
        // Check only the non-relocatable prologue bytes of SEH functions.
        const Hook hooks[] = {
            { LoginRva, "\x55\x8b\xec\x83\xec\x24\x89\x4d\xe0", 9,
                reinterpret_cast<void*>(LogIn), reinterpret_cast<void**>(&originalLogin) },
            { PollRva, "\x55\x8b\xec\x6a\xff\x68", 6,
                reinterpret_cast<void*>(Receive), reinterpret_cast<void**>(&originalPoll) },
            { CloseRva, "\x55\x8b\xec\x83\xec\x38\x89\x4d\xd8", 9,
                reinterpret_cast<void*>(Disconnect), reinterpret_cast<void**>(&originalClose) },
            { DestroyRva, "\x55\x8b\xec\x6a\xff\x68", 6,
                reinterpret_cast<void*>(Destroy), reinterpret_cast<void**>(&originalDestroy) },
            { SendRva, "\x55\x8b\xec\x6a\xff\x68", 6,
                reinterpret_cast<void*>(Serialize), reinterpret_cast<void**>(&send) }
        };
        for (const auto& hook : hooks)
            if (memcmp(image + hook.rva, hook.signature, hook.length)) return false;
        if (memcmp(image + SendRva, "\x55\x8b\xec\x6a\xff\x68", 6) ||
            memcmp(image + 0x168a9, "\x8b\x45\xd8\x83\xb8\x80\x20\x00\x00\x65", 10) ||
            memcmp(image + 0x4f706, "\x6a\x04\x8b\x45\x80\x83\xc0\x08\x50", 9) ||
            memcmp(image + 0xe4a73, "\x83\x7e\x04\xff", 4)) return false;

        size_t created = 0;
        for (const auto& hook : hooks)
        {
            if (MH_CreateHook(image + hook.rva, hook.detour, hook.original) != MH_OK) break;
            ++created;
        }
        bool success = created == sizeof(hooks) / sizeof(hooks[0]);
        for (const auto& hook : hooks)
            if (success) success = MH_QueueEnableHook(image + hook.rva) == MH_OK;
        if (success) success = MH_ApplyQueued() == MH_OK;
        if (!success)
        {
            for (size_t i = 0; i < created; ++i)
            {
                MH_DisableHook(image + hooks[i].rva);
                MH_RemoveHook(image + hooks[i].rva);
            }
            return false;
        }
        if (timer) KillTimer(nullptr, timer);
        timer = 0;
        connections.clear();
        return true;
    }
}

bool Install()
{
    return InstallInImage(reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr)));
}

void MaintainConnections()
{
    if (nativeDepth) return;
    // A failed send removes its connection. Snapshot object identities rather
    // than keeping iterators into the live collection across native sends.
    const auto active = connections;
    const DWORD now = GetTickCount();
    for (const auto& entry : active) KeepAlive(entry.object, now);
}
}
