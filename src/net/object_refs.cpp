#include "net/object_refs.h"
#include "game/sacred_addr.h"
#include "sacred/net.h"
#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstring>

namespace
{
    // The allocation's request (ENG 005FB03B): `cmp eax, 1F4h; jae; call netPlayers; mov cl, [eax+4]; test cl, cl;
    // jnz; push 3E8h; mov ecx, esi; call requestRefs`. The pump waits below 500 (007DC413), which stays.
    constexpr uint32_t kGameLimit = 500, kRequestBelow = 2000;
    uintptr_t g_requestLimit = 0;
    const Sig::Entry kSigs[] = {
        {"objectRefRequestLimit", "3D F4 01 00 00 73 ?? E8 ?? ?? ?? ?? 8A 48 04 84 C9 75 ?? 68 E8 03 00 00 8B CE E8", 1,
            Sig::Take::Match, &g_requestLimit},
    };

    using PumpFn = void(__fastcall*)(Sacred::cNetPlayers* self, void* edx);
    PumpFn g_pump = nullptr;
    uint32_t g_requests = 0;

    // Called only while the allocation has no free ref.
    void __fastcall waitForRefs(Sacred::cNetPlayers* self, void* edx)
    {
        if (!self->refsRequested)
        {
            // The last reply held no usable ref. Logged for the first and then every 10th request.
            if (g_requests++ % 10 == 0)
            {
                LOG("Object refs: none free after the server's last reply, asking again (request {})", g_requests);
            }
            Sacred::Addr::cObjectManager_requestRefs(*Sacred::Addr::g_pObjectManager, 1000);
        }
        self->awaitingRefs = 1;     // the reply clears both flags
        g_pump(self, edx);
    }
}

void ObjectRefs::install()
{
    if (Sig::resolve(kSigs) == 0 && Patch::imm32(g_requestLimit, kGameLimit, kRequestBelow))
    {
        LOG("Object refs: asked for at {} free (the game asked at {}, when the frame already waits for them)",
            kRequestBelow, kGameLimit);
    }
    const uintptr_t site = Sacred::Addr::objectRefWaitPumpCall;
    if (!site || !Sacred::Addr::cObjectManager_requestRefs || !Patch::verify(site, {0xE8}))
    {
        return;
    }
    int32_t rel = 0;
    std::memcpy(&rel, reinterpret_cast<const void*>(site + 1), sizeof(rel));
    g_pump = reinterpret_cast<PumpFn>(site + 5 + rel);
    if (Patch::redirectCall(site, reinterpret_cast<const void*>(&waitForRefs)))
    {
        LOG("Object refs: waiting for the server's refs reads its reply");
    }
}
