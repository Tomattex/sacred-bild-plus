#include "game/portal_click.h"

#include "game/layout_check.h"
#include "game/sacred_addr.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/engine.h"
#include "sacred/object.h"
#include "sacred/world.h"
#include "sig.h"

#include <windows.h>
#include <cstdint>
#include <cstring>

namespace
{
    constexpr uint32_t kGate = 802, kGateUnderworld = 1180;     // FX_STARGATE and FX_STARGATE_UW
    // World units to the iso plane (ENG 00622620): 48 and 24 a cell of 53.66563 units.
    constexpr float kIsoX = 48.0f / 53.66563f, kIsoY = 24.0f / 53.66563f;

    // The left click's handler (ENG 006172C0), on foot over an object: `mov ecx, [esp+64h]; mov edx, [esp+68h]`, the point of
    // the ground under the cursor for the event 7, with the object's id in eax. With the point 0, 0 the event's handler (ENG
    // 0053A170) walks to the object's own place, as it does for a rider.
    uintptr_t g_clickPoint = 0;
    // The effects' answer to what class of thing they are for the cursor (ENG 005A61A0, query 1): `xor eax, eax; pop esi;
    // ret 8`, 0 as a living foe, which comes before all else. Only the portals can be under the cursor at all.
    uintptr_t g_class = 0;
    // The cursor's chooser (ENG 00611E70): whether an object's type takes the open hand (ENG 004263C0, called only here), and
    // the look it keeps at [esp+10h].
    uintptr_t g_handCall = 0, g_hand = 0;

    // The rectangle of an effect for the cursor (ENG 005B6680, thiscall (the rectangle, the zoom) -> whether it has one), called
    // for each effect as the objects are drawn. The callers move it by the screen's center less the view's origin.
    struct Box
    {
        int32_t x, y;
        int16_t width, height;
    };
    uintptr_t g_boxCalls[2] = {};

    const Sig::Entry kSigs[] = {
        {"portalBoxFirst", "8B 96 60 0B 00 00 8D 8C 24 88 00 00 00 52 33 DB 51 8B C8", 0x56, Sig::Take::Match, &g_boxCalls[0]},
        {"portalBoxSecond", "8B 96 60 0B 00 00 52 51 8B C8 E8 ?? ?? ?? ?? 84 C0 0F 84 ?? ?? ?? ?? 8B 53 04 8B 8C 24 B8 00 00 00", 10,
            Sig::Take::Match, &g_boxCalls[1]},
        {"portalClickPoint", "8B 4C 24 64 8B 54 24 68 C7 44 24 18 07 00 00 00 89 5C 24 1C 89 5C 24 20 89 5C 24 24 C7 44 24 14", 0,
            Sig::Take::Match, &g_clickPoint},
        {"portalClass", "8B C8 E8 ?? ?? ?? ?? 66 81 66 48 FE FF 33 C0 5E C2 08 00 90 90 90 90 90 90 90 90 90", 13, Sig::Take::Match,
            &g_class},
        {"portalHandCall", "50 E8 ?? ?? ?? ?? 84 C0 0F 84 ?? ?? ?? ?? 8B 56 10 8B 0D ?? ?? ?? ?? 52 E8 ?? ?? ?? ?? 84 C0 74 0C 8B 46 14 "
            "F6 C4 40", 1, Sig::Take::Match, &g_handCall},
        {"portalHand", "50 E8 ?? ?? ?? ?? 84 C0 0F 84 ?? ?? ?? ?? 8B 56 10 8B 0D ?? ?? ?? ?? 52 E8 ?? ?? ?? ?? 84 C0 74 0C 8B 46 14 "
            "F6 C4 40", 2, Sig::Take::Rel32, &g_hand},
    };

    bool isGate(uint32_t type)
    {
        return type == kGate || type == kGateUnderworld;
    }

    uint8_t __fastcall boxOf(const Sacred::cObject* effect, void*, Box* box, float zoom)
    {
        if (!isGate(effect->type) || !(zoom > 0.0f))
        {
            return 0;
        }
        // The view's origin (+14h, on the iso plane) stands at the screen's center; a pixel is `zoom` units of the plane.
        const Sacred::cEngine* engine = Sacred::cEngine::instance();
        const auto* view = engine ? reinterpret_cast<const uint8_t*>(engine->worldView()) : nullptr;
        if (!view)
        {
            return 0;
        }
        int32_t origin[2];
        std::memcpy(origin, view + 0x14, sizeof(origin));
        // The whirl's inside, over the portal's place. The game's was 100 x 200.
        constexpr float kWidth = 140.0f, kHeight = 260.0f;
        const float across = (effect->x - effect->y) * kIsoX, down = (effect->x + effect->y) * kIsoY;
        box->x = origin[0] + static_cast<int32_t>((across - kWidth / 2.0f - origin[0]) / zoom);
        box->y = origin[1] + static_cast<int32_t>((down - kHeight - origin[1]) / zoom);
        box->width = static_cast<int16_t>(kWidth / zoom);
        box->height = static_cast<int16_t>(kHeight / zoom);
        return 1;
    }

