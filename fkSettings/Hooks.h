//https://github.com/nizikawa-worms/wkJellyWorm/blob/master/src/Hooks.h
//Modified to support Windows XP
#pragma once
#include <cstddef>
#include <cstring>

typedef struct IUnknown IUnknown;
#include <Windows.h>
#include "include/MinHook.h"

namespace Hooks
{
	//static DWORD scanPattern(const char* name, const char* pattern, const char* mask, DWORD expected = 0);
    DWORD scanPattern2(const char* name, const char* pattern, DWORD expected = 0, HMODULE module = nullptr);

    // Validate the common frontend version and each feature's required image
    // extent before reading any of its code or data sites.
    inline const IMAGE_NT_HEADERS* FrontendHeaders(const BYTE* image, size_t requiredSize)
    {
        if (!image) return nullptr;
        const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 0x1000) return nullptr;
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(image + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
            nt->FileHeader.TimeDateStamp != 0x3587be19 || nt->OptionalHeader.SizeOfImage < requiredSize) return nullptr;
        return nt;
    }

    // A feature owns just the hooks it created. Roll those back on any early
    // return, including a partially applied queue, without disturbing earlier groups.
    template<size_t Count>
    class Batch
    {
        void* targets[Count]{};
        size_t created = 0;
    public:
        Batch() = default;
        Batch(const Batch&) = delete;
        Batch& operator=(const Batch&) = delete;

        ~Batch()
        {
            while (created)
            {
                void* target = targets[--created];
                MH_DisableHook(target);
                MH_RemoveHook(target);
            }
        }

        bool Add(void* target, void* detour, void** original)
        {
            if (created == Count || MH_CreateHook(target, detour, original) != MH_OK) return false;
            targets[created++] = target;
            return true;
        }

        bool AddApi(const wchar_t* module, const char* name, void* detour, void** original)
        {
            if (created == Count ||
                MH_CreateHookApiEx(module, name, detour, original, &targets[created]) != MH_OK) return false;
            ++created;
            return true;
        }

        bool Commit(bool (*finish)() = nullptr)
        {
            if (created != Count) return false;
            for (void* target : targets)
                if (MH_QueueEnableHook(target) != MH_OK) return false;
            if (MH_ApplyQueued() != MH_OK || (finish && !finish())) return false;
            created = 0;
            return true;
        }
    };

    struct Site
    {
        size_t rva;
        const void* signature;
        size_t length;
        void* detour;
        void** original;
    };

    template<size_t Count>
    bool Install(BYTE* image, const Site (&sites)[Count], bool (*finish)() = nullptr)
    {
        // Check every site before creating any hook; addresses are relative to this executable.
        for (const auto& site : sites)
            if (memcmp(image + site.rva, site.signature, site.length)) return false;
        Batch<Count> batch;
        for (const auto& site : sites)
            if (!batch.Add(image + site.rva, site.detour, site.original)) return false;
        return batch.Commit(finish);
    }
}
