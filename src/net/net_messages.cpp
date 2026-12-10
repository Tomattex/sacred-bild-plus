#include "net/net_messages.h"
#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstring>
#include <iterator>

namespace
{
    // The dispatcher in cNet's pump reads each message's type at `mov ax, [eax+0Eh]; mov ebx, esi` (eax the message,
    // esi its first word: size in bits 0-21 with the header, sender in 27-31; ecx the header size).
    uintptr_t g_dispatchType = 0;   // ENG 007DCF75
    const Sig::Entry kSigs[] = {
        {"netDispatchType", "8B 44 24 2C 8B 30 8D 2C 01 66 8B 40 0E 8B DE 8B D0 81 E3 FF FF 3F 00", 9, Sig::Take::Match,
            &g_dispatchType},
    };
    uintptr_t g_dispatchBack = 0;

    NetMessages::Filter g_filters[4] = {};
    size_t g_filterCount = 0;
    int g_installed = 0;            // 0 not tried, 1 in, -1 failed

    void __cdecl onMessage(uint8_t* msg, uint32_t headerSize)
    {
        uint32_t word = 0;
        uint16_t type = 0;
        std::memcpy(&word, msg, 4);
        std::memcpy(&type, msg + 0xE, 2);
        bool keep = true;
        for (size_t i = 0; i < g_filterCount; ++i)
        {
            keep = g_filters[i](type, word >> 27, (word & 0x3FFFFF) - headerSize) && keep;
        }
        if (!keep)
        {
            const uint16_t none = 0;
            std::memcpy(msg + 0xE, &none, 2);
        }
    }

    __declspec(naked) void dispatchStub()
    {
        __asm {
            pushad
            push ecx
            push eax
            call onMessage
            add esp, 8
            popad
            mov ax, word ptr [eax + 0x0E]
            mov ebx, esi
            jmp dword ptr [g_dispatchBack]
        }
    }

    bool install()
    {
        if (Sig::resolve(kSigs) != 0 || !Patch::verify(g_dispatchType, {0x66, 0x8B, 0x40, 0x0E, 0x8B, 0xDE}))
        {
            return false;
        }
        g_dispatchBack = g_dispatchType + 6;
        uint8_t jmp[6] = {0xE9, 0, 0, 0, 0, 0x90};
        const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&dispatchStub) - (g_dispatchType + 5));
        std::memcpy(jmp + 1, &rel, sizeof(rel));
        return Patch::write(g_dispatchType, jmp, sizeof(jmp));
    }
}

bool NetMessages::add(Filter filter)
{
    if (g_installed == 0)
    {
        g_installed = install() ? 1 : -1;
        if (g_installed < 0)
        {
            LOG("Net messages: the pump's dispatch not found");
        }
    }
    if (g_installed < 0 || g_filterCount == std::size(g_filters))
    {
        return false;
    }
    g_filters[g_filterCount++] = filter;
    return true;
}