    bool __cdecl portal(uint32_t id)
    {
        auto* objects = Sacred::cObjectManager::instance();
        const Sacred::cObject* object = objects && id ? objects->object(id) : nullptr;
        return object && isGate(object->type);
    }

    // The game drops what has its middle a hundred pixels or more from the cursor, the upper and the lower end of a portal.
    decltype(Sacred::Addr::worldPick)::Ptr g_pick = nullptr;

    uint32_t __fastcall pick(Sacred::cWorldView* view, void* edx, int x, int y, uint32_t exclude, int32_t* rect)
    {
        uint32_t picked = g_pick(view, edx, x, y, exclude, rect);
        if (picked || !view || !Sacred::Layout::worldPick())
        {
            return picked;
        }
        auto* objects = Sacred::cObjectManager::instance();
        EnterCriticalSection(&view->pickLock);
        const Sacred::PickEntry* end = view->pickEnd;
        for (const Sacred::PickEntry* e = view->pickBegin; objects && e && e < end && !picked; ++e)
        {
            if (x < e->x || x > e->x + e->width || y < e->y || y > e->y + e->height || e->id == exclude)
            {
                continue;
            }
            const Sacred::cObject* object = objects->object(e->id);
            if (object && isGate(object->type))
            {
                picked = e->id;
                if (rect)
                {
                    rect[0] = e->x;
                    rect[1] = e->y;
                    rect[2] = static_cast<uint16_t>(e->width) | (static_cast<int32_t>(e->height) << 16);
                }
            }
        }
        LeaveCriticalSection(&view->pickLock);
        return picked;
    }

    uint32_t __cdecl openHand()
    {
        return Sacred::Addr::cTextureNames_find(*Sacred::Addr::g_pTextureNames, "mouse_action.tga");
    }

    __declspec(naked) void clickPointStub()
    {
        __asm
        {
            push eax
            push eax
            call portal
            add esp, 4
            test al, al
            pop eax
            jnz place
            mov ecx, [esp + 4 + 0x64]
            mov edx, [esp + 4 + 0x68]
            ret
        place:
            xor ecx, ecx
            xor edx, edx
            ret
        }
    }

    __declspec(naked) void handStub()
    {
        __asm
        {
            cmp dword ptr [esp + 4], 802     // kGate
            je gate
            cmp dword ptr [esp + 4], 1180    // kGateUnderworld
            je gate
            jmp dword ptr [g_hand]
        gate:
            // Not the answer "yes": that would also set the mark of a lit model on the effect.
            call openHand
            mov [esp + 8 + 0x10], eax
            xor eax, eax
            ret 4
        }
    }
}

void PortalClick::install()
{
    if (Sig::resolve(kSigs) != 0 || !Sacred::Addr::g_pTextureNames || !Sacred::Addr::cTextureNames_find)
    {
        LOG("Portal clicks: the code is not the expected one, a click on a portal stays a click on the ground");
        return;
    }
    // xor eax, eax; cmp dword ptr [esp+8], 1; jne $+2; mov al, 3; pop esi; ret 8
    const uint8_t classOf[] = {0x33, 0xC0, 0x83, 0x7C, 0x24, 0x08, 0x01, 0x75, 0x02, 0xB0, 0x03, 0x5E, 0xC2, 0x08, 0x00};
    uint8_t call[8] = {0xE8, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&clickPointStub) - (g_clickPoint + 5));
    std::memcpy(call + 1, &rel, sizeof(rel));
    const bool click = Patch::write(g_clickPoint, call, sizeof(call));
    const bool hand = Patch::redirectCall(g_handCall, reinterpret_cast<const void*>(&handStub));
    const bool last = Patch::write(g_class, classOf, sizeof(classOf));
    bool boxes = true;
    for (uintptr_t site : g_boxCalls)
    {
        boxes = Patch::redirectCall(site, reinterpret_cast<const void*>(&boxOf)) && boxes;
    }
    boxes = Patch::hook(g_pick, Sacred::Addr::worldPick, &pick, "worldPick (portals)") && boxes;
    LOG("Portal clicks: at every zoom {}, into the portal {}, the open hand {}, after foes and people {}", boxes ? "on" : "off", click ? "on" : "off", hand ? "on" : "off",
        last ? "on" : "off");
}
